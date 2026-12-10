// Crash reports, see CrashReporter.h.

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>
#else
#include <curl/curl.h>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "CrashReporter.h"
#include "logtee.h"
#include "version.h"

namespace {

const char* const REPORT_URL = "https://www.ewocprojects.com/crashreport.php";
const char* const ARGUMENT = "--crash-report";
const size_t MAX_LOG = 900 * 1024;   // per file, the server refuses more than 1 MB

#ifdef _WIN32
const char* const PLATFORM = "windows";
#elif defined(__APPLE__)
const char* const PLATFORM = "mac";
#else
const char* const PLATFORM = "linux";
#endif

// where logtee.cpp and the crash handlers put their files
std::string logDirectory() {
#ifdef _WIN32
    char localappdata[MAX_PATH];
    if (FAILED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localappdata))) return "";
    return std::string(localappdata) + "\\EWOCvj2\\";
#else
    const char* home = std::getenv("HOME");
    if (!home) return "";
#ifdef __APPLE__
    return std::string(home) + "/Library/Logs/EWOCvj2/";
#else
    return std::string(home) + "/.ewocvj2/";
#endif
#endif
}

// ---------------------------------------------------------------- starting the reporter

std::atomic<bool> launched{false};

#ifdef _WIN32
wchar_t reporterExe[MAX_PATH] = L"";
#else
char reporterExe[4096] = "";
char crashLogPath[4096] = "";
#endif

#ifndef _WIN32

// only async-signal-safe calls from here on
void writeText(int fd, const char* text) {
    ssize_t ignored = write(fd, text, std::strlen(text));
    (void)ignored;
}

void signalHandler(int signal) {
    logtee_flush(200, false);   // get the last output lines into EWOCvj2.log first
    int fd = open(crashLogPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        writeText(fd, "\n=== CRASH: ");
        writeText(fd, signal == SIGSEGV ? "segmentation fault" : signal == SIGABRT ? "abort" :
                      signal == SIGBUS ? "bus error" : signal == SIGFPE ? "arithmetic exception" : "illegal instruction");
        writeText(fd, " ===\n");
        void* frames[64];
        int count = backtrace(frames, 64);
        backtrace_symbols_fd(frames, count, fd);
        close(fd);
    }
    CrashReporter::launch();
    raise(signal);   // SA_RESETHAND: this time it ends the program the normal way
}

void terminateHandler() {
    int fd = open(crashLogPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        writeText(fd, "\nuncaught C++ exception");
        if (std::exception_ptr current = std::current_exception()) {
            try {
                std::rethrow_exception(current);
            } catch (const std::exception& e) {
                writeText(fd, ": ");
                writeText(fd, e.what());
            } catch (...) {
            }
        }
        writeText(fd, "\n");
        close(fd);
    }
    abort();   // on to signalHandler()
}

#endif

// ---------------------------------------------------------------- removing personal data

void replaceAll(std::string& text, const std::string& what, const std::string& with) {
    if (what.size() < 3) return;   // would hit all over the place
    auto same = [](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); };
    std::string result;
    size_t done = 0;
    for (size_t i = 0; i + what.size() <= text.size();) {
        size_t j = 0;
        while (j < what.size() && same(text[i + j], what[j])) j++;
        if (j == what.size()) {
            result.append(text, done, i - done);
            result += with;
            i += what.size();
            done = i;
        } else {
            i++;
        }
    }
    result.append(text, done, std::string::npos);
    text.swap(result);
}

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

std::string anonymize(std::string text) {
#ifdef _WIN32
    const std::string home = environment("USERPROFILE");
    const std::string user = environment("USERNAME");
    const std::string computer = environment("COMPUTERNAME");
#else
    const std::string home = environment("HOME");
    const std::string user = environment("USER");
    char hostname[256] = "";
    gethostname(hostname, sizeof(hostname) - 1);
    const std::string computer = hostname;
#endif
    std::string otherSlashes = home;
    for (char& c : otherSlashes) {
        if (c == '\\') c = '/';
    }
    replaceAll(text, home, "<home>");
    replaceAll(text, otherSlashes, "<home>");
    replaceAll(text, computer, "<computer>");
    replaceAll(text, user, "<user>");

    static const std::regex address("\\b([0-9]{1,3}\\.){3}[0-9]{1,3}\\b");
    static const std::regex email("[A-Za-z0-9._%+-]{1,64}@[A-Za-z0-9.-]{1,64}\\.[A-Za-z]{2,8}");
    static const std::regex token("hf_[A-Za-z0-9]{10,80}");
    // what other computers are called, from the bin sharing messages
    static const std::regex seat("(seat ?name|seat|sender|client|owner|subscriber)(:? +'?| *')[^'\\n(),]{1,64}",
                                 std::regex::icase);

    // line by line: std::regex runs out of stack on very long input
    std::string result, line;
    std::istringstream in(text);
    while (std::getline(in, line)) {
        if (line.size() > 1000) line.resize(1000);
        line = std::regex_replace(line, address, "<ip>");
        line = std::regex_replace(line, email, "<email>");
        line = std::regex_replace(line, token, "<token>");
        if (line.find("DEBUG:") != std::string::npos || line.find("seat") != std::string::npos) {
            line = std::regex_replace(line, seat, "$1$2<name>");
        }
        result += line;
        result += '\n';
    }
    return result;
}

// the end of the file, which is where the crash is
std::string readLog(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return "";
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    in.seekg(size > (std::streamoff)MAX_LOG ? size - (std::streamoff)MAX_LOG : 0);
    std::ostringstream content;
    content << in.rdbuf();
    std::string text = anonymize(content.str());
    if (text.size() > MAX_LOG) text.erase(0, text.size() - MAX_LOG);
    return text;
}

// ---------------------------------------------------------------- sending

#ifdef _WIN32

// true when the server answers that it has mailed the report
bool post(const std::string& body, const std::string& contentType) {
    std::string url = REPORT_URL;
    std::wstring wurl(url.begin(), url.end());
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256] = {0};
    wchar_t path[1024] = {0};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts)) return false;

    HINTERNET session = WinHttpOpen(L"EWOCvj2-CrashReporter/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host, parts.nPort, 0) : nullptr;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"POST", path, nullptr, WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = false;
    if (request) {
        std::wstring header = L"Content-Type: " + std::wstring(contentType.begin(), contentType.end());
        DWORD status = 0, statusSize = sizeof(status), count = 0;
        char answer[3] = {0};
        ok = WinHttpSendRequest(request, header.c_str(), (DWORD)-1, (LPVOID)body.data(), (DWORD)body.size(),
                                (DWORD)body.size(), 0) &&
             WinHttpReceiveResponse(request, nullptr) &&
             WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &statusSize, nullptr) &&
             status == 200 && WinHttpReadData(request, answer, 2, &count) && std::strcmp(answer, "OK") == 0;
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return ok;
}

#else

size_t collect(char* data, size_t size, size_t count, void* user) {
    static_cast<std::string*>(user)->append(data, size * count);
    return size * count;
}

bool post(const std::string& body, const std::string& contentType) {
    CURL* curl = curl_easy_init();
    if (!curl) return false;
    std::string answer;
    curl_slist* headers = curl_slist_append(nullptr, ("Content-Type: " + contentType).c_str());
    curl_easy_setopt(curl, CURLOPT_URL, REPORT_URL);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "EWOCvj2-CrashReporter/1.0");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &answer);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    // as in Updater.cpp: the certificates need not be where the build machine had them
    for (const char* certs : {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt",
                              "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem"}) {
        if (access(certs, R_OK) == 0) {
            curl_easy_setopt(curl, CURLOPT_CAINFO, certs);
            break;
        }
    }
    long status = 0;
    CURLcode result = curl_easy_perform(curl);
    if (result == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return status == 200 && answer.compare(0, 2, "OK") == 0;
}

#endif

bool sendReport(const std::string& crashLog, const std::string& programLog) {
    // the logs are text, so a boundary this specific can't occur in them by accident
    const std::string boundary = "----EWOCvj2CrashReport7f3a9c1e5b";
    std::string body;
    auto part = [&](const std::string& name, const std::string& fileName, const std::string& content) {
        body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"";
        if (!fileName.empty()) body += "; filename=\"" + fileName + "\"\r\nContent-Type: text/plain";
        body += "\r\n\r\n" + content + "\r\n";
    };
    part("version", "", EWOCVJ2_VERSION);
    part("platform", "", PLATFORM);
    if (!crashLog.empty()) part("crashlog", "crash.log", crashLog);
    if (!programLog.empty()) part("programlog", "EWOCvj2.log", programLog);
    body += "--" + boundary + "--\r\n";
    return post(body, "multipart/form-data; boundary=" + boundary);
}

// ---------------------------------------------------------------- the reporter

// a requester that comes up in front: the program that had the focus has just disappeared
bool ask(const char* question) {
#ifdef _WIN32
    return MessageBoxA(nullptr, question, "EWOCvj2 crashed",
                       MB_YESNO | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST) == IDYES;
#else
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Yes"},
    };
    const SDL_MessageBoxData box = {SDL_MESSAGEBOX_ERROR, nullptr, "EWOCvj2 crashed", question, 2, buttons, nullptr};
    int answer = 0;
    return SDL_ShowMessageBox(&box, &answer) && answer == 1;
#endif
}

void tell(const char* message) {
#ifdef _WIN32
    MessageBoxA(nullptr, message, "EWOCvj2 crash report", MB_OK | MB_SETFOREGROUND | MB_TOPMOST);
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "EWOCvj2 crash report", message, nullptr);
#endif
}

// the crashed program may still be on screen, covering it all, while the system winds it down
void waitForExit(long pid) {
    if (pid <= 0) return;
#ifdef _WIN32
    if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid)) {
        WaitForSingleObject(process, 15000);
        CloseHandle(process);
    }
#else
    for (int i = 0; i < 150 && kill((pid_t)pid, 0) == 0; i++) usleep(100000);
#endif
}

}  // namespace

namespace CrashReporter {

bool runIfRequested(const std::string& arguments) {
    if (arguments.compare(0, std::strlen(ARGUMENT), ARGUMENT) != 0) return false;

    // read at once: starting the program again empties EWOCvj2.log
    const std::string directory = logDirectory();
    const std::string crashLog = readLog(directory + "crash.log");
    const std::string programLog = readLog(directory + "EWOCvj2.log");

    waitForExit(std::atol(arguments.c_str() + std::strlen(ARGUMENT)));

    if (ask("EWOCvj2 has crashed.\n\n"
            "Do you want to send anonymous crash log data to the developer, to help get this fixed?\n\n"
            "Your user name, computer name and IP addresses are removed. Names of files you used can be in it.")) {
        tell(sendReport(crashLog, programLog) ? "The crash report was sent. Thank you!"
                                              : "The crash report could not be sent.");
    }
    return true;
}

void install() {
#ifdef _WIN32
    GetModuleFileNameW(nullptr, reporterExe, MAX_PATH);
#else
    const std::string log = logDirectory() + "crash.log";
    std::snprintf(crashLogPath, sizeof(crashLogPath), "%s", log.c_str());
#ifdef __APPLE__
    uint32_t size = sizeof(reporterExe);
    if (_NSGetExecutablePath(reporterExe, &size) != 0) reporterExe[0] = 0;
#else
    // from an AppImage: start the AppImage itself, our own mount disappears with us
    const char* appimage = std::getenv("APPIMAGE");
    if (appimage) {
        std::snprintf(reporterExe, sizeof(reporterExe), "%s", appimage);
    } else if (ssize_t length = readlink("/proc/self/exe", reporterExe, sizeof(reporterExe) - 1); length > 0) {
        reporterExe[length] = 0;
    }
#endif
    void* frame[1];
    backtrace(frame, 1);   // loads what it needs now, which is not safe inside a signal handler

    // a stack of its own, to also report stack overflows (of the main thread)
    static char stack[64 * 1024];
    stack_t alternative = {};
    alternative.ss_sp = stack;
    alternative.ss_size = sizeof(stack);
    sigaltstack(&alternative, nullptr);
    struct sigaction action = {};
    action.sa_handler = signalHandler;
    action.sa_flags = SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&action.sa_mask);
    for (int signal : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) sigaction(signal, &action, nullptr);
    std::set_terminate(terminateHandler);
#endif
}

void launch() {
    if (launched.exchange(true) || !reporterExe[0]) return;
#ifdef _WIN32
    // no heap use here, it may be what broke
    static wchar_t command[MAX_PATH + 64];
    wsprintfW(command, L"\"%s\" --crash-report %lu", reporterExe, GetCurrentProcessId());
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    if (CreateProcessW(nullptr, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        AllowSetForegroundWindow(process.dwProcessId);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
#else
    char pid[24];
    char* end = pid + sizeof(pid) - 1;
    *end = 0;
    for (long n = getpid(); n > 0; n /= 10) *--end = (char)('0' + n % 10);
    if (fork() == 0) {
        setsid();
        // our stdout/stderr lead into the log pipe, which disappears together with the crashed program
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) {
            dup2(null, 0);
            dup2(null, 1);
            dup2(null, 2);
        }
        char argument[] = "--crash-report";
        char* arguments[] = {reporterExe, argument, end, nullptr};
        execv(reporterExe, arguments);
        _exit(127);
    }
#endif
}

}  // namespace CrashReporter
