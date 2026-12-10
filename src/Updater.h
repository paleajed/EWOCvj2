#pragma once
// Automatic program update: at startup the download page on www.ewocprojects.com is checked for an installer
// (EWOCvj2_<anything>_<version>.exe / .AppImage / .dmg) newer than EWOCVJ2_VERSION (version.h). If there is one
// the user is asked whether to update; on yes it is downloaded, installed and the program is restarted.

namespace Updater {

// Call at startup, after SDL video is initialized and before the program's windows are created.
// Returns true when an update was started: the program must then exit right away, a helper process waits for
// that, installs the new version and starts it again.
// Without a network, or with the website down, it returns false after a few seconds at most.
bool checkAtStartup();

}  // namespace Updater
