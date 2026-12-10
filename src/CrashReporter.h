#pragma once
// Crash reports. A process that has just crashed is in no state to show a requester or talk to a server, so its
// crash handler only writes crash.log and starts the program a second time as a reporter. That one asks the user
// whether to send crash.log and EWOCvj2.log, and posts them to server/crashreport.php, which mails them on.
// Personal data (user name, computer name, IP addresses, ...) is removed before sending.

#include <string>

namespace CrashReporter {

// Call first thing in main, with the command line arguments. True: this process was started as the reporter,
// it has done its job and must exit right away - without touching the log files.
bool runIfRequested(const std::string& arguments);

// Call once at startup. On Linux and macOS this also installs the crash handlers (Windows has its own, which
// write the call stack, in start.cpp).
void install();

// Starts the reporter. For use in a crash handler, after crash.log has been written. Only the first call counts.
void launch();

}  // namespace CrashReporter
