/**
 * SAMInstaller.cpp
 *
 * Downloads and installs SAM 3 (Segment Anything Model 3) for ComfyUI
 *
 * License: GPL3
 */

#if defined(WIN32) && !defined(__linux__)
#define WINDOWS
#elif defined(__linux__) && !defined(WIN32)
#define POSIX
#define LINUX
#elif defined(__APPLE__)
#define POSIX
#define MACOS
#endif

#include "SAMInstaller.h"
#include "InstallVerification.h"
#include "ComfyUILocation.h"

#include <filesystem>
#include <iostream>
#include <fstream>
#include <chrono>

#ifdef WINDOWS
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#else
#include <curl/curl.h>
#endif

namespace fs = std::filesystem;

// ============================================================================
// File-scope helper: run python -c "..." and return true if exit code is 0
// ============================================================================

static bool checkPythonImports(const std::string& pythonExe, const std::string& importStatement) {
    if (!fs::exists(pythonExe)) return false;
    std::string cmd = "\"" + pythonExe + "\" -c \"" + importStatement + "\"";
#ifdef WINDOWS
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    char cmdLine[2048];
    strncpy(cmdLine, cmd.c_str(), sizeof(cmdLine) - 1);
    cmdLine[sizeof(cmdLine) - 1] = '\0';
    if (!CreateProcessA(NULL, cmdLine, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 30000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exitCode == 0;
#else
    cmd += " >/dev/null 2>&1";
    return system(cmd.c_str()) == 0;
#endif
}

// ============================================================================
// Constructor / Destructor
// ============================================================================

SAMInstaller::SAMInstaller() {
}

SAMInstaller::~SAMInstaller() {
    cancelInstallation();
    if (installThread && installThread->joinable()) {
        installThread->join();
    }
}

// ============================================================================
// Public Methods
// ============================================================================

bool SAMInstaller::installAll(const SAMInstallConfig& config) {
    if (installing.load()) {
        std::string errMsg = "Installation already in progress";
        setError(errMsg);
        std::lock_guard<std::mutex> lock(progressMutex);
        progress.state = SAMInstallProgress::State::FAILED;
        progress.errorMessage = errMsg;
        progress.status = "FAILED: " + errMsg;
        if (progressCallback) progressCallback(progress);
        printf("[SAMInstaller] %s\n", errMsg.c_str());
        return false;
    }

    if (config.installDir.empty()) {
        std::string errMsg = "Installation directory not specified";
        setError(errMsg);
        std::lock_guard<std::mutex> lock(progressMutex);
        progress.state = SAMInstallProgress::State::FAILED;
        progress.errorMessage = errMsg;
        progress.status = "FAILED: " + errMsg;
        if (progressCallback) progressCallback(progress);
        printf("[SAMInstaller] %s\n", errMsg.c_str());
        return false;
    }

    currentConfig = config;
    shouldCancel.store(false);
    installing.store(true);

    if (installThread && installThread->joinable()) {
        installThread->join();
    }
    installThread = std::make_unique<std::thread>(&SAMInstaller::installAllThread, this, config);

    return true;
}

void SAMInstaller::cancelInstallation() {
    shouldCancel.store(true);
}

SAMInstallProgress SAMInstaller::getProgress() const {
    std::lock_guard<std::mutex> lock(progressMutex);
    return progress;
}

void SAMInstaller::setProgressCallback(std::function<void(const SAMInstallProgress&)> callback) {
    std::lock_guard<std::mutex> lock(progressMutex);
    progressCallback = callback;
}

bool SAMInstaller::isSAMInstalled(const std::string& installDir) {
    // Fully installed = ComfyUI base + model weights + Python dependencies
    // (ComfyUI-SAM3 custom node is bundled with the application)
    bool comfy = ComfyUIInstaller::isComfyUIInstalled(installDir);
    bool model = isSAMModelDownloaded(installDir);
    bool pkgs  = areSAMPythonPackagesInstalled(installDir);
    bool moge  = isMogeModelDownloaded(installDir);
    printf("[SAMInstaller] isSAMInstalled: comfy=%d model=%d pkgs=%d moge=%d\n", comfy, model, pkgs, moge);
    return comfy && model && pkgs && moge;
}

bool SAMInstaller::isMogeModelDownloaded(const std::string& installDir) {
    return ComfyUIInstaller::isComponentInstalled(ComfyUIInstaller::getMogeModelComponent(), installDir);
}

bool SAMInstaller::areSAMPythonPackagesInstalled(const std::string& installDir) {
    // Check site-packages directories directly — no subprocess spawn needed.
    // This keeps status checks instant and flash-free in the UI thread.
    // Our own venv, or the python environment of an adopted user-owned ComfyUI
    std::string sitePackages = ComfyUILocation::sitePackages(installDir);
    if (sitePackages.empty() || !fs::exists(sitePackages)) {
        printf("[SAMInstaller] areSAMPythonPackagesInstalled: site-packages not found: %s\n", sitePackages.c_str());
        return false;
    }
    printf("[SAMInstaller] areSAMPythonPackagesInstalled: checking %s\n", sitePackages.c_str());

    // Every package name as it appears in site-packages
    static const char* required[] = {
        "pycocotools", "timm", "einops", "skimage", "psutil", nullptr
    };
    for (int i = 0; required[i]; ++i) {
        bool found = fs::exists(std::string(sitePackages) + "/" + required[i]);
        printf("[SAMInstaller]   %s: %s\n", required[i], found ? "OK" : "MISSING");
        if (!found) return false;
    }
    return true;
}

bool SAMInstaller::isSAMModelDownloaded(const std::string& installDir) {
    // SAM 3 model is stored at models/sam3/sam3.pt relative to ComfyUI root
    std::vector<std::string> modelPaths = {
        ComfyUILocation::findModelFile(installDir, "sam3/sam3.pt"),
        installDir + "/models/sam3/sam3.pt"
    };

    for (const auto& path : modelPaths) {
        if (fs::exists(path)) {
            // Sanity check: model should be at least 1GB (actual ~3.4GB)
            try {
                auto fileSize = fs::file_size(path);
                if (fileSize > 1000000000LL) {
                    return true;
                }
            } catch (...) {
                // file_size can throw; if it does, file exists but we can't check size
                return true;
            }
        }
    }

    return false;
}

int64_t SAMInstaller::getRequiredDiskSpace() {
    return SAM3_MODEL_SIZE + MOGE_MODEL_SIZE;  // ~3.5GB SAM 3 model + ~0.7GB MoGe model
}

std::string SAMInstaller::getLastError() const {
    std::lock_guard<std::mutex> lock(errorMutex);
    return lastError;
}

void SAMInstaller::clearError() {
    std::lock_guard<std::mutex> lock(errorMutex);
    lastError.clear();
}

// ============================================================================
// Installation Thread
// ============================================================================

void SAMInstaller::installAllThread(SAMInstallConfig config) {
    SAMInstallProgress prog;
    prog.state = SAMInstallProgress::State::CHECKING;
    prog.status = "Checking installation...";
    updateProgress(prog);

    // Step 1: Ensure ComfyUI base is installed, coordinating with other installers
    // via the COMFYUI_BASE named mutex so we don't race with a simultaneous
    // ComfyUI installer doing the same clone into the same directory.
    std::string installDir = config.installDir;
    {
        SAMInstaller* self = this;
        SAMInstallConfig configCopy = config;

        bool comfyuiReady = installPrerequisiteWithLock(
            PrerequisiteIds::COMFYUI_BASE,
            [installDir]() { return ComfyUIInstaller::isComfyUIInstalled(installDir); },
            [self, installDir, configCopy]() -> bool {
                // We won the lock and ComfyUI isn't installed yet — install it ourselves
                ComfyUIInstaller baseInstaller;
                InstallConfig baseConfig;
                baseConfig.installDir = installDir;
                baseConfig.tempDir = configCopy.tempDir;
                baseConfig.connectionTimeout = configCopy.connectionTimeout;
                baseConfig.downloadTimeout = configCopy.downloadTimeout;
                baseConfig.installFluxKlein = false;

                baseInstaller.setProgressCallback([self](const InstallProgress& p) {
                    SAMInstallProgress samProg;
                    samProg.state = SAMInstallProgress::State::DOWNLOADING;
                    samProg.status = "ComfyUI base: " + p.status;
                    samProg.percentComplete = p.percentComplete * 0.5f;
                    samProg.bytesDownloaded = p.bytesDownloaded;
                    samProg.bytesTotal = p.bytesTotal;
                    self->updateProgress(samProg);
                });

                if (!baseInstaller.installComfyUIBase(baseConfig)) return false;

                while (baseInstaller.isInstalling()) {
                    if (self->shouldCancel.load()) {
                        baseInstaller.cancelInstallation();
                        return false;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                }
                return ComfyUIInstaller::isComfyUIInstalled(installDir);
            },
            5000,
            [self](const std::string&) {
                SAMInstallProgress waitProg;
                waitProg.state = SAMInstallProgress::State::DOWNLOADING;
                waitProg.status = "Waiting for ComfyUI base installation by another installer...";
                self->updateProgress(waitProg);
            }
        );

        if (!comfyuiReady) {
            if (shouldCancel.load()) {
                prog.state = SAMInstallProgress::State::CANCELLED;
                prog.status = "Installation cancelled";
            } else {
                prog.state = SAMInstallProgress::State::FAILED;
                prog.errorMessage = "ComfyUI base installation failed";
                prog.status = prog.errorMessage;
            }
            updateProgress(prog);
            installing.store(false);
            return;
        }
    }

    if (shouldCancel.load()) {
        prog.state = SAMInstallProgress::State::CANCELLED;
        prog.status = "Installation cancelled";
        updateProgress(prog);
        installing.store(false);
        return;
    }

    // An adopted (user-owned) ComfyUI: we are about to write models and python packages into it
    if (ComfyUILocation::isExternal(installDir)) {
        std::string problem;
        if (!ComfyUILocation::ensureWritable(installDir, problem)) {
            ComfyUILocation::setRejection(problem);
            prog.state = SAMInstallProgress::State::FAILED;
            prog.errorMessage = problem + " (failed)";
            prog.status = prog.errorMessage;
            updateProgress(prog);
            installing.store(false);
            return;
        }
    }

    // Step 2: Check if SAM3 node is already installed
    if (isSAMInstalled(installDir)) {
        prog.state = SAMInstallProgress::State::COMPLETE;
        prog.status = "SAM 3 already installed";
        prog.percentComplete = 100.0f;
        updateProgress(prog);
        installing.store(false);
        return;
    }

    // Step 3: Download SAM 3 model (~3.5GB)
    // (ComfyUI-SAM3 custom node is bundled with the application)

    // Find ComfyUI root directory
    std::string comfyDir;
    if (fs::exists(ComfyUILocation::root(installDir))) {
        comfyDir = ComfyUILocation::root(installDir);
    } else {
        comfyDir = installDir;
    }

    if (!isSAMModelDownloaded(installDir)) {
        prog.state = SAMInstallProgress::State::DOWNLOADING;
        prog.status = "Downloading SAM 3 model (~3.5GB)...";
        prog.percentComplete = 25.0f;
        updateProgress(prog);

        // Determine model destination path
        // same folder isSAMModelDownloaded() checks (the base path, not root, for ComfyUI Desktop)
        std::string modelDir = fs::exists(ComfyUILocation::root(installDir)) ? ComfyUILocation::modelsDir(installDir) + "/sam3"
                                                                             : comfyDir + "/models/sam3";
        createDirectories(modelDir);
        std::string modelPath = modelDir + "/" + SAM3_MODEL_FILENAME;

        // Try the shared parallel-chunk downloader first (much faster than one stream); it resumes
        // too. The old single-stream downloadModel() stays as fallback and as the exact-size check.
        bool modelOk = false;
        {
            bool alreadyComplete = fs::exists(modelPath) &&
                static_cast<int64_t>(fs::file_size(modelPath)) == SAM3_MODEL_SIZE;
            if (!alreadyComplete) {
                ComfyUIInstaller dl;
                InstallConfig dlConfig;
                dlConfig.installDir = installDir;
                dlConfig.tempDir = config.tempDir;
                dlConfig.connectionTimeout = config.connectionTimeout;
                dlConfig.downloadTimeout = config.downloadTimeout;
                SAMInstaller* self = this;
                dl.setProgressCallback([self](const InstallProgress& p) {
                    SAMInstallProgress sp;
                    sp.state = SAMInstallProgress::State::DOWNLOADING;
                    sp.bytesDownloaded = p.bytesDownloaded;
                    sp.bytesTotal = p.bytesTotal;
                    sp.percentComplete = 25.0f + (p.bytesTotal > 0 ?
                        (float)p.bytesDownloaded / (float)p.bytesTotal * 60.0f : 0.0f);
                    sp.status = "Downloading SAM 3 model: " + formatBytes(p.bytesDownloaded) + " / " + formatBytes(p.bytesTotal);
                    self->updateProgress(sp);
                });
                bool dlOk = false;
                std::atomic<bool> dlDone{false};
                std::thread dlThread([&]() {
                    dlOk = dl.downloadBigFile(dlConfig, SAM3_MODEL_URL, modelPath, SAM3_MODEL_SIZE);
                    dlDone.store(true);
                });
                while (!dlDone.load()) {
                    if (shouldCancel.load()) dl.cancelInstallation();
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                }
                dlThread.join();
                modelOk = dlOk && fs::exists(modelPath) &&
                          static_cast<int64_t>(fs::file_size(modelPath)) == SAM3_MODEL_SIZE;
            }
        }
        if (!modelOk && !shouldCancel.load()) modelOk = downloadModel(SAM3_MODEL_URL, modelPath);
        if (!modelOk) {
            prog.state = SAMInstallProgress::State::FAILED;
            prog.errorMessage = "Failed to download SAM 3 model: " + getLastError();
            prog.status = prog.errorMessage;
            updateProgress(prog);
            installing.store(false);
            return;
        }
    }

    // Step 3b: MoGe geometry model (AI Depth in projection mapping). The LTX installers download the
    // same file; ComfyUIInstaller::installMogeModel() holds a process-wide mutex so only one of
    // them does it at a time (a second caller waits, then finds it installed).
    if (!isMogeModelDownloaded(installDir)) {
        prog.state = SAMInstallProgress::State::DOWNLOADING;
        prog.status = "Downloading AI Depth model (~0.7GB)...";
        prog.percentComplete = 86.0f;
        updateProgress(prog);

        ComfyUIInstaller mogeInstaller;
        InstallConfig mogeConfig;
        mogeConfig.installDir = installDir;
        mogeConfig.tempDir = config.tempDir;
        mogeConfig.connectionTimeout = config.connectionTimeout;
        mogeConfig.downloadTimeout = config.downloadTimeout;

        SAMInstaller* self = this;
        mogeInstaller.setProgressCallback([self](const InstallProgress& p) {
            SAMInstallProgress mp;
            mp.state = SAMInstallProgress::State::DOWNLOADING;
            mp.bytesDownloaded = p.bytesDownloaded;
            mp.bytesTotal = p.bytesTotal;
            mp.percentComplete = 86.0f + p.percentComplete * 0.05f;
            mp.status = "Downloading AI Depth model: " + formatBytes(p.bytesDownloaded) + " / " + formatBytes(p.bytesTotal);
            self->updateProgress(mp);
        });

        // installMogeModel() blocks: run it on its own thread so a cancel can reach it
        bool mogeOk = false;
        std::atomic<bool> mogeDone{false};
        std::thread mogeThread([&]() {
            mogeOk = mogeInstaller.installMogeModel(mogeConfig);
            mogeDone.store(true);
        });
        while (!mogeDone.load()) {
            if (shouldCancel.load()) mogeInstaller.cancelInstallation();
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
        mogeThread.join();

        if (shouldCancel.load()) {
            prog.state = SAMInstallProgress::State::CANCELLED;
            prog.status = "Installation cancelled";
            updateProgress(prog);
            installing.store(false);
            return;
        }
        if (!mogeOk) {
            prog.state = SAMInstallProgress::State::FAILED;
            prog.errorMessage = "Failed to download AI Depth (MoGe) model";
            prog.status = prog.errorMessage;
            updateProgress(prog);
            installing.store(false);
            return;
        }
    }

    // Step 4: Install Python dependencies for ComfyUI-SAM3
    std::string pythonExe = ComfyUILocation::python(config.installDir);
    if (!fs::exists(pythonExe)) {
        prog.state = SAMInstallProgress::State::FAILED;
        prog.errorMessage = "Venv python not found: " + pythonExe;
        prog.status = prog.errorMessage;
        updateProgress(prog);
        installing.store(false);
        return;
    }

    // ComfyUI Desktop's uv-created venv has no pip
    ComfyUILocation::ensurePip(pythonExe);

    // pip's own --retries only covers a single invocation's connection
    // attempts; a mid-download ReadTimeoutError from PyPI (observed in
    // practice — files.pythonhosted.org read timeout) still aborts the
    // whole batch. Retry the full install a few times: pip skips packages
    // that already succeeded, so each retry only has to finish what's left.
    for (int attempt = 1; attempt <= 5 && !areSAMPythonPackagesInstalled(config.installDir); attempt++) {
        prog.state = SAMInstallProgress::State::DOWNLOADING;
        prog.status = "Installing SAM 3 Python dependencies" +
                      (attempt > 1 ? " (retry " + std::to_string(attempt) + "/5)..." : "...");
        prog.percentComplete = 92.0f;
        updateProgress(prog);

        std::string samDeps = "\"" + pythonExe + "\" -m pip install --timeout 120 --retries 5 "
                               "pycocotools timm ftfy regex iopath einops scikit-image psutil";
#ifdef WINDOWS
        STARTUPINFOA si = {};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi = {};
        char cmdLine[2048];
        strncpy(cmdLine, samDeps.c_str(), sizeof(cmdLine) - 1);
        cmdLine[sizeof(cmdLine) - 1] = '\0';
        if (CreateProcessA(NULL, cmdLine, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 900000);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
#else
        system(samDeps.c_str());
#endif
    }

    // Step 6: Verify installation
    prog.state = SAMInstallProgress::State::VERIFYING;
    prog.status = "Verifying installation...";
    prog.percentComplete = 98.0f;
    updateProgress(prog);

    // Detailed verification so the failure reason is visible in the UI
    bool comfy = ComfyUIInstaller::isComfyUIInstalled(installDir);
    bool model = isSAMModelDownloaded(installDir);

    // Check packages individually so we can name the missing one
    std::string missingPkg;
    bool pkgs = false;
    {
        std::string sp = ComfyUILocation::sitePackages(installDir);
        if (sp.empty() || !fs::exists(sp)) {
            missingPkg = "site-packages(" + sp + ")";
        } else {
            static const char* required[] = { "pycocotools", "timm", "einops", "skimage", "psutil", nullptr };
            pkgs = true;
            for (int i = 0; required[i]; ++i) {
                if (!fs::exists(sp + "/" + required[i])) {
                    missingPkg = required[i];
                    pkgs = false;
                    break;
                }
            }
        }
    }

    bool moge = isMogeModelDownloaded(installDir);

    if (comfy && model && pkgs && moge) {
        prog.state = SAMInstallProgress::State::COMPLETE;
        prog.status = "SAM 3 installed successfully.";
        prog.percentComplete = 100.0f;
        updateProgress(prog);
    } else {
        std::string reason;
        if (!comfy) reason += " comfy=NO";
        if (!model) reason += " model=NO";
        if (!moge)  reason += " moge=NO";
        if (!pkgs)  reason += " pkgs=NO(" + missingPkg + ")";
        prog.state = SAMInstallProgress::State::FAILED;
        prog.errorMessage = "Verification failed:" + reason;
        prog.status = prog.errorMessage;
        updateProgress(prog);
    }

    installing.store(false);
}

// ============================================================================
// Model Download
// ============================================================================

std::string SAMInstaller::formatBytes(int64_t bytes) {
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < 1048576) return std::to_string(bytes / 1024) + " KB";
    if (bytes < 1073741824LL) return std::to_string(bytes / 1048576) + " MB";
    char buf[64];
    snprintf(buf, sizeof(buf), "%.1f GB", bytes / 1073741824.0);
    return buf;
}

#ifdef WINDOWS

bool SAMInstaller::downloadModel(const std::string& url, const std::string& destPath) {
    // Parse URL
    std::wstring wurl(url.begin(), url.end());

    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);
    wchar_t hostName[256] = {0};
    wchar_t urlPath[2048] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = sizeof(hostName) / sizeof(wchar_t);
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = sizeof(urlPath) / sizeof(wchar_t);

    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) {
        setError("Failed to parse URL: " + url);
        return false;
    }

    DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    INTERNET_PORT port = urlComp.nPort;

    // Check for partial download (resume support). Must match the exact
    // expected size — a truncated download (observed in practice: ~20MB
    // short, missing the checkpoint's zip central directory) previously
    // passed this check because it only required >1GB, so it was never
    // resumed/redownloaded and ComfyUI failed to load it as "corrupted".
    int64_t existingSize = 0;
    if (fs::exists(destPath)) {
        existingSize = static_cast<int64_t>(fs::file_size(destPath));
        if (existingSize == SAM3_MODEL_SIZE) {
            return true;  // Already downloaded, complete
        }
        if (existingSize > SAM3_MODEL_SIZE) {
            // Stale/corrupt — larger than the real file, resuming won't work
            fs::remove(destPath);
            existingSize = 0;
        }
    }

    HINTERNET hSession = WinHttpOpen(L"EWOCvj2-SAMInstaller/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        setError("WinHttpOpen failed");
        return false;
    }

    // Set timeouts
    int timeout = currentConfig.connectionTimeout;
    WinHttpSetTimeouts(hSession, timeout, timeout, timeout,
                       currentConfig.downloadTimeout > 0 ? currentConfig.downloadTimeout : 0);

    HINTERNET hConnect = WinHttpConnect(hSession, hostName, port, 0);
    if (!hConnect) {
        setError("WinHttpConnect failed");
        WinHttpCloseHandle(hSession);
        return false;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlPath,
                                            NULL, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        setError("WinHttpOpenRequest failed");
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    // Enable automatic redirect following
    DWORD optionValue = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &optionValue, sizeof(optionValue));

    // Add Range header for resume
    if (existingSize > 0) {
        std::wstring rangeHeader = L"Range: bytes=" + std::to_wstring(existingSize) + L"-";
        WinHttpAddRequestHeaders(hRequest, rangeHeader.c_str(), -1,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        setError("WinHttpSendRequest failed");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    if (!WinHttpReceiveResponse(hRequest, NULL)) {
        setError("WinHttpReceiveResponse failed");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    // Check status code
    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                        WINHTTP_NO_HEADER_INDEX);

    if (statusCode != 200 && statusCode != 206) {
        setError("HTTP error " + std::to_string(statusCode) + " downloading model");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    // Get content length
    int64_t totalSize = SAM3_MODEL_SIZE;  // fallback estimate
    wchar_t contentLenBuf[64] = {0};
    DWORD contentLenSize = sizeof(contentLenBuf);
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH,
                            WINHTTP_HEADER_NAME_BY_INDEX, contentLenBuf,
                            &contentLenSize, WINHTTP_NO_HEADER_INDEX)) {
        totalSize = _wtoi64(contentLenBuf);
        if (statusCode == 206) {
            totalSize += existingSize;
        }
    }

    // Open output file (append if resuming, otherwise create)
    std::ios_base::openmode mode = std::ios::binary;
    if (existingSize > 0 && statusCode == 206) {
        mode |= std::ios::app;
    } else {
        existingSize = 0;  // Server doesn't support resume, start over
    }
    std::ofstream outFile(destPath, mode);
    if (!outFile.is_open()) {
        setError("Failed to open output file: " + destPath);
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    // Download loop with progress
    char buffer[65536];
    DWORD bytesRead = 0;
    int64_t totalDownloaded = existingSize;
    auto lastProgressUpdate = std::chrono::steady_clock::now();

    while (WinHttpReadData(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        if (shouldCancel.load()) {
            outFile.close();
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            setError("Download cancelled");
            return false;
        }

        outFile.write(buffer, bytesRead);
        totalDownloaded += bytesRead;

        // Update progress every 0.5 seconds
        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<float>(now - lastProgressUpdate).count() > 0.5f) {
            SAMInstallProgress prog;
            prog.state = SAMInstallProgress::State::DOWNLOADING;
            prog.bytesDownloaded = totalDownloaded;
            prog.bytesTotal = totalSize;
            if (totalSize > 0) {
                prog.percentComplete = 25.0f + (static_cast<float>(totalDownloaded) / totalSize) * 70.0f;
            }
            prog.status = "Downloading SAM 3 model: " + formatBytes(totalDownloaded) + " / " + formatBytes(totalSize);
            updateProgress(prog);
            lastProgressUpdate = now;
        }

        bytesRead = 0;
    }

    outFile.close();
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    // Verify exact size — see the resume-check comment above for why a
    // loose ">1GB" threshold let a truncated download through undetected.
    if (totalDownloaded != SAM3_MODEL_SIZE) {
        setError("Downloaded file size mismatch (" + formatBytes(totalDownloaded) + " / expected " +
                 formatBytes(SAM3_MODEL_SIZE) + ") — download was truncated");
        fs::remove(destPath);
        return false;
    }

    return true;
}

#else  // Linux / POSIX

static size_t curlWriteCallback(void* ptr, size_t size, size_t nmemb, void* userdata) {
    std::ofstream* outFile = static_cast<std::ofstream*>(userdata);
    size_t totalBytes = size * nmemb;
    outFile->write(static_cast<char*>(ptr), totalBytes);
    return totalBytes;
}

struct CurlProgressData {
    SAMInstaller* installer;
    int64_t existingSize;
};

static int curlProgressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                curl_off_t /*ultotal*/, curl_off_t /*ulnow*/) {
    CurlProgressData* data = static_cast<CurlProgressData*>(clientp);
    int64_t totalDownloaded = data->existingSize + dlnow;
    int64_t totalSize = data->existingSize + dltotal;

    if (totalSize > 0) {
        SAMInstallProgress prog;
        prog.state = SAMInstallProgress::State::DOWNLOADING;
        prog.bytesDownloaded = totalDownloaded;
        prog.bytesTotal = totalSize;
        prog.percentComplete = 25.0f + (static_cast<float>(totalDownloaded) / totalSize) * 70.0f;
        prog.status = "Downloading SAM 3 model: " + SAMInstaller::formatBytes(totalDownloaded) +
                      " / " + SAMInstaller::formatBytes(totalSize);
        data->installer->updateProgress(prog);
    }

    return 0;  // 0 = continue, non-zero = abort
}

bool SAMInstaller::downloadModel(const std::string& url, const std::string& destPath) {
    // Check for partial download. Must match the exact expected size — a
    // truncated download (observed in practice: ~20MB short, missing the
    // checkpoint's zip central directory) previously passed this check
    // because it only required >1GB, so it was never resumed/redownloaded
    // and ComfyUI failed to load it as "corrupted".
    int64_t existingSize = 0;
    if (fs::exists(destPath)) {
        existingSize = static_cast<int64_t>(fs::file_size(destPath));
        if (existingSize == SAM3_MODEL_SIZE) {
            return true;  // Already downloaded, complete
        }
        if (existingSize > SAM3_MODEL_SIZE) {
            // Stale/corrupt — larger than the real file, resuming won't work
            fs::remove(destPath);
            existingSize = 0;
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
    }
    std::ofstream outFile(destPath, mode);
    if (!outFile.is_open()) {
        setError("Failed to open output file: " + destPath);
        curl_easy_cleanup(curl);
        return false;
    }

    CurlProgressData progressData;
    progressData.installer = this;
    progressData.existingSize = existingSize;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outFile);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curlProgressCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &progressData);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    if (existingSize > 0) {
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(existingSize));
    }

    if (currentConfig.connectionTimeout > 0) {
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(currentConfig.connectionTimeout));
    }

    CURLcode res = curl_easy_perform(curl);
    outFile.close();

    if (res != CURLE_OK) {
        setError("curl download failed: " + std::string(curl_easy_strerror(res)));
        curl_easy_cleanup(curl);
        return false;
    }

    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    if (httpCode != 200 && httpCode != 206) {
        setError("HTTP error " + std::to_string(httpCode) + " downloading model");
        return false;
    }

    // Verify exact size — see the resume-check comment above for why a
    // loose ">1GB" threshold let a truncated download through undetected.
    int64_t finalSize = static_cast<int64_t>(fs::file_size(destPath));
    if (finalSize != SAM3_MODEL_SIZE) {
        setError("Downloaded file size mismatch (" + formatBytes(finalSize) + " / expected " +
                 formatBytes(SAM3_MODEL_SIZE) + ") — download was truncated");
        fs::remove(destPath);
        return false;
    }

    return true;
}

#endif  // WINDOWS / POSIX

// ============================================================================
// Utility
// ============================================================================

bool SAMInstaller::createDirectories(const std::string& path) {
    try {
        fs::create_directories(path);
        return true;
    } catch (const std::exception& e) {
        setError("Failed to create directory: " + path + " - " + e.what());
        return false;
    }
}

bool SAMInstaller::fileExists(const std::string& path) {
    return fs::exists(path);
}

void SAMInstaller::updateProgress(const SAMInstallProgress& newProgress) {
    std::lock_guard<std::mutex> lock(progressMutex);
    progress = newProgress;
    if (progressCallback) {
        progressCallback(progress);
    }
}

void SAMInstaller::setError(const std::string& error) {
    std::lock_guard<std::mutex> lock(errorMutex);
    lastError = error;
    std::cerr << "[SAMInstaller] Error: " << error << std::endl;
}
