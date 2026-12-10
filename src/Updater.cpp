// Automatic program update, see Updater.h.
//
// "Installing" differs per platform:
//   Windows: the Inno Setup installer is run with /SILENT (only a progress window) once we have exited, because it
//            has to overwrite our exe. Its "launch program" step is skipped when silent, so we start it ourselves.
//   Linux:   the downloaded AppImage is the program: it replaces the AppImage we run from, under the same file
//            name so shortcuts keep working.
//   macOS:   once we have exited, the .app in the .dmg replaces ours. If that isn't possible (no write access),
//            the .dmg is opened for the user to drag it over by hand.

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include <SDL3/SDL.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <string>
#include <thread>

#include "InstallerLog.h"
#include "Updater.h"
#include "version.h"

namespace fs = std::filesystem;

namespace {

const char* const LOG = "Updater";
// the page that links the current installers, and the script behind its download buttons
const char* const PAGE_URL = "https://www.ewocprojects.com/download.html";
const char* const FILE_URL = "https://www.ewocprojects.com/downloadbutton_getfile.php?file=";

#ifdef _WIN32
const char* const EXTENSION = "exe";
#elif defined(__APPLE__)
const char* const EXTENSION = "dmg";
#else
const char* const EXTENSION = "AppImage";
#endif

// ---------------------------------------------------------------- versions

// 0.9 < 0.91 < 0.99 < 0.99a < 0.99b < 1.0 : the digits after the dot are decimals, not a number of their own
struct Version {
    int major = 0;
    std::string decimals;
    std::string letters;
    int revision = 0;      // digits after the letter(s), as in 0.99d3
};

bool parseVersion(const std::string& text, Version& v) {
    static const std::regex form("([0-9]{1,4})\\.([0-9]{1,8})([a-z]{0,4})([0-9]{0,4})", std::regex::icase);
    std::smatch m;
    if (!std::regex_match(text, m, form)) return false;
    v.major = std::stoi(m[1].str());
    v.decimals = m[2].str();
    while (v.decimals.size() > 1 && v.decimals.back() == '0') v.decimals.pop_back();   // 0.90 is 0.9
    v.letters = m[3].str();
    for (char& c : v.letters) c = (char)std::tolower((unsigned char)c);
    v.revision = m[4].length() ? std::stoi(m[4].str()) : 0;
    return true;
}

bool isNewer(const Version& a, const Version& b) {
    if (a.major != b.major) return a.major > b.major;
    if (a.decimals != b.decimals) return a.decimals > b.decimals;
    if (a.letters.size() != b.letters.size()) return a.letters.size() > b.letters.size();
    if (a.letters != b.letters) return a.letters > b.letters;
    return a.revision > b.revision;
}

// The newest installer for this platform that the page mentions
bool findNewestInstaller(const std::string& page, std::string& fileName, std::string& versionText, Version& version) {
    const std::regex form(std::string("EWOCvj2_[A-Za-z0-9_]*_([0-9]+\\.[0-9]+[A-Za-z]*[0-9]*)\\.") + EXTENSION,
                          std::regex::icase);
    bool found = false;
    for (std::sregex_iterator it(page.begin(), page.end(), form), end; it != end; ++it) {
        Version v;
        if (!parseVersion((*it)[1].str(), v)) continue;
        if (found && !isNewer(v, version)) continue;
        found = true;
        version = v;
        versionText = (*it)[1].str();
        fileName = it->str();
    }
    return found;
}

// ---------------------------------------------------------------- https

// receives the data as it comes in; total is 0 when the server doesn't say. Return false to abort.
using Sink = std::function<bool(const char* data, size_t size, int64_t total)>;

#ifdef _WIN32

// overallTimeoutMs 0 = no limit on the whole transfer, only on it stalling
bool httpGet(const std::string& url, const Sink& sink, int overallTimeoutMs) {
    const auto start = std::chrono::steady_clock::now();
    std::wstring wurl(url.begin(), url.end());   // our urls are plain ASCII
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256] = {0};
    wchar_t path[2048] = {0};
    wchar_t query[2048] = {0};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    parts.lpszExtraInfo = query;
    parts.dwExtraInfoLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts)) return false;

    HINTERNET session = nullptr, connection = nullptr, request = nullptr;
    bool ok = false;
    do {
        session = WinHttpOpen(L"EWOCvj2-Updater/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) break;
        const int step = overallTimeoutMs ? overallTimeoutMs : 15000;
        WinHttpSetTimeouts(session, step, step, step, overallTimeoutMs ? overallTimeoutMs : 60000);
        connection = WinHttpConnect(session, host, parts.nPort, 0);
        if (!connection) break;
        // certificates are checked (WinHTTP's default): what we download here gets executed
        std::wstring object = std::wstring(path) + query;
        request = WinHttpOpenRequest(connection, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH);
        if (!request) break;
        if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request, nullptr)) {
            InstallerLog::error(LOG, "request failed (error " + std::to_string(GetLastError()) + "): " + url);
            break;
        }
        DWORD status = 0, statusSize = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            nullptr, &status, &statusSize, nullptr);
        if (status != 200) {
            InstallerLog::error(LOG, "HTTP " + std::to_string(status) + ": " + url);
            break;
        }
        int64_t total = 0;
        wchar_t length[32] = {0};
        DWORD lengthSize = sizeof(length);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, length, &lengthSize, nullptr)) {
            total = _wtoi64(length);
        }
        int64_t received = 0;
        char buffer[65536];
        while (true) {
            DWORD count = 0;
            if (!WinHttpReadData(request, buffer, sizeof(buffer), &count)) {
                InstallerLog::error(LOG, "connection lost (error " + std::to_string(GetLastError()) + "): " + url);
                break;
            }
            if (count == 0) {
                ok = total == 0 || received == total;
                break;
            }
            received += count;
            if (!sink(buffer, count, total)) break;
            if (overallTimeoutMs && std::chrono::steady_clock::now() - start > std::chrono::milliseconds(overallTimeoutMs)) break;
        }
    } while (false);
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return ok;
}

#else

struct CurlTarget {
    const Sink* sink;
    CURL* curl;
};

size_t curlWrite(char* data, size_t size, size_t count, void* user) {
    auto* target = static_cast<CurlTarget*>(user);
    curl_off_t length = 0;
    curl_easy_getinfo(target->curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &length);
    return (*target->sink)(data, size * count, length > 0 ? (int64_t)length : 0) ? size * count : 0;
}

bool httpGet(const std::string& url, const Sink& sink, int overallTimeoutMs) {
    CURL* curl = curl_easy_init();
    if (!curl) return false;
    CurlTarget target{&sink, curl};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "EWOCvj2-Updater/1.0");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWrite);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &target);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
#endif
    // the bundled libcurl looks for the certificates where they were on the build machine, which need not
    // be where this system keeps them
    for (const char* certs : {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt",
                              "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem"}) {
        if (access(certs, R_OK) == 0) {
            curl_easy_setopt(curl, CURLOPT_CAINFO, certs);
            break;
        }
    }
    if (overallTimeoutMs) {
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)overallTimeoutMs);
    } else {
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
    }
    CURLcode result = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    if (result != CURLE_OK) InstallerLog::error(LOG, std::string(curl_easy_strerror(result)) + ": " + url);
    return result == CURLE_OK;
}

#endif

// ---------------------------------------------------------------- what we are running from

#ifndef _WIN32
// Linux: the AppImage file. macOS: the .app bundle. Empty for a development build, which can't be replaced.
std::string installedProgram() {
#ifdef __APPLE__
    char exe[4096];
    uint32_t size = sizeof(exe);
    if (_NSGetExecutablePath(exe, &size) != 0) return "";
    std::error_code ec;
    std::string path = fs::canonical(exe, ec).string();
    size_t at = path.rfind(".app/Contents/MacOS/");
    return (ec || at == std::string::npos) ? "" : path.substr(0, at + 4);
#else
    const char* appimage = std::getenv("APPIMAGE");
    return appimage ? appimage : "";
#endif
}
#endif

// ---------------------------------------------------------------- download

// is this really an installer, and not for instance an error page or half a file?
bool looksLikeInstaller(const fs::path& file) {
    std::error_code ec;
    auto size = fs::file_size(file, ec);
    if (ec || size < 1024 * 1024) return false;
    std::ifstream in(file, std::ios::binary);
    char magic[4] = {0};
#ifdef __APPLE__
    in.seekg(-512, std::ios::end);   // a .dmg ends with a 512 byte trailer
    in.read(magic, 4);
    return in && std::memcmp(magic, "koly", 4) == 0;
#else
    in.read(magic, 4);
#ifdef _WIN32
    return in && magic[0] == 'M' && magic[1] == 'Z';
#else
    return in && std::memcmp(magic, "\x7f" "ELF", 4) == 0;
#endif
#endif
}

// Downloads to 'destination' while showing a progress window. Closing that window cancels.
bool downloadWithProgress(const std::string& url, const fs::path& destination, const std::string& title,
                          bool& cancelled) {
    std::atomic<int64_t> received{0}, total{0};
    std::atomic<bool> cancel{false}, done{false}, ok{false};

    std::thread worker([&] {
        std::ofstream out(destination, std::ios::binary | std::ios::trunc);
        if (!out) {
            InstallerLog::error(LOG, "can't write " + destination.string());
            done = true;
            return;
        }
        bool complete = httpGet(url, [&](const char* data, size_t size, int64_t length) {
            out.write(data, (std::streamsize)size);
            received += (int64_t)size;
            total = length;
            return !cancel && out.good();
        }, 0);
        out.close();
        ok = complete && !cancel && !out.fail();
        done = true;
    });

    // a software renderer, so nothing of the program's own OpenGL setup is touched
    SDL_Window* window = SDL_CreateWindow(title.c_str(), 440, 100, 0);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER) : nullptr;
    while (!done) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) cancel = true;
        }
        if (renderer) {
            const int64_t got = received, all = total;
            std::string text = "Downloading update: " + std::to_string(got / (1024 * 1024)) + " MB";
            if (all > 0) text += " of " + std::to_string(all / (1024 * 1024)) + " MB";
            SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);
            SDL_RenderClear(renderer);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            // SDL's built-in font is only 8x8 pixels per character, which looks squashed: draw it twice as high
            SDL_SetRenderScale(renderer, 1.0f, 2.0f);
            SDL_RenderDebugText(renderer, 20.0f, 10.0f, text.c_str());   // y in scaled units
            SDL_SetRenderScale(renderer, 1.0f, 1.0f);
            SDL_FRect frame{20.0f, 52.0f, 400.0f, 24.0f};
            SDL_RenderRect(renderer, &frame);
            SDL_FRect bar{22.0f, 54.0f, 0.0f, 20.0f};
            if (all > 0) {
                bar.w = 396.0f * (float)got / (float)all;
            } else {   // size unknown: a block moving back and forth
                const int phase = (int)(SDL_GetTicks() / 6 % 632);
                bar.x += (float)(phase < 316 ? phase : 632 - phase);
                bar.w = 80.0f;
            }
            SDL_SetRenderDrawColor(renderer, 147, 112, 219, 255);
            SDL_RenderFillRect(renderer, &bar);
            SDL_RenderPresent(renderer);
        }
        SDL_Delay(30);
    }
    worker.join();
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    // closing our window must not reach the program's main loop as a request to quit
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

    cancelled = cancel;
    return ok;
}

// ---------------------------------------------------------------- install and restart

#ifdef _WIN32

bool downloadAndLaunch(const std::string& url, const std::string& fileName, const std::string& title,
                       bool& cancelled) {
    std::error_code ec;
    fs::path folder = fs::temp_directory_path(ec) / "EWOCvj2_update";
    fs::create_directories(folder, ec);
    fs::path installer = folder / fileName;
    if (!downloadWithProgress(url, installer, title, cancelled) || !looksLikeInstaller(installer)) {
        fs::remove(installer, ec);
        return false;
    }

    wchar_t exe[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    // handed over in the environment, so no path needs quoting inside the PowerShell command
    SetEnvironmentVariableW(L"EWOC_UPDATE_PID", std::to_wstring(GetCurrentProcessId()).c_str());
    SetEnvironmentVariableW(L"EWOC_UPDATE_SETUP", installer.wstring().c_str());
    SetEnvironmentVariableW(L"EWOC_UPDATE_EXE", exe);

    // waits for us to exit, runs the installer, then starts the program again - also when the installation was
    // cancelled, in which case that is still the old version.  Started through explorer.exe for the same reason
    // as in the installer's own [Run] section.
    wchar_t sysdir[MAX_PATH] = {0};
    GetSystemDirectoryW(sysdir, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(sysdir) +L"\\WindowsPowerShell\\v1.0\\powershell.exe\""
        L" -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
        L"Wait-Process -Id $env:EWOC_UPDATE_PID -ErrorAction SilentlyContinue; "
        L"try { Start-Process -FilePath $env:EWOC_UPDATE_SETUP -ArgumentList '/SILENT','/NORESTART' -Wait } catch {}; "
        L"Start-Process explorer.exe -ArgumentList ([char]34 + $env:EWOC_UPDATE_EXE + [char]34)\"";

    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    // working directory away from the installation folder, so the helper doesn't hold it open
    if (!CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        folder.wstring().c_str(), &startup, &process)) {
        InstallerLog::error(LOG, "can't start the installer helper (error " + std::to_string(GetLastError()) + ")");
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

#else

// runs 'script' in a shell that outlives us
bool runDetached(const char* script) {
    setenv("EWOC_UPDATE_PID", std::to_string(getpid()).c_str(), 1);
    pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        setsid();
        // our stdout/stderr lead into the log pipe, which disappears together with us
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) {
            dup2(null, 0);
            dup2(null, 1);
            dup2(null, 2);
        }
        execl("/bin/sh", "sh", "-c", script, (char*)nullptr);
        _exit(127);
    }
    return true;
}

bool downloadAndLaunch(const std::string& url, const std::string& fileName, const std::string& title,
                       bool& cancelled) {
    std::error_code ec;
    const std::string program = installedProgram();
#ifdef __APPLE__
    fs::path folder = fs::temp_directory_path(ec) / "EWOCvj2_update";
    fs::create_directories(folder, ec);
    fs::path download = folder / fileName;
#else
    // next to the AppImage, so that it can be moved over it in one go
    fs::path download = program + ".update";
#endif
    if (!downloadWithProgress(url, download, title, cancelled) || !looksLikeInstaller(download)) {
        fs::remove(download, ec);
        return false;
    }

#ifdef __APPLE__
    setenv("EWOC_UPDATE_APP", program.c_str(), 1);
    setenv("EWOC_UPDATE_DMG", download.c_str(), 1);
    return runDetached(
        "while kill -0 \"$EWOC_UPDATE_PID\" 2>/dev/null; do sleep 0.2; done\n"
        "app=\"$EWOC_UPDATE_APP\"\n"
        "mnt=$(mktemp -d)\n"
        "ok=0\n"
        "if hdiutil attach \"$EWOC_UPDATE_DMG\" -nobrowse -readonly -mountpoint \"$mnt\"; then\n"
        "  rm -rf \"$app.new\"\n"
        "  if ditto \"$mnt/EWOCvj2.app\" \"$app.new\" && mv \"$app\" \"$app.old\"; then\n"
        "    if mv \"$app.new\" \"$app\"; then ok=1; rm -rf \"$app.old\"; else mv \"$app.old\" \"$app\"; fi\n"
        "  fi\n"
        "  rm -rf \"$app.new\"\n"
        "  hdiutil detach \"$mnt\"\n"
        "fi\n"
        "rmdir \"$mnt\"\n"
        "if [ $ok = 1 ]; then rm -f \"$EWOC_UPDATE_DMG\"; open -n \"$app\"; else open \"$EWOC_UPDATE_DMG\"; fi\n");
#else
    if (chmod(download.c_str(), 0755) != 0 || std::rename(download.c_str(), program.c_str()) != 0) {
        InstallerLog::error(LOG, "can't replace " + program + ": " + std::strerror(errno));
        fs::remove(download, ec);
        return false;
    }
    setenv("EWOC_UPDATE_APP", program.c_str(), 1);
    // what the old AppImage set up points into its mount, which is about to go away
    for (const char* name : {"APPDIR", "APPIMAGE", "ARGV0", "OWD", "LD_LIBRARY_PATH"}) unsetenv(name);
    return runDetached(
        "while kill -0 \"$EWOC_UPDATE_PID\" 2>/dev/null; do sleep 0.2; done\n"
        "exec \"$EWOC_UPDATE_APP\"\n");
#endif
}

#endif

}  // namespace

namespace Updater {

bool checkAtStartup() {
#ifndef _WIN32
    if (installedProgram().empty()) {
        InstallerLog::step(LOG, "not running from an installed package, no update check");
        return false;
    }
#endif

    std::string page;
    if (!httpGet(PAGE_URL, [&](const char* data, size_t size, int64_t) {
            page.append(data, size);
            return page.size() < 4 * 1024 * 1024;
        }, 4000)) {
        InstallerLog::step(LOG, "could not check for updates");
        return false;
    }

    std::string fileName, versionText;
    Version latest, current;
    if (!findNewestInstaller(page, fileName, versionText, latest)) {
        InstallerLog::error(LOG, std::string("no .") + EXTENSION + " installer found on " + PAGE_URL);
        return false;
    }
    if (!parseVersion(EWOCVJ2_VERSION, current) || !isNewer(latest, current)) {
        InstallerLog::step(LOG, std::string("up to date (running ") + EWOCVJ2_VERSION + ", website has " + versionText + ")");
        return false;
    }
    InstallerLog::step(LOG, "new version available: " + fileName);

    const std::string question = "EWOCvj2 " + versionText + " is available (you have " + EWOCVJ2_VERSION + ").\n\n"
                                 "Download and install it now? The program restarts when it is done.";
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Not now"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Update"},
    };
    const SDL_MessageBoxData box = {SDL_MESSAGEBOX_INFORMATION, nullptr, "EWOCvj2 update", question.c_str(),
                                    2, buttons, nullptr};
    int answer = 0;
    if (!SDL_ShowMessageBox(&box, &answer)) {
        InstallerLog::error(LOG, std::string("can't ask about the update: ") + SDL_GetError());
        return false;
    }
    if (answer != 1) return false;

    bool cancelled = false;
    if (downloadAndLaunch(FILE_URL + fileName, fileName, "EWOCvj2 " + versionText, cancelled)) return true;
    if (!cancelled) {
        InstallerLog::error(LOG, "update to " + versionText + " failed");
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "EWOCvj2 update",
                                 "The update failed. EWOCvj2 will start as it is.", nullptr);
    }
    return false;
}

}  // namespace Updater
