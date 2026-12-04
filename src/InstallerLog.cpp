// See InstallerLog.h. Only runLogged() lives here (it needs the platform process APIs).

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdio>
#include <sys/wait.h>
#endif
#include <chrono>
#include "InstallerLog.h"

namespace InstallerLog {

namespace {
// split buffered output into lines (on \n or \r - progress bars rewrite their line with \r)
void flushLines(std::string& carry, const std::string& source, const std::function<void(const std::string&)>& onLine,
                bool final) {
    size_t pos;
    while ((pos = carry.find_first_of("\r\n")) != std::string::npos) {
        std::string line = carry.substr(0, pos);
        carry.erase(0, pos + 1);
        if (line.find_first_not_of(" \t") == std::string::npos) continue;
        output(source, line);
        if (onLine) onLine(line);
    }
    if (final && carry.find_first_not_of(" \t") != std::string::npos) {
        output(source, carry);
        if (onLine) onLine(carry);
        carry.clear();
    }
}
}

int runLogged(const std::string& source, const std::string& cmd, int timeoutMs,
              std::function<void(const std::string&)> onLine) {
    command(source, cmd);
    int rc = -1;
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        error(source, "could not create output pipe for: " + cmd);
        return -1;
    }
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    si.hStdInput = NULL;
    PROCESS_INFORMATION pi = {};
    std::string cmdCopy = cmd;
    if (!CreateProcessA(NULL, &cmdCopy[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        DWORD err = GetLastError();
        CloseHandle(hRead);
        CloseHandle(hWrite);
        error(source, "could not start (error " + std::to_string(err) + "): " + cmd);
        return -1;
    }
    CloseHandle(hWrite);

    auto start = std::chrono::steady_clock::now();
    std::string carry;
    char buf[4096];
    bool timedOut = false;
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(hRead, NULL, 0, NULL, &avail, NULL) && avail > 0) {
            DWORD got = 0;
            if (ReadFile(hRead, buf, sizeof(buf), &got, NULL) && got > 0) {
                carry.append(buf, got);
                flushLines(carry, source, onLine, false);
            }
            continue;
        }
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
            // drain what is left
            DWORD got = 0;
            while (PeekNamedPipe(hRead, NULL, 0, NULL, &avail, NULL) && avail > 0 &&
                   ReadFile(hRead, buf, sizeof(buf), &got, NULL) && got > 0) {
                carry.append(buf, got);
            }
            break;
        }
        if (timeoutMs > 0 && std::chrono::steady_clock::now() - start > std::chrono::milliseconds(timeoutMs)) {
            TerminateProcess(pi.hProcess, 1);
            timedOut = true;
            break;
        }
    }
    flushLines(carry, source, onLine, true);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hRead);
    rc = timedOut ? -2 : static_cast<int>(exitCode);
    if (timedOut) error(source, "timed out after " + std::to_string(timeoutMs / 1000) + "s: " + cmd);
#else
    (void)timeoutMs;   // no timeout on POSIX (popen)
    std::string full = cmd.find("2>&1") == std::string::npos ? cmd + " 2>&1" : cmd;
    FILE* pipe = popen(full.c_str(), "r");
    if (!pipe) {
        error(source, "could not start: " + cmd);
        return -1;
    }
    std::string carry;
    char buf[4096];
    while (fgets(buf, sizeof(buf), pipe)) {
        carry += buf;
        flushLines(carry, source, onLine, false);
    }
    flushLines(carry, source, onLine, true);
    int st = pclose(pipe);
    rc = (st == -1) ? -1 : (WIFEXITED(st) ? WEXITSTATUS(st) : 1);
#endif
    commandResult(source, rc, rc != 0 ? cmd : "");
    return rc;
}

}  // namespace InstallerLog
