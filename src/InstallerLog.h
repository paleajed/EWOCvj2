#pragma once
// Console logging shared by all installers (ComfyUI, SAM, ReCoNet, Real-ESRGAN, video upscaling, dataset
// downloader). Everything goes to std::cerr, which the program also streams into its log file, so a failed
// install can be traced step by step after the fact - the UI only shows the last status line.
//
// Throttling: progress updates repeat the same text with changing numbers many times a second (downloads,
// git/pip progress). A line whose text, with digits removed, equals the previous line of the same source is
// only logged once every few seconds, so the log shows every step without being flooded.

#include <iostream>
#include <string>
#include <mutex>
#include <map>
#include <chrono>
#include <cctype>
#include <functional>

namespace InstallerLog {

namespace detail {
inline std::mutex& mtx() { static std::mutex m; return m; }
struct Last { std::string text, shape; std::chrono::steady_clock::time_point when; std::string error; };
inline std::map<std::string, Last>& last() { static std::map<std::string, Last> m; return m; }
inline std::string shapeOf(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (char c : s) if (!std::isdigit((unsigned char)c)) r += c;
    return r;
}
}

namespace detail {
// throttle state is kept per 'key' (status lines and command output of one source are tracked apart,
// otherwise alternating between them would defeat the throttling)
inline void throttled(const std::string& key, const std::string& source, const std::string& msg);
}

// A step / status line. Repeats that differ only in numbers are throttled (see top of file).
inline void step(const std::string& source, const std::string& msg) {
    detail::throttled(source, source, msg);
}

inline void detail::throttled(const std::string& key, const std::string& source, const std::string& msg) {
    if (msg.empty()) return;
    std::lock_guard<std::mutex> lock(detail::mtx());
    auto& l = detail::last()[key];
    std::string shape = detail::shapeOf(msg);
    auto now = std::chrono::steady_clock::now();
    if (msg == l.text) return;                                                   // exact repeat
    if (shape == l.shape && now - l.when < std::chrono::seconds(3)) return;     // only numbers changed
    if (shape != l.shape) l.error.clear();                                       // a new step: errors may repeat again
    l.text = msg;
    l.shape = shape;
    l.when = now;
    std::cerr << "[" << source << "] " << msg << std::endl;
}

// An error. Always logged, except the identical error twice in a row from the same source.
inline void error(const std::string& source, const std::string& msg) {
    if (msg.empty()) return;
    std::lock_guard<std::mutex> lock(detail::mtx());
    auto& l = detail::last()[source];
    if (l.error == msg) return;
    l.error = msg;
    std::cerr << "[" << source << "] ERROR: " << msg << std::endl;
}

// External command about to run / its result.
inline void command(const std::string& source, const std::string& cmd) {
    std::lock_guard<std::mutex> lock(detail::mtx());
    detail::last()[source + "#out"] = detail::Last();
    std::cerr << "[" << source << "] run: " << cmd << std::endl;
}
inline void commandResult(const std::string& source, int exitCode, const std::string& cmd = "") {
    std::lock_guard<std::mutex> lock(detail::mtx());
    detail::last()[source + "#out"] = detail::Last();
    if (exitCode == 0) std::cerr << "[" << source << "] exit 0" << std::endl;
    else std::cerr << "[" << source << "] FAILED (exit " << exitCode << ")" << (cmd.empty() ? "" : ": " + cmd) << std::endl;
}
// One line of a command's output (throttled like step()).
inline void output(const std::string& source, const std::string& line) {
    if (line.find_first_not_of(" \t\r\n") == std::string::npos) return;
    detail::throttled(source + "#out", source, "  | " + line);
}

// Runs cmd hidden (no console window), logs the command, every output line (stdout+stderr, throttled) and
// the exit code. onLine (optional) also gets each line. timeoutMs <= 0 = wait forever; on timeout the
// process is killed and -2 returned. -1 = could not be started. Defined in InstallerLog.cpp.
int runLogged(const std::string& source, const std::string& cmd, int timeoutMs = 0,
              std::function<void(const std::string&)> onLine = nullptr);

// For a progress struct with .status (and .errorMessage): log the status as a step and a new error.
template <class P>
inline void progress(const std::string& source, const P& p) {
    step(source, p.status);
}
template <class P>
inline void progressWithError(const std::string& source, const P& p) {
    step(source, p.status);
    if (!p.errorMessage.empty()) error(source, p.errorMessage);
}

}  // namespace InstallerLog
