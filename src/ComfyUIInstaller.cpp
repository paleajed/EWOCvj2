/**
 * ComfyUIInstaller.cpp
 *
 * Implementation of ComfyUI download and installation
 *
 * License: GPL3
 */

#include "ComfyUIInstaller.h"
#include "InstallerLog.h"
#include "InstallVerification.h"
#include "ComfyUILocation.h"
#include "nlohmann/json.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <chrono>
#include <thread>
#include <algorithm>
#include <set>
#include <map>
#include <cstring>
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <shlwapi.h>
#include <shellapi.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#else
#include <curl/curl.h>
#include <sys/statvfs.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <climits>
#endif

namespace fs = std::filesystem;

// Shared across every ComfyUIInstaller instance (and thus every concurrently-downloading LoRA/
// model slot) - see the doc comment on sGlobalActiveConnections in ComfyUIInstaller.h.
std::atomic<int> ComfyUIInstaller::sGlobalActiveConnections{0};

bool ComfyUIInstaller::tryClaimGlobalConnectionSlot() {
    int cur = sGlobalActiveConnections.load();
    while (cur < kGlobalMaxConnections) {
        if (sGlobalActiveConnections.compare_exchange_weak(cur, cur + 1)) return true;
        // compare_exchange_weak refreshed cur to the current value on failure - loop and retry.
    }
    return false;
}

void ComfyUIInstaller::releaseGlobalConnectionSlot() {
    sGlobalActiveConnections.fetch_sub(1);
}

// Shared across every ComfyUIInstaller instance - serializes clone/download/patch/pip-install of
// the ComfyUI LLM Node + Qwen2.5-1.5B-Instruct components (see sharedLlmMutex's doc comment in
// ComfyUIInstaller.h) since Flux Klein and all three LTX backends can each be installed through
// their own instance/thread and now share those two components.
std::mutex ComfyUIInstaller::sharedLlmMutex;

// Serializes the download of the MoGe model (shared by the LTX installers and the SAM 3 installer).
std::mutex ComfyUIInstaller::sharedMogeMutex;

#ifdef __APPLE__
// This installer is deliberately decoupled from Program/mainprogram, so it
// resolves the .app bundle's Contents/Resources itself (mirrors
// Program::Program()'s resourcedir resolution in program.cpp) rather than
// depending on the global Program object.
static std::string getBundleResourceDir() {
    char exePath[PATH_MAX];
    uint32_t exePathSize = sizeof(exePath);
    if (_NSGetExecutablePath(exePath, &exePathSize) != 0) return "";
    std::error_code ec;
    fs::path resolvedExe = fs::canonical(exePath, ec);
    if (ec) return "";
    // resolvedExe is .../EWOCvj2.app/Contents/MacOS/EWOCvj2
    return resolvedExe.parent_path().parent_path().string() + "/Resources";
}
#endif

// ============================================================================
// File-scope helper: get the venv site-packages directory (no subprocess)
// ============================================================================
static std::string getVenvSitePackages(const std::string& installDir) {
    // Works for our own venv and for an adopted user-owned ComfyUI (see ComfyUILocation.h)
    return ComfyUILocation::sitePackages(installDir);
}

// Check if all listed packages exist in the venv site-packages.
// Matches either the importable module directory (e.g. "llama_cpp") or any
// dist-info directory whose name starts with "<pkg>-" (e.g. "llama_cpp_python-0.3.dist-info").
// Avoids spawning a Python process, keeping status checks instant and flash-free.
static bool checkPackagesInSitePackages(const std::string& installDir,
                                         const std::vector<std::string>& packages) {
    std::string sp = getVenvSitePackages(installDir);
    if (!fs::exists(sp)) return false;
    for (const auto& pkg : packages) {
        if (fs::exists(sp + "/" + pkg)) continue;
        // Fallback: scan for a dist-info whose stem starts with "<pkg>-"
        std::string distPrefix = pkg + "-";
        bool found = false;
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(sp, ec)) {
            std::string name = entry.path().filename().string();
            if (name.size() > distPrefix.size() &&
                name.compare(0, distPrefix.size(), distPrefix) == 0 &&
                name.find(".dist-info") != std::string::npos) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

// Return the installed torch version string from torch/version.py, e.g. "2.6.0+cu128".
// Returns empty string if torch is not installed or version cannot be read.
static std::string getTorchVersion(const std::string& installDir) {
    std::string sp = getVenvSitePackages(installDir);
    if (sp.empty()) return "";
    fs::path versionFile = fs::path(sp) / "torch" / "version.py";
    if (!fs::exists(versionFile)) return "";
    std::ifstream f(versionFile.string());
    std::string line;
    while (std::getline(f, line)) {
        // Must be an assignment: __version__ = '2.6.0+cu128'
        // Skip comments and lines where __version__ appears only as a string literal
        auto vpos = line.find("__version__");
        if (vpos == std::string::npos) continue;
        auto eqpos = line.find('=', vpos);
        if (eqpos == std::string::npos) continue;
        // Skip comment lines
        auto hashpos = line.find('#');
        if (hashpos != std::string::npos && hashpos < vpos) continue;
        // Find quoted version string after '='
        auto q1 = line.find_first_of("'\"", eqpos);
        if (q1 == std::string::npos) continue;
        char qc = line[q1];
        auto q2 = line.find(qc, q1 + 1);
        if (q2 == std::string::npos) continue;
        return line.substr(q1 + 1, q2 - q1 - 1);
    }
    return "";
}

// Returns true only if torch is installed with CUDA support (+cuXXX in version).
static bool isTorchCudaInstalled(const std::string& installDir) {
    std::string ver = getTorchVersion(installDir);
    return !ver.empty() && ver.find("+cu") != std::string::npos;
}

// Returns the numeric CUDA version from the torch build tag, e.g. 128 for "+cu128", 130 for "+cu130".
// Returns 0 if torch is not installed or has no CUDA build.
static int getTorchCudaVersionNum(const std::string& installDir) {
    std::string ver = getTorchVersion(installDir);
    auto pos = ver.find("+cu");
    if (pos == std::string::npos) return 0;
    try { return std::stoi(ver.substr(pos + 3)); } catch (...) { return 0; }
}


// Return the installed ComfyUI core version string from comfyui_version.py, e.g. "0.31.0".
// Returns empty string if ComfyUI isn't installed or the version can't be read.
static std::string getComfyUICoreVersion(const std::string& installDir) {
    return ComfyUILocation::versionOfRoot(ComfyUILocation::root(installDir));
}

// Turns "X.Y.Z" into a single comparable integer (X*1e6 + Y*1e3 + Z). Missing/unparsable
// components default to 0, so "0.32" and "0.32.0" compare equal.
static long parseSemverComparable(const std::string& v) {
    return ComfyUILocation::semverComparable(v);
}

// LTX-2.5's diffusion-decoder VAE (decoder.diff_blocks/det_stages/shared_adaln keys)
// needs core support that only landed in ComfyUI v0.32.0 (2026-08-11); v0.33.1
// additionally fixes a float64-device bug in that same decoder. Older cores mis-detect
// the checkpoint as a plain conv VAE and fail with a state_dict shape-mismatch error.
static constexpr const char* LTX25_MIN_COMFYUI_VERSION = "0.33.1";

static bool comfyUICoreSupportsLtx25(const std::string& installDir) {
    std::string ver = getComfyUICoreVersion(installDir);
    if (ver.empty()) return true;  // can't read the version file - don't block the install on it
    return parseSemverComparable(ver) >= parseSemverComparable(LTX25_MIN_COMFYUI_VERSION);
}

// "unet/x" <-> "diffusion_models/x", "clip/x" <-> "text_encoders/x": the other folder ComfyUI also
// reads that model type from. Empty path when the relative path isn't in one of those folders.
static fs::path modelsAlternatePath(const std::string& modelsDir, const std::string& relPath) {
    static const char* pairs[][2] = {
        {"unet/", "diffusion_models/"}, {"diffusion_models/", "unet/"},
        {"clip/", "text_encoders/"}, {"text_encoders/", "clip/"}
    };
    for (const auto& p : pairs) {
        std::string from = p[0];
        if (relPath.compare(0, from.size(), from) == 0) {
            return fs::path(modelsDir) / (std::string(p[1]) + relPath.substr(from.size()));
        }
    }
    return fs::path();
}

// Precondition of the model installers (Flux / LTX): a ComfyUI to put the models into. Our own copy
// must be fully installed (the base installer did that); a user-owned ComfyUI we adopt only needs to
// exist - if it lacks our base custom nodes (Manager, VideoHelperSuite) the model install adds them
// itself (see downloadLtxComponents()/installFluxKleinThread()). Tries adopting an existing ComfyUI
// first; false (with the reason queued for ComfyUILocation::takeRejection()) when one was found but
// can't be used.
static bool comfyUIReadyForModels(const std::string& installDir) {
    if (!ComfyUILocation::isExternal(installDir) && ComfyUIInstaller::isComfyUIInstalled(installDir)) return true;
    if (!ComfyUILocation::adoptExistingIfAny(installDir)) return false;
    if (ComfyUILocation::isExternal(installDir)) {
        // we're about to write into the user's ComfyUI: make sure that's allowed (asks for elevation if not)
        std::string problem;
        if (!ComfyUILocation::ensureWritable(installDir, problem)) {
            ComfyUILocation::setRejection(problem);
            return false;
        }
        return true;
    }
    return ComfyUIInstaller::isComfyUIInstalled(installDir);
}

// ============================================================================
// File-scope helper: strip ANSI escape sequences from a string
// ============================================================================
static std::string stripAnsi(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    bool inEscape = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (inEscape) {
            if ((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z'))
                inEscape = false;
        } else if (s[i] == '\033' && i + 1 < s.size() && s[i+1] == '[') {
            inEscape = true;
            ++i;
        } else {
            out += s[i];
        }
    }
    return out;
}

// ============================================================================
// File-scope helper: flush a string buffer of lines through onLine
// ============================================================================
static void flushLines(std::string& carry, std::function<void(const std::string&)>& onLine) {
    size_t pos;
    while ((pos = carry.find_first_of("\n\r")) != std::string::npos) {
        std::string line = stripAnsi(carry.substr(0, pos));
        carry = carry.substr(pos + 1);
        size_t start = line.find_first_not_of(" \t");
        if (start != std::string::npos) line = line.substr(start);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
        if (!line.empty()) onLine(line);
    }
}

// ============================================================================
// File-scope helper: run a command, read stdout+stderr line-by-line (splitting
// on both \n and \r), call onLine for each non-empty line. Returns exit code.
//
// On Windows we use CreateProcess + anonymous pipe instead of _popen/_pclose.
// _popen routes through cmd.exe which cannot find the MSYS2 DLLs that git needs,
// causing STATUS_DLL_INIT_FAILED (0xC0000142 / -1073741502). CreateProcess
// inherits the current process environment where the DLLs are already resolved.
// ============================================================================
static int runCommandCaptureRaw(const std::string& cmd,
                                 std::function<void(const std::string&)> onLine);

// Logged wrapper: the command, its output (throttled) and its exit code go to the console/log file
static int runCommandCapture(const std::string& cmd,
                              std::function<void(const std::string&)> onLine) {
    InstallerLog::command("ComfyUIInstaller", cmd);
    int rc = runCommandCaptureRaw(cmd, [&](const std::string& line) {
        InstallerLog::output("ComfyUIInstaller", line);
        if (onLine) onLine(line);
    });
    if (rc == -1) InstallerLog::error("ComfyUIInstaller", "could not start: " + cmd);
    InstallerLog::commandResult("ComfyUIInstaller", rc, rc != 0 ? cmd : "");
    return rc;
}

static int runCommandCaptureRaw(const std::string& cmd,
                                 std::function<void(const std::string&)> onLine) {
#ifdef _WIN32
    // Create an anonymous pipe: child writes, parent reads
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;  // child inherits write end

    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return -1;
    // Make read end non-inheritable so child doesn't get it
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError  = hWrite;  // merge stderr → stdout
    si.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi = {};
    // CreateProcess needs a mutable copy of the command string
    std::string cmdCopy = cmd;
    if (!CreateProcessA(NULL, &cmdCopy[0], NULL, NULL, TRUE,
                        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(hRead);
        CloseHandle(hWrite);
        return -1;
    }
    // Parent must close write end so ReadFile returns EOF when child exits
    CloseHandle(hWrite);

    char buf[2048];
    std::string carry;
    DWORD bytesRead;
    while (ReadFile(hRead, buf, sizeof(buf) - 1, &bytesRead, NULL) && bytesRead > 0) {
        buf[bytesRead] = '\0';
        carry += buf;
        flushLines(carry, onLine);
    }
    // Flush any remaining partial line
    if (!carry.empty()) {
        std::string line = stripAnsi(carry);
        size_t start = line.find_first_not_of(" \t");
        if (start != std::string::npos) line = line.substr(start);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
        if (!line.empty()) onLine(line);
    }

    CloseHandle(hRead);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return static_cast<int>(exitCode);

#else
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return -1;

    char buf[2048];
    std::string carry;
    while (fgets(buf, sizeof(buf), pipe)) {
        carry += buf;
        flushLines(carry, onLine);
    }
    if (!carry.empty()) {
        std::string line = stripAnsi(carry);
        size_t start = line.find_first_not_of(" \t");
        if (start != std::string::npos) line = line.substr(start);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
        if (!line.empty()) onLine(line);
    }
    return pclose(pipe);
#endif
}

// ============================================================================
// ComfyUILocation: parts that need to run processes (kept out of the header, which must not pull in
// windows.h - winsock2.h has to come first, see project notes)
// ============================================================================
namespace ComfyUILocation {

// pip is not a given in an adopted environment: ComfyUI Desktop creates its venv with uv, which
// doesn't seed pip. Checks once per interpreter and bootstraps it with the stdlib's ensurepip.
bool ensurePip(const std::string& pythonExe) {
    static std::mutex m;
    static std::set<std::string> done;
    std::lock_guard<std::mutex> lock(m);
    if (pythonExe.empty() || done.count(pythonExe)) return true;

    auto run = [&](const std::string& args) {
        return runCommandCapture("\"" + pythonExe + "\" " + args, [](const std::string& l) {
            printf("[ComfyUILocation] %s\n", l.c_str());
        });
    };
    bool ok = (run("-m pip --version") == 0);
    if (!ok) {
        printf("[ComfyUILocation] pip missing in %s - bootstrapping with ensurepip\n", pythonExe.c_str());
        ok = (run("-m ensurepip --upgrade") == 0) && (run("-m pip --version") == 0);
    }
    if (ok) done.insert(pythonExe);
    else printf("[ComfyUILocation] could not get pip into %s\n", pythonExe.c_str());
    return ok;
}

// Can we create a file in `dir` (creating the dir if need be)?
static bool canWriteDir(const std::string& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::string probe = dir + "/.ewocvj2_write_test";
    {
        std::ofstream f(probe, std::ios::trunc);
        if (!f) return false;
        f << "x";
    }
    fs::remove(probe, ec);
    return true;
}

static std::string nearestExistingDir(std::string dir) {
    std::error_code ec;
    while (!dir.empty() && !fs::exists(dir, ec)) {
        std::string parent = fs::path(dir).parent_path().string();
        if (parent == dir) return "";
        dir = parent;
    }
    return dir;
}

bool ensureWritable(const std::string& installDir, std::string& problem) {
    problem.clear();
    if (!isExternal(installDir)) return true;

    // result per install dir: once the user has answered (or it worked), don't ask again this session
    static std::mutex m;
    static std::map<std::string, std::string> results;   // installDir -> problem ("" = fine)
    std::lock_guard<std::mutex> lock(m);
    auto it = results.find(installDir);
    if (it != results.end()) { problem = it->second; return problem.empty(); }

    // everything we put into / change in the user's ComfyUI
    std::vector<std::string> dirs = { modelsDir(installDir), customNodesDir(installDir) };
    std::string sp = sitePackages(installDir);
    if (!sp.empty()) dirs.push_back(sp);

    auto findBad = [&]() {
        std::vector<std::string> bad;
        for (const auto& d : dirs) {
            if (!canWriteDir(d)) bad.push_back(nearestExistingDir(d));
        }
        return bad;
    };

    std::vector<std::string> bad = findBad();
#ifdef _WIN32
    if (!bad.empty()) {
        // Typically ComfyUI Desktop installed for all users / into a protected folder. Ask for
        // administrator rights ONCE (a single UAC prompt), only to grant the current user modify rights on
        // those folders; everything else then runs unelevated.
        const char* dom = std::getenv("USERDOMAIN");
        const char* usr = std::getenv("USERNAME");
        if (usr) {
            std::string account = (dom ? std::string(dom) + "\\" : std::string()) + usr;
            std::string cmds;
            for (const auto& b : bad) {
                if (b.empty()) continue;
                std::string winPath = b;
                for (auto& c : winPath) if (c == '/') c = '\\';
                if (!cmds.empty()) cmds += " & ";
                cmds += "icacls \"" + winPath + "\" /grant \"" + account + ":(OI)(CI)M\" /C /Q";
            }
            printf("[ComfyUILocation] no write access to the ComfyUI folders - requesting elevation: %s\n", cmds.c_str());
            std::string params = "/S /C \"" + cmds + "\"";
            SHELLEXECUTEINFOA sei = {};
            sei.cbSize = sizeof(sei);
            sei.fMask = SEE_MASK_NOCLOSEPROCESS;
            sei.lpVerb = "runas";
            sei.lpFile = "cmd.exe";
            sei.lpParameters = params.c_str();
            sei.nShow = SW_HIDE;
            if (ShellExecuteExA(&sei) && sei.hProcess) {
                WaitForSingleObject(sei.hProcess, 180000);
                CloseHandle(sei.hProcess);
            } else {
                printf("[ComfyUILocation] elevation was declined or failed (error %lu)\n", (unsigned long)GetLastError());
            }
            bad = findBad();
        }
    }
#endif
    if (!bad.empty()) {
        printf("[ComfyUILocation] still no write access to %s\n", bad.front().c_str());
        problem = "No permission to write to your ComfyUI folders.";
    }
    results[installDir] = problem;
    return problem.empty();
}

} // namespace ComfyUILocation

// ============================================================================
// Constructor / Destructor
// ============================================================================

ComfyUIInstaller::ComfyUIInstaller() {
}

ComfyUIInstaller::~ComfyUIInstaller() {
    cancelInstallation();
    if (installThread && installThread->joinable()) {
        installThread->join();
    }
}

// ============================================================================
// Installation Methods
// ============================================================================

bool ComfyUIInstaller::installComfyUIBase(const InstallConfig& config) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }

    // Validate config
    if (config.installDir.empty()) {
        setError("Installation directory not specified");
        return false;
    }

    // Check disk space
    int64_t required = getRequiredDiskSpace(InstallComponent::COMFYUI_BASE);
    int64_t available = getFreeDiskSpace(config.installDir);
    if (available > 0 && available < required) {
        setError("Insufficient disk space. Required: " + formatSize(required) +
                 ", Available: " + formatSize(available));
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    // Start installation in background thread
    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installComfyUIBaseThread, this, config);

    return true;
}

bool ComfyUIInstaller::installFluxKlein(const InstallConfig& config) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }

    if (config.installDir.empty()) {
        setError("Installation directory not specified");
        return false;
    }

    // Check if ComfyUI base is installed
    if (!comfyUIReadyForModels(config.installDir)) {
        setError(ComfyUILocation::peekRejection().empty() ? "ComfyUI base must be installed first"
                                                         : "The ComfyUI found on this computer cannot be used");
        return false;
    }

    // Check disk space
    int64_t required = getRequiredDiskSpace(InstallComponent::FLUX_KLEIN);
    int64_t available = getFreeDiskSpace(config.installDir);
    if (available > 0 && available < required) {
        setError("Insufficient disk space. Required: " + formatSize(required) +
                 ", Available: " + formatSize(available));
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installFluxKleinThread, this, config);

    return true;
}

bool ComfyUIInstaller::installLtxBF16(const InstallConfig& config) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }
    if (config.installDir.empty()) {
        setError("Installation directory not specified");
        return false;
    }
    if (!comfyUIReadyForModels(config.installDir)) {
        setError(ComfyUILocation::peekRejection().empty() ? "ComfyUI base must be installed first"
                                                         : "The ComfyUI found on this computer cannot be used");
        return false;
    }
    if (config.hfToken.empty() &&
        !isComponentInstalled(getLtxClipBF16Component(), config.installDir)) {
        setError("A HuggingFace access token is required to download the gated LTX-2.5 weights");
        return false;
    }

    // An update that only adds the Licon MSR LoRA + node pack needs ~1GB, not the full model's
    int64_t required = isLtxBF16UpdateAvailable(config.installDir)
        ? 2LL * 1024 * 1024 * 1024 : getRequiredDiskSpace(InstallComponent::LTX_BF16);
    int64_t available = getFreeDiskSpace(config.installDir);
    if (available > 0 && available < required) {
        setError("Insufficient disk space. Required: " + formatSize(required) +
                 ", Available: " + formatSize(available));
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installLtxBF16Thread, this, config);

    return true;
}

bool ComfyUIInstaller::installLtxNVFP4(const InstallConfig& config) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }
    if (config.installDir.empty()) {
        setError("Installation directory not specified");
        return false;
    }
    if (!comfyUIReadyForModels(config.installDir)) {
        setError(ComfyUILocation::peekRejection().empty() ? "ComfyUI base must be installed first"
                                                         : "The ComfyUI found on this computer cannot be used");
        return false;
    }
    if (config.hfToken.empty() &&
        !isComponentInstalled(getLtxClipInt8ConvrotComponent(), config.installDir)) {
        // Fast Blackwell and Consumer share the int8-convrot text encoder; skip the token
        // requirement only if it's already on disk from the other one of the two.
        setError("A HuggingFace access token is required to download the gated LTX-2.5 text encoder");
        return false;
    }

    int64_t required = isLtxNVFP4UpdateAvailable(config.installDir)
        ? 2LL * 1024 * 1024 * 1024 : getRequiredDiskSpace(InstallComponent::LTX_NVFP4);
    int64_t available = getFreeDiskSpace(config.installDir);
    if (available > 0 && available < required) {
        setError("Insufficient disk space. Required: " + formatSize(required) +
                 ", Available: " + formatSize(available));
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installLtxNVFP4Thread, this, config);

    return true;
}

bool ComfyUIInstaller::installLtxGGUF(const InstallConfig& config) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }
    if (config.installDir.empty()) {
        setError("Installation directory not specified");
        return false;
    }
    if (!comfyUIReadyForModels(config.installDir)) {
        setError(ComfyUILocation::peekRejection().empty() ? "ComfyUI base must be installed first"
                                                         : "The ComfyUI found on this computer cannot be used");
        return false;
    }
    if (config.hfToken.empty() &&
        !isComponentInstalled(getLtxClipInt8ConvrotComponent(), config.installDir)) {
        // Fast Blackwell and Consumer share the int8-convrot text encoder; skip the token
        // requirement only if it's already on disk from the other one of the two.
        setError("A HuggingFace access token is required to download the gated LTX-2.5 text encoder");
        return false;
    }

    int64_t required = isLtxGGUFUpdateAvailable(config.installDir)
        ? 2LL * 1024 * 1024 * 1024 : getRequiredDiskSpace(InstallComponent::LTX_GGUF);
    int64_t available = getFreeDiskSpace(config.installDir);
    if (available > 0 && available < required) {
        setError("Insufficient disk space. Required: " + formatSize(required) +
                 ", Available: " + formatSize(available));
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installLtxGGUFThread, this, config);

    return true;
}

bool ComfyUIInstaller::installLocalLora(const std::string& localFilePath, const std::string& installDir) {
    clearError();
    if (!fileExists(localFilePath)) {
        setError("LoRA file not found: " + localFilePath);
        return false;
    }

    std::string lorasDir = ComfyUILocation::modelsDir(installDir) + "/loras";
    if (!createDirectories(lorasDir)) {
        setError("Failed to create loras directory: " + lorasDir);
        return false;
    }

    std::string filename = fs::path(localFilePath).filename().string();
    std::string destPath = lorasDir + "/" + filename;
    std::error_code ec;
    fs::copy_file(localFilePath, destPath, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        setError("Failed to copy LoRA file: " + ec.message());
        return false;
    }

    return true;
}

bool ComfyUIInstaller::isLoraInstalled(const std::string& installDir, const std::string& filename) {
    return fs::exists(ComfyUILocation::findModelFile(installDir, "loras/" + filename));
}

std::vector<std::string> ComfyUIInstaller::listInstalledLoras(const std::string& installDir) {
    std::vector<std::string> result;

    std::vector<std::string> lorasDirs = { ComfyUILocation::modelsDir(installDir) + "/loras" };
    for (const auto& d : ComfyUILocation::extraModelsDirs(installDir)) lorasDirs.push_back(d + "/loras");
    std::error_code ec;
    for (const auto& lorasDir : lorasDirs) {
        if (!fs::exists(lorasDir, ec) || ec) continue;
        for (const auto& entry : fs::directory_iterator(lorasDir, ec)) {
            if (ec) break;
            if (!entry.is_regular_file()) continue;

            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".safetensors" || ext == ".pt" || ext == ".ckpt") {
                result.push_back(entry.path().filename().string());
            }
        }
    }

    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

bool ComfyUIInstaller::installLoraFromUrl(const std::string& url, const std::string& filename,
                                           const InstallConfig& config) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }
    if (config.installDir.empty()) {
        setError("Installation directory not specified");
        return false;
    }
    if (url.empty() || filename.empty()) {
        setError("LoRA URL and filename are required");
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installLoraFromUrlThread,
                                                    this, url, filename, config);

    return true;
}

void ComfyUIInstaller::installLoraFromUrlThread(std::string url, std::string filename, InstallConfig config) {
    InstallProgress prog;
    prog.state = InstallProgress::State::DOWNLOADING;
    prog.status = "Downloading LoRA: " + filename;
    prog.currentFile = filename;
    prog.filesTotal = 1;
    updateProgress(prog);

    std::string lorasDir = ComfyUILocation::modelsDir(config.installDir) + "/loras";
    if (!createDirectories(lorasDir)) {
        setError("Failed to create loras directory: " + lorasDir);
        prog.state = InstallProgress::State::FAILED;
        prog.errorMessage = getLastError();
        prog.status = "Failed to create loras directory";
        updateProgress(prog);
        installing.store(false);
        return;
    }

    std::string localPath = lorasDir + "/" + filename;
    if (!downloadFileWithResume(url, localPath)) {
        prog.state = InstallProgress::State::FAILED;
        prog.status = "Failed to download LoRA";
        prog.errorMessage = getLastError();
        updateProgress(prog);
        installing.store(false);
        return;
    }

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "LoRA installed: " + filename;
    prog.filesCompleted = 1;
    prog.percentComplete = 100.0f;
    updateProgress(prog);
    installing.store(false);
}

bool ComfyUIInstaller::installAll(const InstallConfig& config) {
    if (installing.load()) {
        std::string errMsg = "Installation already in progress";
        setError(errMsg);
        std::lock_guard<std::mutex> lock(progressMutex);
        progress.state = InstallProgress::State::FAILED;
        progress.status = "FAILED: " + errMsg;
        if (progressCallback) progressCallback(progress);
        printf("[Installer] %s\n", errMsg.c_str());
        return false;
    }

    if (config.installDir.empty()) {
        std::string errMsg = "Installation directory not specified";
        setError(errMsg);
        std::lock_guard<std::mutex> lock(progressMutex);
        progress.state = InstallProgress::State::FAILED;
        progress.status = "FAILED: " + errMsg;
        if (progressCallback) progressCallback(progress);
        printf("[Installer] %s\n", errMsg.c_str());
        return false;
    }

    // Check disk space for selected components
    int64_t required = getRequiredDiskSpace(InstallComponent::COMFYUI_BASE);
    if (config.installFluxKlein) required += getRequiredDiskSpace(InstallComponent::FLUX_KLEIN);
    int64_t available = getFreeDiskSpace(config.installDir);
    if (available > 0 && available < required) {
        std::string errMsg = "Insufficient disk space. Required: " + formatSize(required) +
                             ", Available: " + formatSize(available);
        setError(errMsg);
        // Notify via progress callback so the UI can display the error
        {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.state = InstallProgress::State::FAILED;
            progress.errorMessage = errMsg;
            progress.status = "FAILED: " + errMsg;
            if (progressCallback) {
                progressCallback(progress);
            }
        }
        printf("[Installer] %s\n", errMsg.c_str());
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);
    runningInstallAll.store(true);  // Prevents sub-threads from clearing installing flag

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&ComfyUIInstaller::installAllThread, this, config);

    return true;
}

void ComfyUIInstaller::cancelInstallation() {
    shouldCancel.store(true);
}

InstallProgress ComfyUIInstaller::getProgress() const {
    std::lock_guard<std::mutex> lock(progressMutex);
    return progress;
}

void ComfyUIInstaller::setProgressCallback(std::function<void(const InstallProgress&)> callback) {
    std::lock_guard<std::mutex> lock(progressMutex);
    progressCallback = std::move(callback);
}

// ============================================================================
// Verification Methods
// ============================================================================

bool ComfyUIInstaller::isComfyUIInstalled(const std::string& installDir) {
    // The venv Python executable is essential — without it nothing works.
    // Check it first regardless of any manifest, since the manifest may
    // pre-date the venv requirement or reflect a partial install.
    fs::path comfyPath = ComfyUILocation::root(installDir);
    fs::path venvPython = ComfyUILocation::python(installDir);
    if (!fs::exists(comfyPath / "main.py") || !fs::exists(venvPython)) {
        return false;
    }

    // A user-owned ComfyUI we adopted has no manifest of ours - judge it by its components
    // (our Manager / VideoHelperSuite nodes) like the no-manifest fallback below
    if (ComfyUILocation::isExternal(installDir)) {
        return getMissingComponents(getComfyUIBaseComponents(), installDir).empty();
    }

    // Check manifest for verified installation
    auto result = InstallVerification::verifyInstallation(installDir, "comfyui_base");
    if (result.isValid()) {
        return true;
    }

    // Fall back to component-based checking (for backwards compatibility)
    // But only if manifest doesn't exist (not if it exists but verification failed)
    if (!result.manifestExists) {
        auto components = getComfyUIBaseComponents();
        auto missing = getMissingComponents(components, installDir);
        return missing.empty();
    }

    // Manifest exists but verification failed - installation is incomplete/corrupted
    return false;
}

bool ComfyUIInstaller::isFluxKleinInstalled(const std::string& installDir) {
    // Always check if all components exist (handles case where new components were added)
    auto components = getFluxKleinComponents();
    auto missing = getMissingComponents(components, installDir);
    if (!missing.empty()) {
        printf("[FluxKlein] isFluxKleinInstalled: missing %zu component(s):\n", missing.size());
        for (const auto& m : missing) printf("[FluxKlein]   - %s\n", m.id.c_str());
        for (const auto& c : components) {
            bool ok = isComponentInstalled(c, installDir);
            printf("[FluxKlein]   component '%s': %s\n", c.id.c_str(), ok ? "OK" : "MISSING");
        }
        return false;
    }

    // Check manifest only for incomplete (interrupted) installations.
    // Don't fail on size mismatches — the component check above already verified
    // file sizes with current constants; an old manifest may carry stale expected sizes.
    auto result = InstallVerification::verifyInstallation(installDir, "flux_klein");
    if (result.manifestExists && !result.manifestComplete) {
        printf("[FluxKlein] isFluxKleinInstalled: manifest incomplete (install was interrupted)\n");
        return false;
    }

    std::vector<std::string> requiredPkgs = {"gguf", "transformers", "accelerate"};
#ifndef _WIN32
    requiredPkgs.push_back("llama_cpp_python");
#endif
    if (!checkPackagesInSitePackages(installDir, requiredPkgs)) {
        printf("[FluxKlein] isFluxKleinInstalled: missing pip packages\n");
        return false;
    }
#ifdef __APPLE__
    if (getTorchVersion(installDir).empty()) {
        printf("[FluxKlein] isFluxKleinInstalled: torch not found\n");
        return false;
    }
#else
    if (!isTorchCudaInstalled(installDir)) {
        printf("[FluxKlein] isFluxKleinInstalled: CUDA torch not found (version='%s')\n",
               getTorchVersion(installDir).c_str());
        return false;
    }
#endif

    printf("[FluxKlein] isFluxKleinInstalled: OK\n");
    return true;
}

bool ComfyUIInstaller::isLtxBF16Installed(const std::string& installDir) {
    auto components = getLtxBF16Components();
    auto missing = getMissingComponents(components, installDir);
    if (!missing.empty()) return false;

    auto result = InstallVerification::verifyInstallation(installDir, "ltx_bf16");
    if (result.manifestExists && !result.manifestComplete) return false;

    return true;
}

bool ComfyUIInstaller::isLtxNVFP4Installed(const std::string& installDir) {
    auto components = getLtxNVFP4Components();
    auto missing = getMissingComponents(components, installDir);
    if (!missing.empty()) return false;

    auto result = InstallVerification::verifyInstallation(installDir, "ltx_nvfp4");
    if (result.manifestExists && !result.manifestComplete) return false;

    return true;
}

bool ComfyUIInstaller::isLtxGGUFInstalled(const std::string& installDir) {
    auto components = getLtxGGUFComponents();
    auto missing = getMissingComponents(components, installDir);
    if (!missing.empty()) return false;

    auto result = InstallVerification::verifyInstallation(installDir, "ltx_gguf");
    if (result.manifestExists && !result.manifestComplete) return false;

    return true;
}

// Components that arrived after the first LTX release (Licon MSR): when these are the ONLY
// thing missing from an otherwise-complete variant, that's an update, not a broken install.
static bool ltxUpdateOnlyMissing(const std::vector<ModelComponent>& components,
                                  const std::string& installDir) {
    auto missing = ComfyUIInstaller::getMissingComponents(components, installDir);
    if (missing.empty()) return false;
    for (const auto& m : missing) {
        if (m.id != "ltx_licon_msr_custom_nodes" && m.id != "ltx_promptrelay_custom_nodes" &&
            m.id != "ltx_lora_presets") return false;
    }
    return true;
}

bool ComfyUIInstaller::isLtxBF16UpdateAvailable(const std::string& installDir) {
    return ltxUpdateOnlyMissing(getLtxBF16Components(), installDir);
}

bool ComfyUIInstaller::isLtxNVFP4UpdateAvailable(const std::string& installDir) {
    return ltxUpdateOnlyMissing(getLtxNVFP4Components(), installDir);
}

bool ComfyUIInstaller::isLtxGGUFUpdateAvailable(const std::string& installDir) {
    return ltxUpdateOnlyMissing(getLtxGGUFComponents(), installDir);
}

bool ComfyUIInstaller::detectNvidiaGPU(std::string& gpuNameOut) {
    gpuNameOut.clear();
#ifdef __APPLE__
    return false;
#else
    std::string first;
    int rc = InstallerLog::runLogged("ComfyUIInstaller", "nvidia-smi --query-gpu=name --format=csv,noheader", 15000,
        [&first](const std::string& line) {
            if (first.empty() && line.find_first_not_of(" \t") != std::string::npos) first = line;
        });
    if (rc != 0 || first.empty()) {
        InstallerLog::step("ComfyUIInstaller", "no NVIDIA GPU detected");
        return false;
    }
    size_t s = first.find_first_not_of(" \t"), e = first.find_last_not_of(" \t\r\n");
    gpuNameOut = first.substr(s, e - s + 1);
    InstallerLog::step("ComfyUIInstaller", "NVIDIA GPU detected: " + gpuNameOut);
    return true;
#endif
}

const std::vector<int>& ComfyUIInstaller::torchCudaBuilds() {
    static const std::vector<int> builds = []() {
        const char* src = "ComfyUIInstaller";
        // highest compute capability of all GPUs x10 (8.9 -> 89), 0 = unknown: the newest card decides,
        // an older second card may then be left unsupported by the chosen build
        int maxCC = 0;
        int driver = 0;     // driver major version (581.57 -> 581), 0 = unknown
        auto parseDriver = [&driver](const std::string& s) {
            if (driver) return;
            size_t p = s.find_first_of("0123456789");
            if (p == std::string::npos) return;
            try { driver = std::stoi(s.substr(p)); } catch (...) {}
        };
        int rc = InstallerLog::runLogged(src, "nvidia-smi --query-gpu=compute_cap,driver_version --format=csv,noheader",
            15000, [&](const std::string& line) {
                size_t comma = line.find(',');
                if (comma == std::string::npos) return;
                std::string ccs = line.substr(0, comma);
                size_t p = ccs.find_first_of("0123456789");
                if (p == std::string::npos) return;
                try {
                    int cc = (int)(std::stod(ccs.substr(p)) * 10.0 + 0.5);
                    if (cc > maxCC) maxCC = cc;
                } catch (...) { return; }
                parseDriver(line.substr(comma + 1));
            });
        if (rc != 0 || !driver) {
            // drivers older than 510 don't know the compute_cap field: ask for the driver version alone
            maxCC = 0;
            InstallerLog::runLogged(src, "nvidia-smi --query-gpu=driver_version --format=csv,noheader", 15000,
                [&](const std::string& line) { parseDriver(line); });
        }

        std::vector<int> b;
        bool modernArch = maxCC == 0 || maxCC >= 75;   // Turing or newer (or unknown)
        if (modernArch && driver >= 580) b.push_back(130);
        if (modernArch && (driver >= 570 || driver == 0)) b.push_back(128);
        if (maxCC < 100) b.push_back(126);             // Blackwell needs cu128+
        if (b.empty()) b.push_back(128);

        std::string list;
        for (int c : b) list += (list.empty() ? "cu" : ", cu") + std::to_string(c);
        InstallerLog::step(src, "PyTorch CUDA build choice: " + list + " (compute capability " +
                           (maxCC ? std::to_string(maxCC / 10) + "." + std::to_string(maxCC % 10) : "unknown") +
                           ", driver " + (driver ? std::to_string(driver) : "unknown") + ")");
        return b;
    }();
    return builds;
}

std::string ComfyUIInstaller::torchIndexUrl(int cuda) {
    return "https://download.pytorch.org/whl/cu" + std::to_string(cuda);
}

std::string ComfyUIInstaller::torchCudaLabel(int cuda) {
    return "CUDA " + std::to_string(cuda / 10) + "." + std::to_string(cuda % 10);
}

int ComfyUIInstaller::torchCudaOf(const std::string& pythonExe, bool& works) {
    works = false;
    if (pythonExe.empty() || !fs::exists(pythonExe)) return 0;
    int cuda = 0;
    std::string cmd = "\"" + pythonExe + "\" -c \"import torch;print('TORCHCUDA', torch.version.cuda);"
                      "t=torch.ones(1,device='cuda');print('TORCHOK', int((t+1).sum().item()))\"";
    InstallerLog::runLogged("ComfyUIInstaller", cmd, 120000, [&](const std::string& line) {
        size_t p = line.find("TORCHCUDA ");
        if (p != std::string::npos) {
            std::string v = line.substr(p + 10);      // "12.8", "13.0" or "None"
            size_t dot = v.find('.');
            if (dot != std::string::npos) {
                try { cuda = std::stoi(v.substr(0, dot)) * 10 + std::stoi(v.substr(dot + 1, 1)); } catch (...) { cuda = 0; }
            }
        }
        if (line.find("TORCHOK 2") != std::string::npos) works = true;
    });
    return cuda;
}

bool ComfyUIInstaller::torchCudaCurrent(const std::string& pythonExe) {
    bool works = false;
    int cuda = torchCudaOf(pythonExe, works);
    int want = torchCudaBuilds().front();
    InstallerLog::step("ComfyUIInstaller", "PyTorch in " + pythonExe + ": " +
        (cuda ? "cu" + std::to_string(cuda) : std::string("none/CPU-only")) +
        (works ? ", runs on the GPU" : ", does not run on the GPU") + "; wanted cu" + std::to_string(want));
    return works && cuda >= want;
}

bool ComfyUIInstaller::detectBlackwellGPU(std::string& gpuNameOut) {
    gpuNameOut.clear();
#ifdef __APPLE__
    // No NVIDIA GPUs on modern Macs / no nvidia-smi to shell out to.
    return false;
#else
    std::string output;
#ifdef _WIN32
    // Redirect nvidia-smi's stdout through a temp file - simplest portable capture on Windows.
    std::string tempFile = fs::temp_directory_path().string() + "\\ewocvj2_nvidia_smi_" +
                            std::to_string(GetCurrentProcessId()) + ".txt";
    std::string cmd = "nvidia-smi --query-gpu=name,compute_cap --format=csv,noheader > \"" +
                       tempFile + "\" 2>nul";
    int rc = std::system(cmd.c_str());
    if (rc == 0 && fs::exists(tempFile)) {
        std::ifstream in(tempFile);
        std::stringstream ss;
        ss << in.rdbuf();
        output = ss.str();
    }
    std::error_code ec;
    fs::remove(tempFile, ec);
    if (rc != 0) return false;
#else
    FILE* pipe = popen("nvidia-smi --query-gpu=name,compute_cap --format=csv,noheader 2>/dev/null", "r");
    if (!pipe) return false;
    char buffer[512];
    while (fgets(buffer, sizeof(buffer), pipe)) {
        output += buffer;
    }
    int rc = pclose(pipe);
    if (rc != 0) return false;
#endif

    // Each line looks like: "NVIDIA GeForce RTX 5090, 12.0"
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        size_t commaPos = line.rfind(',');
        if (commaPos == std::string::npos) continue;
        std::string name = line.substr(0, commaPos);
        std::string capStr = line.substr(commaPos + 1);
        // Trim whitespace
        auto trim = [](std::string& s) {
            size_t start = s.find_first_not_of(" \t\r\n");
            size_t end = s.find_last_not_of(" \t\r\n");
            s = (start == std::string::npos) ? "" : s.substr(start, end - start + 1);
        };
        trim(name);
        trim(capStr);
        try {
            float cap = std::stof(capStr);
            if (cap >= 10.0f) {
                gpuNameOut = name;
                return true;
            }
        } catch (...) {
            continue;
        }
    }
    return false;
#endif
}

int64_t ComfyUIInstaller::getRequiredDiskSpace(InstallComponent component) {
    switch (component) {
        case InstallComponent::COMFYUI_BASE:
            // ComfyUI portable (~2.5GB compressed, ~4GB extracted)
            return 5LL * 1024 * 1024 * 1024;  // 5GB with safety margin

        case InstallComponent::FLUX_KLEIN:
            // Klein GGUF (2.41GB) + Qwen3 4B (7.49GB) + flux2-vae (0.31GB) = ~10.2GB
            return 11LL * 1024 * 1024 * 1024;  // 11GB with safety margin

        case InstallComponent::LTX_BF16:
            // Dev transformer (~44GB, exact size unknown - gated repo) + bf16 text encoder
            // (~24GB) + shared VAE (~1.4GB)
            return 75LL * 1024 * 1024 * 1024;  // 75GB with safety margin

        case InstallComponent::LTX_NVFP4:
            // Distilled NVFP4 transformer (~22.1GB, rockerBOO's comfy_quant-fixed convrot
            // re-tag) + shared quantized text encoder (~8.3GB) + shared VAE (~1.4GB)
            return 38LL * 1024 * 1024 * 1024;  // 38GB with safety margin

        case InstallComponent::LTX_GGUF:
            // Distilled GGUF Q4_K_M transformer (~14GB) + shared quantized text encoder (~8.3GB) + shared VAE (~1.4GB)
            return 26LL * 1024 * 1024 * 1024;  // 26GB with safety margin

        default:
            return 0;
    }
}

int64_t ComfyUIInstaller::getDownloadSize(InstallComponent component) {
    switch (component) {
        case InstallComponent::COMFYUI_BASE:
            return 0;  // ComfyUI is installed via git clone, no archive to download

        case InstallComponent::FLUX_KLEIN:
            return FLUX_KLEIN_GGUF_SIZE + FLUX_KLEIN_QWEN_SIZE + FLUX_KLEIN_VAE_SIZE;

        case InstallComponent::LTX_BF16:
            // LTX_BF16_UNET_SIZE (~44GB) and LTX_CLIP_BF16_SIZE (~24GB) are both 0 (gated
            // repo, exact size unknown without a token) - add a flat estimate so this
            // preflight check doesn't silently under-count required disk space.
            return LTX_BF16_UNET_SIZE + LTX_CLIP_BF16_SIZE + LTX_VAE_SIZE +
                   70LL * 1024 * 1024 * 1024;  // ~44GB transformer + ~24GB text encoder, rounded up

        case InstallComponent::LTX_NVFP4:
            // LTX_CLIP_INT8CONVROT_SIZE is 0 (gated, exact size unknown) - add a flat
            // estimate (~12GB) so this doesn't under-count required disk space.
            return LTX_NVFP4_UNET_SIZE + LTX_CLIP_INT8CONVROT_SIZE + LTX_VAE_SIZE +
                   13LL * 1024 * 1024 * 1024;

        case InstallComponent::LTX_GGUF:
            return LTX_GGUF_UNET_SIZE + LTX_CLIP_INT8CONVROT_SIZE + LTX_VAE_SIZE +
                   13LL * 1024 * 1024 * 1024;

        default:
            return 0;
    }
}

std::string ComfyUIInstaller::formatSize(int64_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unitIndex = 0;
    double size = static_cast<double>(bytes);

    while (size >= 1024.0 && unitIndex < 4) {
        size /= 1024.0;
        unitIndex++;
    }

    std::ostringstream oss;
    oss.precision(2);
    oss << std::fixed << size << " " << units[unitIndex];
    return oss.str();
}

// ============================================================================
// Prerequisites Detection and Installation
// ============================================================================

bool ComfyUIInstaller::checkPrerequisites() {
    std::string pythonPath;
    bool git = isGitInstalled();
    bool py = isPython312Installed(pythonPath);
    InstallerLog::step("ComfyUIInstaller", std::string("prerequisites: git ") + (git ? "found" : "NOT found") +
                       ", python 3.12 " + (py ? "found (" + pythonPath + ")" : "NOT found"));
    return git && py;
}

bool ComfyUIInstaller::isGitInstalled() {
#ifdef _WIN32
    // Check common installation paths (cmd\git.exe is the preferred native wrapper)
    std::vector<std::string> searchPaths = {
        "C:\\Program Files\\Git\\cmd\\git.exe",
        "C:\\Program Files (x86)\\Git\\cmd\\git.exe",
        "C:\\Git\\cmd\\git.exe",
        "C:\\Program Files\\Git\\bin\\git.exe",
        "C:\\Program Files (x86)\\Git\\bin\\git.exe"
    };

    for (const auto& path : searchPaths) {
        if (fs::exists(path)) {
            return true;
        }
    }

    // Check if git is in PATH
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    ZeroMemory(&pi, sizeof(pi));

    char cmdLine[] = "cmd /c where git >nul 2>&1";
    if (CreateProcessA(NULL, cmdLine, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 5000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (exitCode == 0) return true;
    }

    return false;
#else
#ifndef __APPLE__
    // Linux: check local standalone git first
    {
        const char* home = getenv("HOME");
        std::string localGit = std::string(home ? home : "/root") + "/.local/share/EWOCvj2/git/git";
        if (fs::exists(localGit)) return true;
    }
#endif
    return system("which git > /dev/null 2>&1") == 0;
#endif
}

extern std::string getProgramDataPath();

std::string ComfyUIInstaller::aiPythonPath() {
#ifdef _WIN32
    return getProgramDataPath() + "\\EWOCvj2\\pyenv\\Scripts\\python.exe";
#else
    return getProgramDataPath() + "/EWOCvj2/pyenv/bin/python3";
#endif
}

bool ComfyUIInstaller::useAiPython(std::string& pythonPath, std::string& error) {
    // (ReCoNet and the upscalers can install at the same time)
    static std::mutex venvMutex;
    std::lock_guard<std::mutex> lock(venvMutex);

    const std::string venvPython = aiPythonPath();
    auto works = [&venvPython]() {
        return fs::exists(venvPython) &&
               runCommandCapture("\"" + venvPython + "\" -c \"import sys, pip\"", nullptr) == 0;
    };
    if (!works()) {
        // not there yet, or broken (for instance because the Python it was made from has been uninstalled)
        const std::string venvDir = getProgramDataPath() + "/EWOCvj2/pyenv";
        InstallerLog::step("ComfyUIInstaller", "creating the private Python environment " + venvDir + " from " + pythonPath);
        std::vector<std::string> output;
        const int r = runCommandCapture("\"" + pythonPath + "\" -m venv --clear \"" + venvDir + "\"",
                                        [&output](const std::string& line) {
                                            output.push_back(line);
                                            printf("[ComfyUIInstaller] venv: %s\n", line.c_str());
                                        });
        if (r != 0 || !works()) {
            error = "Failed to create a Python environment in " + venvDir + " (python: " + pythonPath +
                    ", exit code " + std::to_string(r) + ")";
            if (!output.empty()) error += ": " + output.back();
            return false;
        }
    }
    pythonPath = venvPython;
    return true;
}

bool ComfyUIInstaller::isPython312Installed(std::string& pythonPath) {
    // Helper to verify a path actually runs Python 3.12
    auto isPy312 = [](const std::string& path) -> bool {
        if (path != "python3.12" && !fs::exists(path)) return false;
#ifdef _WIN32
        // Use CreateProcess+pipe — avoids cmd.exe PATH/DLL issues
        SECURITY_ATTRIBUTES sa = {};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE hRead = NULL, hWrite = NULL;
        if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return false;
        SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA si = {};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hWrite;
        si.hStdError  = hWrite;
        si.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);

        PROCESS_INFORMATION pi = {};
        // (a 32-bit 3.12 is not usable: there is no 32-bit PyTorch)
        std::string cmdCopy = "\"" + path + "\" -c \"import sys,struct;print('Python %d.%d' % sys.version_info[:2] "
                              "if struct.calcsize('P') == 8 else '32-bit')\"";
        if (!CreateProcessA(NULL, &cmdCopy[0], NULL, NULL, TRUE,
                            CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            CloseHandle(hRead); CloseHandle(hWrite);
            return false;
        }
        CloseHandle(hWrite);

        char buf[128] = {};
        DWORD bytesRead;
        ReadFile(hRead, buf, sizeof(buf) - 1, &bytesRead, NULL);
        CloseHandle(hRead);
        WaitForSingleObject(pi.hProcess, 5000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (exitCode != 0) return false;
#else
        // path must be quoted — the standalone install lives under
        // "~/Library/Application Support/...", which contains a space; an
        // unquoted path here makes the shell split it into two tokens and
        // the version check silently, permanently fails.
        // (a 32-bit 3.12 is not usable: there is no 32-bit PyTorch)
        FILE* pipe = popen(("\"" + path + "\" -c \"import sys,struct;print('Python %d.%d' % sys.version_info[:2] "
                            "if struct.calcsize('P') == 8 else '32-bit')\" 2>&1").c_str(), "r");
        if (!pipe) return false;
        char buf[128] = {};
        fgets(buf, sizeof(buf), pipe);
        pclose(pipe);
#endif
        return std::string(buf).find("Python 3.12") != std::string::npos;
    };

    // Check EWOCVJ2_PYTHON environment variable
    const char* envPython = getenv("EWOCVJ2_PYTHON");
    if (envPython && isPy312(envPython)) {
        pythonPath = envPython;
        return true;
    }

#ifdef _WIN32
    // Check Windows Registry (HKLM then HKCU)
    auto checkReg = [&isPy312](HKEY root, const char* subKey, REGSAM view) -> std::string {
        HKEY hKey;
        if (RegOpenKeyExA(root, subKey, 0, KEY_READ | view, &hKey) != ERROR_SUCCESS) return "";
        auto readValue = [&hKey](const char* valueName) -> std::string {
            char buf[MAX_PATH + 1] = {};
            DWORD size = MAX_PATH;
            DWORD type = 0;
            if (RegQueryValueExA(hKey, valueName, nullptr, &type, (LPBYTE)buf, &size) != ERROR_SUCCESS) return "";
            if (type != REG_SZ && type != REG_EXPAND_SZ) return "";
            return std::string(buf);
        };
        std::string exe = readValue("ExecutablePath");
        std::string dir = readValue(nullptr);
        RegCloseKey(hKey);
        if (!exe.empty() && isPy312(exe)) return exe;
        if (!dir.empty()) {
            // (the value ends with a backslash for python.org installs, not for every installer)
            exe = (fs::path(dir) / "python.exe").string();
            if (isPy312(exe)) return exe;
        }
        return "";
    };

    // (a 32-bit and a 64-bit view: the 3.12 on a heavily installed system can be registered in either)
    for (REGSAM view : {(REGSAM)KEY_WOW64_64KEY, (REGSAM)KEY_WOW64_32KEY}) {
        std::string reg = checkReg(HKEY_LOCAL_MACHINE, "SOFTWARE\\Python\\PythonCore\\3.12\\InstallPath", view);
        if (reg.empty()) reg = checkReg(HKEY_CURRENT_USER, "SOFTWARE\\Python\\PythonCore\\3.12\\InstallPath", view);
        if (reg.empty()) reg = checkReg(HKEY_LOCAL_MACHINE, "SOFTWARE\\Python\\PythonCore\\3.12-32\\InstallPath", view);
        if (reg.empty()) reg = checkReg(HKEY_CURRENT_USER, "SOFTWARE\\Python\\PythonCore\\3.12-32\\InstallPath", view);
        if (!reg.empty()) { pythonPath = reg; return true; }
    }

    // Check common install locations (the profile folder doesn't have to be C:\Users\<user name>: use the
    // environment instead of guessing it)
    std::vector<std::string> knownPaths = {
        "C:\\Python312\\python.exe",
        "C:\\Program Files\\Python312\\python.exe",
        "C:\\Program Files (x86)\\Python312\\python.exe"
    };
    for (const char* var : {"LOCALAPPDATA", "ProgramFiles", "ProgramW6432", "ProgramFiles(x86)"}) {
        const char* base = getenv(var);
        if (!base || !*base) continue;
        if (std::string(var) == "LOCALAPPDATA") {
            knownPaths.push_back((fs::path(base) / "Programs" / "Python" / "Python312" / "python.exe").string());
            knownPaths.push_back((fs::path(base) / "Programs" / "Python" / "Python312-32" / "python.exe").string());
        } else {
            knownPaths.push_back((fs::path(base) / "Python312" / "python.exe").string());
        }
    }
    for (const auto& p : knownPaths) {
        if (isPy312(p)) { pythonPath = p; return true; }
    }

    // The Python launcher knows every registered 3.12, wherever it was installed
    {
        std::string launcherOut;
        int rc = runCommandCapture("py -3.12 -c \"import sys; print(sys.executable)\"",
                                   [&launcherOut](const std::string& line) { launcherOut = line; });
        if (rc == 0 && !launcherOut.empty() && isPy312(launcherOut)) {
            pythonPath = launcherOut;
            return true;
        }
    }

    // Last resort: check PATH
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    char cmdLine[] = "cmd /c where python3.12 >nul 2>&1";
    if (CreateProcessA(NULL, cmdLine, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 5000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (exitCode == 0) { pythonPath = "python3.12"; return true; }
    }

    return false;
#else
    // macOS/Linux: prefer standalone downloaded python3.12
    {
        const char* home = getenv("HOME");
#ifdef __APPLE__
        std::string standalone = std::string(home ? home : "/root") +
                                 "/Library/Application Support/EWOCvj2/python312/bin/python3.12";
#else
        std::string standalone = std::string(home ? home : "/root") +
                                 "/.local/share/EWOCvj2/python312/bin/python3.12";
#endif
        if (isPy312(standalone)) { pythonPath = standalone; return true; }
    }
    // Fallback: system python3.12 (including Homebrew on macOS)
    const std::vector<std::string> sysPaths = {
        "/opt/homebrew/bin/python3.12",  // Homebrew on Apple Silicon
        "/usr/local/bin/python3.12",     // Homebrew on Intel Mac or Linux
        "/usr/bin/python3.12",
        "python3.12"
    };
    for (const auto& p : sysPaths) {
        if (isPy312(p)) { pythonPath = p; return true; }
    }
    return false;
#endif
}

bool ComfyUIInstaller::installPrerequisites(const InstallConfig& config) {
    std::string tempDir = config.tempDir.empty() ?
        (fs::path(config.installDir) / "temp").string() : config.tempDir;
    createDirectories(tempDir);

    // Install Python 3.12 if missing (with lock - coordinates with ReCoNet/VideoUpscaling installers)
    {
        InstallProgress prog;
        prog.state = InstallProgress::State::DOWNLOADING;
        prog.status = "Checking/Installing Python 3.12...";
        prog.currentFile = "Python 3.12";
        updateProgress(prog);

        std::string tempDirCopy = tempDir;
        ComfyUIInstaller* self = this;

        bool result = installPrerequisiteWithLock(
            PrerequisiteIds::PYTHON312,
            []() { std::string p; return isPython312Installed(p); },
            [self, tempDirCopy]() { return self->installPython312(tempDirCopy); },
            5000,
            [self](const std::string&) {
                InstallProgress prog;
                prog.state = InstallProgress::State::DOWNLOADING;
                prog.status = "Prerequisites: Waiting for Python 3.12 installation by another installer...";
                prog.currentFile = "Python 3.12";
                self->updateProgress(prog);
            }
        );

        if (!result) {
            setError("Failed to install Python 3.12 prerequisite");
            return false;
        }
    }

    // Install Git if missing (with lock)
    {
        InstallProgress prog;
        prog.state = InstallProgress::State::DOWNLOADING;
        prog.status = "Checking/Installing Git...";
        prog.currentFile = "Git for Windows";
        updateProgress(prog);

        std::string tempDirCopy = tempDir;
        ComfyUIInstaller* self = this;

        bool result = installPrerequisiteWithLock(
            PrerequisiteIds::GIT,
            []() { return isGitInstalled(); },
            [self, tempDirCopy]() { return self->installGit(tempDirCopy); },
            5000,
            [self](const std::string&) {
                InstallProgress prog;
                prog.state = InstallProgress::State::DOWNLOADING;
                prog.status = "Prerequisites: Waiting for Git installation by another installer...";
                prog.currentFile = "Git for Windows";
                self->updateProgress(prog);
            }
        );

        if (!result) {
            setError("Failed to install Git prerequisite");
            return false;
        }
    }

    return true;
}

bool ComfyUIInstaller::installGit(const std::string& tempDir) {
#ifdef _WIN32
    std::string installerPath = (fs::path(tempDir) / "git-installer.exe").string();

    // Delete any existing file to prevent the downloader seeing a "complete"
    // file via HTTP 416 and then trying to execute a locked copy left by
    // another installer or a previous run.  Poll until deletion succeeds so
    // we don't silently skip the download when the file is still in use.
    std::error_code deleteEc;
    if (fs::exists(installerPath)) {
        for (int attempt = 0; attempt < 60 && fs::exists(installerPath); attempt++) {
            fs::remove(installerPath, deleteEc);
            if (!fs::exists(installerPath)) break;
            if (attempt == 0) {
                // Update status so the user can see we're waiting
                InstallProgress waitProg;
                waitProg.state = InstallProgress::State::DOWNLOADING;
                waitProg.status = "Waiting for previous Git installer to finish...";
                waitProg.currentFile = "Git Installer";
                updateProgress(waitProg);
            }
            Sleep(1000);
        }
        if (fs::exists(installerPath)) {
            setError("Cannot replace git-installer.exe (file is in use by another process)");
            return false;
        }
    }

    InstallProgress prog;
    prog.state = InstallProgress::State::DOWNLOADING;
    prog.status = "Downloading Git for Windows...";
    prog.currentFile = "Git Installer";
    updateProgress(prog);

    // Download Git installer (fresh download, no resume for installers)
    if (!downloadFileWithResume(GIT_URL, installerPath, GIT_SIZE)) {
        setError("Failed to download Git installer");
        // Clean up partial download
        fs::remove(installerPath, deleteEc);
        return false;
    }

    // Verify downloaded file size before running installer
    int64_t downloadedSize = getFileSize(installerPath);
    // Allow some tolerance (within 10% of expected size)
    if (downloadedSize < GIT_SIZE * 0.9) {
        setError("Git installer download appears corrupted (size mismatch: expected ~" +
                 formatSize(GIT_SIZE) + ", got " + formatSize(downloadedSize) + ")");
        fs::remove(installerPath, deleteEc);
        return false;
    }

    prog.state = InstallProgress::State::INSTALLING_NODES;
    prog.status = "Installing Git (may request admin rights)...";
    updateProgress(prog);

    // Run silent install with elevation using ShellExecuteEx
    // Git installer options:
    // /VERYSILENT - No UI at all
    // /NORESTART - Don't restart
    // /NOCANCEL - No cancel button
    // /SP- - Suppress "This will install..." dialog
    // /CLOSEAPPLICATIONS - Close applications that need to be closed

    // Remove the Zone.Identifier ADS ("Mark of the Web") that the downloader
    // stamps on the file.  Without this, Windows SmartScreen may block or delay
    // execution of the installer.  Failure is silently ignored (ADS may not exist).
    {
        std::string zoneAds = installerPath + ":Zone.Identifier";
        DeleteFileA(zoneAds.c_str());
    }

    // Windows Defender scans every new .exe on download; scanning a ~60 MB
    // installer can take 30+ seconds.  Wait before the first attempt and retry
    // for up to 2 minutes to give AV time to release the file lock.
    Sleep(3000);

    SHELLEXECUTEINFOA sei = {0};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = "runas";  // Request elevation
    sei.lpFile = installerPath.c_str();
    sei.lpParameters = "/VERYSILENT /NORESTART /NOCANCEL /SP- /CLOSEAPPLICATIONS";
    sei.nShow = SW_HIDE;

    bool launched = false;
    DWORD lastErr = 0;
    InstallerLog::command("ComfyUIInstaller", "(elevated) " + installerPath + " " + sei.lpParameters);
    for (int attempt = 0; attempt < 60 && !launched; attempt++) {  // up to 2 minutes
        if (attempt > 0) {
            Sleep(2000);
        }
        if (ShellExecuteExA(&sei)) {
            launched = true;
        } else {
            lastErr = GetLastError();
            // Only retry on access-related errors (AV scan lock, etc.)
            if (lastErr != ERROR_SHARING_VIOLATION &&
                lastErr != ERROR_LOCK_VIOLATION &&
                lastErr != ERROR_ACCESS_DENIED) {
                break;
            }
        }
    }

    if (!launched) {
        if (lastErr == ERROR_CANCELLED) {
            setError("Git installation cancelled - admin rights required");
        } else {
            setError("Failed to run Git installer (error " + std::to_string(lastErr) + ")");
        }
        return false;
    }

    // Wait for installation to complete (max 5 minutes - Git takes longer)
    if (sei.hProcess) {
        DWORD waitResult = WaitForSingleObject(sei.hProcess, 300000);

        DWORD exitCode = 1;
        GetExitCodeProcess(sei.hProcess, &exitCode);
        CloseHandle(sei.hProcess);
        sei.hProcess = nullptr;
        InstallerLog::commandResult("ComfyUIInstaller", waitResult == WAIT_TIMEOUT ? -2 : (int)exitCode,
                                    "Git installer " + installerPath);

        if (waitResult == WAIT_TIMEOUT) {
            setError("Git installation timed out");
            return false;
        }
    }

    // Cleanup installer
    std::error_code ec;
    fs::remove(installerPath, ec);

    // Refresh PATH for the current process by reading it fresh from the registry.
    // The git installer updates HKLM\SYSTEM\...\Environment\Path; without this
    // the spawned git clone processes can't find git or its support DLLs.
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
                          "SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment",
                          0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            char regPath[32767] = {};
            DWORD regPathSize = sizeof(regPath);
            DWORD regType = 0;
            if (RegQueryValueExA(hKey, "Path", nullptr, &regType,
                                 reinterpret_cast<LPBYTE>(regPath), &regPathSize) == ERROR_SUCCESS) {
                SetEnvironmentVariableA("PATH", regPath);
            }
            RegCloseKey(hKey);
        } else {
            // Registry read failed — fall back to manually prepending the standard git path
            DWORD bufferSize = 32767;
            char* curPath = new char[bufferSize];
            GetEnvironmentVariableA("PATH", curPath, bufferSize);
            std::string updated = std::string("C:\\Program Files\\Git\\cmd;") + curPath;
            SetEnvironmentVariableA("PATH", updated.c_str());
            delete[] curPath;
        }
    }

    // Poll until git.exe is actually present on disk.
    // ShellExecuteExA with "runas" can return sei.hProcess=NULL or exit an
    // intermediate launcher before the elevated installer finishes, causing
    // the GIT mutex to be released prematurely.  Keep spinning here (still
    // holding the mutex) so no other installer can observe isGitInstalled()=false.
    {
        const int maxWaitMs = 300000;  // 5 minutes
        const int pollMs    = 2000;
        for (int elapsed = 0; !isGitInstalled() && elapsed < maxWaitMs; elapsed += pollMs) {
            Sleep(pollMs);
        }
    }

    // Verify installation
    if (!isGitInstalled()) {
        setError("Git installation verification failed");
        return false;
    }

    return true;
#elif defined(__APPLE__)
    // macOS: git comes from Xcode Command Line Tools or Homebrew
    if (system("which git > /dev/null 2>&1") == 0) return true;
    // Trigger CLT install dialog (user must accept it)
    system("xcode-select --install > /dev/null 2>&1");
    std::this_thread::sleep_for(std::chrono::seconds(3));
    if (system("which git > /dev/null 2>&1") == 0) return true;
    setError("Git not found. Please install Xcode Command Line Tools (run: xcode-select --install) or Homebrew (brew install git).");
    return false;
#else
    // Linux: download static git binary to ~/.local/share/EWOCvj2/git/git
    const char* home = getenv("HOME");
    std::string gitDir = std::string(home ? home : "/root") + "/.local/share/EWOCvj2/git";
    std::string gitBin  = gitDir + "/git";

    std::error_code ec;
    fs::create_directories(gitDir, ec);
    if (ec) {
        setError("Failed to create git directory: " + gitDir);
        return false;
    }

    // Remove any previous partial download
    if (fs::exists(gitBin)) fs::remove(gitBin, ec);

    InstallProgress prog;
    prog.state = InstallProgress::State::DOWNLOADING;
    prog.status = "Downloading static git binary (~11 MB)...";
    prog.currentFile = "git";
    updateProgress(prog);

    if (!downloadFileWithResume(GIT_LINUX_URL, gitBin, GIT_LINUX_SIZE)) {
        setError("Failed to download static git binary");
        fs::remove(gitBin, ec);
        return false;
    }

    // Make executable
    if (chmod(gitBin.c_str(), 0755) != 0) {
        setError("Failed to set executable permission on git binary");
        fs::remove(gitBin, ec);
        return false;
    }

    // Verify it runs
    if (!isGitInstalled()) {
        setError("Git binary verification failed after download");
        return false;
    }

    return true;
#endif
}

bool ComfyUIInstaller::installPython312(const std::string& tempDir) {
#ifdef _WIN32
    std::string installerPath = (fs::path(tempDir) / "python312-installer.exe").string();

    std::error_code deleteEc;
    if (fs::exists(installerPath)) {
        fs::remove(installerPath, deleteEc);
    }

    InstallProgress prog;
    prog.state = InstallProgress::State::DOWNLOADING;
    prog.status = "Downloading Python 3.12 installer (~25 MB)...";
    prog.currentFile = "Python 3.12";
    updateProgress(prog);

    if (!downloadFileWithResume(PYTHON_312_URL, installerPath, PYTHON_312_SIZE)) {
        setError("Failed to download Python 3.12 installer");
        fs::remove(installerPath, deleteEc);
        return false;
    }

    int64_t downloadedSize = getFileSize(installerPath);
    if (downloadedSize < PYTHON_312_SIZE * 0.9) {
        setError("Python 3.12 installer download appears corrupted (size mismatch: expected ~" +
                 formatSize(PYTHON_312_SIZE) + ", got " + formatSize(downloadedSize) + ")");
        fs::remove(installerPath, deleteEc);
        return false;
    }

    prog.state = InstallProgress::State::INSTALLING_NODES;
    prog.status = "Installing Python 3.12 (may request admin rights)...";
    updateProgress(prog);

    // Silent install: all users, fixed dir, with pip, no test suite, no launcher
    std::string installDir = "C:\\Python312";
    std::string cmd = "\"" + installerPath + "\" /quiet InstallAllUsers=1 "
                      "TargetDir=\"" + installDir + "\" PrependPath=0 "
                      "Include_pip=1 Include_test=0 Include_launcher=0";

    SHELLEXECUTEINFOA sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = "runas";
    sei.lpFile = "cmd.exe";
    std::string args = "/c \"" + cmd + "\"";
    sei.lpParameters = args.c_str();
    sei.nShow = SW_HIDE;

    bool launched = false;
    DWORD lastErr = 0;
    InstallerLog::command("ComfyUIInstaller", "(elevated) cmd.exe " + args);
    for (int attempt = 0; attempt < 5 && !launched; attempt++) {
        if (attempt > 0) Sleep(1000);
        if (ShellExecuteExA(&sei)) {
            launched = true;
        } else {
            lastErr = GetLastError();
            if (lastErr != ERROR_SHARING_VIOLATION &&
                lastErr != ERROR_LOCK_VIOLATION &&
                lastErr != ERROR_ACCESS_DENIED) {
                break;
            }
        }
    }

    if (!launched) {
        if (lastErr == ERROR_CANCELLED) {
            setError("Python 3.12 installation cancelled - admin rights required");
        } else {
            setError("Failed to launch Python 3.12 installer (error " + std::to_string(lastErr) + ")");
        }
        return false;
    }

    // Wait up to 10 minutes for installer
    DWORD waitResult = WaitForSingleObject(sei.hProcess, 600000);
    DWORD exitCode = 1;
    GetExitCodeProcess(sei.hProcess, &exitCode);
    CloseHandle(sei.hProcess);
    InstallerLog::commandResult("ComfyUIInstaller", waitResult == WAIT_TIMEOUT ? -2 : (int)exitCode, "Python 3.12 installer");

    if (waitResult == WAIT_TIMEOUT) {
        setError("Python 3.12 installer timed out");
        return false;
    }
    // 3010/1641: installed, a restart is pending - that is fine
    // 1638: another (for instance a newer 3.12.x) version is already installed: use that one when it is found
    if (exitCode == 1638) {
        std::string existing;
        if (isPython312Installed(existing)) return true;
        setError("Python 3.12 installer reports that another version of Python 3.12 is already installed (code 1638), "
                 "but it could not be found. Repair or uninstall that Python 3.12, or set the EWOCVJ2_PYTHON "
                 "environment variable to its python.exe.");
        return false;
    }
    if (exitCode != 0 && exitCode != 3010 && exitCode != 1641) {
        setError("Python 3.12 installer failed with exit code " + std::to_string(exitCode));
        return false;
    }

    // Cleanup
    std::error_code ec;
    fs::remove(installerPath, ec);

    std::string pythonPath;
    if (!isPython312Installed(pythonPath)) {
        setError("Python 3.12 installation verification failed");
        return false;
    }

    return true;
#elif defined(__APPLE__)
{
    // macOS: download python-build-standalone (arch-specific tarball)
    const char* home = getenv("HOME");
    std::string pythonDir = std::string(home ? home : "/root") +
                            "/Library/Application Support/EWOCvj2/python312";
    struct utsname u;
    uname(&u);
    bool isArm = (std::string(u.machine) == "arm64");
    const char* pyUrl = isArm ? PYTHON_MACOS_ARM64_URL : PYTHON_MACOS_X86_64_URL;
    int64_t pySize = isArm ? PYTHON_MACOS_ARM64_SIZE : PYTHON_MACOS_X86_64_SIZE;
    std::string tarballPath = (fs::path(tempDir) / "cpython-3.12-macos.tar.gz").string();

    // Final safety re-check: another installer (ReCoNet/VideoUpscaling) can
    // finish installing Python in the window between the outer lock's
    // isInstalledFn() check and this point — observed in practice. Without
    // this, extracting a fresh tarball into pythonDir here would overwrite
    // files a concurrent pip install is actively using against the same
    // shared standalone Python.
    {
        std::string existingPath;
        if (isPython312Installed(existingPath)) {
            return true;
        }
    }

    std::error_code ec;
    fs::create_directories(tempDir, ec);
    fs::create_directories(pythonDir, ec);

    if (fs::exists(tarballPath)) fs::remove(tarballPath, ec);

    InstallProgress prog;
    prog.state = InstallProgress::State::DOWNLOADING;
    prog.status = std::string("Downloading Python 3.12 for macOS ") + (isArm ? "ARM64" : "x86_64") + " (~15 MB)...";
    prog.currentFile = "Python 3.12";
    updateProgress(prog);

    if (!downloadFileWithResume(pyUrl, tarballPath, pySize)) {
        setError("Failed to download Python 3.12 macOS tarball");
        fs::remove(tarballPath, ec);
        return false;
    }

    prog.state = InstallProgress::State::EXTRACTING;
    prog.status = "Extracting Python 3.12...";
    updateProgress(prog);

    std::string extractCmd = "tar xf \"" + tarballPath + "\" -C \"" + pythonDir +
                             "\" --strip-components=1 2>/dev/null";
    if (system(extractCmd.c_str()) != 0) {
        setError("Failed to extract Python 3.12 macOS tarball");
        fs::remove(tarballPath, ec);
        return false;
    }

    fs::remove(tarballPath, ec);

    std::string pythonPath;
    if (!isPython312Installed(pythonPath)) {
        setError("Python 3.12 macOS standalone verification failed");
        return false;
    }

    return true;
}
#else
    // Linux: download python-build-standalone tarball and extract
    const char* home = getenv("HOME");
    std::string pythonDir = std::string(home ? home : "/root") + "/.local/share/EWOCvj2/python312";
    std::string tarballPath = (fs::path(tempDir) / "cpython-3.12-linux.tar.gz").string();

    std::error_code ec;
    fs::create_directories(tempDir, ec);
    fs::create_directories(pythonDir, ec);

    // Remove any previous partial download
    if (fs::exists(tarballPath)) fs::remove(tarballPath, ec);

    InstallProgress prog;
    prog.state = InstallProgress::State::DOWNLOADING;
    prog.status = "Downloading Python 3.12 standalone (~28 MB)...";
    prog.currentFile = "Python 3.12";
    updateProgress(prog);

    if (!downloadFileWithResume(PYTHON_LINUX_URL, tarballPath, PYTHON_LINUX_SIZE)) {
        setError("Failed to download Python 3.12 standalone tarball");
        fs::remove(tarballPath, ec);
        return false;
    }

    prog.state = InstallProgress::State::EXTRACTING;
    prog.status = "Extracting Python 3.12...";
    updateProgress(prog);

    // Extract with --strip-components=1 so bin/python3.12 lands directly under pythonDir
    std::string extractCmd = "tar xf \"" + tarballPath + "\" -C \"" + pythonDir +
                             "\" --strip-components=1 2>/dev/null";
    if (system(extractCmd.c_str()) != 0) {
        setError("Failed to extract Python 3.12 tarball");
        fs::remove(tarballPath, ec);
        return false;
    }

    // Cleanup tarball
    fs::remove(tarballPath, ec);

    std::string pythonPath;
    if (!isPython312Installed(pythonPath)) {
        setError("Python 3.12 standalone verification failed");
        return false;
    }

    return true;
#endif
}

// ============================================================================
// Uninstallation Methods
// ============================================================================

bool ComfyUIInstaller::uninstallFluxKlein(const std::string& installDir) {
    fs::path modelsPath = ComfyUILocation::modelsDir(installDir);

    std::error_code ec;

    // Remove Klein models
    fs::remove(modelsPath / "unet" / "flux-2-klein-4b-Q4_K_S.gguf", ec);
    fs::remove(modelsPath / "clip" / "qwen_3_4b.safetensors", ec);
    fs::remove(modelsPath / "vae" / "flux2-vae.safetensors", ec);

    // Also remove old Schnell files if present
    fs::remove(modelsPath / "unet" / "flux1-schnell-Q4_K_S.gguf", ec);
    fs::remove(modelsPath / "unet" / "flux1-schnell-fp8.safetensors", ec);
    fs::remove(modelsPath / "vae" / "ae.safetensors", ec);
    fs::remove(modelsPath / "clip" / "clip_l.safetensors", ec);
    fs::remove(modelsPath / "clip" / "t5xxl_fp8_e4m3fn.safetensors", ec);

    return true;
}

bool ComfyUIInstaller::uninstallLtxBF16(const std::string& installDir) {
    fs::path modelsPath = ComfyUILocation::modelsDir(installDir);
    std::error_code ec;
    // Only remove files exclusive to this backend - the VAE is shared with the other two.
    fs::remove(modelsPath / "unet" / "ltx-2.5-22b-dev-transformer-bf16.safetensors", ec);
    fs::remove(modelsPath / "clip" / "gemma4-12b-with-proj-ltx-2.5-bf16.safetensors", ec);
    return true;
}

bool ComfyUIInstaller::uninstallLtxNVFP4(const std::string& installDir) {
    fs::path modelsPath = ComfyUILocation::modelsDir(installDir);
    std::error_code ec;
    // Only remove the transformer - the text encoder and VAE are shared with LTX 2 Consumer.
    fs::remove(modelsPath / "unet" / "ltx-2.5-22b-distilled-transformer-nvfp4-convrot.safetensors", ec);
    // Also clean up the old vonkaiser-sourced file name (pre-comfy_quant-fix installs, see
    // LTX_NVFP4_UNET_URL) if it's still lying around from before this file was replaced.
    fs::remove(modelsPath / "unet" / "ltx-2.5-22b-distilled-transformer-nvfp4.safetensors", ec);
    return true;
}

bool ComfyUIInstaller::uninstallLtxGGUF(const std::string& installDir) {
    fs::path modelsPath = ComfyUILocation::modelsDir(installDir);
    std::error_code ec;
    // Only remove the transformer - the text encoder and VAE are shared with LTX 2 Fast Blackwell.
    fs::remove(modelsPath / "unet" / "LTX-2.5-Distilled-Q4_K_M.gguf", ec);
    return true;
}

bool ComfyUIInstaller::uninstallAll(const std::string& installDir) {
    fs::path comfyPath(installDir);
    std::error_code ec;
    fs::remove_all(comfyPath, ec);
    return !ec;
}

// ============================================================================
// Error Handling
// ============================================================================

std::string ComfyUIInstaller::getLastError() const {
    std::lock_guard<std::mutex> lock(errorMutex);
    return lastError;
}

void ComfyUIInstaller::clearError() {
    std::lock_guard<std::mutex> lock(errorMutex);
    lastError.clear();
}

// ============================================================================
// Installation Threads
// ============================================================================

void ComfyUIInstaller::installComfyUIBaseThread(InstallConfig config) {
    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);

    prog.state = InstallProgress::State::CHECKING;
    prog.status = "Checking existing installation...";
    updateProgress(prog);

    // The user may already have a ComfyUI of their own: use that one (models + custom nodes then
    // get checked for / installed inside it) instead of cloning a second copy - but only if it is
    // new enough. If it isn't, stop here; the UI shows the reason via ComfyUILocation::takeRejection().
    if (!ComfyUILocation::adoptExistingIfAny(config.installDir)) {
        setError("The ComfyUI found on this computer cannot be used");
        prog.state = InstallProgress::State::FAILED;
        prog.errorMessage = getLastError();
        prog.status = "FAILED: " + prog.errorMessage;
        updateProgress(prog);
        if (!runningInstallAll.load()) installing.store(false);
        return;
    }
    if (ComfyUILocation::isExternal(config.installDir)) {
        prog.status = "Using your existing ComfyUI at " + ComfyUILocation::root(config.installDir);
        updateProgress(prog);

        std::string problem;
        if (!ComfyUILocation::ensureWritable(config.installDir, problem)) {
            ComfyUILocation::setRejection(problem);
            setError(problem);
            prog.state = InstallProgress::State::FAILED;
            prog.errorMessage = problem;
            prog.status = "FAILED: " + problem;
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }
    }

    // Use component-based approach to find what's missing
    auto allComponents = getComfyUIBaseComponents();
    auto missingComponents = getMissingComponents(allComponents, config.installDir);

    // Check if everything is already installed
    if (missingComponents.empty()) {
        prog.state = InstallProgress::State::COMPLETE;
        prog.status = "ComfyUI base already installed";
        prog.percentComplete = 100.0f;
        updateProgress(prog);
        if (!runningInstallAll.load()) installing.store(false);
        return;
    }

    // Log what's missing
    prog.status = "Installing " + std::to_string(missingComponents.size()) + " missing component(s)...";
    updateProgress(prog);

    // Create directories
    if (!createDirectories(config.installDir)) {
        prog.state = InstallProgress::State::FAILED;
        prog.errorMessage = "Failed to create installation directory";
        updateProgress(prog);
        if (!runningInstallAll.load()) installing.store(false);
        return;
    }

    std::string tempDir = config.tempDir.empty() ?
        (fs::path(config.installDir) / "temp").string() : config.tempDir;
    createDirectories(tempDir);

    // Check and install prerequisites (7-Zip, Git) - only if portable component is missing
    bool needsPortable = false;
    for (const auto& comp : missingComponents) {
        if (comp.id == "comfyui_portable") {
            needsPortable = true;
            break;
        }
    }

    if (needsPortable && !checkPrerequisites()) {
        prog.state = InstallProgress::State::CHECKING;
        prog.status = "Installing prerequisites...";
        updateProgress(prog);

        if (!installPrerequisites(config)) {
            prog.state = InstallProgress::State::FAILED;
            prog.errorMessage = "Failed to install prerequisites: " + getLastError();
            prog.status = "FAILED: " + prog.errorMessage;
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }
    }

    // Clone ComfyUI from GitHub and set up a Python venv (both Windows and Linux)
    if (needsPortable) {
        std::string comfyDir = (fs::path(config.installDir) / "ComfyUI").string();
        if (!fs::exists(comfyDir + "/main.py")) {
            // git refuses to clone into a non-empty directory. ComfyUI/ can already exist without the
            // code: the Inno Setup installer creates it (and we may not delete/rename it - no delete
            // right on an installer-made folder), the build's post-build step drops bundled nodes into
            // ComfyUI/custom_nodes, or an earlier attempt was interrupted. Then check ComfyUI out IN
            // PLACE (git init + fetch + checkout works in a non-empty folder); files already there that
            // aren't part of ComfyUI (our custom nodes) stay untouched.
            const std::string comfyUrl = "https://github.com/comfyanonymous/ComfyUI.git";
            std::error_code dirEc;
            fs::remove_all(comfyDir + "_clone", dirEc);   // leftover of the older clone-next-to-it approach
            dirEc.clear();
            bool inPlace = fs::exists(comfyDir, dirEc) && !fs::is_empty(comfyDir, dirEc);
            bool cloned;
            if (!inPlace) {
                cloned = cloneRepositoryWithProgress(comfyUrl, comfyDir, prog, "ComfyUI");
            } else {
                InstallerLog::step("ComfyUIInstaller", "ComfyUI folder exists without ComfyUI code - checking out in place: " + comfyDir);
                // safe.directory: the folder is owned by the installer (Administrators), which git otherwise
                // rejects as "dubious ownership" for everything after init
                std::string git = "\"" + findGitExecutable() + "\" -c safe.directory=* -C \"" + comfyDir + "\" ";
                prog.state = InstallProgress::State::INSTALLING_NODES;
                prog.status = "ComfyUI: Connecting to GitHub...";
                prog.percentComplete = -1.0f;
                updateProgress(prog);
                auto showLine = [&](const std::string& line) {
                    prog.status = "ComfyUI: " + line;
                    updateProgress(prog);
                };
                cloned = runCommandCapture(git + "init", nullptr) == 0;
                if (cloned) {
                    runCommandCapture(git + "remote remove origin", nullptr);   // may not exist - ignored
                    cloned = runCommandCapture(git + "remote add origin " + comfyUrl, nullptr) == 0;
                }
                if (cloned) cloned = runCommandCapture(git + "fetch --depth 1 --progress origin master:refs/remotes/origin/master",
                                                       showLine) == 0;
                if (cloned) cloned = runCommandCapture(git + "checkout -f -B master origin/master", showLine) == 0;
                if (cloned) runCommandCapture(git + "branch --set-upstream-to=origin/master master", nullptr);
                if (!cloned) setError("git checkout of ComfyUI into the existing folder failed: " + comfyDir);
            }
            if (cloned && !fs::exists(comfyDir + "/main.py")) {
                setError("ComfyUI checkout finished but main.py is missing in " + comfyDir);
                cloned = false;
            }
            if (!cloned) {
                prog.state = InstallProgress::State::FAILED;
                prog.errorMessage = "Failed to clone ComfyUI: " + getLastError();
                prog.status = "FAILED: " + prog.errorMessage;
                updateProgress(prog);
                if (!runningInstallAll.load()) installing.store(false);
                return;
            }
        }

#ifdef __APPLE__
        // Deploy our bundled custom ComfyUI nodes (e.g. ComfyUI-SAM3) into
        // the just-(or previously-)cloned ComfyUI's custom_nodes/. Done
        // here rather than at app startup because ComfyUI's own directory
        // may not exist yet at startup — cloning into a non-empty directory
        // fails, so this can only safely run after the clone above, not
        // before it. overwrite_existing keeps it in sync on every install
        // pass, whether ComfyUI was freshly cloned or already present.
        {
            std::string bundledCustomNodesDir = getBundleResourceDir() + "/custom_nodes";
            std::string targetCustomNodesDir = comfyDir + "/custom_nodes";
            std::error_code nodesEc;
            if (!bundledCustomNodesDir.empty() && fs::exists(bundledCustomNodesDir)) {
                fs::create_directories(targetCustomNodesDir, nodesEc);
                fs::copy(bundledCustomNodesDir, targetCustomNodesDir,
                    fs::copy_options::overwrite_existing | fs::copy_options::recursive, nodesEc);
            }
        }
#endif

        // Create venv
        std::string venvDir = comfyDir + "/venv";
        if (!fs::exists(venvDir + "/pyvenv.cfg")) {
            prog.state = InstallProgress::State::INSTALLING_NODES;
            prog.status = "ComfyUI: Creating Python virtual environment...";
            prog.percentComplete = -1.0f;
            updateProgress(prog);

            std::string python3;
            isPython312Installed(python3);
#ifdef _WIN32
            if (python3.empty()) {
                // (not just "python": that can be any version - 3.13/3.14 have no PyTorch wheels for this setup -
                // or the Microsoft Store stub on a system with many Pythons)
                setError("Python 3.12 was not found. Install Python 3.12 (python.org) or set the EWOCVJ2_PYTHON "
                         "environment variable to its python.exe.");
                prog.state = InstallProgress::State::FAILED;
                prog.errorMessage = getLastError();
                prog.status = "FAILED: " + prog.errorMessage;
                updateProgress(prog);
                if (!runningInstallAll.load()) installing.store(false);
                return;
            }
            // Capture the output so that a Python error ends up in the message
            std::string createVenv = "\"" + python3 + "\" -m venv \"" + venvDir + "\"";
            {
                std::vector<std::string> venvOutput;
                int r = runCommandCapture(createVenv, [&venvOutput](const std::string& line) {
                    venvOutput.push_back(line);
                    printf("[ComfyUIInstaller] venv: %s\n", line.c_str());
                });
                if (r != 0) {
                    std::string detail;
                    for (size_t li = venvOutput.size() > 4 ? venvOutput.size() - 4 : 0; li < venvOutput.size(); li++) {
                        detail += "\n" + venvOutput[li];
                    }
                    setError("Failed to create Python 3.12 venv (python: " + python3 + ", exit code " +
                             std::to_string(r) + ")" + detail);
                    prog.state = InstallProgress::State::FAILED;
                    prog.errorMessage = getLastError();
                    prog.status = "FAILED: " + prog.errorMessage;
                    updateProgress(prog);
                    if (!runningInstallAll.load()) installing.store(false);
                    return;
                }
            }
#else
            if (python3.empty()) python3 = "python3.12";
            std::string createVenv = "\"" + python3 + "\" -m venv \"" + venvDir + "\"";
            if (runCommandCapture(createVenv + " 2>&1", nullptr) != 0) {
                setError("Failed to create Python 3.12 venv (python: " + python3 + ")");
                prog.state = InstallProgress::State::FAILED;
                prog.errorMessage = getLastError();
                prog.status = "FAILED: " + prog.errorMessage;
                updateProgress(prog);
                if (!runningInstallAll.load()) installing.store(false);
                return;
            }
#endif
        }

#ifdef _WIN32
        std::string pythonExeNew = venvDir + "/Scripts/python.exe";
        std::string venvPipNew   = venvDir + "/Scripts/pip.exe";
#else
        std::string pythonExeNew = venvDir + "/bin/python3";
        std::string venvPipNew   = venvDir + "/bin/pip";
#endif

        // Install PyTorch FIRST so requirements.txt doesn't overwrite it.
        // macOS uses standard PyTorch (with MPS/Metal backend).
        // Windows/Linux use CUDA-enabled builds from the PyTorch index.
        if (fs::exists(pythonExeNew)) {
#ifdef __APPLE__
            prog.status = "ComfyUI: Installing PyTorch (MPS/Metal) — ~700 MB...";
            prog.percentComplete = -1.0f;
            updateProgress(prog);
            runPipWithProgress(pythonExeNew,
                "torch torchvision torchaudio --upgrade",
                prog, "PyTorch (MPS)");
#else
            prog.status = "ComfyUI: Installing PyTorch (CUDA) — this is the big one, ~2-3 GB...";
            prog.percentComplete = -1.0f;
            updateProgress(prog);
            // The CUDA build this GPU + driver can run (cu130 on current cards and drivers, for the
            // optimized Blackwell kernels), then lower builds if pip can't get it.
            for (int cuda : torchCudaBuilds()) {
                if (runPipWithProgress(pythonExeNew,
                        "torch torchvision torchaudio --index-url " + torchIndexUrl(cuda) + " --upgrade",
                        prog, "PyTorch " + torchCudaLabel(cuda))) break;
                prog.status = "ComfyUI: Retrying PyTorch with a lower CUDA build...";
                updateProgress(prog);
            }
#endif
        }

        // Install ComfyUI requirements (torch already installed above, pip will skip it)
        std::string requirementsFile = comfyDir + "/requirements.txt";
        if (fs::exists(requirementsFile) && fs::exists(venvPipNew)) {
            if (!runPipWithProgress(pythonExeNew,
                    "-r \"" + requirementsFile + "\"",
                    prog, "ComfyUI deps")) {
                // Non-fatal: log but continue
                printf("[Installer] Warning: some ComfyUI requirements failed\n");
            }
        }
    }

    auto startTime = std::chrono::steady_clock::now();

    std::string nodesDir = ComfyUILocation::customNodesDir(config.installDir);

    // Count total files and nodes to install
    prog.filesTotal = 0;
    for (const auto& comp : missingComponents) {
        prog.filesTotal += static_cast<int>(comp.files.size());
        prog.filesTotal += static_cast<int>(comp.customNodes.size());
    }
    prog.filesCompleted = 0;

    // Calculate total download size for missing components
    int64_t totalBytes = 0;
    int64_t downloadedBytes = 0;
    for (const auto& comp : missingComponents) {
        for (const auto& f : comp.files) {
            totalBytes += f.expectedSize;
        }
    }

    // Install each missing component
    for (const auto& component : missingComponents) {
        if (shouldCancel.load()) {
            prog.state = InstallProgress::State::CANCELLED;
            prog.status = "Installation cancelled";
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }

        prog.status = "Installing " + component.name + "...";
        updateProgress(prog);

        // Download files for this component
        for (const auto& file : component.files) {
            if (shouldCancel.load()) break;

            prog.state = InstallProgress::State::DOWNLOADING;
            prog.currentFile = file.description;
            prog.statusPrefix = "File " + std::to_string(prog.filesCompleted + 1) + "/" + std::to_string(prog.filesTotal) + ": ";
            prog.status = prog.statusPrefix + "Downloading " + file.description;
            if (file.expectedSize > 0) {
                prog.status += " (" + formatSize(file.expectedSize) + ")";
            }
            prog.percentComplete = (totalBytes > 0) ?
                (static_cast<float>(downloadedBytes) / totalBytes * 100.0f) : 0.0f;
            updateProgress(prog);

            std::string localPath = (fs::path(tempDir) / fs::path(file.localPath).filename()).string();

            // Retry download with resume support for large files
            bool downloadSuccess = false;
            for (int attempt = 0; attempt < currentConfig.maxRetries && !downloadSuccess; attempt++) {
                if (attempt > 0) {
                    prog.status = prog.statusPrefix + "Retrying " + file.description + " (attempt " + std::to_string(attempt + 1) + "/" + std::to_string(currentConfig.maxRetries) + ")";
                    updateProgress(prog);
                    std::this_thread::sleep_for(std::chrono::seconds(2));  // Brief pause before retry
                }
                downloadSuccess = downloadFileWithResume(file.url, localPath, file.expectedSize);
            }

            if (!downloadSuccess) {
                if (file.required) {
                    prog.state = InstallProgress::State::FAILED;
                    prog.errorMessage = "Failed to download " + file.description + ": " + getLastError();
                    prog.status = "FAILED: " + prog.errorMessage;
                    updateProgress(prog);
                    if (!runningInstallAll.load()) installing.store(false);
                    return;
                }
            }

            downloadedBytes += file.expectedSize;
            prog.filesCompleted++;
        }

        // Clone custom nodes for this component
        createDirectories(nodesDir);
        for (const auto& nodeUrl : component.customNodes) {
            if (shouldCancel.load()) break;

            // Extract repo name from URL
            std::string repoName = nodeUrl;
            size_t lastSlash = repoName.rfind('/');
            if (lastSlash != std::string::npos) {
                repoName = repoName.substr(lastSlash + 1);
            }
            if (repoName.size() > 4 && repoName.substr(repoName.size() - 4) == ".git") {
                repoName = repoName.substr(0, repoName.size() - 4);
            }

            prog.state = InstallProgress::State::INSTALLING_NODES;
            prog.statusPrefix = "File " + std::to_string(prog.filesCompleted + 1) + "/" + std::to_string(prog.filesTotal) + ": ";
            prog.status = prog.statusPrefix + "Installing node: " + repoName + "...";
            updateProgress(prog);

            std::string targetDir = (fs::path(nodesDir) / repoName).string();
            if (!fs::exists(targetDir)) {
                if (!cloneRepositoryWithProgress(nodeUrl, targetDir, prog, repoName)) {
                    prog.state = InstallProgress::State::FAILED;
                    prog.errorMessage = "Failed to clone " + repoName;
                    prog.status = prog.statusPrefix + "FAILED: " + prog.errorMessage;
                    updateProgress(prog);
                    if (!runningInstallAll.load()) installing.store(false);
                    return;
                }
            }

            prog.filesCompleted++;
        }
    }

    // Install Python dependencies for VideoHelperSuite (cv2, imageio-ffmpeg)
    std::string pythonExe = ComfyUILocation::python(config.installDir);
    if (fs::exists(pythonExe)) {
        runPipWithProgress(pythonExe,
            "opencv-python imageio-ffmpeg av numexpr pandas",
            prog, "Video deps");
    }

    // Verification
    prog.state = InstallProgress::State::VERIFYING;
    prog.status = "Verifying installation...";
    updateProgress(prog);

    // Cleanup temp files
    if (config.cleanupOnFailure) {
        std::error_code ec;
        fs::remove_all(tempDir, ec);
    }

    auto endTime = std::chrono::steady_clock::now();
    prog.elapsedTime = std::chrono::duration<float>(endTime - startTime).count();

    // Write installation manifest for verification on next startup (its paths are relative to our
    // own <installDir>/ComfyUI, so none for a user-owned ComfyUI - that one is judged by its components)
    if (!ComfyUILocation::isExternal(config.installDir)) {
        InstallManifest manifest;
        manifest.componentId = "comfyui_base";
        manifest.componentName = "ComfyUI Base";
        manifest.version = "0.7.0";
        manifest.complete = true;

        // Add key files to manifest for verification
        manifest.addFile("ComfyUI/main.py", 0);
        manifest.addDirectory("ComfyUI/custom_nodes/ComfyUI-Manager");
        manifest.addDirectory("ComfyUI/custom_nodes/ComfyUI-VideoHelperSuite");

        InstallVerification::writeManifest(config.installDir, manifest);
    }

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "ComfyUI base installation complete";
    prog.percentComplete = 100.0f;
    updateProgress(prog);

    if (!runningInstallAll.load()) installing.store(false);
}

void ComfyUIInstaller::installFluxKleinThread(InstallConfig config) {
    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);

    prog.state = InstallProgress::State::CHECKING;
    prog.status = "Checking existing FLUX.2 Klein installation...";
    updateProgress(prog);

    // Use component-based approach to find what's missing
    auto allComponents = getFluxKleinComponents();
    auto missingComponents = getMissingComponents(allComponents, config.installDir);

    // Check if everything is already installed (components + pip packages + torch)
    if (missingComponents.empty()) {
        std::vector<std::string> earlyOutPkgs = {"gguf", "transformers", "accelerate"};
#ifndef _WIN32
        earlyOutPkgs.push_back("llama_cpp_python");
#endif
        bool torchReady;
#ifdef __APPLE__
        torchReady = !getTorchVersion(config.installDir).empty();
#else
        torchReady = isTorchCudaInstalled(config.installDir);
#endif
        if (checkPackagesInSitePackages(config.installDir, earlyOutPkgs) && torchReady) {
            prog.state = InstallProgress::State::COMPLETE;
            prog.status = "FLUX.2 Klein already installed";
            prog.percentComplete = 100.0f;
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }
        // Components present but pip packages or torch missing — fall through to pip install
        prog.status = "Installing missing Python packages...";
        updateProgress(prog);
    } else {
        // Log what's missing
        prog.status = "Installing " + std::to_string(missingComponents.size()) + " missing component(s)...";
        updateProgress(prog);
    }

    auto startTime = std::chrono::steady_clock::now();

    // Create model directories
    fs::path modelsPath = ComfyUILocation::modelsDir(config.installDir);
    std::string nodesDir = ComfyUILocation::customNodesDir(config.installDir);
    createDirectories((modelsPath / "unet").string());
    createDirectories((modelsPath / "vae").string());
    createDirectories((modelsPath / "clip").string());

    // Count total files and nodes to install
    prog.filesTotal = 0;
    for (const auto& comp : missingComponents) {
        prog.filesTotal += static_cast<int>(comp.files.size());
        prog.filesTotal += static_cast<int>(comp.customNodes.size());
    }
    prog.filesCompleted = 0;

    // Calculate total download size for missing components
    int64_t totalBytes = 0;
    int64_t downloadedBytes = 0;
    for (const auto& comp : missingComponents) {
        for (const auto& f : comp.files) {
            totalBytes += f.expectedSize;
        }
    }

    // Ensure git is available before any git clone operations
    if (!isGitInstalled()) {
        prog.state = InstallProgress::State::CHECKING;
        prog.status = "Waiting for Git to be installed...";
        updateProgress(prog);

        std::string tempDirGit = config.tempDir.empty() ?
            (fs::path(config.installDir) / "temp").string() : config.tempDir;
        createDirectories(tempDirGit);

        ComfyUIInstaller* self = this;
        bool gitReady = installPrerequisiteWithLock(
            PrerequisiteIds::GIT,
            []() { return isGitInstalled(); },
            [self, tempDirGit]() { return self->installGit(tempDirGit); },
            5000,
            [self](const std::string&) {
                InstallProgress waitProg;
                waitProg.state = InstallProgress::State::DOWNLOADING;
                waitProg.status = "Waiting for Git installation by another installer...";
                self->updateProgress(waitProg);
            }
        );

        if (!gitReady) {
            prog.state = InstallProgress::State::FAILED;
            prog.errorMessage = "Git is required but could not be installed";
            prog.status = "FAILED: " + prog.errorMessage;
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }
    }

    // getComfyUILlmNodeComponent()/getQwenInstructComponent() are shared with all three LTX
    // backends, each installable through its own ComfyUIInstaller instance/thread at the same
    // time (see sharedLlmMutex's doc comment in ComfyUIInstaller.h) - held for just those two
    // components below so a concurrent LTX install can't clone the same repo or write the same
    // partial .safetensors file at once.
    std::unique_lock<std::mutex> llmLock(sharedLlmMutex, std::defer_lock);

    // Install each missing component
    for (const auto& component : missingComponents) {
        if (shouldCancel.load()) {
            prog.state = InstallProgress::State::CANCELLED;
            prog.status = "Installation cancelled";
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }

        bool isSharedLlmComponent = (component.id == "comfyui_llm_node" || component.id == "qwen_1_5b_instruct");
        if (isSharedLlmComponent) {
            if (!llmLock.owns_lock()) llmLock.lock();
            // A concurrent LTX install may have just finished installing this shared component
            // while we were waiting for the lock - skip re-downloading it.
            if (isComponentInstalled(component, config.installDir)) {
                prog.filesCompleted += static_cast<int>(component.files.size() + component.customNodes.size());
                continue;
            }
        }

        prog.status = "Installing " + component.name + "...";
        updateProgress(prog);

        // Download files for this component
        for (const auto& file : component.files) {
            if (shouldCancel.load()) break;

            prog.state = InstallProgress::State::DOWNLOADING;
            prog.currentFile = file.description;
            prog.statusPrefix = "File " + std::to_string(prog.filesCompleted + 1) + "/" + std::to_string(prog.filesTotal) + ": ";
            prog.status = prog.statusPrefix + "Downloading " + file.description;
            if (file.expectedSize > 0) {
                prog.status += " (" + formatSize(file.expectedSize) + ")";
            }
            prog.percentComplete = (totalBytes > 0) ?
                (static_cast<float>(downloadedBytes) / totalBytes * 100.0f) : 0.0f;
            updateProgress(prog);

            std::string localPath = ComfyUILocation::modelFilePath(config.installDir, file.localPath);

            // Create parent directory
            fs::path parentDir = fs::path(localPath).parent_path();
            createDirectories(parentDir.string());

            // Retry download with resume support for large files
            bool downloadSuccess = false;
            for (int attempt = 0; attempt < currentConfig.maxRetries && !downloadSuccess; attempt++) {
                if (attempt > 0) {
                    prog.status = prog.statusPrefix + "Retrying " + file.description + " (attempt " + std::to_string(attempt + 1) + "/" + std::to_string(currentConfig.maxRetries) + ")";
                    updateProgress(prog);
                    std::this_thread::sleep_for(std::chrono::seconds(2));
                }
                downloadSuccess = downloadFileWithResume(file.url, localPath, file.expectedSize);
            }

            if (!downloadSuccess) {
                if (file.required) {
                    prog.state = InstallProgress::State::FAILED;
                    prog.errorMessage = "Failed to download " + file.description + ": " + getLastError();
                    prog.status = prog.statusPrefix + "FAILED: " + prog.errorMessage;
                    updateProgress(prog);
                    if (!runningInstallAll.load()) installing.store(false);
                    return;
                }
            }

            downloadedBytes += file.expectedSize;
            prog.filesCompleted++;
        }

        // Clone custom nodes for this component
        for (const auto& nodeUrl : component.customNodes) {
            if (shouldCancel.load()) break;

            // Extract repo name from URL
            std::string repoName = nodeUrl;
            size_t lastSlash = repoName.rfind('/');
            if (lastSlash != std::string::npos) {
                repoName = repoName.substr(lastSlash + 1);
            }
            if (repoName.size() > 4 && repoName.substr(repoName.size() - 4) == ".git") {
                repoName = repoName.substr(0, repoName.size() - 4);
            }

            prog.state = InstallProgress::State::INSTALLING_NODES;
            std::string nodePrefix = "File " + std::to_string(prog.filesCompleted + 1) + "/" + std::to_string(prog.filesTotal) + ": ";
            prog.status = nodePrefix + "Installing " + repoName + "...";
            updateProgress(prog);

            std::string targetDir = nodesDir + "/" + repoName;

            if (!fs::exists(targetDir)) {
                if (!cloneRepositoryWithProgress(nodeUrl, targetDir, prog, repoName)) {
                    std::cerr << "[ComfyUIInstaller] Warning: Failed to clone " << repoName << std::endl;
                }
            } else {
                pullRepository(targetDir);
            }

            // Patch ComfyUI_LLM_Node to make llama_cpp import optional
            if (repoName == "ComfyUI_LLM_Node") {
                std::string llmNodeFile = targetDir + "/LLM_Node.py";
                if (fs::exists(llmNodeFile)) {
                    std::ifstream inFile(llmNodeFile);
                    std::string content((std::istreambuf_iterator<char>(inFile)),
                                        std::istreambuf_iterator<char>());
                    inFile.close();

                    std::string oldImport = "from llama_cpp import Llama\nimport torch";
                    std::string newImport = "try:\n    from llama_cpp import Llama\n    LLAMA_CPP_AVAILABLE = True\nexcept ImportError:\n    Llama = None\n    LLAMA_CPP_AVAILABLE = False\nimport torch";
                    size_t pos = content.find(oldImport);
                    if (pos != std::string::npos) {
                        content.replace(pos, oldImport.length(), newImport);
                    }

                    std::string oldMaxLen = "generate_kwargs = {'max_length': max_tokens}";
                    std::string newMaxLen = "generate_kwargs = {'max_new_tokens': max_tokens}";
                    pos = content.find(oldMaxLen);
                    if (pos != std::string::npos) {
                        content.replace(pos, oldMaxLen.length(), newMaxLen);
                    }

                    // Fix device defaulting to unconditional "cuda" - on machines
                    // without CUDA (e.g. Apple Silicon), this crashed every LLM
                    // node call with "Torch not compiled with CUDA enabled" since
                    // ComfyUI instantiates LLM_Node() with no args, so this default
                    // is the only device selection that ever runs.
                    std::string oldDevice = "def __init__(self, device=\"cuda\"):";
                    std::string newDevice = "def __init__(self, device=\"cuda\" if torch.cuda.is_available() else (\"mps\" if torch.backends.mps.is_available() else \"cpu\")):";
                    pos = content.find(oldDevice);
                    if (pos != std::string::npos) {
                        content.replace(pos, oldDevice.length(), newDevice);
                    }

                    std::ofstream outFile(llmNodeFile);
                    outFile << content;
                    outFile.close();
                }
            }

            prog.filesCompleted++;
        }
    }

    std::string pythonExe = ComfyUILocation::python(config.installDir);

    if (fs::exists(pythonExe)) {
        // Ensure correct PyTorch is installed
#ifdef __APPLE__
        if (getTorchVersion(config.installDir).empty()) {
            prog.status = "Installing PyTorch (MPS/Metal)...";
            updateProgress(prog);
            runPipWithProgress(pythonExe,
                "torch torchvision torchaudio --upgrade",
                prog, "PyTorch (MPS)");
        }
#else
        // Our own ComfyUI gets exactly the CUDA build torchCudaBuilds() picks for this GPU + driver:
        // upgraded when below it (Blackwell needs cu130 for the optimized comfy_kitchen kernels,
        // cu128 falls back to slow eager mode), replaced when above it (e.g. a cu130 build on a
        // Pascal card or an older driver, which installs fine but can't run).
        // A user-owned ComfyUI keeps the CUDA torch it already has (any cuXXX build): only a
        // missing / CPU-only torch is replaced there.
        int torchCuda = getTorchCudaVersionNum(config.installDir);
        int wantCuda = torchCudaBuilds().front();
        if (ComfyUILocation::isExternal(config.installDir) ? (torchCuda == 0) : (torchCuda != wantCuda)) {
            InstallerLog::step("ComfyUIInstaller", "PyTorch is " +
                (torchCuda ? "cu" + std::to_string(torchCuda) : std::string("missing or CPU-only")) +
                ", wanted cu" + std::to_string(wantCuda));
            prog.status = "Installing/upgrading PyTorch CUDA (current: " +
                          getTorchVersion(config.installDir) + ")...";
            updateProgress(prog);
            // A different CUDA build of the same torch version counts as "already satisfied" for pip,
            // so a build that has to change is removed first.
            if (torchCuda != 0) {
                InstallerLog::runLogged("ComfyUIInstaller",
                    "\"" + pythonExe + "\" -m pip uninstall -y torch torchvision torchaudio", 600000);
            }
            for (int cuda : torchCudaBuilds()) {
                if (runPipWithProgress(pythonExe,
                        "torch torchvision torchaudio --index-url " + torchIndexUrl(cuda) + " --upgrade",
                        prog, "PyTorch " + torchCudaLabel(cuda))) break;
            }
        }
#endif

        // GGUF dependencies (needed for loading GGUF quantized models)
        runPipWithProgress(pythonExe, "gguf sentencepiece protobuf", prog, "GGUF deps");

        // Transformers and accelerate for prompt enhancer and LLM node
        runPipWithProgress(pythonExe, "transformers accelerate", prog, "Transformers deps");

        // llama-cpp-python for LLM_Node (not supported on Windows)
#ifdef __APPLE__
        // macOS: build with Metal GPU acceleration
        {
            bool llmOk = runPipWithProgress(pythonExe,
                "--no-cache-dir llama-cpp-python",
                prog, "llama-cpp-python (Metal)",
                "CMAKE_ARGS=-DGGML_METAL=on");
            if (!llmOk) {
                runPipWithProgress(pythonExe, "llama-cpp-python",
                                   prog, "llama-cpp-python (CPU)");
            }
        }
#elif !defined(_WIN32)
        {
            bool llmOk = runPipWithProgress(pythonExe,
                "llama-cpp-python "
                "--extra-index-url https://abetlen.github.io/llama-cpp-python/whl/cu128",
                prog, "llama-cpp-python (cu128)");
            if (!llmOk) {
                llmOk = runPipWithProgress(pythonExe,
                    "llama-cpp-python "
                    "--extra-index-url https://abetlen.github.io/llama-cpp-python/whl/cu124",
                    prog, "llama-cpp-python (cu124)");
            }
            if (!llmOk) {
                runPipWithProgress(pythonExe, "llama-cpp-python",
                                   prog, "llama-cpp-python (CPU)");
            }
        }
#endif
    }

    // Verification
    prog.state = InstallProgress::State::VERIFYING;
    prog.status = "Verifying (torch: " + getTorchVersion(config.installDir) + ")...";
    updateProgress(prog);

    auto endTime = std::chrono::steady_clock::now();
    prog.elapsedTime = std::chrono::duration<float>(endTime - startTime).count();

    // Write installation manifest for verification on next startup
    InstallManifest manifest;
    manifest.componentId = "flux_klein";
    manifest.componentName = "FLUX.2 Klein 4B Distilled";
    manifest.version = "1.0";
    manifest.complete = true;

    // Add model files with expected sizes for verification
    std::string modelsBase = "ComfyUI/models/";
    manifest.addFile(modelsBase + "unet/flux-2-klein-4b-Q4_K_S.gguf", FLUX_KLEIN_GGUF_SIZE);
    manifest.addFile(modelsBase + "clip/qwen_3_4b.safetensors", FLUX_KLEIN_QWEN_SIZE);
    manifest.addFile(modelsBase + "vae/flux2-vae.safetensors", FLUX_KLEIN_VAE_SIZE);

    InstallVerification::writeManifest(config.installDir, manifest);

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "FLUX.2 Klein installation complete";
    prog.percentComplete = 100.0f;
    updateProgress(prog);

    if (!runningInstallAll.load()) installing.store(false);
}

// Shared by the three LTX install threads: they differ only in which components to
// download and what filenames go in the manifest - no custom nodes or pip packages
// are needed (every node LTX-2.5 uses ships in core ComfyUI or, for GGUF, the
// ComfyUI-GGUF node already cloned as part of the ComfyUI base install).
bool ComfyUIInstaller::updateComfyUICoreForLtx25(const InstallConfig& config, InstallProgress& prog) {
    // A user-owned ComfyUI is never updated behind their back - it was already checked against
    // the minimum version when it was adopted (ComfyUILocation::adoptExistingIfAny()).
    if (ComfyUILocation::isExternal(config.installDir)) return true;

    std::string comfyDir = ComfyUILocation::root(config.installDir);
    if (!fs::exists(fs::path(comfyDir) / ".git")) {
        // Not a git checkout (unexpected for this installer) - nothing we can auto-update;
        // let the caller proceed and surface the real error if the model load still fails.
        return true;
    }

    std::string beforeVersion = getComfyUICoreVersion(config.installDir);
    prog.status = "Updating ComfyUI core for LTX 2.5 support (currently v" +
                  (beforeVersion.empty() ? std::string("unknown") : beforeVersion) + ")...";
    prog.percentComplete = -1.0f;
    updateProgress(prog);

    if (!pullRepository(comfyDir)) {
        setError("Failed to update ComfyUI core via git pull - LTX 2.5 needs ComfyUI v" +
                  std::string(LTX25_MIN_COMFYUI_VERSION) + "+ (currently v" +
                  (beforeVersion.empty() ? std::string("unknown") : beforeVersion) + ")");
        return false;
    }

    if (!comfyUICoreSupportsLtx25(config.installDir)) {
        // Pulled successfully but still short of the known-good version (e.g. this
        // fork/mirror's master hasn't reached it yet) - don't hard-fail here, since a
        // newer un-tagged commit may already have the fix; let generation itself be
        // the final word.
        printf("[Installer] Warning: ComfyUI core still v%s after update (wanted >= v%s)\n",
               getComfyUICoreVersion(config.installDir).c_str(), LTX25_MIN_COMFYUI_VERSION);
    }

    // Re-sync Python deps: a core update can add new requirements (new text-encoder
    // modules, etc.) that won't otherwise get installed until requirements.txt is re-run.
#ifdef _WIN32
    std::string pythonExe = comfyDir + "/venv/Scripts/python.exe";
    std::string pipExe = comfyDir + "/venv/Scripts/pip.exe";
#else
    std::string pythonExe = comfyDir + "/venv/bin/python3";
    std::string pipExe = comfyDir + "/venv/bin/pip";
#endif
    std::string requirementsFile = comfyDir + "/requirements.txt";
    if (fs::exists(requirementsFile) && fs::exists(pipExe)) {
        prog.status = "Updating ComfyUI dependencies...";
        updateProgress(prog);
        if (!runPipWithProgress(pythonExe, "-r \"" + requirementsFile + "\"", prog, "ComfyUI deps")) {
            printf("[Installer] Warning: some ComfyUI requirements failed after core update\n");
        }
    }

    return true;
}

bool ComfyUIInstaller::downloadLtxComponents(const InstallConfig& config,
                                              const std::vector<ModelComponent>& allComponents,
                                              const std::string& backendLabel,
                                              InstallProgress& prog) {
    // An adopted user-owned ComfyUI may lack our base custom nodes (ComfyUI-Manager, VideoHelperSuite):
    // add them first (no clone / venv / torch work - the ComfyUI itself is already there).
    if (ComfyUILocation::isExternal(config.installDir) && !isComfyUIInstalled(config.installDir)) {
        bool wasRunningAll = runningInstallAll.exchange(true);   // keep the base thread from clearing `installing`
        installComfyUIBaseThread(config);
        runningInstallAll.store(wasRunningAll);
        if (getProgress().state == InstallProgress::State::FAILED) {
            prog.state = InstallProgress::State::FAILED;
            prog.status = getProgress().status;
            return false;
        }
    }

    if (!comfyUICoreSupportsLtx25(config.installDir) && !updateComfyUICoreForLtx25(config, prog)) {
        prog.state = InstallProgress::State::FAILED;
        prog.status = "FAILED: " + getLastError();
        updateProgress(prog);
        return false;
    }

    auto missingComponents = getMissingComponents(allComponents, config.installDir);
    if (missingComponents.empty()) {
        return true;
    }

    prog.status = "Installing " + std::to_string(missingComponents.size()) + " missing component(s)...";
    updateProgress(prog);

    fs::path modelsPath = ComfyUILocation::modelsDir(config.installDir);
    std::string nodesDir = ComfyUILocation::customNodesDir(config.installDir);
    createDirectories((modelsPath / "unet").string());
    createDirectories((modelsPath / "vae").string());
    createDirectories((modelsPath / "clip").string());

    prog.filesTotal = 0;
    for (const auto& comp : missingComponents) {
        prog.filesTotal += static_cast<int>(comp.files.size());
        prog.filesTotal += static_cast<int>(comp.customNodes.size());
    }
    prog.filesCompleted = 0;

    int64_t totalBytes = 0, downloadedBytes = 0;
    for (const auto& comp : missingComponents)
        for (const auto& f : comp.files) totalBytes += f.expectedSize;

    // Set once ComfyUI_LLM_Node is cloned below (getComfyUILlmNodeComponent()) - gates the
    // transformers/accelerate/llama-cpp-python pip installs after the component loop, same deps
    // installFluxKleinThread() installs inline for its own copy of this node.
    bool installedLlmNode = false;

    // getComfyUILlmNodeComponent()/getQwenInstructComponent() are shared with Flux Klein and the
    // other two LTX backends, each installable through its own ComfyUIInstaller instance/thread
    // (see sharedLlmMutex's doc comment in ComfyUIInstaller.h) - held from the first shared
    // component through the trailing pip-install block below, so a concurrent install of a
    // different backend can't clone the same repo or write the same partial file at once.
    std::unique_lock<std::mutex> llmLock(sharedLlmMutex, std::defer_lock);

    for (const auto& component : missingComponents) {
        bool isSharedLlmComponent = (component.id == "comfyui_llm_node" || component.id == "qwen_1_5b_instruct");
        if (isSharedLlmComponent) {
            if (!llmLock.owns_lock()) llmLock.lock();
            // A concurrent install of a different backend may have just finished installing this
            // shared component while we were waiting for the lock - skip re-downloading it.
            if (isComponentInstalled(component, config.installDir)) {
                prog.filesCompleted += static_cast<int>(component.files.size() + component.customNodes.size());
                continue;
            }
        }

        // The MoGe model is also installed with SAM 3 (SAMInstaller) - held only while this one
        // component downloads, released at the end of the iteration.
        std::unique_lock<std::mutex> mogeLock(sharedMogeMutex, std::defer_lock);
        if (component.id == "moge_model") {
            mogeLock.lock();
            if (isComponentInstalled(component, config.installDir)) {
                prog.filesCompleted += static_cast<int>(component.files.size() + component.customNodes.size());
                continue;
            }
        }

        for (const auto& file : component.files) {
            if (shouldCancel.load()) {
                prog.state = InstallProgress::State::CANCELLED;
                prog.status = "Installation cancelled";
                updateProgress(prog);
                return false;
            }

            prog.state = InstallProgress::State::DOWNLOADING;
            prog.currentFile = file.description;
            prog.statusPrefix = "File " + std::to_string(prog.filesCompleted + 1) + "/" + std::to_string(prog.filesTotal) + ": ";
            prog.status = prog.statusPrefix + "Downloading " + file.description;
            if (file.expectedSize > 0) prog.status += " (" + formatSize(file.expectedSize) + ")";
            prog.percentComplete = (totalBytes > 0) ?
                (static_cast<float>(downloadedBytes) / totalBytes * 100.0f) : 0.0f;
            updateProgress(prog);

            std::string localPath = ComfyUILocation::modelFilePath(config.installDir, file.localPath);
            createDirectories(fs::path(localPath).parent_path().string());

            bool downloadSuccess = false;
            for (int attempt = 0; attempt < currentConfig.maxRetries && !downloadSuccess; attempt++) {
                if (attempt > 0) {
                    prog.status = prog.statusPrefix + "Retrying " + file.description +
                                  " (attempt " + std::to_string(attempt + 1) + "/" + std::to_string(currentConfig.maxRetries) + ")";
                    updateProgress(prog);
                    std::this_thread::sleep_for(std::chrono::seconds(2));
                }
                downloadSuccess = downloadFileWithResume(file.url, localPath, file.expectedSize);
            }

            if (!downloadSuccess) {
                if (file.required) {
                    prog.state = InstallProgress::State::FAILED;
                    prog.errorMessage = "Failed to download " + file.description + ": " + getLastError();
                    prog.status = prog.statusPrefix + "FAILED: " + prog.errorMessage;
                    updateProgress(prog);
                    return false;
                }
            }

            downloadedBytes += file.expectedSize;
            prog.filesCompleted++;
        }

        // Clone custom nodes for this component (e.g. Lightricks' ComfyUI-LTXVideo for IC-LoRA)
        createDirectories(nodesDir);
        for (const auto& nodeUrl : component.customNodes) {
            if (shouldCancel.load()) {
                prog.state = InstallProgress::State::CANCELLED;
                prog.status = "Installation cancelled";
                updateProgress(prog);
                return false;
            }

            std::string repoName = nodeUrl;
            size_t lastSlash = repoName.rfind('/');
            if (lastSlash != std::string::npos) repoName = repoName.substr(lastSlash + 1);
            if (repoName.size() > 4 && repoName.substr(repoName.size() - 4) == ".git") {
                repoName = repoName.substr(0, repoName.size() - 4);
            }

            prog.state = InstallProgress::State::INSTALLING_NODES;
            prog.statusPrefix = "File " + std::to_string(prog.filesCompleted + 1) + "/" + std::to_string(prog.filesTotal) + ": ";
            prog.status = prog.statusPrefix + "Installing node: " + repoName + "...";
            updateProgress(prog);

            std::string targetDir = (fs::path(nodesDir) / repoName).string();
            if (!fs::exists(targetDir)) {
                if (!cloneRepositoryWithProgress(nodeUrl, targetDir, prog, repoName)) {
                    prog.state = InstallProgress::State::FAILED;
                    prog.errorMessage = "Failed to clone " + repoName;
                    prog.status = prog.statusPrefix + "FAILED: " + prog.errorMessage;
                    updateProgress(prog);
                    return false;
                }
            }

            // Install the node's own Python dependencies, if it ships a requirements.txt
            std::string nodeRequirements = (fs::path(targetDir) / "requirements.txt").string();
            std::string nodePythonExe = ComfyUILocation::python(config.installDir);
            if (fs::exists(nodeRequirements) && fs::exists(nodePythonExe)) {
                prog.status = prog.statusPrefix + "Installing " + repoName + " dependencies...";
                updateProgress(prog);
                runPipWithProgress(nodePythonExe, "-r \"" + nodeRequirements + "\"", prog, repoName + " deps");
            }

            // ComfyUI-LTXVideo#525: its requirements.txt pins kornia unbounded, but
            // pyramid_blending.py imports `pad` from kornia.geometry.transform.pyramid - a name
            // kornia stopped re-exporting as of 0.8.3 (it was always just torch.nn.functional.pad).
            // An unbounded pip install grabs the latest, breaking the whole package's import and
            // silently taking every node in it - including LTXICLoRALoaderModelOnly - down with
            // it. Pin below that right after the generic requirements install so this repo
            // specifically ends up on a working version regardless of what pip resolved above.
            if (repoName == "ComfyUI-LTXVideo" && fs::exists(nodePythonExe)) {
                runPipWithProgress(nodePythonExe, "\"kornia<0.8.3\"", prog, "kornia (LTXVideo compat pin)");
            }

            // ComfyUI-BFSNodes pins insightface==0.7.3, which PyPI only ever published as an
            // sdist (no wheel for any platform/arch) - installing it means compiling its C/Cython
            // extensions, which requires a C++ toolchain (e.g. MSVC Build Tools on Windows) we
            // can't assume users have. insightface>=1.0 stopped building its Cython face3d
            // extension by default (opt-in only via --with-face3d now) and ships a plain
            // py3-none-any wheel, while keeping the FaceAnalysis/.prepare()/.get() API that
            // ltx_identity_overlap.py actually calls unchanged. Override the pin so this installs
            // from a prebuilt wheel instead of building from source.
            if (repoName == "ComfyUI-BFSNodes" && fs::exists(nodePythonExe)) {
                runPipWithProgress(nodePythonExe, "\"insightface>=1.0\"", prog, "insightface (BFSNodes wheel-only pin)");
            }

            // Patch ComfyUI_LLM_Node to make llama_cpp import optional - same patch
            // installFluxKleinThread() applies to its own copy of this node, needed here too now
            // that the LTX "Enhance" workflows (workflows/ltx_*/enhance.json) use it as well.
            if (repoName == "ComfyUI_LLM_Node") {
                installedLlmNode = true;
                std::string llmNodeFile = targetDir + "/LLM_Node.py";
                if (fs::exists(llmNodeFile)) {
                    std::ifstream inFile(llmNodeFile);
                    std::string content((std::istreambuf_iterator<char>(inFile)),
                                        std::istreambuf_iterator<char>());
                    inFile.close();

                    std::string oldImport = "from llama_cpp import Llama\nimport torch";
                    std::string newImport = "try:\n    from llama_cpp import Llama\n    LLAMA_CPP_AVAILABLE = True\nexcept ImportError:\n    Llama = None\n    LLAMA_CPP_AVAILABLE = False\nimport torch";
                    size_t pos = content.find(oldImport);
                    if (pos != std::string::npos) {
                        content.replace(pos, oldImport.length(), newImport);
                    }

                    std::string oldMaxLen = "generate_kwargs = {'max_length': max_tokens}";
                    std::string newMaxLen = "generate_kwargs = {'max_new_tokens': max_tokens}";
                    pos = content.find(oldMaxLen);
                    if (pos != std::string::npos) {
                        content.replace(pos, oldMaxLen.length(), newMaxLen);
                    }

                    std::string oldDevice = "def __init__(self, device=\"cuda\"):";
                    std::string newDevice = "def __init__(self, device=\"cuda\" if torch.cuda.is_available() else (\"mps\" if torch.backends.mps.is_available() else \"cpu\")):";
                    pos = content.find(oldDevice);
                    if (pos != std::string::npos) {
                        content.replace(pos, oldDevice.length(), newDevice);
                    }

                    std::ofstream outFile(llmNodeFile);
                    outFile << content;
                    outFile.close();
                }
            }

            prog.filesCompleted++;
        }
    }

    // Same LLM Python deps installFluxKleinThread() installs inline for its own copy of
    // ComfyUI_LLM_Node - only run once, gated on this run having actually (re)cloned it above
    // (an already-installed node from a prior run skips the clone branch, in which case its deps
    // are presumably already installed too). Still under llmLock, so a concurrent install of a
    // different backend can't pip-install the same packages into the shared venv at once.
    if (installedLlmNode) {
        std::string pythonExe = ComfyUILocation::python(config.installDir);
        if (fs::exists(pythonExe)) {
            prog.status = "Installing LLM dependencies...";
            updateProgress(prog);
            runPipWithProgress(pythonExe, "transformers accelerate", prog, "Transformers deps");

#ifdef __APPLE__
            {
                bool llmOk = runPipWithProgress(pythonExe,
                    "--no-cache-dir llama-cpp-python",
                    prog, "llama-cpp-python (Metal)",
                    "CMAKE_ARGS=-DGGML_METAL=on");
                if (!llmOk) {
                    runPipWithProgress(pythonExe, "llama-cpp-python",
                                       prog, "llama-cpp-python (CPU)");
                }
            }
#elif !defined(_WIN32)
            {
                bool llmOk = runPipWithProgress(pythonExe,
                    "llama-cpp-python "
                    "--extra-index-url https://abetlen.github.io/llama-cpp-python/whl/cu128",
                    prog, "llama-cpp-python (cu128)");
                if (!llmOk) {
                    llmOk = runPipWithProgress(pythonExe,
                        "llama-cpp-python "
                        "--extra-index-url https://abetlen.github.io/llama-cpp-python/whl/cu124",
                        prog, "llama-cpp-python (cu124)");
                }
                if (!llmOk) {
                    runPipWithProgress(pythonExe, "llama-cpp-python",
                                       prog, "llama-cpp-python (CPU)");
                }
            }
#endif
        }
    }

    return true;
}

void ComfyUIInstaller::installLtxBF16Thread(InstallConfig config) {
    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);
    prog.state = InstallProgress::State::CHECKING;
    prog.status = "Checking existing LTX 2 High Quality installation...";
    updateProgress(prog);

    auto startTime = std::chrono::steady_clock::now();
    auto components = getLtxBF16Components();

    if (!downloadLtxComponents(config, components, "LTX 2 High Quality", prog)) {
        if (!runningInstallAll.load()) installing.store(false);
        return;
    }

    prog.state = InstallProgress::State::VERIFYING;
    prog.status = "Verifying...";
    updateProgress(prog);
    prog.elapsedTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();

    InstallManifest manifest;
    manifest.componentId = "ltx_bf16";
    manifest.componentName = "LTX 2 High Quality";
    manifest.version = "1.0";
    manifest.complete = true;
    std::string modelsBase = "ComfyUI/models/";
    manifest.addFile(modelsBase + "unet/ltx-2.5-22b-dev-transformer-bf16.safetensors", LTX_BF16_UNET_SIZE);
    manifest.addFile(modelsBase + "clip/gemma4-12b-with-proj-ltx-2.5-bf16.safetensors", LTX_CLIP_BF16_SIZE);
    manifest.addFile(modelsBase + "vae/ltx-2.5-video-vae-bf16.safetensors", LTX_VAE_SIZE);
    InstallVerification::writeManifest(config.installDir, manifest);

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "LTX 2 High Quality installation complete";
    prog.percentComplete = 100.0f;
    updateProgress(prog);
    if (!runningInstallAll.load()) installing.store(false);
}

void ComfyUIInstaller::installLtxNVFP4Thread(InstallConfig config) {
    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);
    prog.state = InstallProgress::State::CHECKING;
    prog.status = "Checking existing LTX 2 Fast Blackwell installation...";
    updateProgress(prog);

    // Reclaim disk space from the old vonkaiser-sourced transformer file (see comment on
    // LTX_NVFP4_UNET_URL) - it now lives under a filename getLtxNVFP4Components() no longer
    // references (deliberately, so downloadFileWithResume() never "resumes" the new file by
    // appending onto this unrelated old one), so it would otherwise sit here unused forever.
    {
        std::error_code ec;
        fs::remove(fs::path(ComfyUILocation::modelsDir(config.installDir)) / "unet" /
                   "ltx-2.5-22b-distilled-transformer-nvfp4.safetensors", ec);
    }

    auto startTime = std::chrono::steady_clock::now();
    auto components = getLtxNVFP4Components();

    if (!downloadLtxComponents(config, components, "LTX 2 Fast Blackwell", prog)) {
        if (!runningInstallAll.load()) installing.store(false);
        return;
    }

    prog.state = InstallProgress::State::VERIFYING;
    prog.status = "Verifying...";
    updateProgress(prog);
    prog.elapsedTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();

    InstallManifest manifest;
    manifest.componentId = "ltx_nvfp4";
    manifest.componentName = "LTX 2 Fast Blackwell";
    manifest.version = "1.0";
    manifest.complete = true;
    std::string modelsBase = "ComfyUI/models/";
    manifest.addFile(modelsBase + "unet/ltx-2.5-22b-distilled-transformer-nvfp4-convrot.safetensors", LTX_NVFP4_UNET_SIZE);
    manifest.addFile(modelsBase + "clip/gemma4-12b-with-proj-ltx-2.5-comfy-int8-convrot.safetensors", LTX_CLIP_INT8CONVROT_SIZE);
    manifest.addFile(modelsBase + "vae/ltx-2.5-video-vae-bf16.safetensors", LTX_VAE_SIZE);
    InstallVerification::writeManifest(config.installDir, manifest);

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "LTX 2 Fast Blackwell installation complete";
    prog.percentComplete = 100.0f;
    updateProgress(prog);
    if (!runningInstallAll.load()) installing.store(false);
}

void ComfyUIInstaller::installLtxGGUFThread(InstallConfig config) {
    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);
    prog.state = InstallProgress::State::CHECKING;
    prog.status = "Checking existing LTX 2 Consumer installation...";
    updateProgress(prog);

    auto startTime = std::chrono::steady_clock::now();
    auto components = getLtxGGUFComponents();

    if (!downloadLtxComponents(config, components, "LTX 2 Consumer", prog)) {
        if (!runningInstallAll.load()) installing.store(false);
        return;
    }

    prog.state = InstallProgress::State::VERIFYING;
    prog.status = "Verifying...";
    updateProgress(prog);
    prog.elapsedTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();

    InstallManifest manifest;
    manifest.componentId = "ltx_gguf";
    manifest.componentName = "LTX 2 Consumer";
    manifest.version = "1.0";
    manifest.complete = true;
    std::string modelsBase = "ComfyUI/models/";
    manifest.addFile(modelsBase + "unet/LTX-2.5-Distilled-Q4_K_M.gguf", LTX_GGUF_UNET_SIZE);
    manifest.addFile(modelsBase + "clip/gemma4-12b-with-proj-ltx-2.5-comfy-int8-convrot.safetensors", LTX_CLIP_INT8CONVROT_SIZE);
    manifest.addFile(modelsBase + "vae/ltx-2.5-video-vae-bf16.safetensors", LTX_VAE_SIZE);
    InstallVerification::writeManifest(config.installDir, manifest);

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "LTX 2 Consumer installation complete";
    prog.percentComplete = 100.0f;
    updateProgress(prog);
    if (!runningInstallAll.load()) installing.store(false);
}


void ComfyUIInstaller::installAllThread(InstallConfig config) {
    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);

    // Calculate total steps based on what will be installed
    int totalSteps = 1; // ComfyUI base is always required
    if (config.installFluxKlein) totalSteps++;
    int currentStep = 0;

    // Install base first (always required) - with lock to prevent multiple installers
    currentStep++;
    {
        ComfyUIInstaller* self = this;
        InstallConfig configCopy = config;
        int stepNum = currentStep;
        int stepTotal = totalSteps;

        auto isInstalledFn = [configCopy]() {
            return isComfyUIInstalled(configCopy.installDir);
        };

        auto installFn = [self, configCopy]() -> bool {
            self->installComfyUIBaseThread(configCopy);
            // Check if installation succeeded
            return self->progress.state != InstallProgress::State::FAILED;
        };

        bool comfyuiReady = installPrerequisiteWithLock(
            PrerequisiteIds::COMFYUI_BASE,
            isInstalledFn,
            installFn,
            5000,
            [self, stepNum, stepTotal](const std::string&) {
                InstallProgress prog;
                prog.state = InstallProgress::State::DOWNLOADING;
                prog.status = "Step " + std::to_string(stepNum) + "/" + std::to_string(stepTotal) + ": Waiting for ComfyUI base installation by another installer...";
                prog.currentFile = "ComfyUI";
                self->updateProgress(prog);
            }
        );

        if (!comfyuiReady && !shouldCancel.load()) {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.state = InstallProgress::State::FAILED;
            if (progress.errorMessage.empty()) {
                progress.errorMessage = "Failed to install ComfyUI base";
            }
            progress.status = "FAILED: " + progress.errorMessage;
            runningInstallAll.store(false);
            installing.store(false);
            return;
        }
    }

    // Immediately reclaim installing flag to prevent race condition with user's while loop
    // (sub-thread sets installing=false at end, but we're not done yet)
    installing.store(true);

    if (shouldCancel.load() || progress.state == InstallProgress::State::FAILED) {
        runningInstallAll.store(false);
        installing.store(false);
        return;
    }

    // Install FLUX.2 Klein if enabled
    if (config.installFluxKlein) {
        currentStep++;
        // Update progress for Flux phase
        {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.status = "Step " + std::to_string(currentStep) + "/" + std::to_string(totalSteps) + ": Installing Flux.2 Klein...";
            progress.percentComplete = 0.0f;
            progress.filesCompleted = 0;
            if (progressCallback) {
                progressCallback(progress);
            }
        }

        installFluxKleinThread(config);
    }

    // Final status
    {
        std::lock_guard<std::mutex> lock(progressMutex);
        progress.state = InstallProgress::State::COMPLETE;
        progress.percentComplete = 100.0f;

        // Build status message based on what was installed
        std::string installed;
        installed = "ComfyUI base";
        if (config.installFluxKlein) installed += " + FLUX.2 Klein";
        progress.status = installed + " installation complete";

        if (progressCallback) {
            progressCallback(progress);
        }
    }

    // Final cleanup
    runningInstallAll.store(false);
    installing.store(false);
}


// ============================================================================
// Download Helpers
// ============================================================================

bool ComfyUIInstaller::downloadFile(const DownloadFile& file) {
    return downloadFileWithResume(file.url, file.localPath, file.expectedSize);
}

#ifdef _WIN32
// Windows implementation using WinHTTP
bool ComfyUIInstaller::downloadFileWithResume(const std::string& url, const std::string& localPath,
                                               int64_t expectedSize) {
    // A fresh download (nothing already on disk to resume) tries the parallel-chunk path first -
    // see downloadFileParallel()'s doc comment in ComfyUIInstaller.h for why. Falls through to
    // the single-stream logic below, completely unchanged, whenever that path declines (small
    // file, no Range support) or fails outright (it always cleans up its own partial file first).
    bool hasPartialDownload = fs::exists(localPath) && getFileSize(localPath) > 0;
    InstallerLog::step("ComfyUIInstaller", "download " + url + " -> " + localPath +
                       (hasPartialDownload ? " (resuming at " + std::to_string(getFileSize(localPath)) + " bytes)" : ""));
    if (!hasPartialDownload && downloadFileParallel(url, localPath, expectedSize)) {
        return true;
    }

    // Parse URL
    std::wstring wurl(url.begin(), url.end());

    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);

    wchar_t hostName[256] = {0};
    wchar_t urlPath[2048] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = 256;
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = 2048;

    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) {
        setError("Failed to parse URL: " + url);
        return false;
    }

    // Create parent directories
    fs::path localFilePath(localPath);
    if (localFilePath.has_parent_path()) {
        createDirectories(localFilePath.parent_path().string());
    }

    // Check for existing file (complete or partial download)
    int64_t existingSize = 0;
    if (fs::exists(localPath)) {
        existingSize = getFileSize(localPath);
    }

    // Open session
    HINTERNET hSession = WinHttpOpen(L"EWOCvj2-Installer/1.0",
                                      WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME,
                                      WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        setError("Failed to open HTTP session for: " + url);
        return false;
    }

    // Set timeouts
    DWORD timeout = currentConfig.connectionTimeout;
    WinHttpSetTimeouts(hSession, timeout, timeout, timeout, currentConfig.downloadTimeout);

    // Connect
    INTERNET_PORT port = urlComp.nPort;
    if (port == 0) {
        port = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    }

    HINTERNET hConnect = WinHttpConnect(hSession, hostName, port, 0);
    if (!hConnect) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hSession);
        setError("Failed to connect to server: " + std::string(hostName, hostName + wcslen(hostName)) +
                 " (error " + std::to_string(err) + ")");
        return false;
    }

    // Open request with redirect flag
    DWORD flags = WINHTTP_FLAG_REFRESH;  // Don't use cached version
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
        flags |= WINHTTP_FLAG_SECURE;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlPath,
                                             NULL, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        setError("Failed to open HTTP request (error " + std::to_string(err) + ")");
        return false;
    }

    // Enable automatic redirects (up to 10)
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    DWORD maxRedirects = 10;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, &maxRedirects, sizeof(maxRedirects));

    // For HTTPS, enable modern TLS protocols
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
        // TLS 1.2 = 0x00000800, TLS 1.3 = 0x00002000
        DWORD secFlags = 0x00000800 | 0x00002000;
        WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secFlags, sizeof(secFlags));

        // Also ignore certificate errors for development (remove in production if needed)
        DWORD secOptions = SECURITY_FLAG_IGNORE_UNKNOWN_CA |
                           SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                           SECURITY_FLAG_IGNORE_CERT_CN_INVALID;
        WinHttpSetOption(hRequest, WINHTTP_OPTION_SECURITY_FLAGS, &secOptions, sizeof(secOptions));
    }

    // Add Range header for resume if we have a partial file
    if (existingSize > 0 && currentConfig.resumeDownloads) {
        std::wstring rangeHeader = L"Range: bytes=" + std::to_wstring(existingSize) + L"-";
        WinHttpAddRequestHeaders(hRequest, rangeHeader.c_str(), -1,
                                  WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    // The official LTX-2.5 weights are gated on HuggingFace - attach the user's token if
    // one was provided and this download actually targets that gated repo.
    if (!currentConfig.hfToken.empty() &&
        url.find("huggingface.co/Lightricks/LTX-2.5") != std::string::npos) {
        std::wstring authHeader(currentConfig.hfToken.begin(), currentConfig.hfToken.end());
        authHeader = L"Authorization: Bearer " + authHeader;
        WinHttpAddRequestHeaders(hRequest, authHeader.c_str(), -1,
                                  WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    // Send request
    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        setError("Failed to send HTTP request to " + url + " (error " + std::to_string(err) + ")");
        return false;
    }

    // Receive response
    if (!WinHttpReceiveResponse(hRequest, NULL)) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        setError("Failed to receive HTTP response from " + url + " (error " + std::to_string(err) + ")");
        return false;
    }

    // Check status code
    DWORD statusCode = 0;
    DWORD statusCodeSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        NULL, &statusCode, &statusCodeSize, NULL);

    // 416 = Range Not Satisfiable - file is already complete!
    if (statusCode == 416) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        // Update progress to show file was already downloaded
        {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.status = progress.currentFile + " already downloaded";
            progress.percentComplete = 100.0f;
            if (progressCallback) {
                progressCallback(progress);
            }
        }
        return true;
    }

    if (statusCode != 200 && statusCode != 206) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        setError("HTTP error " + std::to_string(statusCode) + " downloading " + url);
        return false;
    }

    // If server returned 200 instead of 206, it doesn't support resume - start fresh
    if (statusCode == 200 && existingSize > 0) {
        existingSize = 0;  // Will overwrite file
    }

    // Get content length from server (more reliable than hardcoded sizes)
    wchar_t contentLength[32] = {0};
    DWORD contentLengthSize = sizeof(contentLength);
    int64_t totalSize = expectedSize;
    int64_t serverReportedSize = 0;  // Track what server says
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH, NULL,
                            contentLength, &contentLengthSize, NULL)) {
        serverReportedSize = _wtoi64(contentLength);
        if (statusCode == 206) {
            totalSize = serverReportedSize + existingSize;
            serverReportedSize = totalSize;
        } else {
            totalSize = serverReportedSize;
        }
    }

    // Open file for writing (append if resuming)
    std::ios_base::openmode mode = std::ios::binary;
    if (existingSize > 0 && statusCode == 206) {
        mode |= std::ios::app;
    } else {
        mode |= std::ios::trunc;
        existingSize = 0;
    }

    std::ofstream outFile(localPath, mode);
    if (!outFile) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        setError("Failed to open output file: " + localPath);
        return false;
    }

    // Download data
    char buffer[65536];
    DWORD bytesRead = 0;
    int64_t totalDownloaded = existingSize;
    auto lastProgressUpdate = std::chrono::steady_clock::now();
    auto startTime = std::chrono::steady_clock::now();

    while (WinHttpReadData(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        if (shouldCancel.load()) {
            outFile.close();
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return false;
        }

        outFile.write(buffer, bytesRead);
        totalDownloaded += bytesRead;

        // Update progress periodically
        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<float>(now - lastProgressUpdate).count() > 0.5f) {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.bytesDownloaded = totalDownloaded;
            progress.bytesTotal = totalSize;

            // Calculate percentage
            if (totalSize > 0) {
                progress.percentComplete = (static_cast<float>(totalDownloaded) / totalSize) * 100.0f;
            }

            float elapsed = std::chrono::duration<float>(now - startTime).count();
            if (elapsed > 0) {
                progress.downloadSpeed = static_cast<float>(totalDownloaded - existingSize) / elapsed;
                if (progress.downloadSpeed > 0 && totalSize > 0) {
                    progress.estimatedTimeRemaining =
                        static_cast<float>(totalSize - totalDownloaded) / progress.downloadSpeed;
                }
            }

            // Update status with size info (preserve prefix like "File 1/5: ")
            progress.status = progress.statusPrefix + "Downloading " + progress.currentFile + " (" +
                             formatSize(totalDownloaded) + " / " + formatSize(totalSize) + ")";

            if (progressCallback) {
                progressCallback(progress);
            }

            lastProgressUpdate = now;
        }
    }

    outFile.close();
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    // Verify download - use server-reported size if available, otherwise skip strict check
    int64_t actualSize = getFileSize(localPath);
    if (serverReportedSize > 0) {
        // Verify against what server told us
        if (actualSize != serverReportedSize) {
            setError("Downloaded file size mismatch. Expected: " + std::to_string(serverReportedSize) +
                     ", Got: " + std::to_string(actualSize));
            return false;
        }
    } else if (actualSize <= 0) {
        // No server size, but file is empty or missing
        setError("Download resulted in empty file");
        return false;
    }

    return true;
}

// Minimum file size worth splitting across multiple connections - below this the per-connection
// setup overhead (TLS handshake, redirect chain, HF signed-URL issuance) isn't worth paying
// several times over for what a single stream would finish quickly anyway.
static constexpr int64_t kMinParallelDownloadSize = 20LL * 1024 * 1024;

bool ComfyUIInstaller::downloadFileParallel(const std::string& url, const std::string& localPath,
                                             int64_t expectedSize) {
    // Probe with a 1-byte Range request: tells us both whether the server honors Range (a 206
    // with a Content-Range total) and the exact total size, without pulling any real data yet.
    std::wstring wurl(url.begin(), url.end());
    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);
    wchar_t hostName[256] = {0};
    wchar_t urlPath[2048] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = 256;
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) return false;

    HINTERNET probeSession = WinHttpOpen(L"EWOCvj2-Installer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!probeSession) return false;
    DWORD probeTimeout = currentConfig.connectionTimeout;
    WinHttpSetTimeouts(probeSession, probeTimeout, probeTimeout, probeTimeout, currentConfig.downloadTimeout);

    INTERNET_PORT probePort = urlComp.nPort;
    if (probePort == 0) probePort = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    HINTERNET probeConnect = WinHttpConnect(probeSession, hostName, probePort, 0);
    if (!probeConnect) { WinHttpCloseHandle(probeSession); return false; }

    DWORD probeFlags = WINHTTP_FLAG_REFRESH;
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) probeFlags |= WINHTTP_FLAG_SECURE;
    HINTERNET probeRequest = WinHttpOpenRequest(probeConnect, L"GET", urlPath, NULL, WINHTTP_NO_REFERER,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES, probeFlags);
    if (!probeRequest) { WinHttpCloseHandle(probeConnect); WinHttpCloseHandle(probeSession); return false; }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(probeRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
    DWORD maxRedirects = 10;
    WinHttpSetOption(probeRequest, WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, &maxRedirects, sizeof(maxRedirects));
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
        DWORD secFlags = 0x00000800 | 0x00002000;
        WinHttpSetOption(probeSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secFlags, sizeof(secFlags));
        DWORD secOptions = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                            SECURITY_FLAG_IGNORE_CERT_CN_INVALID;
        WinHttpSetOption(probeRequest, WINHTTP_OPTION_SECURITY_FLAGS, &secOptions, sizeof(secOptions));
    }
    WinHttpAddRequestHeaders(probeRequest, L"Range: bytes=0-0", -1,
                              WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    if (!currentConfig.hfToken.empty() && url.find("huggingface.co/Lightricks/LTX-2.5") != std::string::npos) {
        std::wstring authHeader(currentConfig.hfToken.begin(), currentConfig.hfToken.end());
        authHeader = L"Authorization: Bearer " + authHeader;
        WinHttpAddRequestHeaders(probeRequest, authHeader.c_str(), -1,
                                  WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    bool probeOk = WinHttpSendRequest(probeRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                    WinHttpReceiveResponse(probeRequest, NULL);
    DWORD probeStatus = 0;
    int64_t totalSize = 0;
    if (probeOk) {
        DWORD statusSize = sizeof(probeStatus);
        WinHttpQueryHeaders(probeRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             NULL, &probeStatus, &statusSize, NULL);
        if (probeStatus == 206) {
            // Content-Range: bytes 0-0/<total>
            wchar_t rangeBuf[64] = {0};
            DWORD rangeBufSize = sizeof(rangeBuf);
            if (WinHttpQueryHeaders(probeRequest, WINHTTP_QUERY_CONTENT_RANGE, NULL, rangeBuf, &rangeBufSize, NULL)) {
                std::wstring rangeStr(rangeBuf);
                size_t slashPos = rangeStr.find(L'/');
                if (slashPos != std::wstring::npos) {
                    totalSize = _wtoi64(rangeStr.substr(slashPos + 1).c_str());
                }
            }
        }
    }
    WinHttpCloseHandle(probeRequest);
    WinHttpCloseHandle(probeConnect);
    WinHttpCloseHandle(probeSession);

    if (probeStatus != 206 || totalSize < kMinParallelDownloadSize) {
        return false;  // no Range support, or not worth splitting - caller falls back
    }
    if (expectedSize > 0 && std::abs(totalSize - expectedSize) > expectedSize / 20) {
        // Server size wildly disagrees with what we expected (>5%) - let the single-stream path
        // handle it normally rather than pre-sizing the file to a possibly-wrong length.
        return false;
    }

    fs::path localFilePath(localPath);
    if (localFilePath.has_parent_path()) {
        createDirectories(localFilePath.parent_path().string());
    }

    // Pre-size the output file so each worker thread can seek to its own region and write there
    // independently - concurrent writes to disjoint byte ranges of the same file from separate
    // handles are safe on Windows.
    {
        std::ofstream presize(localPath, std::ios::binary | std::ios::trunc);
        if (!presize) {
            setError("Failed to create output file: " + localPath);
            return false;
        }
        presize.seekp(totalSize - 1);
        presize.put('\0');
        presize.close();
        if (!presize || getFileSize(localPath) != totalSize) {
            std::error_code ec;
            fs::remove(localPath, ec);
            setError("Failed to pre-size output file: " + localPath);
            return false;
        }
    }

    // Adaptive concurrency: start with a conservative worker count and grow the pool while
    // aggregate throughput keeps meaningfully improving, instead of committing to a fixed
    // connection count up front. Workers pull fixed-size pieces off a shared queue (nextOffset)
    // rather than each owning one fixed byte range, so growing mid-download is just "spawn one
    // more puller" - no rebalancing of already-assigned ranges needed. Piece size scales with the
    // file so even a borderline-small file still gets split into several pieces (giving the
    // growth logic something to work with), capped so a huge file doesn't end up with an
    // unreasonably small piece size either.
    int64_t pieceSize = std::max<int64_t>(4LL * 1024 * 1024,
                                           std::min<int64_t>(24LL * 1024 * 1024, totalSize / 8));
    std::atomic<int64_t> nextOffset{0};
    std::atomic<int64_t> totalDownloaded{0};
    std::atomic<bool> anyChunkFailed{false};
    std::atomic<int> activeWorkers{0};
    std::vector<std::thread> workers;

    // Each worker claims one process-wide connection-budget slot for as long as it's alive (see
    // sGlobalActiveConnections in ComfyUIInstaller.h) - several downloads auto-tuning at once
    // this way still can't collectively exceed that shared ceiling. Returns false without
    // spawning anything if no slot is currently available.
    auto spawnWorker = [this, &url, &localPath, totalSize, pieceSize, &nextOffset, &totalDownloaded,
                         &anyChunkFailed, &activeWorkers, &workers]() -> bool {
        if (!tryClaimGlobalConnectionSlot()) return false;
        activeWorkers.fetch_add(1);
        workers.emplace_back([this, &url, &localPath, totalSize, pieceSize, &nextOffset,
                               &totalDownloaded, &anyChunkFailed, &activeWorkers]() {
            while (!shouldCancel.load() && !anyChunkFailed.load()) {
                int64_t start = nextOffset.fetch_add(pieceSize);
                if (start >= totalSize) break;  // queue drained
                int64_t end = std::min(start + pieceSize - 1, totalSize - 1);
                bool ok = false;
                for (int attempt = 0; attempt < 3 && !shouldCancel.load(); attempt++) {
                    if (attempt > 0)
                        std::this_thread::sleep_for(std::chrono::seconds(2));
                    ok = downloadFileRangeChunk(url, localPath, start, end, totalDownloaded);
                    if (ok) break;
                }
                if (!ok) {
                    anyChunkFailed.store(true);
                    break;
                }
            }
            activeWorkers.fetch_sub(1);
            releaseGlobalConnectionSlot();
        });
        return true;
    };

    int connectionsUsed = 0;
    for (int i = 0; i < 2; i++) {
        if (spawnWorker()) connectionsUsed++;
    }
    if (connectionsUsed == 0) {
        // Every global connection slot is already claimed by other in-flight downloads right now
        // - fall back to the single-stream path (it doesn't compete for this budget, so it always
        // has room for its one connection) rather than waiting on one to free up.
        return false;
    }

    auto startTime = std::chrono::steady_clock::now();
    auto lastMeasureTime = startTime;
    int64_t lastMeasureBytes = 0;
    float lastThroughput = 0.0f;
    bool stillGrowing = true;

    while (activeWorkers.load() > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        auto now = std::chrono::steady_clock::now();
        int64_t downloaded = totalDownloaded.load();

        {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.bytesDownloaded = downloaded;
            progress.bytesTotal = totalSize;
            if (totalSize > 0) progress.percentComplete = static_cast<float>(downloaded) / totalSize * 100.0f;
            float elapsed = std::chrono::duration<float>(now - startTime).count();
            if (elapsed > 0) {
                progress.downloadSpeed = static_cast<float>(downloaded) / elapsed;
                if (progress.downloadSpeed > 0 && totalSize > 0) {
                    progress.estimatedTimeRemaining = static_cast<float>(totalSize - downloaded) / progress.downloadSpeed;
                }
            }
            progress.status = progress.statusPrefix + "Downloading " + progress.currentFile + " (" +
                             formatSize(downloaded) + " / " + formatSize(totalSize) + ", " +
                             std::to_string(connectionsUsed) + " connections)";
            if (progressCallback) progressCallback(progress);
        }

        // Re-measure throughput roughly every 1.2s and decide whether adding more workers is
        // still paying off. A ~10% improvement bar is a deliberately loose heuristic - the goal
        // is just to stop growing once more connections stop helping, not to find an exact
        // optimum.
        if (stillGrowing && nextOffset.load() < totalSize) {
            float measureElapsed = std::chrono::duration<float>(now - lastMeasureTime).count();
            if (measureElapsed >= 1.2f) {
                float throughput = static_cast<float>(downloaded - lastMeasureBytes) / measureElapsed;
                if (lastThroughput > 0.0f && throughput < lastThroughput * 1.10f) {
                    stillGrowing = false;  // diminishing returns - stop adding workers
                } else {
                    for (int i = 0; i < 2; i++) {
                        if (!spawnWorker()) { stillGrowing = false; break; }  // global budget exhausted
                        connectionsUsed++;
                    }
                }
                lastThroughput = throughput;
                lastMeasureBytes = downloaded;
                lastMeasureTime = now;
            }
        }
    }

    for (auto& t : workers) t.join();

    if (shouldCancel.load() || anyChunkFailed.load()) {
        std::error_code ec;
        fs::remove(localPath, ec);
        setError("Parallel download failed or was cancelled: " + url);
        return false;
    }

    int64_t actualSize = getFileSize(localPath);
    if (actualSize != totalSize) {
        setError("Downloaded file size mismatch. Expected: " + std::to_string(totalSize) +
                 ", Got: " + std::to_string(actualSize));
        std::error_code ec;
        fs::remove(localPath, ec);
        return false;
    }

    return true;
}

bool ComfyUIInstaller::downloadFileRangeChunk(const std::string& url, const std::string& localPath,
                                               int64_t rangeStart, int64_t rangeEnd,
                                               std::atomic<int64_t>& totalDownloaded) {
    std::wstring wurl(url.begin(), url.end());
    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);
    wchar_t hostName[256] = {0};
    wchar_t urlPath[2048] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = 256;
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) return false;

    HINTERNET hSession = WinHttpOpen(L"EWOCvj2-Installer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    DWORD timeout = currentConfig.connectionTimeout;
    WinHttpSetTimeouts(hSession, timeout, timeout, timeout, currentConfig.downloadTimeout);

    INTERNET_PORT port = urlComp.nPort;
    if (port == 0) port = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    HINTERNET hConnect = WinHttpConnect(hSession, hostName, port, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

    DWORD flags = WINHTTP_FLAG_REFRESH;
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) flags |= WINHTTP_FLAG_SECURE;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlPath, NULL, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
    DWORD maxRedirects = 10;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, &maxRedirects, sizeof(maxRedirects));
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
        DWORD secFlags = 0x00000800 | 0x00002000;
        WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secFlags, sizeof(secFlags));
        DWORD secOptions = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                            SECURITY_FLAG_IGNORE_CERT_CN_INVALID;
        WinHttpSetOption(hRequest, WINHTTP_OPTION_SECURITY_FLAGS, &secOptions, sizeof(secOptions));
    }

    std::wstring rangeHeader = L"Range: bytes=" + std::to_wstring(rangeStart) + L"-" + std::to_wstring(rangeEnd);
    WinHttpAddRequestHeaders(hRequest, rangeHeader.c_str(), -1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    if (!currentConfig.hfToken.empty() && url.find("huggingface.co/Lightricks/LTX-2.5") != std::string::npos) {
        std::wstring authHeader(currentConfig.hfToken.begin(), currentConfig.hfToken.end());
        authHeader = L"Authorization: Bearer " + authHeader;
        WinHttpAddRequestHeaders(hRequest, authHeader.c_str(), -1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hRequest, NULL)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusCodeSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                         NULL, &statusCode, &statusCodeSize, NULL);
    if (statusCode != 206) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    std::fstream outFile(localPath, std::ios::binary | std::ios::in | std::ios::out);
    if (!outFile) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }
    outFile.seekp(rangeStart, std::ios::beg);

    char buffer[65536];
    DWORD bytesRead = 0;
    int64_t chunkTotal = rangeEnd - rangeStart + 1;
    int64_t chunkReceived = 0;
    bool ok = true;
    while (WinHttpReadData(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        if (shouldCancel.load()) { ok = false; break; }
        outFile.write(buffer, bytesRead);
        chunkReceived += bytesRead;
        totalDownloaded.fetch_add(bytesRead);
    }
    outFile.close();
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    return ok && chunkReceived == chunkTotal;
}

#else
// Linux/Unix implementation using libcurl
static size_t writeCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    std::ofstream* file = static_cast<std::ofstream*>(userp);
    size_t totalSize = size * nmemb;
    file->write(static_cast<const char*>(contents), totalSize);
    return totalSize;
}

bool ComfyUIInstaller::downloadFileWithResume(const std::string& url, const std::string& localPath,
                                               int64_t expectedSize) {
    // A fresh download (nothing already on disk to resume) tries the parallel-chunk path first -
    // see downloadFileParallel()'s doc comment in ComfyUIInstaller.h for why. Falls through to
    // the single-stream logic below, completely unchanged, whenever that path declines (small
    // file, no Range support) or fails outright (it always cleans up its own partial file first).
    bool hasPartialDownload = fs::exists(localPath) && getFileSize(localPath) > 0;
    InstallerLog::step("ComfyUIInstaller", "download " + url + " -> " + localPath +
                       (hasPartialDownload ? " (resuming at " + std::to_string(getFileSize(localPath)) + " bytes)" : ""));
    if (!hasPartialDownload && downloadFileParallel(url, localPath, expectedSize)) {
        return true;
    }

    // Create parent directories
    fs::path localFilePath(localPath);
    if (localFilePath.has_parent_path()) {
        createDirectories(localFilePath.parent_path().string());
    }

    // Check for existing partial download
    int64_t existingSize = 0;
    if (currentConfig.resumeDownloads && fs::exists(localPath)) {
        existingSize = getFileSize(localPath);
        if (expectedSize > 0 && existingSize >= expectedSize) {
            return true;  // Already complete
        }
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        setError("Failed to initialize curl");
        return false;
    }

    std::ios_base::openmode mode = std::ios::binary;
    if (existingSize > 0) {
        mode |= std::ios::app;
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(existingSize));
    } else {
        mode |= std::ios::trunc;
    }

    std::ofstream outFile(localPath, mode);
    if (!outFile) {
        curl_easy_cleanup(curl);
        setError("Failed to open output file: " + localPath);
        return false;
    }

    struct CurlProgress {
        ComfyUIInstaller* installer;
        int64_t expectedSize;
        int64_t resumeOffset;
        std::chrono::steady_clock::time_point lastUpdate;
    };
    CurlProgress curlProg{this, expectedSize, existingSize, std::chrono::steady_clock::now()};

    auto xferCallback = +[](void* ptr, curl_off_t dltotal, curl_off_t dlnow,
                             curl_off_t, curl_off_t) -> int {
        auto* d = static_cast<CurlProgress*>(ptr);
        if (d->installer->shouldCancel.load()) return 1;

        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<float>(now - d->lastUpdate).count() < 0.25f) return 0;
        d->lastUpdate = now;

        int64_t totalReceived = d->resumeOffset + static_cast<int64_t>(dlnow);
        int64_t total = dltotal > 0 ? d->resumeOffset + static_cast<int64_t>(dltotal) : d->expectedSize;

        InstallProgress prog;
        {
            std::lock_guard<std::mutex> lock(d->installer->progressMutex);
            prog = d->installer->progress;
        }
        prog.bytesDownloaded = totalReceived;
        prog.bytesTotal = total;
        if (total > 0)
            prog.percentComplete = static_cast<float>(totalReceived) / static_cast<float>(total) * 100.0f;
        std::string sizeStr = " (" + std::to_string(totalReceived / (1024*1024)) + " MB";
        if (total > 0)
            sizeStr += " / " + std::to_string(total / (1024*1024)) + " MB";
        sizeStr += ")";
        prog.status = prog.statusPrefix + "Downloading" + sizeStr;
        d->installer->updateProgress(prog);
        return 0;
    };

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outFile);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, currentConfig.connectionTimeout / 1000);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "EWOCvj2-Installer/1.0");
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
    if (currentConfig.downloadTimeout > 0)
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, currentConfig.downloadTimeout / 1000);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xferCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &curlProg);

    // The official LTX-2.5 weights are gated on HuggingFace - attach the user's token if
    // one was provided and this download actually targets that gated repo.
    struct curl_slist* headers = nullptr;
    if (!currentConfig.hfToken.empty() &&
        url.find("huggingface.co/Lightricks/LTX-2.5") != std::string::npos) {
        std::string authHeader = "Authorization: Bearer " + currentConfig.hfToken;
        headers = curl_slist_append(headers, authHeader.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    }

    CURLcode res = curl_easy_perform(curl);

    outFile.close();
    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res == CURLE_ABORTED_BY_CALLBACK) {
        return false;
    }

    if (res != CURLE_OK) {
        setError("Download failed: " + std::string(curl_easy_strerror(res)));
        return false;
    }

    // Verify download
    if (expectedSize > 0) {
        int64_t actualSize = getFileSize(localPath);
        if (actualSize != expectedSize) {
            setError("Downloaded file size mismatch");
            return false;
        }
    }

    return true;
}

// Minimum file size worth splitting across multiple connections - see the Windows copy of this
// constant/comment above (identical reasoning, duplicated because it's compiled into whichever
// one of the two #ifdef _WIN32 branches applies).
static constexpr int64_t kMinParallelDownloadSize = 20LL * 1024 * 1024;

bool ComfyUIInstaller::downloadFileParallel(const std::string& url, const std::string& localPath,
                                             int64_t expectedSize) {
    // libcurl's implicit lazy curl_global_init() (triggered by the first curl_easy_init()) isn't
    // safe to race from multiple threads - the existing single-stream path never hit this since
    // it only ever ran one curl_easy_init() at a time, but the chunk workers below all start
    // together, so make sure global init has already happened before any of them do.
    static std::once_flag curlGlobalInitFlag;
    std::call_once(curlGlobalInitFlag, []() { curl_global_init(CURL_GLOBAL_ALL); });

    // Probe with a tiny ranged GET: tells us both whether the server honors Range (a 206
    // response) and the exact total size (parsed out of the Content-Range response header),
    // without pulling any real data yet.
    CURL* probe = curl_easy_init();
    if (!probe) return false;

    std::string headerBuf;
    auto headerCallback = +[](char* buffer, size_t size, size_t nitems, void* userdata) -> size_t {
        static_cast<std::string*>(userdata)->append(buffer, size * nitems);
        return size * nitems;
    };
    auto discardBody = +[](void*, size_t size, size_t nmemb, void*) -> size_t { return size * nmemb; };

    curl_easy_setopt(probe, CURLOPT_URL, url.c_str());
    curl_easy_setopt(probe, CURLOPT_RANGE, "0-1");
    curl_easy_setopt(probe, CURLOPT_WRITEFUNCTION, discardBody);
    curl_easy_setopt(probe, CURLOPT_HEADERFUNCTION, headerCallback);
    curl_easy_setopt(probe, CURLOPT_HEADERDATA, &headerBuf);
    curl_easy_setopt(probe, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(probe, CURLOPT_CONNECTTIMEOUT, currentConfig.connectionTimeout / 1000);
    curl_easy_setopt(probe, CURLOPT_USERAGENT, "EWOCvj2-Installer/1.0");

    struct curl_slist* probeHeaders = nullptr;
    if (!currentConfig.hfToken.empty() &&
        url.find("huggingface.co/Lightricks/LTX-2.5") != std::string::npos) {
        std::string authHeader = "Authorization: Bearer " + currentConfig.hfToken;
        probeHeaders = curl_slist_append(probeHeaders, authHeader.c_str());
        curl_easy_setopt(probe, CURLOPT_HTTPHEADER, probeHeaders);
    }

    CURLcode probeRes = curl_easy_perform(probe);
    long probeStatus = 0;
    curl_easy_getinfo(probe, CURLINFO_RESPONSE_CODE, &probeStatus);
    if (probeHeaders) curl_slist_free_all(probeHeaders);
    curl_easy_cleanup(probe);

    if (probeRes != CURLE_OK || probeStatus != 206) {
        return false;  // no Range support (or request failed) - caller falls back
    }

    // Content-Range: bytes 0-1/<total>  (header name case can vary by server/proxy)
    int64_t totalSize = 0;
    size_t crPos = headerBuf.find("ontent-Range:");
    if (crPos == std::string::npos) crPos = headerBuf.find("ontent-range:");
    if (crPos != std::string::npos) {
        size_t slashPos = headerBuf.find('/', crPos);
        if (slashPos != std::string::npos) {
            totalSize = std::strtoll(headerBuf.c_str() + slashPos + 1, nullptr, 10);
        }
    }

    if (totalSize < kMinParallelDownloadSize) {
        return false;  // not worth splitting - caller falls back
    }
    if (expectedSize > 0 && std::abs(totalSize - expectedSize) > expectedSize / 20) {
        // Server size wildly disagrees with what we expected (>5%) - let the single-stream path
        // handle it normally rather than pre-sizing the file to a possibly-wrong length.
        return false;
    }

    fs::path localFilePath(localPath);
    if (localFilePath.has_parent_path()) {
        createDirectories(localFilePath.parent_path().string());
    }

    // Pre-size the output file so each worker thread can seek to its own region and write there
    // independently - concurrent writes to disjoint byte ranges of the same file from separate
    // handles are safe.
    {
        std::ofstream presize(localPath, std::ios::binary | std::ios::trunc);
        if (!presize) {
            setError("Failed to create output file: " + localPath);
            return false;
        }
        presize.seekp(totalSize - 1);
        presize.put('\0');
        presize.close();
        if (!presize || getFileSize(localPath) != totalSize) {
            std::error_code ec;
            fs::remove(localPath, ec);
            setError("Failed to pre-size output file: " + localPath);
            return false;
        }
    }

    // Adaptive concurrency: start with a conservative worker count and grow the pool while
    // aggregate throughput keeps meaningfully improving, instead of committing to a fixed
    // connection count up front. Workers pull fixed-size pieces off a shared queue (nextOffset)
    // rather than each owning one fixed byte range, so growing mid-download is just "spawn one
    // more puller" - no rebalancing of already-assigned ranges needed. Piece size scales with the
    // file so even a borderline-small file still gets split into several pieces (giving the
    // growth logic something to work with), capped so a huge file doesn't end up with an
    // unreasonably small piece size either.
    int64_t pieceSize = std::max<int64_t>(4LL * 1024 * 1024,
                                           std::min<int64_t>(24LL * 1024 * 1024, totalSize / 8));
    std::atomic<int64_t> nextOffset{0};
    std::atomic<int64_t> totalDownloaded{0};
    std::atomic<bool> anyChunkFailed{false};
    std::atomic<int> activeWorkers{0};
    std::vector<std::thread> workers;

    // Each worker claims one process-wide connection-budget slot for as long as it's alive (see
    // sGlobalActiveConnections in ComfyUIInstaller.h) - several downloads auto-tuning at once
    // this way still can't collectively exceed that shared ceiling. Returns false without
    // spawning anything if no slot is currently available.
    auto spawnWorker = [this, &url, &localPath, totalSize, pieceSize, &nextOffset, &totalDownloaded,
                         &anyChunkFailed, &activeWorkers, &workers]() -> bool {
        if (!tryClaimGlobalConnectionSlot()) return false;
        activeWorkers.fetch_add(1);
        workers.emplace_back([this, &url, &localPath, totalSize, pieceSize, &nextOffset,
                               &totalDownloaded, &anyChunkFailed, &activeWorkers]() {
            while (!shouldCancel.load() && !anyChunkFailed.load()) {
                int64_t start = nextOffset.fetch_add(pieceSize);
                if (start >= totalSize) break;  // queue drained
                int64_t end = std::min(start + pieceSize - 1, totalSize - 1);
                bool ok = false;
                for (int attempt = 0; attempt < 3 && !shouldCancel.load(); attempt++) {
                    if (attempt > 0)
                        std::this_thread::sleep_for(std::chrono::seconds(2));
                    ok = downloadFileRangeChunk(url, localPath, start, end, totalDownloaded);
                    if (ok) break;
                }
                if (!ok) {
                    anyChunkFailed.store(true);
                    break;
                }
            }
            activeWorkers.fetch_sub(1);
            releaseGlobalConnectionSlot();
        });
        return true;
    };

    int connectionsUsed = 0;
    for (int i = 0; i < 2; i++) {
        if (spawnWorker()) connectionsUsed++;
    }
    if (connectionsUsed == 0) {
        // Every global connection slot is already claimed by other in-flight downloads right now
        // - fall back to the single-stream path (it doesn't compete for this budget, so it always
        // has room for its one connection) rather than waiting on one to free up.
        return false;
    }

    auto startTime = std::chrono::steady_clock::now();
    auto lastMeasureTime = startTime;
    int64_t lastMeasureBytes = 0;
    float lastThroughput = 0.0f;
    bool stillGrowing = true;

    while (activeWorkers.load() > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        auto now = std::chrono::steady_clock::now();
        int64_t downloaded = totalDownloaded.load();

        {
            std::lock_guard<std::mutex> lock(progressMutex);
            progress.bytesDownloaded = downloaded;
            progress.bytesTotal = totalSize;
            if (totalSize > 0) progress.percentComplete = static_cast<float>(downloaded) / totalSize * 100.0f;
            float elapsed = std::chrono::duration<float>(now - startTime).count();
            if (elapsed > 0) {
                progress.downloadSpeed = static_cast<float>(downloaded) / elapsed;
                if (progress.downloadSpeed > 0 && totalSize > 0) {
                    progress.estimatedTimeRemaining = static_cast<float>(totalSize - downloaded) / progress.downloadSpeed;
                }
            }
            progress.status = progress.statusPrefix + "Downloading " + progress.currentFile + " (" +
                             formatSize(downloaded) + " / " + formatSize(totalSize) + ", " +
                             std::to_string(connectionsUsed) + " connections)";
            if (progressCallback) progressCallback(progress);
        }

        // Re-measure throughput roughly every 1.2s and decide whether adding more workers is
        // still paying off. A ~10% improvement bar is a deliberately loose heuristic - the goal
        // is just to stop growing once more connections stop helping, not to find an exact
        // optimum.
        if (stillGrowing && nextOffset.load() < totalSize) {
            float measureElapsed = std::chrono::duration<float>(now - lastMeasureTime).count();
            if (measureElapsed >= 1.2f) {
                float throughput = static_cast<float>(downloaded - lastMeasureBytes) / measureElapsed;
                if (lastThroughput > 0.0f && throughput < lastThroughput * 1.10f) {
                    stillGrowing = false;  // diminishing returns - stop adding workers
                } else {
                    for (int i = 0; i < 2; i++) {
                        if (!spawnWorker()) { stillGrowing = false; break; }  // global budget exhausted
                        connectionsUsed++;
                    }
                }
                lastThroughput = throughput;
                lastMeasureBytes = downloaded;
                lastMeasureTime = now;
            }
        }
    }

    for (auto& t : workers) t.join();

    if (shouldCancel.load() || anyChunkFailed.load()) {
        std::error_code ec;
        fs::remove(localPath, ec);
        setError("Parallel download failed or was cancelled: " + url);
        return false;
    }

    int64_t actualSize = getFileSize(localPath);
    if (actualSize != totalSize) {
        setError("Downloaded file size mismatch. Expected: " + std::to_string(totalSize) +
                 ", Got: " + std::to_string(actualSize));
        std::error_code ec;
        fs::remove(localPath, ec);
        return false;
    }

    return true;
}

bool ComfyUIInstaller::downloadFileRangeChunk(const std::string& url, const std::string& localPath,
                                               int64_t rangeStart, int64_t rangeEnd,
                                               std::atomic<int64_t>& totalDownloaded) {
    CURL* curl = curl_easy_init();
    if (!curl) return false;

    std::fstream outFile(localPath, std::ios::binary | std::ios::in | std::ios::out);
    if (!outFile) {
        curl_easy_cleanup(curl);
        return false;
    }
    outFile.seekp(rangeStart, std::ios::beg);

    struct ChunkWriteCtx {
        std::fstream* file;
        std::atomic<int64_t>* totalDownloaded;
        ComfyUIInstaller* installer;
    };
    ChunkWriteCtx ctx{&outFile, &totalDownloaded, this};

    auto chunkWriteCallback = +[](void* contents, size_t size, size_t nmemb, void* userp) -> size_t {
        auto* c = static_cast<ChunkWriteCtx*>(userp);
        if (c->installer->shouldCancel.load()) return 0;  // any return != size*nmemb aborts the transfer
        size_t bytes = size * nmemb;
        c->file->write(static_cast<const char*>(contents), bytes);
        c->totalDownloaded->fetch_add(static_cast<int64_t>(bytes));
        return bytes;
    };

    std::string rangeStr = std::to_string(rangeStart) + "-" + std::to_string(rangeEnd);

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_RANGE, rangeStr.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, chunkWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, currentConfig.connectionTimeout / 1000);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "EWOCvj2-Installer/1.0");
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
    if (currentConfig.downloadTimeout > 0)
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, currentConfig.downloadTimeout / 1000);

    struct curl_slist* headers = nullptr;
    if (!currentConfig.hfToken.empty() &&
        url.find("huggingface.co/Lightricks/LTX-2.5") != std::string::npos) {
        std::string authHeader = "Authorization: Bearer " + currentConfig.hfToken;
        headers = curl_slist_append(headers, authHeader.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    }

    CURLcode res = curl_easy_perform(curl);
    long statusCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);

    outFile.close();
    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return res == CURLE_OK && statusCode == 206;
}
#endif

#ifdef _WIN32
bool ComfyUIInstaller::fetchUrlText(const std::string& url, std::string& outBody, std::string& outError) {
    outBody.clear();

    std::wstring wurl(url.begin(), url.end());
    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);

    wchar_t hostName[256] = {0};
    wchar_t urlPath[2048] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = 256;
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = 2048;

    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) {
        outError = "Failed to parse URL: " + url;
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"EWOCvj2-Installer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        outError = "Failed to open HTTP session";
        return false;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 15000, 15000);

    INTERNET_PORT port = urlComp.nPort;
    if (port == 0) {
        port = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    }

    HINTERNET hConnect = WinHttpConnect(hSession, hostName, port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        outError = "Failed to connect to server";
        return false;
    }

    DWORD flags = WINHTTP_FLAG_REFRESH;
    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) flags |= WINHTTP_FLAG_SECURE;

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlPath, NULL, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = "Failed to open HTTP request";
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
        DWORD secFlags = 0x00000800 | 0x00002000;  // TLS 1.2 | TLS 1.3
        WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secFlags, sizeof(secFlags));
    }

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hRequest, NULL)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = "HTTP request failed";
        return false;
    }

    DWORD statusCode = 0, statusCodeSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        NULL, &statusCode, &statusCodeSize, NULL);
    if (statusCode != 200) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = "HTTP error " + std::to_string(statusCode);
        return false;
    }

    char buffer[8192];
    DWORD bytesRead = 0;
    while (WinHttpReadData(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        outBody.append(buffer, bytesRead);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return true;
}
#else
bool ComfyUIInstaller::fetchUrlText(const std::string& url, std::string& outBody, std::string& outError) {
    outBody.clear();

    CURL* curl = curl_easy_init();
    if (!curl) {
        outError = "Failed to initialize curl";
        return false;
    }

    auto writeCb = +[](void* contents, size_t size, size_t nmemb, void* userp) -> size_t {
        std::string* s = static_cast<std::string*>(userp);
        s->append(static_cast<char*>(contents), size * nmemb);
        return size * nmemb;
    };

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outBody);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "EWOCvj2-Installer/1.0");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        outError = curl_easy_strerror(res);
        return false;
    }
    return true;
}
#endif

bool ComfyUIInstaller::fetchLtxLoraCatalog(std::vector<LoraCatalogEntry>& outEntries, std::string& outError) {
    outEntries.clear();

    std::string body;
    if (!fetchUrlText("https://huggingface.co/api/models?search=ltx&filter=lora&limit=30", body, outError)) {
        return false;
    }

    nlohmann::json list;
    try {
        list = nlohmann::json::parse(body);
    } catch (const std::exception& e) {
        outError = std::string("Failed to parse catalog response: ") + e.what();
        return false;
    }
    if (!list.is_array()) {
        outError = "Unexpected catalog response format";
        return false;
    }

    for (const auto& model : list) {
        if (!model.contains("id") || !model.contains("tags") || !model["tags"].is_array()) continue;
        std::string repoId = model["id"].get<std::string>();

        std::vector<std::string> tags;
        for (const auto& t : model["tags"]) {
            if (t.is_string()) tags.push_back(t.get<std::string>());
        }

        // Not filtering on a "comfyui" tag here - it's just the uploader's self-reported claim,
        // not a technical guarantee (some untagged repos load fine, some tagged ones don't).
        // Whether ComfyUI's native LoraLoader can actually read a given repo's key naming
        // (diffusers/PEFT vs. native) is left to ComfyUI itself to reject at generation time -
        // startGeneration()'s disk-existence check plus ComfyUI's own combo validation turn a
        // bad pick into a clean, specific failure instead of blocking it from the list at all.

        std::string baseModel, license;
        for (const auto& t : tags) {
            if (t.rfind("base_model:adapter:Lightricks/LTX-2.", 0) == 0) {
                baseModel = t.substr(std::string("base_model:adapter:").length());
            } else if (baseModel.empty() && t.rfind("base_model:Lightricks/LTX-2.", 0) == 0) {
                baseModel = t.substr(std::string("base_model:").length());
            } else if (t.rfind("license:", 0) == 0) {
                license = t.substr(std::string("license:").length());
            }
        }
        if (baseModel.empty()) continue;  // not an LTX-2.x adapter

        // Resolve an actual .safetensors filename out of the repo's file listing - skip
        // repos where none is found (e.g. diffusers multi-file layout with no flat weights).
        std::string filesBody, filesErr;
        if (!fetchUrlText("https://huggingface.co/api/models/" + repoId, filesBody, filesErr)) continue;

        nlohmann::json repoInfo;
        try {
            repoInfo = nlohmann::json::parse(filesBody);
        } catch (...) {
            continue;
        }
        if (!repoInfo.contains("siblings") || !repoInfo["siblings"].is_array()) continue;

        std::string chosenFile;
        for (const auto& sib : repoInfo["siblings"]) {
            if (!sib.contains("rfilename") || !sib["rfilename"].is_string()) continue;
            std::string fname = sib["rfilename"].get<std::string>();
            std::string lower = fname;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            if (lower.size() >= 12 && lower.compare(lower.size() - 12, 12, ".safetensors") == 0 &&
                lower.find("vae") == std::string::npos &&
                lower.find("text_encoder") == std::string::npos) {
                chosenFile = fname;
                break;
            }
        }
        if (chosenFile.empty()) continue;

        LoraCatalogEntry entry;
        entry.repoId = repoId;
        entry.filename = chosenFile;
        entry.baseModel = baseModel;
        entry.license = license.empty() ? "unknown" : license;
        outEntries.push_back(entry);
    }

    return true;
}

bool ComfyUIInstaller::verifyFile(const std::string& path, int64_t expectedSize,
                                   const std::string& sha256) {
    if (!fs::exists(path)) {
        return false;
    }

    if (expectedSize > 0) {
        int64_t actualSize = getFileSize(path);
        if (actualSize != expectedSize) {
            return false;
        }
    }

    // TODO: Implement SHA256 verification if needed

    return true;
}

// ============================================================================
// Git Operations
// ============================================================================

std::string ComfyUIInstaller::findGitExecutable() {
#ifdef _WIN32
    // Prefer cmd\git.exe — it's a native Windows wrapper that properly sets up
    // the MSYS2 runtime environment before calling the actual git binary.
    // bin\git.exe is the raw MSYS2 binary and fails with STATUS_DLL_INIT_FAILED
    // (0xC0000142) when spawned from cmd.exe via _popen because the MSYS2 DLLs
    // aren't in the cmd.exe PATH.
    std::vector<std::string> gitPaths = {
        "C:\\Program Files\\Git\\cmd\\git.exe",
        "C:\\Program Files (x86)\\Git\\cmd\\git.exe",
        "C:\\Git\\cmd\\git.exe",
        "C:\\Program Files\\Git\\bin\\git.exe",
        "C:\\Program Files (x86)\\Git\\bin\\git.exe",
        "C:\\msys64\\mingw64\\bin\\git.exe",
        "C:\\msys64\\usr\\bin\\git.exe"
    };

    for (const auto& gitPath : gitPaths) {
        if (fs::exists(gitPath)) {
            return gitPath;
        }
    }
    return "git";  // Fall back to PATH
#else
    // Prefer local standalone git if downloaded
    const char* home = getenv("HOME");
    std::string localGit = std::string(home ? home : "/root") + "/.local/share/EWOCvj2/git/git";
    if (fs::exists(localGit)) return localGit;
    return "git";
#endif
}

bool ComfyUIInstaller::cloneRepository(const std::string& url, const std::string& targetDir) {
    // Check if already cloned
    if (fs::exists(fs::path(targetDir) / ".git")) {
        // Try to pull updates instead
        return pullRepository(targetDir);
    }

    // Create parent directory
    fs::path target(targetDir);
    if (target.has_parent_path()) {
        createDirectories(target.parent_path().string());
    }

    // Find git executable
    std::string gitExe = findGitExecutable();

#ifdef _WIN32
    // Use CreateProcess with full quoted path in command line
    // lpApplicationName = NULL so Windows parses the command line for the executable
    std::string cmdStr = "\"" + gitExe + "\" clone --depth 1 " + url + " \"" + targetDir + "\"";
    int exitCode = runCommandCapture(cmdStr, nullptr);   // hidden; command/output (git's fatal:...)/exit logged
    if (exitCode == -1) {
        setError("Failed to execute git clone: " + cmdStr);
        return false;
    }
    if (exitCode != 0) {
        setError("git clone failed with exit code " + std::to_string(exitCode) + ": " + cmdStr);
    }
    return exitCode == 0;
#else
    std::string command = "\"" + gitExe + "\" clone --depth 1 " + url + " \"" + targetDir + "\" 2>&1";
    return runCommandCapture(command, nullptr) == 0;
#endif
}

bool ComfyUIInstaller::pullRepository(const std::string& repoDir) {
    if (!fs::exists(fs::path(repoDir) / ".git")) {
        return false;
    }

    std::string gitExe = findGitExecutable();

#ifdef _WIN32
    // Use CreateProcess with full quoted path in command line
    // safe.directory: our ComfyUI folder may be owned by the installer (Administrators)
    std::string cmdStr = "\"" + gitExe + "\" -c safe.directory=* -C \"" + repoDir + "\" pull";
    // No timeout: pulling ComfyUI core (or a custom node) can take a while when several installs
    // share bandwidth. runCommandCapture runs it hidden and logs command, output and exit code.
    return runCommandCapture(cmdStr, nullptr) == 0;
#else
    std::string command = "\"" + gitExe + "\" -c safe.directory=* -C \"" + repoDir + "\" pull 2>&1";
    return runCommandCapture(command, nullptr) == 0;
#endif
}

bool ComfyUIInstaller::cloneRepositoryWithProgress(const std::string& url,
                                                     const std::string& targetDir,
                                                     InstallProgress& prog,
                                                     const std::string& label) {
    // Check if already cloned
    if (fs::exists(fs::path(targetDir) / ".git")) {
        prog.status = label + ": Already cloned, pulling latest...";
        updateProgress(prog);
        return pullRepository(targetDir);
    }

    fs::path target(targetDir);
    if (target.has_parent_path()) createDirectories(target.parent_path().string());

    std::string gitExe = findGitExecutable();

    // --depth 1: shallow clone (no history, much faster)
    // --progress: force progress output even when not a TTY
    // On Linux: 2>&1 merges stderr into stdout for popen capture.
    // On Windows: CreateProcess already redirects both handles; shell redirects are not supported.
#ifdef _WIN32
    std::string cmd = "\"" + gitExe + "\" clone --depth 1 --progress \""
                    + url + "\" \"" + targetDir + "\"";
#else
    std::string cmd = "\"" + gitExe + "\" clone --depth 1 --progress \""
                    + url + "\" \"" + targetDir + "\" 2>&1";
#endif

    prog.state = InstallProgress::State::INSTALLING_NODES;
    prog.status = label + ": Connecting to GitHub...";
    prog.percentComplete = -1.0f;
    updateProgress(prog);

    // Track phases so we can map them to a rough overall %
    // git phases (shallow clone): Counting → Compressing → Receiving → Resolving → Checkout
    float phaseWeight[] = { 5.0f, 10.0f, 70.0f, 10.0f, 5.0f };
    const char* phaseNames[] = {
        "Counting objects", "Compressing objects",
        "Receiving objects", "Resolving deltas", "Checking out files"
    };
    int currentPhase = 0;
    float phaseProgress = 0.0f;
    std::string gitMessage;   // git's own "fatal:"/"error:" text, for the failure message

    int exitCode = runCommandCapture(cmd, [&](const std::string& line) {
        if (line.find("fatal:") != std::string::npos || line.find("error:") != std::string::npos) {
            if (!gitMessage.empty()) gitMessage += " | ";
            gitMessage += line;
        }
        // Identify which git phase this line belongs to
        for (int p = 0; p < 5; ++p) {
            if (line.find(phaseNames[p]) != std::string::npos) {
                currentPhase = p;
                break;
            }
        }

        // Extract percentage from "XX%" in the line
        size_t pctPos = line.rfind('%');
        int pct = -1;
        if (pctPos != std::string::npos && pctPos > 0) {
            size_t numStart = pctPos;
            while (numStart > 0 && (isdigit(line[numStart-1]) || line[numStart-1] == ' '))
                --numStart;
            std::string numStr = line.substr(numStart, pctPos - numStart);
            size_t ns = numStr.find_first_not_of(' ');
            if (ns != std::string::npos) {
                try { pct = std::stoi(numStr.substr(ns)); } catch (...) {}
            }
        }
        if (pct >= 0) phaseProgress = static_cast<float>(pct);

        // Compute overall percent across phases
        float overallStart = 0.0f;
        for (int p = 0; p < currentPhase; ++p) overallStart += phaseWeight[p];
        float overallEnd = overallStart + phaseWeight[currentPhase];
        float overall = overallStart + (phaseProgress / 100.0f) * (overallEnd - overallStart);

        // Extract speed (MiB/s or KiB/s)
        std::string speed;
        size_t mibPos = line.find("MiB/s");
        size_t kibPos = line.find("KiB/s");
        size_t gibPos = line.find("GiB/s");
        size_t spdPos = (mibPos != std::string::npos) ? mibPos :
                        (kibPos != std::string::npos) ? kibPos :
                        (gibPos != std::string::npos) ? gibPos : std::string::npos;
        if (spdPos != std::string::npos) {
            size_t spdStart = spdPos;
            while (spdStart > 0 && (isdigit(line[spdStart-1]) || line[spdStart-1] == '.'))
                --spdStart;
            speed = " @ " + line.substr(spdStart, spdPos + 5 - spdStart);
        }

        // Build verbose status
        std::string statusLine;
        if (line.find("remote:") != std::string::npos) {
            // Server-side messages: "remote: Counting objects: 1234"
            statusLine = label + ": " + line;
        } else if (pct >= 0) {
            statusLine = label + ": " + std::string(phaseNames[currentPhase])
                       + " " + std::to_string(pct) + "%" + speed;
        } else {
            statusLine = label + ": " + line;
        }

        prog.status = statusLine;
        prog.percentComplete = (pct >= 0) ? overall : -1.0f;
        updateProgress(prog);
    });

    if (exitCode != 0) {
        // details go to the log only (the UI shows its own one-line failure)
        if (!gitMessage.empty()) InstallerLog::error("ComfyUIInstaller", "git: " + gitMessage);
        if (exitCode == -1) InstallerLog::error("ComfyUIInstaller", "git could not be started (not installed / not found): " + cmd);
        setError("git clone failed (exit " + std::to_string(exitCode) + "): " + url);
        return false;
    }

    prog.status = label + ": Clone complete!";
    prog.percentComplete = 100.0f;
    updateProgress(prog);
    return true;
}

bool ComfyUIInstaller::runPipWithProgress(const std::string& pythonExe,
                                           const std::string& args,
                                           InstallProgress& prog,
                                           const std::string& label,
                                           const std::string& envPrefix) {
    // An adopted environment (ComfyUI Desktop's uv venv) may not have pip at all
    if (ComfyUILocation::isExternal(currentConfig.installDir)) ComfyUILocation::ensurePip(pythonExe);

    // -u: unbuffered Python output so progress lines arrive in real-time.
    // PYTHONUNBUFFERED=1 + FORCE_COLOR=1 convince pip/rich to emit the progress
    // bar even when stdout is a pipe rather than a real TTY.
    // --timeout/--retries: a mid-download ReadTimeoutError from PyPI
    // (observed in practice — files.pythonhosted.org read timeout) used to
    // abort the whole install with no recovery, since none of this
    // function's ~20 call sites check its return value or retry on failure.
#ifdef _WIN32
    std::string cmd = "\"" + pythonExe + "\" -u -m pip install --timeout 120 --retries 5 " + args + " --progress-bar on --no-color";
#else
    std::string prefix = envPrefix.empty() ? "" : envPrefix + " ";
    std::string cmd = prefix + "\"" + pythonExe + "\" -u -m pip install --timeout 120 --retries 5 " + args + " --progress-bar on --no-color 2>&1";
#endif

    prog.state = InstallProgress::State::INSTALLING_NODES;
    prog.status = label + ": Resolving dependencies...";
    prog.percentComplete = -1.0f;
    updateProgress(prog);

    std::string currentPackage;
    std::string currentFile;
    std::string currentSize;
    int packagesInstalled = 0;

#ifdef _WIN32
    // Convince pip/rich to emit a progress bar even when piped (not a TTY).
    // These are scoped to this thread's child processes via the inherited env.
    SetEnvironmentVariableA("PYTHONUNBUFFERED", "1");
    SetEnvironmentVariableA("FORCE_COLOR", "1");
    SetEnvironmentVariableA("TERM", "xterm-256color");
#endif

    int exitCode = runCommandCapture(cmd, [&](const std::string& line) {
        std::string statusLine;

        if (line.find("Collecting ") == 0) {
            // "Collecting torch>=2.0"
            currentPackage = line.substr(11);
            size_t sp = currentPackage.find_first_of(" >=<!@");
            if (sp != std::string::npos) currentPackage = currentPackage.substr(0, sp);
            statusLine = label + ": Collecting " + currentPackage + "...";
            prog.percentComplete = -1.0f;

        } else if (line.find("Downloading ") != std::string::npos) {
            // "Downloading torch-2.5.1+cu128-...-linux_x86_64.whl (1.2 GB)"
            size_t dlPos = line.find("Downloading ");
            std::string rest = line.substr(dlPos + 12);
            size_t openParen = rest.rfind('(');
            size_t closeParen = rest.rfind(')');
            if (openParen != std::string::npos && closeParen != std::string::npos) {
                currentSize = rest.substr(openParen + 1, closeParen - openParen - 1);
                std::string fname = rest.substr(0, openParen);
                while (!fname.empty() && fname.back() == ' ') fname.pop_back();
                // Strip .whl and extract package name (up to first dash+digit)
                size_t extPos = fname.rfind(".whl");
                if (extPos != std::string::npos) fname = fname.substr(0, extPos);
                for (size_t i = 0; i < fname.size(); ++i) {
                    if (fname[i] == '-' && i + 1 < fname.size() && isdigit(static_cast<unsigned char>(fname[i+1]))) {
                        fname = fname.substr(0, i);
                        break;
                    }
                }
                currentFile = fname;
                statusLine = label + ": Downloading " + currentFile + " (" + currentSize + ")...";
            } else {
                statusLine = label + ": Downloading " + rest;
            }
            prog.percentComplete = -1.0f;

        } else if (line.find('/') != std::string::npos &&
                   (line.find("MB") != std::string::npos ||
                    line.find("GB") != std::string::npos ||
                    line.find("kB") != std::string::npos)) {
            // Progress bar line: "512.0/1200.0 MB 4.2 MB/s eta 0:02:53"
            float pct = -1.0f;
            std::string speed, eta;

            size_t slashPos = line.find('/');
            if (slashPos != std::string::npos && slashPos > 0) {
                size_t numStart = slashPos;
                while (numStart > 0 &&
                       (isdigit(static_cast<unsigned char>(line[numStart-1])) || line[numStart-1] == '.'))
                    --numStart;
                size_t totalStart = slashPos + 1;
                size_t totalEnd = totalStart;
                while (totalEnd < line.size() &&
                       (isdigit(static_cast<unsigned char>(line[totalEnd])) || line[totalEnd] == '.'))
                    ++totalEnd;
                try {
                    float downloaded = std::stof(line.substr(numStart, slashPos - numStart));
                    float total = std::stof(line.substr(totalStart, totalEnd - totalStart));
                    if (total > 0.0f) pct = (downloaded / total) * 100.0f;
                } catch (...) {}
            }

            // Speed: look for "X.X MB/s" or "X.X kB/s" or "X.X GB/s"
            for (const char* unit : {"GB/s", "MB/s", "kB/s"}) {
                size_t uPos = line.find(unit);
                if (uPos != std::string::npos) {
                    size_t sStart = uPos;
                    while (sStart > 0 &&
                           (isdigit(static_cast<unsigned char>(line[sStart-1])) || line[sStart-1] == '.'))
                        --sStart;
                    speed = " | " + line.substr(sStart, uPos + strlen(unit) - sStart);
                    break;
                }
            }

            // ETA
            size_t etaPos = line.find("eta ");
            if (etaPos != std::string::npos) {
                eta = " | ETA: " + line.substr(etaPos + 4);
                while (!eta.empty() && (eta.back() == ' ' || eta.back() == '\r'))
                    eta.pop_back();
            }

            if (!currentFile.empty()) {
                if (pct >= 0.0f) {
                    char buf[64];
                    snprintf(buf, sizeof(buf), "%.1f%%", pct);
                    statusLine = label + ": Downloading " + currentFile
                               + " (" + currentSize + ") " + buf + speed + eta;
                    prog.percentComplete = pct;
                } else {
                    statusLine = label + ": Downloading " + currentFile + speed + eta;
                    prog.percentComplete = -1.0f;
                }
            } else {
                statusLine = label + ": " + line;
            }

        } else if (line.find("Requirement already satisfied:") != std::string::npos) {
            size_t colonPos = line.find(':');
            std::string pkg = (colonPos != std::string::npos) ? line.substr(colonPos + 2) : line;
            size_t sp = pkg.find_first_of(" >=<!");
            if (sp != std::string::npos) pkg = pkg.substr(0, sp);
            statusLine = label + ": Already have: " + pkg;
            prog.percentComplete = -1.0f;

        } else if (line.find("Installing collected packages:") != std::string::npos) {
            size_t colonPos = line.find(':');
            std::string pkgList = (colonPos != std::string::npos) ? line.substr(colonPos + 2) : "";
            statusLine = label + ": Installing: " + pkgList;
            prog.percentComplete = -1.0f;

        } else if (line.find("Successfully installed") != std::string::npos) {
            size_t siPos = line.find("Successfully installed ");
            std::string pkgList = (siPos != std::string::npos) ? line.substr(siPos + 22) : "";
            // Count packages
            int count = 1;
            for (char c : pkgList) if (c == ' ') ++count;
            if (count > 3) {
                // Abbreviate: show first 3 and count
                std::string brief;
                int shown = 0;
                std::istringstream iss(pkgList);
                std::string tok;
                while (iss >> tok && shown < 3) { brief += (shown ? ", " : "") + tok; ++shown; }
                statusLine = label + ": Installed: " + brief
                           + " (and " + std::to_string(count - 3) + " others)";
            } else {
                statusLine = label + ": Installed: " + pkgList;
            }
            ++packagesInstalled;
            prog.percentComplete = 100.0f;

        } else if (line.find("WARNING:") != std::string::npos ||
                   line.find("ERROR:") != std::string::npos) {
            statusLine = label + ": [pip] " + line;

        } else if (!line.empty() && line.find("\xe2\x94\x81") == std::string::npos) {
            // Skip pure progress-bar art lines (UTF-8 box-drawing char); show everything else
            statusLine = label + ": " + line;
        }

        if (!statusLine.empty()) {
            prog.status = statusLine;
            updateProgress(prog);
        }
    });

#ifdef _WIN32
    SetEnvironmentVariableA("PYTHONUNBUFFERED", nullptr);
    SetEnvironmentVariableA("FORCE_COLOR", nullptr);
    SetEnvironmentVariableA("TERM", nullptr);
#endif

    if (exitCode != 0) {
        setError("pip install failed (exit " + std::to_string(exitCode) + "): " + args);
        return false;
    }
    return true;
}

// ============================================================================
// Archive Extraction
// ============================================================================

bool ComfyUIInstaller::extractZip(const std::string& archivePath, const std::string& targetDir) {
    createDirectories(targetDir);

#ifdef _WIN32
    // Use PowerShell's Expand-Archive
    std::string command = "powershell -Command \"Expand-Archive -Path '" +
                          archivePath + "' -DestinationPath '" + targetDir + "' -Force\"";
    int exitCode = runCommandCapture(command, nullptr);   // hidden; command/output/exit logged
    if (exitCode == -1) setError("Failed to execute zip extraction");
    return exitCode == 0;
#else
    std::string command = "unzip -o \"" + archivePath + "\" -d \"" + targetDir + "\" 2>&1";
    return runCommandCapture(command, nullptr) == 0;
#endif
}

// ============================================================================
// Utility Methods
// ============================================================================

bool ComfyUIInstaller::createDirectories(const std::string& path) {
    std::error_code ec;
    fs::create_directories(path, ec);
    return !ec;
}

bool ComfyUIInstaller::deleteDirectory(const std::string& path) {
    std::error_code ec;
    fs::remove_all(path, ec);
    return !ec;
}

bool ComfyUIInstaller::fileExists(const std::string& path) {
    return fs::exists(path);
}

int64_t ComfyUIInstaller::getFileSize(const std::string& path) {
    std::error_code ec;
    auto size = fs::file_size(path, ec);
    return ec ? -1 : static_cast<int64_t>(size);
}

int64_t ComfyUIInstaller::getFreeDiskSpace(const std::string& path) {
    std::error_code ec;

    // Find existing parent directory
    fs::path checkPath(path);
    while (!fs::exists(checkPath) && checkPath.has_parent_path()) {
        checkPath = checkPath.parent_path();
    }

    if (!fs::exists(checkPath)) {
        return -1;
    }

    auto spaceInfo = fs::space(checkPath, ec);
    return ec ? -1 : static_cast<int64_t>(spaceInfo.available);
}

void ComfyUIInstaller::updateProgress(const InstallProgress& newProgress) {
    InstallerLog::progressWithError("ComfyUIInstaller", newProgress);
    std::lock_guard<std::mutex> lock(progressMutex);
    progress = newProgress;
    if (progressCallback) {
        progressCallback(progress);
    }
}

void ComfyUIInstaller::setError(const std::string& error) {
    InstallerLog::error("ComfyUIInstaller", error);
    std::lock_guard<std::mutex> lock(errorMutex);
    lastError = error;

    // Also update progress error
    std::lock_guard<std::mutex> plock(progressMutex);
    progress.errorMessage = error;
}

// ============================================================================
// File List Builders
// ============================================================================

std::vector<DownloadFile> ComfyUIInstaller::getComfyUIBaseFiles() {
    return {};  // ComfyUI is installed via git clone on all platforms, no archive to download
}

std::vector<DownloadFile> ComfyUIInstaller::getFluxKleinFiles() {
    return {
        // FLUX.2 Klein GGUF Q4_K_S
        {
            FLUX_KLEIN_GGUF_URL,
            "unet/flux-2-klein-4b-Q4_K_S.gguf",
            "FLUX.2 Klein GGUF",
            FLUX_KLEIN_GGUF_SIZE,
            "",
            true
        },
        // Qwen3 4B text encoder
        {
            FLUX_KLEIN_QWEN_URL,
            "clip/qwen_3_4b.safetensors",
            "Qwen3 4B Text Encoder",
            FLUX_KLEIN_QWEN_SIZE,
            "",
            true
        },
        // FLUX.2 VAE
        {
            FLUX_KLEIN_VAE_URL,
            "vae/flux2-vae.safetensors",
            "FLUX.2 VAE",
            FLUX_KLEIN_VAE_SIZE,
            "",
            true
        }
    };
}


// ============================================================================
// Component Management
// ============================================================================

std::vector<ModelComponent> ComfyUIInstaller::getComfyUIBaseComponents() {
    return {
        // ComfyUI base installation
        {
            "comfyui_portable",
            "ComfyUI",
            "Core ComfyUI installation (git clone + venv)",
            {},  // No archive files; installed via git clone in install thread
            {},  // No custom nodes here; cloned directly to installDir/ComfyUI
            {},  // Check is done via directory existence
            true, true
        },
        // ComfyUI Manager
        {
            "comfyui_manager",
            "ComfyUI Manager",
            "Node manager for installing additional custom nodes",
            {},
            {NODE_COMFYUI_MANAGER},
            {},
            true, true
        },
        // Video Helper Suite (needed for video output)
        {
            "video_helper_suite",
            "Video Helper Suite",
            "Video encoding and output nodes",
            {},
            {NODE_VIDEO_HELPER_SUITE},
            {},
            true, true
        }
    };
}

std::vector<ModelComponent> ComfyUIInstaller::getFluxKleinComponents() {
    return {
        // FLUX.2 Klein GGUF Q4_K_S
        {
            "flux_klein_gguf",
            "FLUX.2 Klein (GGUF Q4_K_S)",
            "Fast image generation model with style refs (4 steps, VRAM-efficient)",
            {
                {
                    FLUX_KLEIN_GGUF_URL,
                    "unet/flux-2-klein-4b-Q4_K_S.gguf",
                    "FLUX.2 Klein GGUF",
                    FLUX_KLEIN_GGUF_SIZE, "", true
                }
            },
            {NODE_COMFYUI_GGUF},  // UnetLoaderGGUF: used to come with the long-gone Hunyuan install, so a fresh or adopted ComfyUI lacks it
            {"unet/flux-2-klein-4b-Q4_K_S.gguf"},
            true, true
        },
        // Qwen3 4B text encoder
        {
            "flux_klein_qwen",
            "Qwen3 4B Text Encoder",
            "Qwen3 4B text encoder for FLUX.2 Klein",
            {
                {
                    FLUX_KLEIN_QWEN_URL,
                    "clip/qwen_3_4b.safetensors",
                    "Qwen3 4B Text Encoder",
                    FLUX_KLEIN_QWEN_SIZE, "", true
                }
            },
            {},
            {"clip/qwen_3_4b.safetensors"},
            true, true
        },
        // FLUX.2 VAE
        {
            "flux_klein_vae",
            "FLUX.2 VAE",
            "Autoencoder for FLUX.2 Klein image encoding/decoding",
            {
                {
                    FLUX_KLEIN_VAE_URL,
                    "vae/flux2-vae.safetensors",
                    "FLUX.2 VAE",
                    FLUX_KLEIN_VAE_SIZE, "", true
                }
            },
            {},
            {"vae/flux2-vae.safetensors"},
            true, true
        },
        // ReferenceLatentPlus — per-image strength, timestep gating, mask types
        {
            "reference_latent_plus",
            "ReferenceLatentPlus",
            "Enhanced ReferenceLatent with per-image strength, timestep gating, and mask types (face/background/etc)",
            {},  // No model files
            {NODE_REFERENCE_LATENT_PLUS},
            {},  // Check by node folder existence
            true, true
        },
        // ComfyUI LLM Node + Qwen2.5-1.5B-Instruct - shared with the LTX backends, see
        // getComfyUILlmNodeComponent()/getQwenInstructComponent()
        getComfyUILlmNodeComponent(),
        getQwenInstructComponent()
    };
}

ModelComponent ComfyUIInstaller::getComfyUILlmNodeComponent() {
    return {
        "comfyui_llm_node",
        "ComfyUI LLM Node",
        "LLM integration via transformers for concept-to-prompt translation and the 'Enhance' "
        "prompt-rewrite workflows (workflows/*/enhance.json)",
        {},  // No model files here - model is separate component
        {NODE_COMFYUI_LLM},
        {},  // Check by node folder existence
        true, true
    };
}

ModelComponent ComfyUIInstaller::getQwenInstructComponent() {
    return {
        "qwen_1_5b_instruct",
        "Qwen2.5-1.5B-Instruct",
        "Small LLM for concept-to-prompt translation and prompt enhancement (~3GB)",
        {
            {
                QWEN_1_5B_CONFIG_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/config.json",
                "Qwen config",
                0, "", true
            },
            {
                QWEN_1_5B_TOKENIZER_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/tokenizer.json",
                "Qwen tokenizer",
                0, "", true
            },
            {
                QWEN_1_5B_TOKENIZER_CONFIG_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/tokenizer_config.json",
                "Qwen tokenizer config",
                0, "", true
            },
            {
                QWEN_1_5B_VOCAB_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/vocab.json",
                "Qwen vocab",
                0, "", true
            },
            {
                QWEN_1_5B_MERGES_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/merges.txt",
                "Qwen merges",
                0, "", true
            },
            {
                QWEN_1_5B_GENERATION_CONFIG_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/generation_config.json",
                "Qwen generation config",
                0, "", true
            },
            {
                QWEN_1_5B_MODEL_URL,
                "LLM_checkpoints/Qwen2.5-1.5B-Instruct/model.safetensors",
                "Qwen2.5-1.5B-Instruct model",
                QWEN_1_5B_MODEL_SIZE, "", true
            }
        },
        {},
        {"LLM_checkpoints/Qwen2.5-1.5B-Instruct/model.safetensors"},
        true, true
    };
}

// Lightricks' own ComfyUI-LTXVideo custom nodes - not bundled with core ComfyUI. Needed for
// genuine attention-based IC-LoRA conditioning (LTXICLoRALoaderModelOnly + the proper
// LTXAddVideoICLoRAGuide, which scales cross-attention via attention_strength instead of
// splicing the reference into the latent as a hard keyframe anchor the way core ComfyUI's
// bundled LTXVAddGuide does). No files to download, just the node repo - shared across all
// three LTX backends since any of them can be used with an IC-LoRA control image.
ModelComponent ComfyUIInstaller::getLtxIcLoraCustomNodesComponent() {
    return {
        "ltx_iclora_custom_nodes",
        "LTX IC-LoRA Custom Nodes",
        "Lightricks' ComfyUI-LTXVideo custom nodes - proper attention-based IC-LoRA guide/loader nodes",
        {},
        {"https://github.com/Lightricks/ComfyUI-LTXVideo.git"},
        {},
        true, true
    };
}

// alisson-anjos/ComfyUI-BFSNodes - provides LTXIdentityOverlapConditioning, the node actually
// needed for identity/Face-ID-style LoRAs (e.g. Alissonerdx/LTX-Best-Face-ID). These are trained
// on a fundamentally different mechanism than Lightricks' "Ingredients" IC-LoRAs above: the
// reference is injected as a separate token block sharing the frame-0 RoPE grid but tagged with
// a distinct source-phase (per the LoRA's own model card), not spliced into the latent as a
// keyframe anchor. Using the IC-LoRA guide nodes above on this LoRA family produces exactly the
// "no prompt influence, degraded at low strength" symptom that motivated adding this - the model
// was never trained to interpret a keyframe-anchor signal as identity context.
ModelComponent ComfyUIInstaller::getLtxBfsIdentityCustomNodesComponent() {
    return {
        "ltx_bfs_identity_custom_nodes",
        "LTX BFS Identity Nodes",
        "alisson-anjos/ComfyUI-BFSNodes - LTXIdentityOverlapConditioning for Face-ID/identity LoRAs",
        {},
        {"https://github.com/alisson-anjos/ComfyUI-BFSNodes.git"},
        {},
        true, true
    };
}

// cseti007/ComfyUI-CrossViewWarp - the companion node for the CrossView-Warp IC-LoRA ("Camera
// Control"). Takes a clip + MoGe geometry and produces a depth-warped reprojection into a new
// camera angle, which then feeds an IC-LoRA guide alongside the original clip. Requires
// ComfyUI-LTXVideo (already installed via getLtxIcLoraCustomNodesComponent() for its
// LTXAddVideoICLoRAGuide node) and VideoHelperSuite (already part of the base ComfyUI install)
// for VHS_LoadVideo; ships no requirements.txt of its own (pure NumPy + PyTorch).
ModelComponent ComfyUIInstaller::getLtxCrossViewWarpCustomNodesComponent() {
    return {
        "ltx_crossviewwarp_custom_nodes",
        "LTX CrossView Warp Nodes",
        "cseti007/ComfyUI-CrossViewWarp - CrossViewWarp node for the Camera Warp IC-LoRA",
        {},
        {"https://github.com/cseti007/ComfyUI-CrossViewWarp.git"},
        {},
        true, true
    };
}

// liconstudio/ComfyUI-Licon-MSR - the LiconMSR node ("Licon MSR") that turns up to 4 subject images
// plus a background image into the fixed-order reference video the Licon MSR IC-LoRA expects.
// Pure NumPy/PyTorch plus opencv-python (its requirements.txt); the guide/loader nodes it feeds
// (LTXICLoRALoaderModelOnly, LTXAddVideoICLoRAGuideAdvanced) come from ComfyUI-LTXVideo
// (getLtxIcLoraCustomNodesComponent()).
ModelComponent ComfyUIInstaller::getLtxLiconMsrCustomNodesComponent() {
    return {
        "ltx_licon_msr_custom_nodes",
        "LTX Licon MSR Nodes",
        "liconstudio/ComfyUI-Licon-MSR - LiconMSR reference-video node for the Multiple subject reference preset",
        {},
        {"https://github.com/liconstudio/ComfyUI-Licon-MSR.git"},
        {},
        true, true
    };
}

// kijai/ComfyUI-PromptRelay - PromptRelayEncode patches the diffusion model so each prompt segment
// only attends to its own part of the latent timeline, and encodes the global ("Figure N: ...")
// plus local (scene) prompts together. The Licon MSR sample workflow encodes its prompts this
// way; a plain CLIPTextEncode leaves the model without the per-reference text binding.
ModelComponent ComfyUIInstaller::getLtxPromptRelayCustomNodesComponent() {
    return {
        "ltx_promptrelay_custom_nodes",
        "LTX Prompt Relay Nodes",
        "kijai/ComfyUI-PromptRelay - PromptRelayEncode for the Multiple subject reference preset",
        {},
        {"https://github.com/kijai/ComfyUI-PromptRelay.git"},
        {},
        true, true
    };
}

// MoGe geometry model - LoadMoGeModel/MoGeInference are core ComfyUI nodes, but the weights
// aren't bundled and won't auto-fetch when submitted via the raw API (only the ComfyUI
// frontend's model-download prompt does that, using this same file's "properties.models" hint
// embedded in the reference workflow). Ungated HF repo. Used by the LTX Camera Warp preset
// (via CrossViewWarp) and by projection mapping's AI Depth (installed with SAM 3).
ModelComponent ComfyUIInstaller::getMogeModelComponent() {
    return {
        "moge_model",
        "MoGe Geometry Model",
        "MoGe geometry estimation model (metric depth) - Camera Warp and projection mapping AI Depth",
        {
            {
                "https://huggingface.co/Comfy-Org/MoGe/resolve/main/geometry_estimation/moge_2_vitl_normal_fp16.safetensors",
                "geometry_estimation/moge_2_vitl_normal_fp16.safetensors",
                "MoGe geometry estimation model",
                661859924, "", true
            }
        },
        {},
        {},
        true, true
    };
}

bool ComfyUIInstaller::installMogeModel(const InstallConfig& config) {
    currentConfig = config;
    ModelComponent moge = getMogeModelComponent();

    // Only one installer at a time downloads the file; whoever comes second waits here and then
    // finds it complete.
    std::lock_guard<std::mutex> lock(sharedMogeMutex);
    if (isComponentInstalled(moge, config.installDir)) return true;

    fs::path modelsPath = ComfyUILocation::modelsDir(config.installDir);
    for (const auto& file : moge.files) {
        std::string localPath = ComfyUILocation::modelFilePath(config.installDir, file.localPath);
        createDirectories(fs::path(localPath).parent_path().string());

        bool ok = false;
        for (int attempt = 0; attempt < config.maxRetries && !ok; attempt++) {
            if (shouldCancel.load()) return false;
            if (attempt > 0) std::this_thread::sleep_for(std::chrono::seconds(2));
            ok = downloadFileWithResume(file.url, localPath, file.expectedSize);
        }
        if (!ok) return false;
    }
    return isComponentInstalled(moge, config.installDir);
}

// Growing list of per-LoRA conditioning/display overrides - see LoraModeOverride's doc comment
// in ComfyUIInstaller.h for why this exists instead of a manual per-slot UI toggle. Add an entry
// here whenever testing (see conversation history / project notes) confirms a specific LoRA
// needs non-default wiring.
static const std::vector<LoraModeOverride> kLoraModeOverrides = {
    {
        "Best_FaceID_v1.0_LoRA.safetensors",
        "Character Retention",
        LORA_WIRING_IDENTITY,
        false,
    },
    {
        "LTX2.3-22B_IC-LoRA-CrossView-Warp_v2_6000.safetensors",
        "Camera Warp",
        LORA_WIRING_CROSSVIEW,
        false,  // needsContentImage
        false,  // bypassImgToVideo
        1.0f,   // forcedGuideStrength - confirmed working well at 1.0 in testing
    },
    {
        "TTM_IC-lora_ltx2.3.safetensors",
        "Cutout Guides",
        LORA_WIRING_GUIDE,
        false,  // needsContentImage
        true,   // bypassImgToVideo - reference workflow runs LTXVImgToVideoConditionOnly with
                // its own "bypass" widget set to true, relying purely on the IC-LoRA guide below
        1.0f,   // forcedGuideStrength - matches the reference LTXAddVideoICLoRAGuide's own
                // strength widget (1.0), not the UI slider's usual 0.5 default
    },
    {
        "LTX25_Ripple_v11.safetensors",
        "First Frame All Frames",
        LORA_WIRING_FIRSTFRAME,
        true,   // needsContentImage - the edited first frame, prepended locally onto the control
                // video before it reaches the single IC-LoRA guide (see LoraWiringMode's comment)
        false,  // bypassImgToVideo
        1.0f,   // forcedGuideStrength - matches the reference workflow's
                // LTXAddVideoICLoRAGuideAdvanced strength/attention_strength widgets (both 1.0)
    },
};

const LoraModeOverride* ComfyUIInstaller::findLoraModeOverride(const std::string& filename) {
    for (const auto& entry : kLoraModeOverrides) {
        if (entry.filename == filename) return &entry;
    }
    return nullptr;
}

// Shared by all three LTX-2.5 backends: the video VAE is identical regardless of
// transformer quantization, so it's downloaded once and reused.
ModelComponent ComfyUIInstaller::getLtxSharedVaeComponent() {
    return {
        "ltx_vae",
        "LTX-2.5 Video VAE",
        "Autoencoder for LTX-2.5 video encoding/decoding (shared across all LTX backends)",
        {
            {
                LTX_VAE_URL,
                "vae/ltx-2.5-video-vae-bf16.safetensors",
                "LTX-2.5 Video VAE",
                LTX_VAE_SIZE, "", true
            }
        },
        {},
        {"vae/ltx-2.5-video-vae-bf16.safetensors"},
        true, true
    };
}

// The four LoRAs baked into standalone presets - see PresetType's own comment on
// LTX_FIRST_FRAME_EDIT/LTX_CHARACTER_RETENTION/LTX_CUTOUT_GUIDES. Camera Warp's LoRA is
// included too even though that preset isn't registered yet, so it's ready to go once it is.
ModelComponent ComfyUIInstaller::getLtxLoraPresetsComponent() {
    return {
        "ltx_lora_presets",
        "LTX-2.5 Preset LoRAs",
        "The LoRAs behind First Frame All Frames, Cutout Guides, Camera Warp, and Multiple subject reference",
        {
            {
                LTX_LORA_RIPPLE_URL,
                "loras/LTX25_Ripple_v11.safetensors",
                "First Frame All Frames LoRA",
                LTX_LORA_RIPPLE_SIZE, "", true
            },
            // Character Retention preset is currently hidden from the preset list - its LoRA is
            // not installed. Re-enable together with the preset (see VideoGenRoom::getFilteredPresets).
            // {
            //     LTX_LORA_FACEID_URL,
            //     "loras/Best_FaceID_v1.0_LoRA.safetensors",
            //     "Character Retention LoRA",
            //     LTX_LORA_FACEID_SIZE, "", true
            // },
            {
                LTX_LORA_CUTOUT_URL,
                "loras/TTM_IC-lora_ltx2.3.safetensors",
                "Cutout Guides LoRA",
                LTX_LORA_CUTOUT_SIZE, "", true
            },
            {
                LTX_LORA_CROSSVIEW_URL,
                "loras/LTX2.3-22B_IC-LoRA-CrossView-Warp_v2_6000.safetensors",
                "Camera Warp LoRA",
                LTX_LORA_CROSSVIEW_SIZE, "", true
            },
            {
                LTX_LORA_LICON_MSR_URL,
                "loras/LTX-2.3-Licon-MSR-V2.safetensors",
                "Multiple Subject Reference LoRA",
                LTX_LORA_LICON_MSR_SIZE, "", true
            }
        },
        {},
        {"loras/LTX25_Ripple_v11.safetensors",
         // "loras/Best_FaceID_v1.0_LoRA.safetensors",  // Character Retention - hidden, see above
         "loras/TTM_IC-lora_ltx2.3.safetensors", "loras/LTX2.3-22B_IC-LoRA-CrossView-Warp_v2_6000.safetensors",
         "loras/LTX-2.3-Licon-MSR-V2.safetensors"},
        true, true
    };
}

// Text encoder for LTX 2 High Quality only - the full bf16 file (~24GB). Gated on HuggingFace.
ModelComponent ComfyUIInstaller::getLtxClipBF16Component() {
    return {
        "ltx_clip_bf16",
        "Gemma 12B Text Encoder (BF16)",
        "Full-precision text encoder tuned for LTX-2.5",
        {
            {
                LTX_CLIP_BF16_URL,
                "clip/gemma4-12b-with-proj-ltx-2.5-bf16.safetensors",
                "Gemma 12B Text Encoder (BF16)",
                LTX_CLIP_BF16_SIZE, "", true
            }
        },
        {},
        {"clip/gemma4-12b-with-proj-ltx-2.5-bf16.safetensors"},
        true, true
    };
}

// Text encoder shared by LTX 2 Fast Blackwell + LTX 2 Consumer - the official int8-convrot
// quantized file (~12GB, ComfyUI's own native quantization scheme), so a 24GB bf16 text
// encoder doesn't defeat the point of those two VRAM-conscious tiers. Gated on HuggingFace.
ModelComponent ComfyUIInstaller::getLtxClipInt8ConvrotComponent() {
    return {
        "ltx_clip_int8convrot",
        "Gemma 12B Text Encoder (int8-convrot)",
        "Quantized text encoder tuned for LTX-2.5 (shared with the other VRAM-conscious LTX tier)",
        {
            {
                LTX_CLIP_INT8CONVROT_URL,
                "clip/gemma4-12b-with-proj-ltx-2.5-comfy-int8-convrot.safetensors",
                "Gemma 12B Text Encoder (int8-convrot)",
                LTX_CLIP_INT8CONVROT_SIZE, "", true
            }
        },
        {},
        {"clip/gemma4-12b-with-proj-ltx-2.5-comfy-int8-convrot.safetensors"},
        true, true
    };
}

std::vector<ModelComponent> ComfyUIInstaller::getLtxBF16Components() {
    return {
        // LTX-2.5 22B "dev" transformer, BF16 (official Lightricks repo, gated)
        {
            "ltx_bf16_unet",
            "LTX-2.5 Dev Transformer (BF16)",
            "Full-precision, non-distilled LTX-2.5 22B transformer",
            {
                {
                    LTX_BF16_UNET_URL,
                    "unet/ltx-2.5-22b-dev-transformer-bf16.safetensors",
                    "LTX-2.5 Dev Transformer (BF16)",
                    LTX_BF16_UNET_SIZE, "", true
                }
            },
            {},
            {"unet/ltx-2.5-22b-dev-transformer-bf16.safetensors"},
            true, true
        },
        getLtxClipBF16Component(),
        getLtxSharedVaeComponent(),
        getLtxIcLoraCustomNodesComponent(),
        getLtxBfsIdentityCustomNodesComponent(),
        getLtxCrossViewWarpCustomNodesComponent(),
        getLtxLiconMsrCustomNodesComponent(),
        getLtxPromptRelayCustomNodesComponent(),
        getMogeModelComponent(),
        getLtxLoraPresetsComponent(),
        // ComfyUI LLM Node + Qwen2.5-1.5B-Instruct - powers the "Enhance" prompt-rewrite box
        // (workflows/ltx_bf16/enhance.json), shared with FLUX.2 Klein and the other LTX backends
        getComfyUILlmNodeComponent(),
        getQwenInstructComponent()
    };
}

std::vector<ModelComponent> ComfyUIInstaller::getLtxNVFP4Components() {
    return {
        // LTX-2.5 22B distilled transformer, NVFP4 (community mirror, ungated)
        {
            "ltx_nvfp4_unet",
            "LTX-2.5 Distilled Transformer (NVFP4)",
            "Distilled LTX-2.5 22B transformer quantized for Blackwell tensor cores",
            {
                {
                    LTX_NVFP4_UNET_URL,
                    "unet/ltx-2.5-22b-distilled-transformer-nvfp4-convrot.safetensors",
                    "LTX-2.5 Distilled Transformer (NVFP4)",
                    LTX_NVFP4_UNET_SIZE, "", true
                }
            },
            {},
            {"unet/ltx-2.5-22b-distilled-transformer-nvfp4-convrot.safetensors"},
            true, true
        },
        getLtxClipInt8ConvrotComponent(),
        getLtxSharedVaeComponent(),
        getLtxIcLoraCustomNodesComponent(),
        getLtxBfsIdentityCustomNodesComponent(),
        getLtxCrossViewWarpCustomNodesComponent(),
        getLtxLiconMsrCustomNodesComponent(),
        getLtxPromptRelayCustomNodesComponent(),
        getMogeModelComponent(),
        getLtxLoraPresetsComponent(),
        // ComfyUI LLM Node + Qwen2.5-1.5B-Instruct - powers the "Enhance" prompt-rewrite box
        // (workflows/ltx_nvfp4/enhance.json), shared with FLUX.2 Klein and the other LTX backends
        getComfyUILlmNodeComponent(),
        getQwenInstructComponent()
    };
}

std::vector<ModelComponent> ComfyUIInstaller::getLtxGGUFComponents() {
    return {
        // LTX-2.5 22B distilled transformer, GGUF Q4_K_M (community mirror, ungated)
        // Uses the ComfyUI-GGUF custom node, already cloned as part of the ComfyUI base install.
        {
            "ltx_gguf_unet",
            "LTX-2.5 Distilled Transformer (GGUF Q4_K_M)",
            "Distilled LTX-2.5 22B transformer, GGUF quantized for consumer VRAM",
            {
                {
                    LTX_GGUF_UNET_URL,
                    "unet/LTX-2.5-Distilled-Q4_K_M.gguf",
                    "LTX-2.5 Distilled Transformer (GGUF)",
                    LTX_GGUF_UNET_SIZE, "", true
                }
            },
            {NODE_COMFYUI_GGUF},
            {"unet/LTX-2.5-Distilled-Q4_K_M.gguf"},
            true, true
        },
        getLtxClipInt8ConvrotComponent(),
        getLtxSharedVaeComponent(),
        getLtxIcLoraCustomNodesComponent(),
        getLtxBfsIdentityCustomNodesComponent(),
        getLtxCrossViewWarpCustomNodesComponent(),
        getLtxLiconMsrCustomNodesComponent(),
        getLtxPromptRelayCustomNodesComponent(),
        getMogeModelComponent(),
        getLtxLoraPresetsComponent(),
        // ComfyUI LLM Node + Qwen2.5-1.5B-Instruct - powers the "Enhance" prompt-rewrite box
        // (workflows/ltx_gguf/enhance.json), shared with FLUX.2 Klein and the other LTX backends
        getComfyUILlmNodeComponent(),
        getQwenInstructComponent()
    };
}

bool ComfyUIInstaller::isComponentInstalled(const ModelComponent& component,
                                             const std::string& installDir) {
    namespace fs = std::filesystem;

    // Special case: ComfyUI portable/git base - require clone AND functional venv
    if (component.id == "comfyui_portable") {
        fs::path comfyPath = ComfyUILocation::root(installDir);
        fs::path venvPython = ComfyUILocation::python(installDir);
        return fs::exists(comfyPath / "main.py") && fs::exists(venvPython);
    }

    // ComfyUI-Manager is only a convenience for our own copy. An adopted ComfyUI never gets the old
    // custom-node version cloned next to it: ComfyUI Desktop ships Manager as a pip package
    // (comfyui_manager, started with --enable-manager) and two Managers would fight each other.
    if (component.id == "comfyui_manager" && ComfyUILocation::isExternal(installDir)) {
        return true;
    }

    // Get the models directory (our own ComfyUI, or the user's adopted one)
    std::string modelsDir = ComfyUILocation::modelsDir(installDir);
    std::string nodesDir = ComfyUILocation::customNodesDir(installDir);

    // Helper to verify file exists with correct size (within 5% tolerance)
    auto verifyFileSize = [](const fs::path& path, int64_t expectedSize) -> bool {
        try {
            if (!fs::exists(path)) return false;
            if (expectedSize <= 0) return true;  // No size check if size unknown
            int64_t actualSize = static_cast<int64_t>(fs::file_size(path));
            int64_t minSize = static_cast<int64_t>(expectedSize * 0.95);
            return actualSize >= minSize;
        } catch (...) {
            return false;
        }
    };

    // Check files with size verification if available
    if (!component.files.empty()) {
        // Use files list which has expected sizes
        // File paths are relative to the models directory
        for (const auto& file : component.files) {
            fs::path filePath = ComfyUILocation::findModelFile(installDir, file.localPath);
            if (!verifyFileSize(filePath, file.expectedSize)) {
                // A user-owned ComfyUI may keep the same model under the newer folder name
                // (ComfyUI treats unet/ = diffusion_models/ and clip/ = text_encoders/ as one type)
                fs::path alt = modelsAlternatePath(modelsDir, file.localPath);
                if (!alt.empty()) alt = ComfyUILocation::findModelFile(installDir, alt.lexically_relative(modelsDir).generic_string());
                if (alt.empty() || !ComfyUILocation::isExternal(installDir) ||
                    !verifyFileSize(alt, file.expectedSize)) {
                    return false;
                }
            }
        }
    } else {
        // Fall back to checkFiles (existence only) for components without file list
        for (const auto& checkFile : component.checkFiles) {
            fs::path filePath = ComfyUILocation::findModelFile(installDir, checkFile);
            if (!fs::exists(filePath)) {
                fs::path alt = modelsAlternatePath(modelsDir, checkFile);
                if (!alt.empty()) alt = ComfyUILocation::findModelFile(installDir, alt.lexically_relative(modelsDir).generic_string());
                if (alt.empty() || !ComfyUILocation::isExternal(installDir) || !fs::exists(alt)) {
                    return false;
                }
            }
        }
    }

    // Check custom nodes (by folder name)
    for (const auto& nodeUrl : component.customNodes) {
        // Extract repo name from URL
        std::string repoName = nodeUrl;
        size_t lastSlash = repoName.rfind('/');
        if (lastSlash != std::string::npos) {
            repoName = repoName.substr(lastSlash + 1);
        }
        // Remove .git suffix
        if (repoName.size() > 4 && repoName.substr(repoName.size() - 4) == ".git") {
            repoName = repoName.substr(0, repoName.size() - 4);
        }

        fs::path nodePath = fs::path(nodesDir) / repoName;
        if (!fs::exists(nodePath)) {
            return false;
        }
    }

    return true;
}

std::vector<ModelComponent> ComfyUIInstaller::getMissingComponents(
    const std::vector<ModelComponent>& components,
    const std::string& installDir) {

    std::vector<ModelComponent> missing;

    for (const auto& component : components) {
        if (component.enabled && !isComponentInstalled(component, installDir)) {
            missing.push_back(component);
        }
    }

    return missing;
}

bool ComfyUIInstaller::installMissingComponents(const InstallConfig& config,
                                                 const std::vector<ModelComponent>& components) {
    if (installing.load()) {
        setError("Installation already in progress");
        return false;
    }

    // Check for missing components
    auto missing = getMissingComponents(components, config.installDir);
    if (missing.empty()) {
        // Nothing to install
        InstallProgress prog;
        prog.state = InstallProgress::State::COMPLETE;
        prog.status = "All components already installed";
        prog.percentComplete = 100.0f;
        updateProgress(prog);
        return true;
    }

    currentConfig = config;
    installing.store(true);
    shouldCancel.store(false);

    // Clean up previous thread
    if (installThread && installThread->joinable()) {
        installThread->join();
    }

    installThread = std::make_unique<std::thread>(
        &ComfyUIInstaller::installMissingComponentsThread, this, config, missing);

    return true;
}

void ComfyUIInstaller::installMissingComponentsThread(InstallConfig config,
                                                       std::vector<ModelComponent> components) {
    namespace fs = std::filesystem;

    InstallProgress prog;
    prog.status = "Starting...";
    updateProgress(prog);

    prog.state = InstallProgress::State::CHECKING;
    prog.status = "Installing missing components...";
    prog.filesTotal = 0;

    // Count total files and nodes
    for (const auto& comp : components) {
        prog.filesTotal += comp.files.size();
        prog.filesTotal += comp.customNodes.size();
    }
    updateProgress(prog);

    std::string modelsDir = ComfyUILocation::modelsDir(config.installDir);
    std::string nodesDir = ComfyUILocation::customNodesDir(config.installDir);

    // Ensure git is available before any git clone operations
    bool hasNodes = false;
    for (const auto& comp : components) {
        if (!comp.customNodes.empty()) { hasNodes = true; break; }
    }
    if (hasNodes && !isGitInstalled()) {
        prog.state = InstallProgress::State::CHECKING;
        prog.status = "Waiting for Git to be installed...";
        updateProgress(prog);

        std::string tempDirGit = config.tempDir.empty() ?
            (fs::path(config.installDir) / "temp").string() : config.tempDir;
        fs::create_directories(tempDirGit);

        ComfyUIInstaller* self = this;
        bool gitReady = installPrerequisiteWithLock(
            PrerequisiteIds::GIT,
            []() { return isGitInstalled(); },
            [self, tempDirGit]() { return self->installGit(tempDirGit); },
            5000,
            [self](const std::string&) {
                InstallProgress waitProg;
                waitProg.state = InstallProgress::State::DOWNLOADING;
                waitProg.status = "Waiting for Git installation by another installer...";
                self->updateProgress(waitProg);
            }
        );

        if (!gitReady) {
            prog.state = InstallProgress::State::FAILED;
            prog.errorMessage = "Git is required but could not be installed";
            prog.status = "FAILED: " + prog.errorMessage;
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }
    }

    int filesCompleted = 0;

    for (const auto& component : components) {
        if (shouldCancel.load()) {
            prog.state = InstallProgress::State::CANCELLED;
            prog.status = "Installation cancelled";
            updateProgress(prog);
            if (!runningInstallAll.load()) installing.store(false);
            return;
        }

        prog.status = "Installing " + component.name + "...";
        updateProgress(prog);

        // Shared with the LTX and SAM 3 installers: one download of the MoGe model at a time
        std::unique_lock<std::mutex> mogeLock(sharedMogeMutex, std::defer_lock);
        if (component.id == "moge_model") {
            mogeLock.lock();
            if (isComponentInstalled(component, config.installDir)) continue;
        }

        // Download files
        for (const auto& file : component.files) {
            if (shouldCancel.load()) break;

            prog.currentFile = file.description;
            prog.status = "Downloading " + file.description;
            updateProgress(prog);

            DownloadFile dlFile = file;
            dlFile.localPath = ComfyUILocation::modelFilePath(config.installDir, file.localPath);

            // Create parent directory
            fs::path parentDir = fs::path(dlFile.localPath).parent_path();
            fs::create_directories(parentDir);

            if (!downloadFile(dlFile)) {
                if (file.required) {
                    prog.state = InstallProgress::State::FAILED;
                    prog.status = "Failed to download " + file.description;
                    prog.errorMessage = getLastError();
                    updateProgress(prog);
                    if (!runningInstallAll.load()) installing.store(false);
                    return;
                }
            }

            filesCompleted++;
            prog.filesCompleted = filesCompleted;
            prog.percentComplete = (float)filesCompleted / (float)prog.filesTotal * 100.0f;
            updateProgress(prog);
        }

        // Clone custom nodes
        for (const auto& nodeUrl : component.customNodes) {
            if (shouldCancel.load()) break;

            // Extract repo name
            std::string repoName = nodeUrl;
            size_t lastSlash = repoName.rfind('/');
            if (lastSlash != std::string::npos) {
                repoName = repoName.substr(lastSlash + 1);
            }
            if (repoName.size() > 4 && repoName.substr(repoName.size() - 4) == ".git") {
                repoName = repoName.substr(0, repoName.size() - 4);
            }

            prog.status = "Installing node: " + repoName;
            updateProgress(prog);

            std::string targetDir = nodesDir + "/" + repoName;
            if (!fs::exists(targetDir)) {
                if (!cloneRepositoryWithProgress(nodeUrl, targetDir, prog, repoName)) {
                    std::cerr << "[ComfyUIInstaller] Warning: Failed to clone " << repoName << std::endl;
                }
            }

            filesCompleted++;
            prog.filesCompleted = filesCompleted;
            prog.percentComplete = (float)filesCompleted / (float)prog.filesTotal * 100.0f;
            updateProgress(prog);
        }
    }

    prog.state = InstallProgress::State::COMPLETE;
    prog.status = "All components installed successfully";
    prog.percentComplete = 100.0f;
    updateProgress(prog);

    if (!runningInstallAll.load()) installing.store(false);
}
