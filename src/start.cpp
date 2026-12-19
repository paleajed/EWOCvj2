#if defined(WIN32) && !defined(__linux__)
#define WINDOWS
#elif defined(__linux__) && !defined(WIN32)
#define POSIX
#define LINUX
#elif defined(__APPLE__)
#define POSIX
#define MACOS
#endif

// SDL doesn't translate Ctrl to Command on macOS (SDL_KMOD_CTRL/SDL_KMOD_GUI are
// distinct, separate flags) — for text-field shortcuts (cut/copy/paste)
// checked via live SDL_GetModState(), accept either on Mac so Cmd+C/X/V
// work the way Mac users expect.  (Real Ctrl is only for opening menus on macOS: Cmd only.)
#ifdef MACOS
#define EWOC_KMOD_CTRL_OR_CMD SDL_KMOD_GUI
#else
#define EWOC_KMOD_CTRL_OR_CMD SDL_KMOD_CTRL
#endif

#ifdef MACOS
#include <unordered_map>
#include "MacWindowUtils.h"
#include "MacMenuBar.h"
#include "MacMenuActions.h"
#endif

#include "boost/bind.hpp"
#include "boost/asio.hpp"
#include "boost/thread/thread.hpp"
#include "boost/date_time/posix_time/posix_time.hpp"
#include "boost/foreach.hpp"

#include <stdio.h>
#include <stdint.h>
#include <cstdlib>

#include <cstring>
#include <string>
#include <assert.h>
#include <ostream>
#include <istream>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <ios>
#include <vector>
#include <numeric>
#include <unordered_set>
#include <list>
#include <map>
#include <tuple>
#include <time.h>
#include <thread>
#include <mutex>
#include <stdexcept>

#ifndef UINT64_C
#define UINT64_C(c) (c ## ULL)
#endif

#define NTDDI_VERSION NTDDI_WIN10
#ifdef WINDOWS
#include "direnthwin/dirent.h"
#include <intrin.h>
#include <shobjidl.h>
#include <Vfw.h>
#include <winsock2.h>
#include <winbase.h>
#define STRSAFE_NO_DEPRECATE
#include <tchar.h>
#include <initguid.h>
#include <dshow.h>
#pragma comment (lib, "strmiids.lib")
#pragma comment (lib, "Quartz.lib")
#pragma comment (lib, "ole32.lib")
#include <windows.h>
#include <tlhelp32.h>
#include <ShellScalingApi.h>
#include <shellapi.h>
#include <comdef.h>
#include <iphlpapi.h>
#endif

#ifndef USE_GLES
#include "GL/glew.h"
#include "GL/gl.h"
#define FREEGLUT_STATIC
#define _LIB
#define FREEGLUT_LIB_PRAGMAS 0
#include "GL/freeglut.h"
#endif
#ifdef LINUX
#include <pthread.h>
#include <alsa/asoundlib.h>
#endif
#ifdef POSIX
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#endif
#include <SDL3/SDL.h>
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <lo/lo.h>
#include <lo/lo_cpp.h>

#include "ImageLoader.h"
#include "LUT.h"
#include "logtee.h"
#include "Updater.h"
#include "CrashReporter.h"
#include <csignal>
extern "C" {
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libavdevice/avdevice.h"
#include "libswscale/swscale.h"
#include "libavutil/avutil.h"
#include "libavutil/pixfmt.h"
#include "libavutil/dict.h"
#include "libavutil/opt.h"
#include "libavutil/imgutils.h"
}

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_BITMAP_H
#include FT_MODULE_H

// my own header
#include "program.h"
#include "HdrPresent.h"
#include "UPnPPortMapper.h"
#include "DataMigration.h"
#include "AIStyleTransfer.h"
#include "RealESRGANWrapper.h"
#include "RealESRGANInstaller.h"
#include "VideoUpscalingInstaller.h"
#include "ReCoNetTrainer.h"
#include "ReCoNetInstaller.h"
#include "ComfyUIInstaller.h"
#include "SAMInstaller.h"
#define PROGRAM_NAME "EWOCvj"

#ifdef WINDOWS
#include <shellapi.h>
#include <shlobj.h>
#endif


typedef struct {
    // Red/Green/Blue color values struct
    double r;       // a fraction between 0 and 1
    double g;       // a fraction between 0 and 1
    double b;       // a fraction between 0 and 1
} rgb;

typedef struct {
    // Hue/Saturation/Value color values struct
    double h;       // angle in degrees
    double s;       // a fraction between 0 and 1
    double v;       // a fraction between 0 and 1
} hsv;

hsv rgb2hsv(rgb in)
{
    // convert Red/Green/Blue color values to Hue/Saturation/Value values
    hsv         out;
    double      min, max, delta;

    min = in.r < in.g ? in.r : in.g;
    min = min  < in.b ? min  : in.b;

    max = in.r > in.g ? in.r : in.g;
    max = max  > in.b ? max  : in.b;

    out.v = max;                                // v
    delta = max - min;
    if (delta < 0.00001)
    {
        out.s = 0;
        out.h = 0; // undefined, maybe nan?
        return out;
    }
    if( max > 0.0 ) { // NOTE: if Max is == 0, this divide would cause a crash
        out.s = (delta / max);                  // s
    } else {
        // if max is 0, then r = g = b = 0
        // s = 0, h is undefined
        out.s = 0.0;
        out.h = NAN;                            // its now undefined
        return out;
    }
    if( in.r >= max )                           // > is bogus, just keeps compilor happy
        out.h = ( in.g - in.b ) / delta;        // between yellow & magenta
    else
    if( in.g >= max )
        out.h = 2.0 + ( in.b - in.r ) / delta;  // between cyan & yellow
    else
        out.h = 4.0 + ( in.r - in.g ) / delta;  // between magenta & cyan

    out.h *= 60.0;                              // degrees

    if( out.h < 0.0 )
        out.h += 360.0;

    return out;
}


rgb hsv2rgb(hsv in)
{
    // convert Hue/Saturation/Value color values to Red/Green/Blue values
    double      hh, p, q, t, ff;
    long        i;
    rgb         out;

    if(in.s <= 0.0) {       // < is bogus, just shuts up warnings
        out.r = in.v;
        out.g = in.v;
        out.b = in.v;
        return out;
    }
    hh = in.h;
    if(hh >= 360.0) hh = 0.0;
    hh /= 60.0;
    i = (long)hh;
    ff = hh - i;
    p = in.v * (1.0 - in.s);
    q = in.v * (1.0 - (in.s * ff));
    t = in.v * (1.0 - (in.s * (1.0 - ff)));

    switch(i) {
        case 0:
            out.r = in.v;
            out.g = t;
            out.b = p;
            break;
        case 1:
            out.r = q;
            out.g = in.v;
            out.b = p;
            break;
        case 2:
            out.r = p;
            out.g = in.v;
            out.b = t;
            break;

        case 3:
            out.r = p;
            out.g = q;
            out.b = in.v;
            break;
        case 4:
            out.r = t;
            out.g = p;
            out.b = in.v;
            break;
        case 5:
        default:
            out.r = in.v;
            out.g = p;
            out.b = q;
            break;
    }
    return out;
}


FT_Library ft;
Globals *glob = nullptr;
Program *mainprogram = nullptr;

#ifdef MACOS
// Reserves a grey strip at the top of the screen so the physical webcam
// housing on MacBook Pro displays doesn't occlude rendered content. Applied
// by shrinking glob->h (the render/hit-testing canvas) so all content -
// which is drawn via glViewport(0, 0, glob->w, glob->h), GL's bottom-left
// origin - is bottom-anchored within the actual full-height window, leaving
// the top strip untouched (painted grey by a scissored clear - see the_loop).
// Mouse Y must be offset by the same amount wherever it's derived from raw
// SDL event coordinates, since those still span the full physical window
// height. In points (like the physical camera housing's real-world size, and
// like other window-geometry constants such as logicalW/H) - multiply by
// glob->dpiscale to get physical pixels, so the reserved strip is a
// consistent physical size across 1x/2x/3x Retina densities rather than
// shrinking in half on non-2x displays.
static constexpr float MARGIN_TOP_WEBCAM_POINTS = 40.0f;
#endif

// Helper function to get programData without including program.h (avoids OpenGL header conflicts)
std::string getProgramDataPath() {
    if (mainprogram) {
        return mainprogram->programData;
    }
#ifdef _WIN32
    const char* local = getenv("LOCALAPPDATA");
    std::string l = local ? local : "C:/Users/Public/AppData/Local";
    for (auto& c : l) if (c == '\\') c = '/';
    return l;
#elif defined(__APPLE__)
    const char* home = getenv("HOME");
    return std::string(home ? home : "/root") + "/Library/Application Support";
#else
    const char* home = getenv("HOME");
    return std::string(home ? home : "/root") + "/.local/share";
#endif
}

std::string getTempPath() {
    if (mainprogram) {
        return mainprogram->temppath;
    }
#ifdef _WIN32
    char buf[MAX_PATH];
    GetTempPathA(MAX_PATH, buf);
    return std::string(buf) + "EWOCvj2";
#elif defined(__APPLE__)
    const char* home = getenv("HOME");
    return std::string(home ? home : "/root") + "/Library/Caches/EWOCvj2";
#else
    const char* home = getenv("HOME");
    return std::string(home ? home : "/root") + "/.ewocvj2/temp";
#endif
}

Mixer *mainmix = nullptr;
BinsMain *binsmain = nullptr;
StyleRoom *mainstyleroom = nullptr;
VideoGenRoom *mainvideogenroom = nullptr;
SegmentationRoom *mainsegmentationroom = nullptr;
LoopStation *loopstation = nullptr;
LoopStation *lp = nullptr;
LoopStation *lpc = nullptr;
Retarget *retarget = nullptr;
float smw, smh;
SDL_GLContext glc;
SDL_GLContext orderglc;
SDL_GLContext splashglc;
float white[] = { 1.0f, 1.0f, 1.0f, 1.0f };
float halfwhite[] = { 1.0f, 1.0f, 1.0f, 0.5f };
float black[] = { 0.0f, 0.0f, 0.0f, 1.0f };
float alphablack[] = { 0.0f, 0.0f, 0.0f, 0.0f };
float orange[] = { 1.0f, 0.5f, 0.0f, 1.0f };
float purple[] = { 0.5f, 0.5f, 1.0f, 1.0f };
float yellow[] = { 0.9f, 0.8f, 0.0f, 1.0f };
float lightblue[4] = { 0.5f, 0.5f, 1.0f, 1.0f };
float darkblue[] = { 0.1f, 0.5f, 1.0f, 1.0f };
float red[] = { 1.0f, 0.0f, 0.0f, 1.0f };
float lightgrey[] = { 0.7f, 0.7f, 0.7f, 1.0f };
float grey[] = { 0.4f, 0.4f, 0.4f, 1.0f };
float pink[] = { 1.0f, 0.5f, 0.5f, 1.0f };
float green[] = { 0.3f, 0.8f, 0.4f, 1.0f };
float darkgreygreen[] = { 0.0f, 0.15f, 0.0f, 1.0f };
float darkgreen1[] = { 0.0f, 0.4f, 0.0f, 1.0f };
float darkgreen2[] = { 0.0f, 0.2f, 0.0f, 1.0f };
float blue[] = { 0.0f, 0.2f, 1.0f, 1.0f };
float alphawhite[] = { 1.0f, 1.0f, 1.0f, 0.5f };
float alphablue[] = { 0.7f, 0.7f, 1.0f, 0.5f };
float alphagreen[] = { 0.0f, 1.0f, 0.2f, 0.5f };
float darkred1[] = { 0.3f, 0.0f, 0.0f, 1.0f };
float darkred2[] = { 0.2f, 0.0f, 0.0f, 1.0f };
float darkred3[] = { 0.2f, 0.0f, 0.0f, 0.5f };
float darkgrey[] = { 0.2f, 0.2f, 0.2f, 1.0f };

std::mutex dellayslock;

static GLuint mixvao;
static GLuint thmvbuf;
static GLuint thmvao;
static GLuint boxvao;
FT_Face face;
FT_Face fallback_face;
LayMidi *laymidiA;
LayMidi *laymidiB;
LayMidi *laymidiC;
LayMidi *laymidiD;
std::vector<Boxx*> allboxes;
int sscount = 0;
bool collectingboxes = true;  // during startup

using namespace boost::asio;
using namespace std;


#ifdef POSIX
void Sleep(int milliseconds) {
	sleep((float)milliseconds / 1000.0f);
}

void strcat_s(char* dest, const char* input) {
    strcat(dest, input);
}
#endif

bool exists(std::string name) {
    if (std::filesystem::exists(name)) {
        return true;
    } else {
        return false;
    }
}

// Scoped cache for media path lookups while a project is being opened: the same media file is probed
// several times (ABSPATH / RELPATH / bin element / shelf element / clip), and every miss on an unplugged
// drive costs a drive scan.  Only active between fscache_begin() and fscache_end(), so lookups of
// temp files that get created / removed (find_unused_filename etc.) never use it.
static std::mutex fscachemutex;
static bool fscacheactive = false;
static std::unordered_map<std::string, bool> fscacheexists;
static std::unordered_map<std::string, std::string> fscachedrives;

static int fscachedepth = 0;    // scopes nest (open_deck() inside Project::open() ...): only the outermost one clears

void fscache_begin() {
    std::lock_guard<std::mutex> lock(fscachemutex);
    if (fscachedepth++ == 0) {
        fscacheexists.clear();
        fscachedrives.clear();
    }
    fscacheactive = true;
}

void fscache_end() {
    std::lock_guard<std::mutex> lock(fscachemutex);
    if (--fscachedepth > 0) return;
    fscachedepth = 0;
    fscacheactive = false;
    fscacheexists.clear();
    fscachedrives.clear();
}

bool exists_cached(const std::string &name) {
    {
        std::lock_guard<std::mutex> lock(fscachemutex);
        if (!fscacheactive) return exists(name);
        auto it = fscacheexists.find(name);
        if (it != fscacheexists.end()) return it->second;
    }
    bool ret = exists(name);
    std::lock_guard<std::mutex> lock(fscachemutex);
    if (fscacheactive) fscacheexists[name] = ret;
    return ret;
}

std::string dirname(std::string pathname)
{
	size_t last_slash_idx1 = pathname.find_last_of("//");
	size_t last_slash_idx2 = pathname.find_last_of("\\");
	if (last_slash_idx1 == std::string::npos) last_slash_idx1 = 0;
	if (last_slash_idx2 == std::string::npos) last_slash_idx2 = 0;
	size_t maxpos = last_slash_idx2;
	if (last_slash_idx1 > last_slash_idx2) maxpos = last_slash_idx1;
	if (pathname.size() != maxpos)
	{
		pathname.erase(maxpos + 1, std::string::npos);
	}
	if (maxpos == 0) pathname = "";
    return pathname;
}

std::string basename(std::string pathname)
{
    if (pathname != "")
    {
        while (pathname.substr(pathname.size() - 1, 1) == "/") {
            pathname = pathname.substr(0, pathname.size() - 1);
        }
        while (pathname.substr(pathname.size() - 1, 1) == "\\") {
            pathname = pathname.substr(0, pathname.size() - 1);
        }

        size_t last_slash_idx1 = pathname.find_last_of("/");
        size_t last_slash_idx2 = pathname.find_last_of("\\");
        if (last_slash_idx1 == std::string::npos) last_slash_idx1 = 0;
        if (last_slash_idx2 == std::string::npos) last_slash_idx2 = 0;
        size_t maxpos = last_slash_idx2;
        if (last_slash_idx1 > last_slash_idx2) maxpos = last_slash_idx1;
        if (!(last_slash_idx1 == 0 && last_slash_idx2 == 0)) {
            if (std::string::npos != maxpos) {
                pathname.erase(0, maxpos + 1);
            }
        }
    }
    return pathname;
}

std::string remove_extension(std::string filename) {
	const size_t period_idx = filename.rfind('.');
	if (std::string::npos != period_idx)
	{
		filename.erase(period_idx);
	}
	return filename;
}


// Function to compare two characters in a case-insensitive
// manner
bool caseInsensitiveCharCompare(char a, char b)
{
    // Convert both characters to lower case and compare
    // them
    return std::tolower(a) == std::tolower(b);
}

// Function to perform a case-insensitive search for a
// substring in a string
bool caseInsensitiveSubstringSearch(const string& str,
                                    const string& substr)
{
    // Use the search function with the case-insensitive
    // character comparison function
    auto it = std::search(str.begin(), str.end(), substr.begin(),
                     substr.end(), caseInsensitiveCharCompare);

    // Return true if the substring was found, false
    // otherwise
    return it != str.end();
}


bool rename(std::string source, std::string destination) {
    namespace fs = std::filesystem;
    try {
        // Check if source exists
        if (!fs::exists(source)) {
            printf("ERROR: Source does not exist: %s\n", source.c_str());
            return false;
        }

        // Perform rename
        fs::rename(source, destination);
        return true;

    } catch (const fs::filesystem_error& e) {
        printf("ERROR: Rename failed: %s (code: %s)\n", e.what(), e.code().message().c_str());
        return false;
    } catch (const std::exception& e) {
        printf("ERROR: Exception: %s\n", e.what());
        return false;
    } catch (...) {
        printf("ERROR: Unknown error during rename\n");
        return false;
    }
}

bool copy_file(const std::string& source_path, const std::string& destination_path) {
    // Validate input parameters
    if (source_path.empty()) {
        printf("Error: Source path cannot be empty\n");
        return false;
    }
    if (destination_path.empty()) {
        printf("Error: Destination path cannot be empty\n");
        return false;
    }

    try {
        // Check if source file exists
        if (!std::filesystem::exists(source_path)) {
            printf("Error: Source file does not exist: %s\n", source_path.c_str());
            return false;
        }

        // Create destination directory if it doesn't exist
        std::filesystem::path dest_dir = std::filesystem::path(destination_path).parent_path();
        if (!dest_dir.empty()) {
            std::filesystem::create_directories(dest_dir);
        }

        // Copy the file
        copy_file(
                source_path,
                destination_path,
                std::filesystem::copy_options::overwrite_existing
        );

        return true;
    }
    catch (const std::filesystem::filesystem_error& e) {
        printf("Error: File system error: %s\n", e.what());
        return false;
    }
    catch (const std::exception& e) {
        printf("Error: %s\n", e.what());
        return false;
    }
}

bool copy_dir(const std::string& source_path, const std::string& destination_path, bool recursive, bool overwrite) {
    // Validate input parameters
    if (source_path.empty()) {
        printf("Error: Source path cannot be empty\n");
        return false;
    }
    if (destination_path.empty()) {
        printf("Error: Destination path cannot be empty\n");
        return false;
    }

    try {
        // Check if source directory exists
        if (!std::filesystem::exists(source_path)) {
            printf("Error: Source directory does not exist: %s\n", source_path.c_str());
            return false;
        }

        // Check if source is a directory
        if (!std::filesystem::is_directory(source_path)) {
            printf("Error: Source is not a directory: %s\n", source_path.c_str());
            return false;
        }

        // Choose copy options based on recursion parameter
        std::filesystem::copy_options options = std::filesystem::copy_options::overwrite_existing;
        if (recursive) {
            options |= std::filesystem::copy_options::recursive;
        }

         if (overwrite) {
            options |= std::filesystem::copy_options::overwrite_existing;
         }
         else {
             options |= std::filesystem::copy_options::skip_existing;
         }

        // Copy the directory
        std::filesystem::copy(source_path, destination_path, options);

        return true;
    }
    catch (const std::filesystem::filesystem_error& e) {
        printf("Error: File system error: %s\n", e.what());
        return false;
    }
    catch (const std::exception& e) {
        printf("Error: %s\n", e.what());
        return false;
    }
}

bool check_permission(std::string directory) {
    namespace fs = std::filesystem;
    try {
        // Check if directory exists
        if (!fs::exists(directory)) {
            return false;
        }

        // Create a temporary file to test write permission
        fs::path temp_file = directory + "write_test_temp_file";
        std::ofstream test_file(temp_file);

        if (!test_file.is_open()) {
            return false;
        }

        test_file.close();
        fs::remove(temp_file);
        return true;

    } catch (...) {
        return false;
    }
}

std::string remove_version(std::string filename) {
	const size_t underscore_idx = filename.rfind('_');
	std::string str = filename.substr(filename.rfind('_') + 1);
    for (int i = 0; i < str.length(); i++) {
        std::string s = str.substr(i, 1);
        if (s != "0" && s != "1" && s != "2" && s != "3" && s != "4" && s != "5" && s != "6" && s != "7" && s != "8" && s != "9") {
            return filename;
        }
    }
	if (std::string::npos != underscore_idx)
	{
        for (int i = underscore_idx; i < filename.length(); i++) {
            filename.erase(i);
        }
	}
	return filename;
}

std::string pathtoplatform(std::string path) {
#ifdef WINDOWS
    std::replace(path.begin(), path.end(), '/', '\\');
#endif
#ifdef POSIX
    std::replace(path.begin(), path.end(), '\\', '/');
#endif
    return path;
}

std::string pathtoposix(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

std::string safe_relative(const std::filesystem::path& path, const std::filesystem::path& base) {
    std::error_code ec;
    std::filesystem::path r = base.empty() ? std::filesystem::relative(path, ec) : std::filesystem::relative(path, base, ec);
    if (ec) return path.generic_string();
    return r.generic_string();
}

void safe_remove_all(const std::filesystem::path& path) {
#ifdef WINDOWS
    // If it's a file, use safe_remove instead
    if (std::filesystem::exists(path) && std::filesystem::is_regular_file(path)) {
        safe_remove(path);
        return;
    }
    // Recursively delete directory contents using FindFirstFile to catch hidden files
    while (std::filesystem::exists(path)) {
        try {
            std::wstring searchPath = path.wstring() + L"\\*";
            WIN32_FIND_DATAW findData;
            HANDLE hFind = FindFirstFileW(searchPath.c_str(), &findData);
            if (hFind != INVALID_HANDLE_VALUE) {
                bool hasMore = true;
                while (hasMore) {
                    std::wstring name(findData.cFileName);
                    if (name != L"." && name != L"..") {
                        std::filesystem::path childPath = path / findData.cFileName;
                        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                            safe_remove_all(childPath);
                        } else {
                            // Always clear all special attributes (read-only, hidden, system)
                            // so desktop.ini and other Google Drive injected files can be deleted
                            SetFileAttributesW(childPath.wstring().c_str(), FILE_ATTRIBUTE_NORMAL);
                            safe_remove(childPath);
                        }
                    }
                    hasMore = FindNextFileW(hFind, &findData);
                }
                FindClose(hFind);
            }
        } catch (...) {
        }
        // Try to remove the directory (should be empty now).
        // If CWD is at or inside this directory, Windows will refuse removal — step out first.
        {
            std::error_code ec;
            auto cwd = std::filesystem::current_path(ec);
            if (!ec) {
                auto cwdStr = cwd.string();
                auto pathStr = path.string();
                if (cwdStr.rfind(pathStr, 0) == 0) {
                    std::filesystem::current_path(path.parent_path(), ec);
                }
            }
        }
        std::wstring wpath(path.wstring());
        if (RemoveDirectoryW(wpath.c_str())) {
            break;
        }
        // If direct removal failed (e.g., Google Drive lock), try rename-then-remove strategy
        if (mainprogram && !mainprogram->temppath.empty()) {
            std::string origname = path.filename().string();
            std::string newpath;
            std::string name = origname;
            int count = 1;
            while (1) {
                newpath = mainprogram->temppath + name;
                if (!exists(newpath)) {
                    break;
                }
                name = origname + std::to_string(count);
                count++;
            }
            std::filesystem::path tempDest(newpath);
            std::wstring wTempDest = tempDest.wstring();
            if (MoveFileW(wpath.c_str(), wTempDest.c_str())) {
                // Successfully moved to temp — try direct removal first
                if (!RemoveDirectoryW(wTempDest.c_str())) {
                    // Fall back to Shell API: it routes through Google Drive's CFAPI namespace
                    // so the sync engine releases its handles before the directory is removed
                    std::wstring pathDoubleNull = wTempDest + L'\0';
                    SHFILEOPSTRUCTW op = {};
                    op.wFunc  = FO_DELETE;
                    op.pFrom  = pathDoubleNull.c_str();
                    op.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
                    SHFileOperationW(&op);
                }
                break;  // Directory is no longer at original path
            }
        }
        Sleep(100);
    }
#endif
#ifdef POSIX
    std::filesystem::remove_all(path);
#endif
}

void safe_remove(const std::filesystem::path& path) {
#ifdef WINDOWS
    // Use DeleteFileW for single files - simpler and works with Google Drive
    // Limit retries to avoid blocking the main thread if another process (e.g. pip subprocess
    // with bInheritHandles=TRUE) has inherited the file handle.
    for (int retries = 0; std::filesystem::exists(path); ++retries) {
        std::wstring wpath(path.wstring());
        if (DeleteFileW(wpath.c_str())) {
            break;
        }
        if (retries >= 20) {
            // Give up after ~2 s; temp file will be cleaned up on next run or by OS
            break;
        }
        Sleep(100);
    }
#endif
#ifdef POSIX
    std::filesystem::remove(path);
#endif
}

// Looks up a user-dirs.dirs entry (e.g. "XDG_DOCUMENTS_DIR") to get the real,
// locale-dependent on-disk name of a standard directory - unlike macOS, Linux
// actually translates these (e.g. "Documenten"/"Video's" on a Dutch locale),
// so the English fallbackName must never be assumed to be the real name.
static std::string getxdguserdirpath(const std::string& key, const std::string& fallbackName) {
    const char* home = std::getenv("HOME");
    if (!home) return "";

    std::string configPath = std::string(home) + "/.config/user-dirs.dirs";
    std::ifstream file(configPath);

    if (file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
            // Look for e.g. XDG_DOCUMENTS_DIR="$HOME/Documents"
            if (line.find(key + "=") == 0) {
                size_t start = line.find('"');
                size_t end = line.rfind('"');

                if (start != std::string::npos && end != std::string::npos && start < end) {
                    start++; // Skip opening quote
                    std::string path = line.substr(start, end - start);

                    // Replace $HOME with actual home directory
                    if (path.find("$HOME/") == 0) {
                        path = std::string(home) + path.substr(5);
                    } else if (path.find("$HOME") == 0) {
                        path = std::string(home) + path.substr(5);
                    }

                    return path;
                }
            }
        }
    }

    // Fallback to default
    return std::string(home) + "/" + fallbackName;
}

std::string getdocumentspath() {
    return getxdguserdirpath("XDG_DOCUMENTS_DIR", "Documents");
}

std::string getvideospath() {
    return getxdguserdirpath("XDG_VIDEOS_DIR", "Videos");
}

#ifdef WINDOWS
std::vector<std::string> getListOfDrives() {
    std::vector<std::string> arrayOfDrives;
    char* szDrives = new char[MAX_PATH]();
    if (GetLogicalDriveStringsA(MAX_PATH, szDrives));
    for (int i = 0; i < 100; i += 4)
        if (szDrives[i] != (char)0)
            arrayOfDrives.push_back(std::string{szDrives[i],szDrives[i+1],szDrives[i+2]});
    delete[] szDrives;
    return arrayOfDrives;
}
#endif

#ifdef POSIX
std::vector<std::string> getListOfDrives() {
    std::vector<std::string> arrayOfDrives;

#ifdef MACOS
    // macOS: volumes are under /Volumes/
    arrayOfDrives.push_back("/");
    std::string volumesPath = "/Volumes/";
    if (exists(volumesPath)) {
        DIR* dir = opendir(volumesPath.c_str());
        if (dir) {
            struct dirent* entry;
            while ((entry = readdir(dir)) != nullptr) {
                if (entry->d_type == DT_DIR &&
                    strcmp(entry->d_name, ".") != 0 &&
                    strcmp(entry->d_name, "..") != 0) {
                    arrayOfDrives.push_back(volumesPath + entry->d_name + "/");
                }
            }
            closedir(dir);
        }
    }
#else
    // Linux: common mount points for external drives
    std::vector<std::string> mountPaths = {
        "/media/",
        "/mnt/",
        "/run/media/" + std::string(getenv("USER") ? getenv("USER") : "") + "/"
    };

    // Always include root filesystem
    arrayOfDrives.push_back("/");

    // Check each mount path for subdirectories (mounted devices)
    for (const auto& mountPath : mountPaths) {
        if (exists(mountPath)) {
            DIR* dir = opendir(mountPath.c_str());
            if (dir) {
                struct dirent* entry;
                while ((entry = readdir(dir)) != nullptr) {
                    if (entry->d_type == DT_DIR &&
                        strcmp(entry->d_name, ".") != 0 &&
                        strcmp(entry->d_name, "..") != 0) {
                        std::string fullPath = mountPath + entry->d_name + "/";
                        arrayOfDrives.push_back(fullPath);
                    }
                }
                closedir(dir);
            }
        }
    }
#endif

    return arrayOfDrives;
}
#endif

static std::string test_driveletters_impl(std::string path) {
#ifdef WINDOWS
    if (path.empty()) return "";

    std::string relativePart;

    // Check if path is a Windows path (has drive letter)
    if (path.length() >= 3 && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) {
        // Windows path - extract relative part after drive letter
        relativePart = path.substr(3, path.length() - 3);
    }
    // Check if path is a Linux mount point path
    else if (path[0] == '/') {
        // Linux/Mac path - extract relative part
        std::vector<std::string> mountPrefixes = {
            "/run/media/",
            "/media/",
            "/mnt/",
            "/Volumes/"
        };

        bool foundPrefix = false;
        for (const auto& prefix : mountPrefixes) {
            if (path.substr(0, prefix.length()) == prefix) {
                size_t deviceStart = prefix.length();
                size_t deviceEnd = path.find('/', deviceStart);
                if (deviceEnd != std::string::npos) {
                    relativePart = path.substr(deviceEnd + 1);
                    foundPrefix = true;
                    break;
                }
            }
        }

        // If no mount prefix found, strip first directory
        if (!foundPrefix) {
            size_t firstSep = path.find('/', 1);
            if (firstSep != std::string::npos) {
                relativePart = path.substr(firstSep + 1);
            } else {
                relativePart = path.substr(1);
            }
        }

        // Convert forward slashes to backslashes for Windows
        for (char& c : relativePart) {
            if (c == '/') c = '\\';
        }
    }
    else {
        return "";
    }

    auto driveletters = getListOfDrives();

    // First try the last successful drive letter if we have one
    if (!mainprogram->lastSuccessfulDrive.empty()) {
        std::string newpath = mainprogram->lastSuccessfulDrive + relativePart;
        if (exists(newpath)) {
            return pathtoplatform(newpath);
        }
    }

    // Try all drive letters if the cached one didn't work
    for (auto letter : driveletters) {
        // Skip if this is the cached drive we already tried
        if (letter == mainprogram->lastSuccessfulDrive) continue;

        std::string newpath = letter + relativePart;
        if (exists(newpath)) {
            mainprogram->lastSuccessfulDrive = letter;  // Cache successful drive
            return pathtoplatform(newpath);
        }
    }
    return "";
#endif

#ifdef POSIX
    if (path.empty()) return "";

    std::string relativePart;

    // Check if path is a Windows path (has drive letter)
    if (path.length() >= 3 && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) {
        // Windows path - extract relative part after drive letter
        relativePart = path.substr(3, path.length() - 3);

        // Convert backslashes to forward slashes for Linux
        for (char& c : relativePart) {
            if (c == '\\') c = '/';
        }
    }
    // Check if path is a Linux path
    else if (path[0] == '/') {
        // Linux/Mac path - extract relative part
#ifdef MACOS
        std::vector<std::string> mountPrefixes = {
            "/Volumes/"
        };
#else
        std::vector<std::string> mountPrefixes = {
            "/run/media/",
            "/media/",
            "/mnt/"
        };
#endif

        bool foundPrefix = false;
        for (const auto& prefix : mountPrefixes) {
            if (path.substr(0, prefix.length()) == prefix) {
                size_t deviceStart = prefix.length();
                size_t deviceEnd = path.find('/', deviceStart);
                if (deviceEnd != std::string::npos) {
                    relativePart = path.substr(deviceEnd + 1);
                    foundPrefix = true;
                    break;
                }
            }
        }

        // If no mount prefix found, strip first directory
        if (!foundPrefix) {
            size_t firstSep = path.find('/', 1);
            if (firstSep != std::string::npos) {
                relativePart = path.substr(firstSep + 1);
            } else {
                relativePart = path.substr(1);
            }
        }
    }
    else {
        return "";
    }

    auto mountPoints = getListOfDrives();

    // First try the last successful mount point if we have one
    if (!mainprogram->lastSuccessfulDrive.empty()) {
        std::string newpath = mainprogram->lastSuccessfulDrive + relativePart;
        if (exists(newpath)) {
            return pathtoplatform(newpath);
        }
    }

    // Try all mount points if the cached one didn't work
    for (const auto& mountPoint : mountPoints) {
        // Skip if this is the cached mount point we already tried
        if (mountPoint == mainprogram->lastSuccessfulDrive) continue;

        std::string newpath = mountPoint + relativePart;
        if (exists(newpath)) {
            mainprogram->lastSuccessfulDrive = mountPoint;  // Cache successful mount point
            return pathtoplatform(newpath);
        }
    }
    return "";
#endif
}

std::string test_driveletters(std::string path) {
    {
        std::lock_guard<std::mutex> lock(fscachemutex);
        if (fscacheactive) {
            auto it = fscachedrives.find(path);
            if (it != fscachedrives.end()) return it->second;
        }
    }
    std::string ret = test_driveletters_impl(path);
    std::lock_guard<std::mutex> lock(fscachemutex);
    if (fscacheactive) fscachedrives[path] = ret;
    return ret;
}

bool isimage(std::string path) {
    // is this file an image?
    return ImageLoader::isImage(path);
}


bool isvideo(std::string path) {
    // is this file a video?
    // watch out: deck and mix files are wrongly checked as MJPEG videos, so always check isvideo last, after mix and deck checks

    // Fast path: classify by extension (O(1), no I/O)
    static const std::unordered_set<std::string> vidExts = {
        "mp4", "mov", "avi", "mkv", "webm", "flv", "wmv", "m4v",
        "mpg", "mpeg", "ts", "mts", "m2ts", "3gp", "ogv", "ogg",
        "vob", "f4v", "dv", "rmvb", "asf", "divx"
    };
    static const std::unordered_set<std::string> imgExts = {
        "png", "jpg", "jpeg", "bmp", "tiff", "tif", "webp",
        "ppm", "pgm", "pbm", "pam", "svg", "gif", "ico", "jxl"
    };
    auto dot = path.rfind('.');
    if (dot != std::string::npos) {
        std::string ext = path.substr(dot + 1);
        for (char& c : ext) c = (char)tolower((unsigned char)c);
        if (vidExts.count(ext)) return true;
        if (imgExts.count(ext)) return false;
    }

    // Fallback: FFmpeg probe for unknown/missing extension
    AVFormatContext *test = nullptr;
    if (avformat_open_input(&test, path.c_str(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(test, nullptr) < 0) {
        avformat_close_input(&test);
        return false;
    }
    if (test->nb_streams == 0) {
        avformat_close_input(&test);
        return false;
    }
    std::string name = test->iformat->name;
    avformat_close_input(&test);
    if (name == "image2" || name == "png_pipe" || name == "bmp_pipe" ||
        name == "jpeg_pipe" || name == "jpegls_pipe" || name == "jpegxl_pipe" ||
        name == "tiff_pipe" || name == "webp_pipe" || name == "ppm_pipe" ||
        name == "pgm_pipe" || name == "pbm_pipe" || name == "pam_pipe" ||
        name == "svg_pipe" || name == "gif" || name == "ico") {
        return false;
    }
    return true;
}

bool islayerfile(std::string path) {
    // is this file a layer file?
    std::string istring = mainprogram->get_typestring(path);

    if (istring.find("EWOCvj LAYERFILE") != std::string::npos) {
        return true;
    }
    return false;
}

bool isdeckfile(std::string path) {
    // is this file a deck file?
    // always check before checking isvideo
    std::string istring = mainprogram->get_typestring(path);

    if (istring.find("EWOCvj DECKFILE") != std::string::npos) {
        return true;
    }
    return false;
}

bool ismixfile(std::string path) {
    // is this file a mix file?
    // always check before checking isvideo
    std::string istring = mainprogram->get_typestring(path);

    if (istring.find("EWOCvj MIXFILE") != std::string::npos) {
        return true;
    }
    return false;
}


bool safegetline(std::istream& is, std::string &t)
{
    t.clear();

    if (!std::getline(is, t, '\n')) {
        return false;  // Failed to read
    }

    // Remove carriage returns
    t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());

    // Add bounds checking
    if (t.length() > 10000) {  // Reasonable config line limit
        printf("ERROR: Config line too long (%zu chars): '%.50s...'\n",
               t.length(), t.c_str());
        t.clear();
        return false;
    }

    return true;
}

void gl_get_tex_size(GLuint tex, int* w, int* h) {
    auto it = mainprogram->texsizemap.find(tex);
    if (it != mainprogram->texsizemap.end()) {
        *w = it->second.first;
        *h = it->second.second;
    } else {
        *w = mainprogram->ow[0];
        *h = mainprogram->oh[0];
    }
}

std::string find_unused_filename(std::string basename, std::string path, std::string extension) {
    // find an unused filename with a certain basename and extension
    // with _0, _1, _2, and so on added to the basename
    std::string outpath;
    std::string name = remove_extension(basename);
    int count = 0;
    while (1) {
        outpath = path + name + extension;
        if (!exists(outpath)) {
            return pathtoplatform(outpath);
        }
        count++;
        name = remove_version(name) + "_" + std::to_string(count);
    }
}


#ifdef POSIX
std::string exec(const char* cmd) {
    // executes Linux command cmd and returns output in result
    std::array<char, 128> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
    if (!pipe) {
        throw std::runtime_error("popen() failed!");
    }
    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }
    return result;
}
#endif


void check_stage(int step) {
    // hop through retargeting stages when every newpath is processed
    mainmix->newpathpos += step;
    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
        mainmix->retargetstage++;
        if (mainmix->retargetstage == 6) {
            mainmix->retargetstage = 0;
            mainmix->retargetingdone = true;
        }
        mainmix->newpathpos = 0;
    }
}

bool retarget_search() {
    // search for a file in the local and glob/
    // earch directories
    // a global search directory is kept in th/
    // e preferences and used at every retarget
    // a local search directory is only used once
    // if the file isn't found, the directories are checked for files with the same filesize, which most reasonably represents one certain file, that was probably renamed
    std::function<std::string(std::string)> search_directory = [&search_directory](std::string path) {
        std::string sn = (*(mainmix->newpaths))[mainmix->newpathpos];
        std::filesystem::directory_entry p1(path);
        for (std::filesystem::recursive_directory_iterator itr(p1, std::filesystem::directory_options::skip_permission_denied); itr != std::filesystem::recursive_directory_iterator(); ++itr)
        {
            if (std::filesystem::is_regular_file(itr->path())) {
                if (basename(itr->path().generic_string()) == basename(sn)) {
                    return itr->path().generic_string();
                }
            }
        };
        std::string s("");
        return s;
    };
    std::function<std::string(std::string)> search_directory_for_same_size = [&search_directory_for_same_size](std::string path) {
        std::filesystem::directory_entry p1(path);
        for (std::filesystem::recursive_directory_iterator itr(p1, std::filesystem::directory_options::skip_permission_denied); itr!=std::filesystem::recursive_directory_iterator(); ++itr)
        {
            if (std::filesystem::is_regular_file(itr->path())) {
                if (std::filesystem::file_size(itr->path()) == retarget->filesize) {
                    return itr->path().generic_string();
                }
            }
        };
        std::string s("");
        return s;
    };

    bool ret = false;
    std::string oldpath = (*(mainmix->newpaths))[mainmix->newpathpos];
    for (std::string dirpath : retarget->searchdirs) {
        std::string retstr = search_directory(dirpath);
        if (retstr != "") {
            (*(mainmix->newpaths))[mainmix->newpathpos] = retstr;
            retarget->pathmemory[oldpath] = retstr;
            ret = true;
            break;
        }
    }
    if (!ret) {
        for (std::string dirpath: retarget->searchdirs) {
            std::string retstr = search_directory_for_same_size(dirpath);
            if (retstr != "") {
                (*(mainmix->newpaths))[mainmix->newpathpos] = retstr;
                retarget->pathmemory[oldpath] = retstr;
                ret = true;
                break;
            }
            else ret = false;
        }
    }
    return ret;
}

void do_retarget() {
    // in this retargeting stage, newfound files are assigned to the correct structures
    // being a layer, a clip, a shelf element or a bin element
    for (int i = 0; i < mainmix->newpathlayers.size(); i++) {
        Layer *lay = mainmix->newpathlayers[i];
        lay->filename = mainmix->newlaypaths[i];
        if (lay->filename == "") {
            lay->frame = 0.0f;
            lay->prevframe = -1;
            lay->numf = 0.0f;
            lay->startframe->value = 0.0f;
            lay->endframe->value = 0.0f;
            continue;
        }

        lay->timeinit = false;
        // load the retargeted videos/images
        if (lay->type == ELEM_FILE || lay->type == ELEM_LAYER) {
            lay->transfered = true;
            lay->open_video(lay->frame, lay->filename, false, true);
        } else if (lay->type == ELEM_IMAGE) {
            float bufr = lay->frame;
            lay->transfered = true;
            lay->open_image(lay->filename, true, true);
            lay->frame = bufr;
        }
    }

    // set up retarget clips
    for (int i = 0; i < mainmix->newpathclips.size(); i++) {
        Clip *clip = mainmix->newpathclips[i];
        clip->path = mainmix->newclippaths[i];
        if (clip->path == "") continue;
        clip->insert(clip->layer, clip->layer->clips->end() - 1);
    }
    for (int i = 0; i < mainmix->newpathlayclips.size(); i++) {
        Clip *clip = mainmix->newpathlayclips[i];
        clip->path = mainmix->newcliplaypaths[i];
        mainmix->newpathcliplays[i]->filename = clip->path;
        clip->path = find_unused_filename("cliptemp_" + remove_extension(basename(clip->path)), mainprogram->temppath, ".layer");
        mainmix->save_layerfile(clip->path, mainmix->newpathcliplays[i], 0, 0);
        mainmix->newpathcliplays[i]->close();
        if (clip->path == "") continue;
        clip->insert(clip->layer, clip->layer->clips->end() - 1);
    }

    // set up retarget shelf elements
    for (int i = 0; i < mainmix->newpathshelfelems.size(); i++) {
        mainmix->newpathshelfelems[i]->path = mainmix->newshelfpaths[i];
        if (mainmix->newpathshelfelems[i]->path == "") {
            blacken(mainmix->newpathshelfelems[i]->tex);
        }
    }

    // set up retarget bin elements
    for (int i = 0; i < mainmix->newpathbinels.size(); i++) {
        mainmix->newpathbinels[i]->path = mainmix->newbinelpaths[i];
        mainmix->newpathbinels[i]->absjpath = mainmix->newbineljpegpaths[i];
        mainmix->newpathbinels[i]->reljpath = safe_relative(mainmix->newpathbinels[i]->absjpath,
                                                                        mainprogram->project->binsdir);
        mainmix->newpathbinels[i]->jpegpath = mainmix->newpathbinels[i]->absjpath;
        mainmix->newpathbinels[i]->tex = mainmix->newbineltexes[i];
        if (mainmix->newpathbinels[i]->name != "") {
            if (mainmix->newpathbinels[i]->absjpath != "") {
                mainmix->newpathbinels[i]->bin->open_positions.emplace(mainmix->newpathbinels[i]->pos);
            }
            else {
                bool dummy = false;
            }
        }
        mainmix->newpathbinels[i]->relpath = safe_relative(mainmix->newbinelpaths[i], mainprogram->project->binsdir);
        if (mainmix->newpathbinels[i]->path == "") {
            mainmix->newpathbinels[i]->name = "";
            blacken(mainmix->newpathbinels[i]->tex);
        }
    }

    // set up retarget style prep elements
    for (int i = 0; i < mainmix->newpathstylelems.size(); i++) {
        mainmix->newpathstylelems[i]->abspath = mainmix->newstyleimagepaths[i];
        mainmix->newpathstylelems[i]->relpath = safe_relative(mainmix->newstyleimagepaths[i], mainprogram->contentpath);
        if (mainmix->newpathstylelems[i]->abspath == "") {
            mainmix->newpathstylelems[i]->name = "";
            blacken(mainmix->newpathstylelems[i]->tex);
        }
    }

    mainmix->newlaypaths.clear();
    mainmix->newclippaths.clear();
    mainmix->newshelfpaths.clear();
    mainmix->newbinelpaths.clear();
    mainmix->newbineltexes.clear();
    mainmix->newpathlayers.clear();
    mainmix->newpathclips.clear();
    mainmix->newpathshelfelems.clear();
    mainmix->newpathbinels.clear();
    mainmix->newpathstylelems.clear();

    check_stage(1);
}

void make_searchbox(bool val) {
    // initialize boxes used for searching during retargeting of files
    short j = retarget->searchboxes.size();
    Boxx *box = new Boxx;
    box->vtxcoords->x1 = -0.4f;
    box->vtxcoords->y1 = -0.2f - j * 0.1f;
    box->vtxcoords->w = 0.8f;
    box->vtxcoords->h = 0.1f;
    box->upvtxtoscr();
    box->tooltiptitle = "Search location list ";
    box->tooltip = "Leftclick path to edit. ";
    retarget->searchboxes.push_back(box);
    Button *globbut = new Button(true);
    globbut->toggle = 1;
    globbut->box->vtxcoords->x1 = 0.3f;
    globbut->box->vtxcoords->y1 = -0.175f - j * 0.1f;
    globbut->box->vtxcoords->w = 0.025f;
    globbut->box->vtxcoords->h = 0.05f;
    globbut->box->upvtxtoscr();
    globbut->box->tooltiptitle = "Save to global search list? ";
    globbut->box->tooltip = "Leftclick to toggle if this path will be saved to the permanent search directory list. ";
    retarget->searchglobalbuttons.push_back(globbut);
    retarget->searchglobalbuttons[j]->value = val;
    Boxx *clbox = new Boxx;
    clbox->vtxcoords->x1 = 0.35f;
    clbox->vtxcoords->y1 = -0.175f - j * 0.1f;
    clbox->vtxcoords->w = 0.025f;
    clbox->vtxcoords->h = 0.05f;
    clbox->upvtxtoscr();
    clbox->tooltiptitle = "Delete path ";
    clbox->tooltip = "Leftclick to delete this path from the list. ";
    retarget->searchclearboxes.push_back(clbox);
}


// copies the frame in fbo to the queue of the recording, stamped with the current time.  Never waits for the
// encoders: when they are too far behind the frame is dropped, and the previous one stays on screen longer
static void grab_record_frame(RecordSession &s, GLuint fbo) {
    RecordSession::Frame frame;
    {
        std::lock_guard<std::mutex> lock(s.m);
        if ((int)s.queue.size() >= (s.hdr ? 6 : RecordSession::MAXQUEUE)) {      // (half float frames are big)
            s.dropped++;
            return;
        }
        if (!s.freebufs.empty()) {
            frame.pixels = std::move(s.freebufs.back());
            s.freebufs.pop_back();
        }
    }
    auto now = std::chrono::steady_clock::now();
    frame.pixels.resize(s.bufsize);
    size_t bytes = (size_t)s.width * s.height * (s.hdr ? 8 : 4);

    GLint prevfbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevfbo);
    // HDR: recordings are SDR, tone mapped instead of clipped (unless they are kept as Hap HDR)
    GLint rectex = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &rectex);
    if (!s.hdr) {
        if (const SdrCopy *sdr = to_sdr((GLuint)rectex)) fbo = sdr->fbo;
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, mainmix->ioBuf);
    glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_DYNAMIC_READ);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    if (s.hdr) glReadPixels(0, 0, s.width, s.height, GL_RGBA, GL_HALF_FLOAT, nullptr);
    else glReadPixels(0, 0, s.width, s.height, GL_BGRA_COMPAT, GL_UNSIGNED_BYTE, nullptr);
    void *data = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT);
    if (data) {
        memcpy(frame.pixels.data(), data, bytes);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, prevfbo);
    if (!data) return;

    // the timestamp is the real time of the frame, so the recording follows the actual framerate
    if (s.captured == 0) s.start = now;
    int64_t pts = std::chrono::duration_cast<std::chrono::microseconds>(now - s.start).count()
                  * RecordSession::TIMEBASE / 1000000;
    if (pts <= s.lastpts) pts = s.lastpts + 1;
    s.lastpts = pts;
    frame.pts = pts;
    frame.seq = s.captured++;
    {
        std::lock_guard<std::mutex> lock(s.m);
        s.queue.push_back(std::move(frame));
    }
    s.cv.notify_one();
}

// called once after every rendered frame: feeds the running recordings and ends the stopped ones
void rec_frames() {
    for (int kind = 0; kind < 2; kind++) {
        std::shared_ptr<RecordSession> s = mainmix->recsession[kind];
        if (!s) continue;
        Layer *lay = s->lay;
        // the recorded layer was replaced
        if (kind == 0 && mainmix->reclay != lay) mainmix->recording[0] = false;

        bool videoend = false;
        if (mainmix->recording[kind] && !s->failed) {
            if (kind == 0) {
                // in place recording of a layer starts when its video starts over
                if (!mainmix->recrep || lay->recstarted) {
                    GLuint fbo = lay->effects[0].empty() ? lay->fbo : lay->effects[0].back()->fbo;
                    grab_record_frame(*s, fbo);
                    videoend = lay->recended;
                }
            }
            else {
                grab_record_frame(*s, ((MixNode *) mainprogram->nodesmain->mixnodes[1][2])->mixfbo);
            }
        }

        if (!mainmix->recording[kind] || s->failed || videoend) {
            // stop: the encoder threads finish the queued frames and close the file
            mainmix->recording[kind] = false;
            if (kind == 0 && mainmix->reclay == lay) {
                lay->recstarted = false;
                lay->recended = false;
                lay->checkre = false;
                if (s->captured == 0 || s->failed) {
                    // nothing to replace the layer with
                    mainmix->reclay = nullptr;
                    mainmix->recrep = false;
                }
            }
            {
                std::lock_guard<std::mutex> lock(s->m);
                s->stop = true;
            }
            s->cv.notify_all();
            mainmix->recsession[kind] = nullptr;
        }
    }
}


void set_scratch_recursive(Layer *lay, float value, bool touch)
{
    for (auto masklay : lay->masks)
    {
        Param *par;
        if (touch)
        {
            par = masklay->scratchtouch;
        }
        else
        {
            par = masklay->scratch;
        }
        par->value = value;
        par->midistarttime = std::chrono::system_clock::now();
        par->midistarted = true;
        for (int i = 0; i < loopstation->elements.size(); i++) {
            if (loopstation->elements[i]->recbut->value) {
                loopstation->elements[i]->add_param_automationentry(par);
            }
        }
        mainprogram->uniformCache->setFloat(par->shadervar.c_str(), par->value);
        set_scratch_recursive(masklay, value, touch);
    }
    for (int m = 0; m < 2; m++)
    {
        for (auto eff : lay->effects[m])
        {
            for (auto effmasklay : eff->masks)
            {
                Param *par;
                if (touch)
                {
                    par = effmasklay->scratchtouch;
                }
                else
                {
                    par = effmasklay->scratch;
                }
                par->value = value;
                par->midistarttime = std::chrono::system_clock::now();
                par->midistarted = true;
                for (int i = 0; i < loopstation->elements.size(); i++) {
                    if (loopstation->elements[i]->recbut->value) {
                        loopstation->elements[i]->add_param_automationentry(par);
                    }
                }
                mainprogram->uniformCache->setFloat(par->shadervar.c_str(), par->value);
                set_scratch_recursive(effmasklay, value, touch);
            }
        }
    }
}

void handle_midi(std::vector<Layer*> &lvec, int deck, int midi0, int midi1, int midi2, std::string midiport) {
	// handle general MIDI layer controls: set values
	for (int j = 0; j < lvec.size(); j++) {
        Param *par = nullptr;
        Button *but = nullptr;
        // genmidibut value 0 means general MIDI is off for this layer
        LayMidi *laymidi = nullptr;
        if (lvec[j]->genmidibut->value == 1) laymidi = laymidiA;
        else if (lvec[j]->genmidibut->value == 2) laymidi = laymidiB;
        else if (lvec[j]->genmidibut->value == 3) laymidi = laymidiC;
        else if (lvec[j]->genmidibut->value == 4) laymidi = laymidiD;
		if (laymidi) {
		    if (midi0 == laymidi->play->midi0 && midi1 == laymidi->play->midi1 && midi2 != 0 && midiport == laymidi->play->midiport) {
		        lvec[j]->playbut->value = !lvec[j]->playbut->value;
		        lvec[j]->revbut->value = false;
		        lvec[j]->bouncebut->value = false;
		        mainmix->midi2 = midi2;
		        but = lvec[j]->playbut;
		        lvec[j]->playbut->midistarttime = std::chrono::system_clock::now();
		    }
		    if (midi0 == laymidi->backw->midi0 && midi1 == laymidi->backw->midi1 && midi2 != 0 && midiport == laymidi->backw->midiport) {
                lvec[j]->revbut->value = !lvec[j]->revbut->value;
                lvec[j]->playbut->value = false;
                lvec[j]->bouncebut->value = false;
                mainmix->midi2 = midi2;
                but = lvec[j]->revbut;
                lvec[j]->revbut->midistarttime = std::chrono::system_clock::now();
            }
            if (midi0 == laymidi->genplay->midi0 && midi1 == laymidi->genplay->midi1 && midi2 != 0 && midiport == laymidi->genplay->midiport) {
                // pause/resume: when playing, stop and remember how in playkind (same codes as the space bar pause:
                // 0 forward, 1 backward, 2 bounce going forward, 3 bounce going backward), else resume that
                Layer *lay = lvec[j];
                if (lay->playbut->value) {
                    lay->playkind = 0;
                    lay->playbut->value = false;
                    but = lay->playbut;
                }
                else if (lay->revbut->value) {
                    lay->playkind = 1;
                    lay->revbut->value = false;
                    but = lay->revbut;
                }
                else if (lay->bouncebut->value == 1) {
                    lay->playkind = 2;
                    lay->bouncebut->value = 0;
                    but = lay->bouncebut;
                }
                else if (lay->bouncebut->value == 2) {
                    lay->playkind = 3;
                    lay->bouncebut->value = 0;
                    but = lay->bouncebut;
                }
                else if (lay->playkind == 1) {
                    lay->revbut->value = true;
                    but = lay->revbut;
                }
                else if (lay->playkind == 2) {
                    lay->bouncebut->value = 1;
                    but = lay->bouncebut;
                }
                else if (lay->playkind == 3) {
                    lay->bouncebut->value = 2;
                    but = lay->bouncebut;
                }
                else {
                    lay->playbut->value = true;
                    but = lay->playbut;
                }
                mainmix->midi2 = midi2;
                but->midistarttime = std::chrono::system_clock::now();
            }
            if (midi0 == laymidi->genbackw->midi0 && midi1 == laymidi->genbackw->midi1 && midi2 != 0 && midiport == laymidi->genbackw->midiport) {
                // reverse the playing direction, bouncing included
                Layer *lay = lvec[j];
                if (lay->playbut->value) {
                    lay->playbut->value = false;
                    lay->revbut->value = true;
                    but = lay->revbut;
                }
                else if (lay->revbut->value) {
                    lay->revbut->value = false;
                    lay->playbut->value = true;
                    but = lay->playbut;
                }
                else if (lay->bouncebut->value == 1) {
                    lay->bouncebut->value = 2;
                    but = lay->bouncebut;
                }
                else if (lay->bouncebut->value == 2) {
                    lay->bouncebut->value = 1;
                    but = lay->bouncebut;
                }
                else {
                    // paused (by genplay or the space bar): reverse the direction it will resume in
                    static const int reversed[4] = {1, 0, 3, 2};
                    if (lay->playkind >= 0 && lay->playkind < 4) lay->playkind = reversed[lay->playkind];
                }
                if (but) {
                    mainmix->midi2 = midi2;
                    but->midistarttime = std::chrono::system_clock::now();
                }
            }
			// the stop control is learned into laymidi->stop (TM_STOP), pausestop is never learned
			if (midi0 == laymidi->stop->midi0 && midi1 == laymidi->stop->midi1 && midi2 != 0 && midiport == laymidi->stop->midiport) {
                lvec[j]->playbut->value = false;
                lvec[j]->revbut->value = false;
                lvec[j]->bouncebut->value = false;
                mainmix->midi2 = midi2;
                but = lvec[j]->stopbut;
                lvec[j]->stopbut->midistarttime = std::chrono::system_clock::now();
			}
            if (midi0 == laymidi->bounce->midi0 && midi1 == laymidi->bounce->midi1 && midi2 != 0 && midiport == laymidi->bounce->midiport) {
                lvec[j]->bouncebut->value = !lvec[j]->bouncebut->value;
                lvec[j]->playbut->value = false;
                lvec[j]->revbut->value = false;
                mainmix->midi2 = midi2;
                but = lvec[j]->bouncebut;
                lvec[j]->bouncebut->midistarttime = std::chrono::system_clock::now();
            }
            if (midi0 == laymidi->loop->midi0 && midi1 == laymidi->loop->midi1 && midi2 != 0 && midiport == laymidi->loop->midiport) {
                lvec[j]->lpbut->value = !lvec[j]->lpbut->value;
                mainmix->midi2 = midi2;
                but = lvec[j]->lpbut;
                lvec[j]->lpbut->midistarttime = std::chrono::system_clock::now();
            }
            if (midi0 == laymidi->scratch1->midi0 && midi1 == laymidi->scratch1->midi1 && midiport == laymidi->scratch1->midiport) {
                lvec[j]->scratch->value = ((float)midi2 - 64.0f) * (laymidi->scrinvert * 2 - 1) / 4.0f;
                mainmix->midi2 = midi2;
                par = lvec[j]->scratch;
                lvec[j]->scratch->midistarttime = std::chrono::system_clock::now();
                lvec[j]->scratch->midistarted = true;
                set_scratch_recursive(lvec[j], lvec[j]->scratch->value, false);
            }
            if (midi0 == laymidi->scratch2->midi0 && midi1 == laymidi->scratch2->midi1 && midiport == laymidi->scratch2->midiport) {
                lvec[j]->scratch->value = ((float)midi2 - 64.0f) * (laymidi->scrinvert * 2 - 1) / 4.0f;
                mainmix->midi2 = midi2;
                par = lvec[j]->scratch;
                lvec[j]->scratch->midistarttime = std::chrono::system_clock::now();
                lvec[j]->scratch->midistarted = true;
                set_scratch_recursive(lvec[j], lvec[j]->scratch->value, false);
            }
			if (midi0 == laymidi->frforw->midi0 && midi1 == laymidi->frforw->midi1 && midi2 != 0 && midiport == laymidi->frforw->midiport && lvec[j]->numf > 0) {
				lvec[j]->frame += 1;
				if (lvec[j]->frame >= lvec[j]->numf) lvec[j]->frame = 0;
			}
			if (midi0 == laymidi->frbackw->midi0 && midi1 == laymidi->frbackw->midi1 && midi2 != 0 && midiport == laymidi->frbackw->midiport && lvec[j]->numf > 0) {
				lvec[j]->frame -= 1;
				if (lvec[j]->frame < 0) lvec[j]->frame = lvec[j]->numf - 1;
			}
			if (midi0 == laymidi->scratchtouch->midi0 && midi1 == laymidi->scratchtouch->midi1 && midi2 != 0 && midiport == laymidi->scratchtouch->midiport) {
				lvec[j]->scratchtouch->value = 1;
                mainmix->midi2 = midi2;
                par = lvec[j]->scratchtouch;
                lvec[j]->scratchtouch->midistarttime = std::chrono::system_clock::now();
                lvec[j]->scratchtouch->midistarted = true;
                set_scratch_recursive(lvec[j], 1, true);
			}
			if (midi0 == laymidi->scratchtouch->midi0 && midi1 == laymidi->scratchtouch->midi1 && midi2 == 0 && midiport == laymidi->scratchtouch->midiport) {
				lvec[j]->scratchtouch->value = 0;
                mainmix->midi2 = midi2;
                par = lvec[j]->scratchtouch;
                lvec[j]->scratchtouch->midistarttime = std::chrono::system_clock::now();
                lvec[j]->scratchtouch->midistarted = true;
                set_scratch_recursive(lvec[j], 0, true);
			}
			if (midi0 == laymidi->speed->midi0 && midi1 == laymidi->speed->midi1 && midiport == laymidi->speed->midiport) {
				// inverted fader (pitch fader style): upper half 1..max speed, lower half 0..1, same curve as midi_set()
				int m2 = -(midi2 - 127);
				if (m2 >= 64) {
					lvec[j]->speed->value = 1.0f + (5.0f / 64.0f) * (m2 - 64.0f);
				}
				else {
					lvec[j]->speed->value = 0.0f + (1.0f / 64.0f) * m2;
				}
				lvec[j]->speed->value = std::clamp(lvec[j]->speed->value, lvec[j]->speed->range[0], lvec[j]->speed->range[1]);
                mainmix->midi2 = midi2;
                par = lvec[j]->speed;
                lvec[j]->speed->midistarttime = std::chrono::system_clock::now();
                lvec[j]->speed->midistarted = true;
			}
			if (midi0 == laymidi->speedzero->midi0 && midi1 == laymidi->speedzero->midi1 && midiport == laymidi->speedzero->midiport) {
				lvec[j]->speed->value = 1.0f;
                mainmix->midi2 = midi2;
                par = lvec[j]->speed;
                lvec[j]->speed->midistarttime = std::chrono::system_clock::now();
                lvec[j]->speed->midistarted = true;
			}
            if (midi0 == laymidi->opacity->midi0 && midi1 == laymidi->opacity->midi1 && midiport == laymidi->opacity->midiport) {
                lvec[j]->opacity->value = (float)midi2 / 127.0f;
                mainmix->midi2 = midi2;
                par = lvec[j]->opacity;
                lvec[j]->opacity->midistarttime = std::chrono::system_clock::now();
                lvec[j]->opacity->midistarted = true;
            }
            if (mainprogram->prevmodus && midi0 == laymidi->crossfade->midi0 && midi1 == laymidi->crossfade->midi1 && midiport == laymidi->crossfade->midiport) {
                mainmix->crossfade->value = (float)midi2 / 127.0f;
                mainmix->midi2 = midi2;
                par = mainmix->crossfade;
                mainmix->crossfade->midistarttime = std::chrono::system_clock::now();
                mainmix->crossfade->midistarted = true;
            }
		    if (!mainprogram->prevmodus && midi0 == laymidi->crossfade->midi0 && midi1 == laymidi->crossfade->midi1 && midiport == laymidi->crossfade->midiport) {
		        mainmix->crossfadecomp->value = (float) midi2 / 127.0f;
		        mainmix->midi2 = midi2;
		        par = mainmix->crossfadecomp;
		        mainmix->crossfadecomp->midistarttime = std::chrono::system_clock::now();
		        mainmix->crossfadecomp->midistarted = true;
		    }
		    if (midi0 == laymidi->beatthres->midi0 && midi1 == laymidi->beatthres->midi1 && midiport == laymidi->beatthres->midiport) {
		        mainprogram->beatthres->value = (float) midi2 / 127.0f;
		        mainmix->midi2 = midi2;
		        par = mainprogram->beatthres;
		        mainprogram->beatthres->midistarttime = std::chrono::system_clock::now();
		        mainprogram->beatthres->midistarted = true;
		    }
		    if (but) {
                for (int i = 0; i < loopstation->elements.size(); i++) {
                    if (loopstation->elements[i]->recbut->value) {
                        loopstation->elements[i]->add_button_automationentry(but);
                    }
                }
            }
            if (par) {
                for (int i = 0; i < loopstation->elements.size(); i++) {
                    if (loopstation->elements[i]->recbut->value) {
                        loopstation->elements[i]->add_param_automationentry(par);
                    }
                }
                mainprogram->uniformCache->setFloat(par->shadervar.c_str(), par->value);
            }
		}
        handle_midi(lvec[j]->masks, deck, midi0, midi1, midi2, midiport);
	    for (int m = 0; m < 2; m++)
	    {
	        for (auto eff: lvec[j]->effects[m])
	        {
	            handle_midi(eff->masks, deck, midi0, midi1, midi2, midiport);
	        }
	    }
	}
}

static bool midi_is_cc(int midi0) {
    return midi0 >= 176 && midi0 < 192;
}

static bool midi_is_trigger(int midi0) {
    // note-on and program change: momentary triggers for buttons
    return (midi0 >= 144 && midi0 < 160) || (midi0 >= 192 && midi0 < 208);
}

void midi_callback( double deltatime, std::vector< unsigned char > *message, void *userData )
{
    // Lightweight callback: just queue the message for main-thread processing
    // userData is the port name owned by the port's PrefItem, it outlives the RtMidiIn (see open_midi_port())
    if (!userData || message->empty()) return;
    int status = (int)message->at(0);
    if (status >= 0xF8) {
        // real time messages: clock, start, continue, stop (see open_midi_port(), which lets them through)
        if (mainprogram && mainprogram->midiclockin && mainprogram->midiclock &&
            (mainprogram->midiclockinport.empty() || mainprogram->midiclockinport == *(std::string*)userData)) {
            mainprogram->midiclock->on_message(message->data(), message->size());
        }
        return;
    }
    if (status == 0xF1 || status == 0xF0) {
        // MIDI timecode: quarter frame, or a SysEx full frame message (a locate); from any MIDI device that is on
        if (mainprogram && mainprogram->timecode) mainprogram->timecode->on_midi(*(std::string*)userData, message->data(), message->size());
        return;
    }
    if (status < 0x80 || status >= 0xF0) return;  // only channel voice messages
    int type = status & 0xF0;
    Program::MidiQueueMessage msg;
    if (type == 0xC0) {
        // program change has no value byte: treat it as a momentary trigger
        if (message->size() < 2) return;
        msg.midi0 = status;
        msg.midi1 = (int)message->at(1);
        msg.midi2 = 127;
    }
    else if (type == 0xD0) {
        return;  // channel pressure: not used
    }
    else {
        if (message->size() < 3) return;
        msg.midi0 = status;
        msg.midi1 = (int)message->at(1);
        msg.midi2 = (int)message->at(2);
        if (type == 0x80) {
            // note-off: normalise to note-on with velocity 0, which is what the rest of the code handles
            msg.midi0 = 0x90 | (status & 0x0F);
            msg.midi2 = 0;
        }
    }
    msg.midiport = *(std::string*)userData;
    {
        std::lock_guard<std::mutex> lock(mainprogram->midiQueueMutex);
        mainprogram->midiQueue.push_back(msg);
    }
}

static bool midi_cc_is_button(int midi0, int midi1, const std::string &midiport) {
    // CC controls that drive buttons must not be coalesced or dead-zone filtered:
    // controllers send press/release (127/0) within one frame, or the same value on every press
    for (bool comp : {false, true}) {
        registered_midi *rm = mainmix->find_midi_registration(comp, midi0, midi1, midiport);
        if (rm && !rm->buts.empty()) return true;
    }
    for (LayMidi *lm : {laymidiA, laymidiB, laymidiC, laymidiD}) {
        if (!lm) continue;
        for (MidiElement *elem : {lm->play, lm->backw, lm->genplay, lm->genbackw, lm->pausestop, lm->bounce, lm->frforw, lm->frbackw,
                                  lm->stop, lm->loop, lm->scratchtouch, lm->speedzero, lm->setcue, lm->tocue}) {
            if (elem->midi0 == midi0 && elem->midi1 == midi1 && elem->midiport == midiport) return true;
        }
    }
    return false;
}

void midi_set();

void process_midi_queue() {
    // Drain the queue
    std::vector<Program::MidiQueueMessage> messages;
    {
        std::lock_guard<std::mutex> lock(mainprogram->midiQueueMutex);
        messages.swap(mainprogram->midiQueue);
    }
    if (messages.empty()) return;

    // Deduplicate continuous CC messages (176-191): keep only the latest value per (midi0, midi1, port)
    std::map<std::tuple<int,int,std::string>, size_t> ccLatestIdx;
    std::vector<bool> skip(messages.size(), false);
    std::vector<bool> ccbutton(messages.size(), false);
    for (size_t i = 0; i < messages.size(); i++) {
        if (midi_is_cc(messages[i].midi0)) {
            ccbutton[i] = midi_cc_is_button(messages[i].midi0, messages[i].midi1, messages[i].midiport);
            if (ccbutton[i]) continue;
            auto key = std::make_tuple(messages[i].midi0, messages[i].midi1, messages[i].midiport);
            auto it = ccLatestIdx.find(key);
            if (it != ccLatestIdx.end()) {
                skip[it->second] = true;  // mark older CC message for skip
            }
            ccLatestIdx[key] = i;
        }
    }

    // Process each non-skipped message, with dead-zone filtering for CC
    for (size_t i = 0; i < messages.size(); i++) {
        if (skip[i]) continue;
        auto& msg = messages[i];

        // Dead-zone filter: skip CC messages where value barely changed (noisy sliders)
        if (midi_is_cc(msg.midi0) && !ccbutton[i]) {
            auto key = std::make_tuple(msg.midi0, msg.midi1, msg.midiport);
            auto it = mainprogram->midiCCLastValue.find(key);
            if (it != mainprogram->midiCCLastValue.end()) {
                float diff = msg.midi2 - it->second;
                if (diff < 0) diff = -diff;
                if (diff < mainprogram->midiCCDeadZone) {
                    continue;  // value hasn't changed enough, skip
                }
            }
            mainprogram->midiCCLastValue[key] = msg.midi2;
        }

        process_midi_message(msg.midi0, msg.midi1, msg.midi2, msg.midiport);
        // apply the param/button change of this message right away: mainmix->midiparam, midibutton
        // and midi2 hold only one pending change, a next message would overwrite it
        midi_set();
    }
}

void process_midi_message(int midi0, int midi1, float midi2, std::string midiport)
{
    // MIDI message processing (runs on main thread)

    // swallow the release (value 0) directly following the message a control was just learned with,
    // any other message ends that
    bool swallow = (midi0 == mainmix->prevmidi0 && midi1 == mainmix->prevmidi1 && midi2 == 0);
    mainmix->prevmidi0 = -1;
    mainmix->prevmidi1 = -1;
    if (swallow) return;

 	if (mainprogram->waitmidi == 0 && mainprogram->tmlearn) {
    	mainprogram->stt = std::chrono::steady_clock::now();
    	mainprogram->savedmessage = {(unsigned char)midi0, (unsigned char)midi1, (unsigned char)(int)midi2};
    	mainprogram->savedmidiport = midiport;
    	mainprogram->waitmidi = 1;
    	return;
    }
    if (mainprogram->waitmidi == 1) {
     	mainprogram->savedmessage = {(unsigned char)midi0, (unsigned char)midi1, (unsigned char)(int)midi2};
    	mainprogram->savedmidiport = midiport;
   		return;
   	}
  	
  	if (mainprogram->midipresets) {
  	    if (mainprogram->configcatmidi == 0) {
            // when learning MIDI setup for assignment to general MIDI layer controls:
            LayMidi *lm = nullptr;
            if (mainprogram->midipresetsset == 0) lm = laymidiA;
            else if (mainprogram->midipresetsset == 1) lm = laymidiB;
            else if (mainprogram->midipresetsset == 2) lm = laymidiC;
            else if (mainprogram->midipresetsset == 3) lm = laymidiD;
            if (!lm) return;
            bool bupm = mainprogram->prevmodus;
            auto learn_elem = [&](MidiElement *elem) {
                // forget the control the element had before, then register the new one for both comp modes
                elem->unregister_midi();
                elem->midi0 = midi0;
                elem->midi1 = midi1;
                elem->midiport = midiport;
                mainprogram->prevmodus = true;
                elem->register_midi();
                mainprogram->prevmodus = false;
                elem->register_midi();
                mainprogram->tmlearn = TM_NONE;
            };
            switch (mainprogram->tmlearn) {
                case TM_NONE:
                    // nothing being learned
                    // set tmchoice to the particular control, when its MIDI assignment is triggered
                    if (lm->genplay->midi0 == midi0 && lm->genplay->midi1 == midi1 &&
                        lm->genplay->midiport == midiport)
                        mainprogram->tmchoice = TM_PLAY;
                    else if (lm->genbackw->midi0 == midi0 && lm->genbackw->midi1 == midi1 &&
                             lm->genbackw->midiport == midiport)
                        mainprogram->tmchoice = TM_BACKW;
                    else if (lm->play->midi0 == midi0 && lm->play->midi1 == midi1 &&
                        lm->play->midiport == midiport)
                        mainprogram->tmchoice = TM_PLAY;
                    else if (lm->backw->midi0 == midi0 && lm->backw->midi1 == midi1 &&
                             lm->backw->midiport == midiport)
                        mainprogram->tmchoice = TM_BACKW;
                    else if (lm->bounce->midi0 == midi0 && lm->bounce->midi1 == midi1 &&
                             lm->bounce->midiport == midiport)
                        mainprogram->tmchoice = TM_BOUNCE;
                    else if (lm->frforw->midi0 == midi0 && lm->frforw->midi1 == midi1 &&
                             lm->frforw->midiport == midiport)
                        mainprogram->tmchoice = TM_FRFORW;
                    else if (lm->frbackw->midi0 == midi0 && lm->frbackw->midi1 == midi1 &&
                             lm->frbackw->midiport == midiport)
                        mainprogram->tmchoice = TM_FRBACKW;
                    else if (lm->stop->midi0 == midi0 && lm->stop->midi1 == midi1 &&
                             lm->stop->midiport == midiport)
                        mainprogram->tmchoice = TM_STOP;
                    else if (lm->loop->midi0 == midi0 && lm->loop->midi1 == midi1 &&
                             lm->loop->midiport == midiport)
                        mainprogram->tmchoice = TM_LOOP;
                    else if (lm->speed->midi0 == midi0 && lm->speed->midi1 == midi1 &&
                             lm->speed->midiport == midiport)
                        mainprogram->tmchoice = TM_SPEED;
                    else if (lm->speedzero->midi0 == midi0 && lm->speedzero->midi1 == midi1 &&
                             lm->speedzero->midiport == midiport)
                        mainprogram->tmchoice = TM_SPEEDZERO;
                    else if (lm->opacity->midi0 == midi0 && lm->opacity->midi1 == midi1 &&
                             lm->opacity->midiport == midiport)
                        mainprogram->tmchoice = TM_OPACITY;
                    else if (lm->scratchtouch->midi0 == midi0 && lm->scratchtouch->midi1 == midi1 &&
                             lm->scratchtouch->midiport == midiport)
                        mainprogram->tmchoice = TM_FREEZE;
                    else if (lm->scratch1->midi0 == midi0 && lm->scratch1->midi1 == midi1 &&
                             lm->scratch1->midiport == midiport)
                        mainprogram->tmchoice = TM_SCRATCH1;
                    else if (lm->scratch2->midi0 == midi0 && lm->scratch2->midi1 == midi1 &&
                             lm->scratch2->midiport == midiport)
                        mainprogram->tmchoice = TM_SCRATCH2;
                    else if (lm->crossfade->midi0 == midi0 && lm->crossfade->midi1 == midi1 &&
                             lm->crossfade->midiport == midiport)
                        mainprogram->tmchoice = TM_CROSS;
                    else if (lm->beatthres->midi0 == midi0 && lm->beatthres->midi1 == midi1 &&
                            lm->beatthres->midiport == midiport)
                        mainprogram->tmchoice = TM_BEATTHRES;
                    else mainprogram->tmchoice = TM_NONE;
                    return;
                    break;
                // all the following learn MIDI parameters for a certain control
                // they are registered for both comp modes
                case TM_PLAY:
                    learn_elem(lm->genplay);
                    break;
                case TM_BACKW:
                    learn_elem(lm->genbackw);
                    break;
                case TM_BOUNCE:
                    learn_elem(lm->bounce);
                    break;
                case TM_FRFORW:
                    learn_elem(lm->frforw);
                    break;
                case TM_FRBACKW:
                    learn_elem(lm->frbackw);
                    break;
                case TM_STOP:
                    learn_elem(lm->stop);
                    break;
                case TM_LOOP:
                    learn_elem(lm->loop);
                    break;
                case TM_SPEED:
                    if (midi_is_trigger(midi0)) return;
                    learn_elem(lm->speed);
                    break;
                case TM_SPEEDZERO:
                    if (midi_is_cc(midi0)) return;
                    learn_elem(lm->speedzero);
                    break;
                case TM_OPACITY:
                    learn_elem(lm->opacity);
                    break;
                case TM_CROSS:
                    learn_elem(lm->crossfade);
                    break;
                case TM_BEATTHRES:
                    learn_elem(lm->beatthres);
                    break;
                case TM_FREEZE:
                    learn_elem(lm->scratchtouch);
                    break;
                case TM_SCRATCH1:
                    if (midi_is_trigger(midi0)) return;
                    learn_elem(lm->scratch1);
                    break;
                case TM_SCRATCH2:
                    if (midi_is_trigger(midi0)) {
                        mainprogram->scratch2phase = 1;
                        return;
                    }
                    if (mainprogram->scratch2phase == 1) {
                        learn_elem(lm->scratch2);
                        mainprogram->scratch2phase = 0;
                    }
                    break;
                default:
                    break;
            }
            mainprogram->prevmodus = bupm;
            return;
        }
	}
	
	
  	if (mainmix->learn) {
        // learn MIDI controls for certain parameters
  		if ((midi0 >= 176 && midi0 < 192) && mainmix->learnparam && mainmix->learnparam->sliding) {
            if (mainmix->learnparam->name == "shiftx" && (midi2 == 0.0f || midi2 == 127.0f)) return;
            if (mainmix->learnparam->name == "wipex" && (midi2 == 0.0f || midi2 == 127.0f)) return;
            if (mainmix->learnparam->name == "shifty" || mainmix->learnparam->name == "wipey") {
                for (int m = 0; m < 2; m++) {
                    // m is the performance/preview mode
                    // learn both x and y for wipe position parameters
                    if (mainmix->learnparam == mainmix->wipey[0]) {
                        if ((mainmix->wipex[0]->midi[1] == midi1 && mainmix->wipex[0]->midiport == midiport) ||
                            midi2 == 0.0f || midi2 == 127.0f) {
                            return;
                        }
                        mainmix->learnparam = mainmix->wipey[0];
                        mainmix->learn = true;
                        break;
                    }
                    if (mainmix->learnparam == mainmix->wipey[1]) {
                        if ((mainmix->wipex[1]->midi[1] == midi1 && mainmix->wipex[1]->midiport == midiport) ||
                            midi2 == 0.0f || midi2 == 127.0f) {
                            return;
                        }
                        mainmix->learnparam = mainmix->wipey[1];
                        mainmix->learn = true;
                        break;
                    }
                    // learn both x and y for shift position parameters of layers
                    bool comp =!mainprogram->prevmodus;
                    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][m] ? mainmix->editedmask[comp][m]->masks : choose_layers(m);
                    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][m] ? mainmix->editedmaskeff[comp][m]->masks : lvecpre;
                    for (int i = 0; i < lvec.size(); i++) {
                        if (mainmix->learnparam == lvec[i]->shifty) {
                            if ((lvec[i]->shiftx->midi[1] == midi1 && lvec[i]->shiftx->midiport == midiport) ||
                                midi2 == 0.0f || midi2 == 127.0f) {
                                return;
                            }
                            mainmix->learnparam = lvec[i]->shifty;
                            mainmix->learn = true;
                        }
                        if (mainmix->learnparam == lvec[i]->blendnode->wipey) {
                            if ((lvec[i]->blendnode->wipex->midi[1] == midi1 && lvec[i]->blendnode->wipex->midiport == midiport) ||
                                midi2 == 0.0f || midi2 == 127.0f) {
                                return;
                            }
                            mainmix->learnparam = lvec[i]->blendnode->wipey;
                            mainmix->learn = true;
                        }
                    }
                }
            }
  		    mainmix->learn = false;
            // forget the control the param had before
            mainmix->learnparam->unregister_midi();
			mainmix->learnparam->midi[0] = midi0;
			mainmix->learnparam->midi[1] = midi1;
			mainmix->learnparam->midiport = midiport;
			if (mainmix->learndouble) {
                // learn for both comp modes: preview and performance
			    bool bupm = mainprogram->prevmodus;
                mainprogram->prevmodus = true;
                mainmix->learnparam->register_midi();
                mainprogram->prevmodus = false;
                mainmix->learnparam->register_midi();
                mainprogram->prevmodus = bupm;
                mainmix->learndouble = false;
			}
            else mainmix->learnparam->register_midi();

            if (!mainmix->learnparam->node) {
                // make a MidiNode for the parameter: preparing for later
                mainmix->learnparam->node = new MidiNode;
                mainmix->learnparam->node->param = mainmix->learnparam;
                mainprogram->nodesmain->currpage->nodes.push_back(mainmix->learnparam->node);
                if (mainmix->learnparam->effect) {
                    // and connect it to its effect when there is one
                    mainprogram->nodesmain->currpage->connect_in2(mainmix->learnparam->node, mainmix->learnparam->effect->node);
                }
            }

            if (mainmix->learnparam->name == "shiftx" || mainmix->learnparam->name == "wipex") {
                // advance to learning the y parameter of layer/output wipe and shift positions
                for (int m = 0; m < 2; m++) {
                    // output wipe
                    if (mainmix->learnparam == mainmix->wipex[0]) {
                        mainmix->learnparam = mainmix->wipey[0];
                        mainmix->learn = true;
                        break;
                    }
                    if (mainmix->learnparam == mainmix->wipex[1]) {
                        mainmix->learnparam = mainmix->wipey[1];
                        mainmix->learn = true;
                        break;
                    }
                    bool comp =!mainprogram->prevmodus;
                    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][m] ? mainmix->editedmask[comp][m]->masks : choose_layers(m);
                    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][m] ? mainmix->editedmaskeff[comp][m]->masks : lvecpre;
                    for (int i = 0; i < lvec.size(); i++) {
                        if (mainmix->learnparam == lvec[i]->shiftx) {
                            mainmix->learnparam = lvec[i]->shifty;
                            mainmix->learn = true;
                        }
                        // layer wipe
                        if (mainmix->learnparam == lvec[i]->blendnode->wipex) {
                            mainmix->learnparam = lvec[i]->blendnode->wipey;
                            mainmix->learn = true;
                        }
                    }
                }
            }
		}
  		else if (mainmix->learnbutton && (midi_is_cc(midi0) || (midi_is_trigger(midi0) && midi2 != 0))) {
            // learn MIDI controls for buttons: CC, note-on or program change
            // forget the control the button had before
            mainmix->learnbutton->unregister_midi();
            mainmix->learnbutton->midi[0] = midi0;
            mainmix->learnbutton->midi[1] = midi1;
            mainmix->learnbutton->midiport = midiport;
            if (mainmix->learndouble) {
                bool bupm = mainprogram->prevmodus;
                mainprogram->prevmodus = true;
                mainmix->learnbutton->register_midi();
                mainprogram->prevmodus = false;
                mainmix->learnbutton->register_midi();
                mainprogram->prevmodus = bupm;
                mainmix->learndouble = false;
            }
            else mainmix->learnbutton->register_midi();
            mainmix->learn = false;
        }

/* 			mainmix->learnbutton->node = new MidiNode;
			mainmix->learnbutton->node->button = mainmix->learnbutton;
			mainprogram->nodesmain->currpage->nodes.push_back(mainmix->learnbutton->node);
			if (mainmix->learnbutton->effect) {
				mainprogram->nodesmain->currpage->connect_in2(mainmix->learnbutton->node, mainmix->learnbutton->effect->node);
			}
reminder: IMPLEMENT someday in node view */
        /* 			mainmix->learnparam->node = new MidiNode;
        mainmix->learnparam->node->param = mainmix->learnparam;
        mainprogram->nodesmain->currpage->nodes.push_back(mainmix->learnparam->node);
        if (mainmix->learnparam->effect) {
            mainprogram->nodesmain->currpage->connect_in2(mainmix->learnparam->node, mainmix->learnparam->effect->node);
        }\
        */

        mainmix->prevmidi0 = midi0;
        mainmix->prevmidi1 = midi1;

		return;
  	}
  	
  	
  	if (midi_is_cc(midi0) || midi_is_trigger(midi0)) {
        // learnMIDI controls for loopstation buttons
        // find() instead of operator[]: don't grow the registrations map with every incoming message
        registered_midi *rm = mainmix->find_midi_registration(!mainprogram->prevmodus, midi0, midi1, midiport);
        // copies: a control can drive several buttons and params
        std::vector<Button*> buts;
        std::vector<Param*> pars;
        if (rm) {
            buts = rm->buts;
            pars = rm->pars;
        }
        int nsame = std::min(8, (int)loopstation->elements.size() - loopstation->scrpos);

        // learn MIDI controls for sending shelf elements to the mix
        std::vector<Button*> launched;
        for (int m = 0; m < 2; m++) {
            for (int i = 0; i < 16; i++) {
                Button *but = mainprogram->shelves[m][0]->buttons[i];
                if (midi0 == but->midi[0] && midi1 == but->midi[1] && midi2 != 0 && midiport == but->midiport) {
                    if (mainprogram->shelves[m][mainmix->currbank[m]]->elements[i]->path != "") {
                        launched.push_back(but);
                        if (std::find(mainmix->midishelfbuttons.begin(), mainmix->midishelfbuttons.end(), but) == mainmix->midishelfbuttons.end()) {
                            mainmix->midishelfbuttons.push_back(but);
                        }
                        but->midistarttime = std::chrono::system_clock::now();
                    }
                }
            }
        }
        if (!launched.empty()) {
            mainmix->midi2 = midi2;
        }

        std::vector<Button*> butsdone;
        for (Button *but : buts) {
            if (midi2 != 0 && std::find(launched.begin(), launched.end(), but) == launched.end()) {
                if (mainprogram->sameeight) {
                    for (int i = 0; i < nsame; i++) {
                        if (but == loopstation->elements[i]->recbut) {
                            but = loopstation->elements[i + loopstation->scrpos]->recbut;
                            break;
                        }
                        if (but == loopstation->elements[i]->loopbut) {
                            but = loopstation->elements[i + loopstation->scrpos]->loopbut;
                            break;
                        }
                        if (but == loopstation->elements[i]->playbut) {
                            but = loopstation->elements[i + loopstation->scrpos]->playbut;
                            break;
                        }
                    }
                }
                // (two assignments can lead to the same loopstation button: don't toggle it twice)
                if (std::find(butsdone.begin(), butsdone.end(), but) != butsdone.end()) continue;
                butsdone.push_back(but);
                mainmix->midi2 = midi2;
                mainmix->midibutton = but;
                but->midistarttime = std::chrono::system_clock::now();
                midi_set();
            }
        }

        std::vector<Param*> parsdone;
        for (Param *par : pars) {
            // set loopstation speed parameter
            if (mainprogram->sameeight) {
                for (int i = 0; i < nsame; i++) {
                    if (par == loopstation->elements[i]->speed) {
                        par = loopstation->elements[i + loopstation->scrpos]->speed;
                        break;
                    }
                }
            }
            if (std::find(parsdone.begin(), parsdone.end(), par) != parsdone.end()) continue;
            parsdone.push_back(par);
            // set midiparam, handled in midi_set()
            mainmix->midi2 = midi2;
            mainmix->midiparam = par;
            par->midistarttime = std::chrono::system_clock::now();
            par->midistarted = true;
            midi_set();
        }
	}




	LayMidi *lm = nullptr;
    // handling general MIDI
    std::vector<Layer*> &lvec0 = choose_layers(0);
	handle_midi(lvec0, 0, midi0, midi1, midi2, midiport);
    std::vector<Layer*> &lvec1 = choose_layers(1);
    handle_midi(lvec1, 1, midi0, midi1, midi2, midiport);
}






Shelf::Shelf(bool side) {
    // make a new shelf with 16 elements and respective overlayed button control elements
	this->side = side;
	for (int i = 0; i < 16; i++) {
 		this->buttons.push_back(new Button(false));
		this->elements.push_back(new ShelfElement(side, i, this->buttons.back()));
	    this->elements.back()->pos = i;
	}
    std::vector<std::string> vec;
    mainprogram->shelfjpegpaths[this] = false;
}

ShelfElement::ShelfElement(bool side, int pos, Button *but) {
    // make a new shelf element with its textures, buttons and boxes
	float boxwidth = 0.1f;
	this->path = "";
	this->type = ELEM_FILE;
	glGenTextures(1, &this->tex);
	glBindTexture(GL_TEXTURE_2D, this->tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
	glGenTextures(1, &this->oldtex);
	glBindTexture(GL_TEXTURE_2D, this->oldtex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);

	this->button = but;
	this->button->toggle = false;
	Boxx* box = this->button->box;
	box->vtxcoords->x1 = -1.0f + (pos % 4) * boxwidth + (2.0f - boxwidth * 4) * side;
	box->vtxcoords->h = boxwidth * (glob->w / glob->h) / (1920.0f / 1080.0f);
	box->vtxcoords->y1 = -1.0f + (int)(3 - (pos / 4)) * box->vtxcoords->h;
	box->vtxcoords->w = boxwidth;
	box->upvtxtoscr();
	box->tooltiptitle = "Video launch shelf";
	box->tooltip = "Shelf containing up to 16 videos/layerfiles/decks/mixes for quick and easy video launching.  Left drag'n'drop to/from other areas.  Doubleclick left loads the shelf element contents into all selected layers/decks. Mousewheel allows walking through the file to allow previewing it. Rightclick launches shelf menu. ";

    this->sbox = new Boxx;
	this->sbox->vtxcoords->x1 = box->vtxcoords->x1;
	this->sbox->vtxcoords->y1 = box->vtxcoords->y1 + 0.05f + 0.009f;
	this->sbox->vtxcoords->w = 0.0075f;
	this->sbox->vtxcoords->h = 0.018f;
	this->sbox->upvtxtoscr();
	this->sbox->tooltiptitle = "Restart when triggered";
	this->sbox->tooltip = "When this video is put in the mix, either through MIDI or dragging, the video will restart from the beginning. ";
	this->pbox = new Boxx;
	this->pbox->vtxcoords->x1 = box->vtxcoords->x1;
	this->pbox->vtxcoords->y1 = box->vtxcoords->y1 + 0.05f - 0.009f;
	this->pbox->vtxcoords->w = 0.0075f;
	this->pbox->vtxcoords->h = 0.018f;
	this->pbox->upvtxtoscr();
	this->pbox->tooltiptitle = "Continue when triggered";
	this->pbox->tooltip = "When this video is put in the mix, either through MIDI or dragging, the video will continue from where it was last stopped . ";
	this->cbox = new Boxx;
	this->cbox->vtxcoords->x1 = box->vtxcoords->x1;
	this->cbox->vtxcoords->y1 = box->vtxcoords->y1 + 0.05f - 0.027f;
	this->cbox->vtxcoords->w = 0.0075f;
	this->cbox->vtxcoords->h = 0.018f;
	this->cbox->upvtxtoscr();
	this->cbox->tooltiptitle = "Catch up when triggered";
	this->cbox->tooltip = "When this video is put in the mix, either through MIDI or dragging, the video will continue from where it would have been if it had been virtually continuously playing . ";
}


void set_glstructures() {

    // set up the main program GL structures, used everywhere

	// quad color and tex-index lookup for box shader
	glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &mainprogram->maxtexes);
#ifdef USE_GLES
	// Metal ANGLE doesn't support GL_EXT_texture_buffer — use sampler2D textures instead
	glGenTextures(1, &mainprogram->bdcoltex);
	glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
	glBindTexture(GL_TEXTURE_2D, mainprogram->bdcoltex);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, MAX_BATCH_QUADS, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
	glGenTextures(1, &mainprogram->bdtextex);
	glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
	glBindTexture(GL_TEXTURE_2D, mainprogram->bdtextex);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8UI, MAX_BATCH_QUADS, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
#else
	// Desktop: TBO for color and tex-index lookup
	glGenBuffers(1, &mainprogram->boxcoltbo);
	glBindBuffer(GL_TEXTURE_BUFFER, mainprogram->boxcoltbo);
	glBufferData(GL_TEXTURE_BUFFER, MAX_BATCH_QUADS * 4, nullptr, GL_DYNAMIC_DRAW);
	glGenBuffers(1, &mainprogram->boxtextbo);
	glBindBuffer(GL_TEXTURE_BUFFER, mainprogram->boxtextbo);
	glBufferData(GL_TEXTURE_BUFFER, MAX_BATCH_QUADS, nullptr, GL_DYNAMIC_DRAW);
	mainprogram->uniformCache->setSampler("boxcolSampler", mainprogram->maxtexes - 2);
	glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
	glGenTextures(1, &mainprogram->bdcoltex);
	glBindTexture(GL_TEXTURE_BUFFER, mainprogram->bdcoltex);
	glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA8, mainprogram->boxcoltbo);
	glBindTexture(GL_TEXTURE_BUFFER, 0);
	mainprogram->uniformCache->setSampler("boxtexSampler", mainprogram->maxtexes - 1);
	glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
	glGenTextures(1, &mainprogram->bdtextex);
	glBindTexture(GL_TEXTURE_BUFFER, mainprogram->bdtextex);
	glTexBuffer(GL_TEXTURE_BUFFER, GL_R8UI, mainprogram->boxtextbo);
	glBindTexture(GL_TEXTURE_BUFFER, 0);
#endif


	glGenTextures(1, &mainprogram->fbotex[0]); //comp = false
    glGenTextures(1, &mainprogram->fbotex[1]);
   	glGenTextures(1, &mainprogram->fbotex[2]); //comp = true
    glGenTextures(1, &mainprogram->fbotex[3]);
    glBindTexture(GL_TEXTURE_2D, mainprogram->fbotex[0]);
	glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[0], mainprogram->oh[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glBindTexture(GL_TEXTURE_2D, mainprogram->fbotex[1]);
	glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[0], mainprogram->oh[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glBindTexture(GL_TEXTURE_2D, mainprogram->fbotex[2]);
	glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[1], mainprogram->oh[1]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glBindTexture(GL_TEXTURE_2D, mainprogram->fbotex[3]);
	glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[1], mainprogram->oh[1]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);

	glGenFramebuffers(1, &mainprogram->frbuf[0]);
	glGenFramebuffers(1, &mainprogram->frbuf[1]);
	glGenFramebuffers(1, &mainprogram->frbuf[2]);
	glGenFramebuffers(1, &mainprogram->frbuf[3]);
	glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[0]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->fbotex[0], 0);
	glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[1]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->fbotex[1], 0);
	glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[2]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->fbotex[2], 0);
	glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[3]);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->fbotex[3], 0);


	GLfloat vcoords[8];
	GLfloat *p = vcoords;
	*p++ = -1.0f; *p++ = -1.0f;
	*p++ = -1.0f; *p++ = 1.0f;
	*p++ = 1.0f; *p++ = -1.0f;
	*p++ = 1.0f; *p++ = 1.0f;

	GLfloat tcoords[] = {0.0f, 0.0f,
						0.0f, 1.0f,
						1.0f, 0.0f,
						1.0f, 1.0f};
					
	GLuint vbuf;	
    glGenBuffers(1, &vbuf);
	glBindBuffer(GL_ARRAY_BUFFER, vbuf);
    glBufferData(GL_ARRAY_BUFFER, 32, vcoords, GL_DYNAMIC_DRAW);
	GLuint tbuf;
    glGenBuffers(1, &tbuf);
	glBindBuffer(GL_ARRAY_BUFFER, tbuf);
    glBufferData(GL_ARRAY_BUFFER, 32, tcoords, GL_DYNAMIC_DRAW);
	glGenVertexArrays(1, &mainprogram->fbovao);
	glBindVertexArray(mainprogram->fbovao);
	glBindBuffer(GL_ARRAY_BUFFER, vbuf);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
	glBindBuffer(GL_ARRAY_BUFFER, tbuf);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
	
	
	// record buffer
    glGenBuffers(1, &mainmix->ioBuf);

	glGenTextures(1, &binsmain->binelpreviewtex);
	glBindTexture(GL_TEXTURE_2D, binsmain->binelpreviewtex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);

	GLfloat tcoords2[8];
	p = tcoords2;
	*p++ = 0.0f; *p++ = 1.0f;
	*p++ = 1.0f; *p++ = 1.0f;
	*p++ = 0.0f; *p++ = 0.0f;
	*p++ = 1.0f; *p++ = 0.0f;

    glGenBuffers(1, &mainprogram->boxvbuf);
    glGenBuffers(1, &mainprogram->boxtbuf);
    glGenVertexArrays(1, &mainprogram->boxvao);
    glBindVertexArray(mainprogram->boxvao);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->boxvbuf);
    glBufferData(GL_ARRAY_BUFFER, 48, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->boxtbuf);
    glBufferData(GL_ARRAY_BUFFER, 32, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);

    SDL_GL_MakeCurrent(mainprogram->requesterwindow, glc);
    glGenBuffers(1, &mainprogram->quboxvbuf);
    glGenBuffers(1, &mainprogram->quboxtbuf);
    glGenVertexArrays(1, &mainprogram->quboxvao);
    glBindVertexArray(mainprogram->quboxvao);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->quboxvbuf);
    glBufferData(GL_ARRAY_BUFFER, 48, vcoords, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->quboxtbuf);
    glBufferData(GL_ARRAY_BUFFER, 32, tcoords2, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
    SDL_GL_MakeCurrent(mainprogram->prefwindow, glc);
    glGenBuffers(1, &mainprogram->prboxvbuf);
    glGenBuffers(1, &mainprogram->prboxtbuf);
    glGenVertexArrays(1, &mainprogram->prboxvao);
    glBindVertexArray(mainprogram->prboxvao);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->prboxvbuf);
    glBufferData(GL_ARRAY_BUFFER, 48, vcoords, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->prboxtbuf);
    glBufferData(GL_ARRAY_BUFFER, 32, tcoords2, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
 	SDL_GL_MakeCurrent(mainprogram->config_midipresetswindow, glc);
	glGenBuffers(1, &mainprogram->tmboxvbuf);
	glGenBuffers(1, &mainprogram->tmboxtbuf);
	glGenVertexArrays(1, &mainprogram->tmboxvao);
	glBindVertexArray(mainprogram->tmboxvao);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->tmboxvbuf);
	glBufferData(GL_ARRAY_BUFFER, 48, vcoords, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->tmboxtbuf);
	glBufferData(GL_ARRAY_BUFFER, 32, tcoords2, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);

    SDL_GL_MakeCurrent(mainprogram->splashwindow, glc);
    glGenBuffers(1, &mainprogram->splboxvbuf);
    glGenBuffers(1, &mainprogram->splboxtbuf);
    glGenVertexArrays(1, &mainprogram->splboxvao);
    glBindVertexArray(mainprogram->splboxvao);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->splboxvbuf);
    glBufferData(GL_ARRAY_BUFFER, 48, vcoords, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, mainprogram->splboxtbuf);
    glBufferData(GL_ARRAY_BUFFER, 32, tcoords2, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);

    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
	mainprogram->bvao = mainprogram->boxvao;
	mainprogram->bvbuf = mainprogram->boxvbuf;
	mainprogram->btbuf = mainprogram->boxtbuf;

	glGenVertexArrays(1, &mainprogram->texvao);
	glBindVertexArray(mainprogram->texvao);
	glGenBuffers(1, &mainprogram->rtvbo);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->rtvbo);
#ifdef USE_GLES
	glBufferData(GL_ARRAY_BUFFER, 48, nullptr, GL_DYNAMIC_DRAW);
#else
	glBufferStorage(GL_ARRAY_BUFFER, 48, nullptr, GL_DYNAMIC_STORAGE_BIT);
#endif
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
	glGenBuffers(1, &mainprogram->rttbo);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->rttbo);
#ifdef USE_GLES
	glBufferData(GL_ARRAY_BUFFER, 32, nullptr, GL_DYNAMIC_DRAW);
#else
	glBufferStorage(GL_ARRAY_BUFFER, 32, nullptr, GL_DYNAMIC_STORAGE_BIT);
#endif
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);

	//set boxdata buffers
	glGenVertexArrays(1, &mainprogram->bdvao);
	glBindVertexArray(mainprogram->bdvao);
	glGenBuffers(1, &mainprogram->bdvbo);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdvbo);
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_QUADS * 4 * 3 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
	glGenBuffers(1, &mainprogram->bdtcbo);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdtcbo);
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_QUADS * 4 * 2 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
	// per-vertex (half width, half height, roundness, rounded-corner bitmask) of the quad the vertex belongs to
	glGenBuffers(1, &mainprogram->bdrdbo);
	glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdrdbo);
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_QUADS * 4 * 4 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 16, nullptr);

	glGenBuffers(1, &mainprogram->bdibo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mainprogram->bdibo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, MAX_BATCH_QUADS * 6 * sizeof(unsigned short), nullptr, GL_DYNAMIC_DRAW);

    glGenTextures(1, &mainmix->minitex);
    glBindTexture(GL_TEXTURE_2D, mainmix->minitex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 192, 108, 0, GL_BGRA_COMPAT, GL_UNSIGNED_BYTE, nullptr);
    //glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[0], mainprogram->oh[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    
    
    // gradient textures for ffgl parameter types red green blue visualisation
    glViewport(0, 0, 256, 32);
    mainprogram->uniformCache->setBool("redoption", true);
    glGenTextures(1, &mainprogram->redgradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->redgradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->redgradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->redgradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->redgradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, red, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, mainprogram->fbotex[0], glob->w, glob->h, false, false);  // initializes mainpogram->btbuf
    draw_direct(nullptr, red, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("redoption", false);

    mainprogram->uniformCache->setBool("greenoption", true);
    glGenTextures(1, &mainprogram->greengradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->greengradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->greengradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->greengradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->greengradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("greenoption", false);

    mainprogram->uniformCache->setBool("blueoption", true);
    glGenTextures(1, &mainprogram->bluegradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bluegradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->bluegradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->bluegradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->bluegradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("blueoption", false);

    mainprogram->uniformCache->setBool("hueoption", true);
    glGenTextures(1, &mainprogram->huegradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->huegradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->huegradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->huegradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->huegradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("hueoption", false);

    mainprogram->uniformCache->setBool("satoption", true);
    glGenTextures(1, &mainprogram->satgradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->satgradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->satgradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->satgradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->satgradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("satoption", false);

    mainprogram->uniformCache->setBool("brightoption", true);
    glGenTextures(1, &mainprogram->brightgradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->brightgradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->brightgradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->brightgradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->brightgradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("brightoption", false);

    mainprogram->uniformCache->setBool("alphaoption", true);
    glGenTextures(1, &mainprogram->alphagradienttex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->alphagradienttex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 32);
    glGenFramebuffers(1, &mainprogram->alphagradientfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->alphagradientfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->alphagradienttex, 0);
    glDrawBuffer_FBO();
    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, -1, glob->w, glob->h, false, false);
    mainprogram->uniformCache->setBool("alphaoption", false);
}


void register_line_draw(float* linec, float x1, float y1, float x2, float y2) {
	register_line_draw(linec, x1, y1, x2, y2, false);
}

void register_line_draw(float* linec, float x1, float y1, float x2, float y2, bool directdraw) {
	gui_line* line = new gui_line;
	line->linec[0] = linec[0];
	line->linec[1] = linec[1];
	line->linec[2] = linec[2];
	line->linec[3] = linec[3];
	line->x1 = x1;
	line->y1 = y1;
	line->x2 = x2;
	line->y2 = y2;
	GUI_Element* gelem = new GUI_Element;
	gelem->type = GUI_LINE;
	gelem->line = line;
	if (directdraw) {
        draw_line(gelem->line);
        delete gelem->line;
        delete gelem;
    }
	else if (binsmain->inbin) mainprogram->binguielems.push_back(gelem);   // (the floating window draws it itself)
	else mainprogram->guielems.push_back(gelem);
}

// The vertex buffer and VAO that draw_line() / draw_triangle() / draw_triangle_row() reuse, one set per GL context: VAOs
// are not shared between contexts, and the floating window's frame runs on the main thread (on the Mac) with a context of
// its own, so a per-thread cache would hand one window the VAO of the other.
struct CtxVertexCache {
    GLuint buf = 0, vao = 0;
    size_t capacity = 0;
};
static CtxVertexCache &ctx_vertex_cache(int which) {
    static thread_local std::unordered_map<void *, CtxVertexCache> caches[3];
    return caches[which][(void *) SDL_GL_GetCurrentContext()];
}

void draw_line(gui_line *line) {
	mainprogram->uniformCache->setBool("linetriangle", true);
	mainprogram->uniformCache->setFloat4v("color", line->linec);

    // GL_LINES + glLineWidth() isn't usable here: macOS's Core Profile only
    // guarantees width=1.0 (GL_ALIASED_LINE_WIDTH_RANGE is typically just
    // [1,1]), and wide-line rasterization isn't portable across GPUs/drivers
    // anyway. Build the line as a thin quad (triangle strip) instead, sized
    // in actual screen pixels so it comes out the same physical thickness
    // on any machine/resolution, then convert back to NDC.
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    float viewport_w = (float)vp[2];
    float viewport_h = (float)vp[3];

    float px1 = (line->x1 * 0.5f + 0.5f) * viewport_w;
    float py1 = (line->y1 * 0.5f + 0.5f) * viewport_h;
    float px2 = (line->x2 * 0.5f + 0.5f) * viewport_w;
    float py2 = (line->y2 * 0.5f + 0.5f) * viewport_h;

    float dx = px2 - px1;
    float dy = py2 - py1;
    float len = sqrtf(dx * dx + dy * dy);
    float dirx = 1.0f, diry = 0.0f;
    if (len > 0.00001f) {
        dirx = dx / len;
        diry = dy / len;
    }
    const float halfThicknessPixels = 1.0f;  // 1px each side -> 2px total
    float offx = -diry * halfThicknessPixels;
    float offy = dirx * halfThicknessPixels;

    // Triangle strip: (p1+off, p1-off, p2+off, p2-off) forms the quad
    // without a twist.
    float qx[4] = { px1 + offx, px1 - offx, px2 + offx, px2 - offx };
    float qy[4] = { py1 + offy, py1 - offy, py2 + offy, py2 - offy };

    GLfloat fvcoords[12];
    for (int i = 0; i < 4; i++) {
        fvcoords[i * 3 + 0] = (qx[i] / viewport_w) * 2.0f - 1.0f;
        fvcoords[i * 3 + 1] = (qy[i] / viewport_h) * 2.0f - 1.0f;
        fvcoords[i * 3 + 2] = 1.0f;
    }

    // Was gen/delete-ing a fresh GPU buffer+VAO on every single call (every
    // line, every frame) - under macOS's GL-over-Metal translation that's a
    // real Metal object alloc/free each time. One persistent buffer reused
    // via glBufferSubData does the same job for a fraction of the cost.
    CtxVertexCache &cvc = ctx_vertex_cache(0);
    GLuint &fvbuf = cvc.buf, &fvao = cvc.vao;
    if (fvbuf == 0) {
        glGenBuffers(1, &fvbuf);
        glGenVertexArrays(1, &fvao);
        glBindVertexArray(fvao);
        glBindBuffer(GL_ARRAY_BUFFER, fvbuf);
        glBufferData(GL_ARRAY_BUFFER, 48, nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    }
    glBindVertexArray(fvao);
    glBindBuffer(GL_ARRAY_BUFFER, fvbuf);
    glBufferSubData(GL_ARRAY_BUFFER, 0, 48, fvcoords);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	mainprogram->uniformCache->setBool("linetriangle", false);
}

// Bitmask of Program::roundnessverts (bit i = quad vertex i: 0 TL, 1 BL, 2 TR, 3 BR) as the float the shaders decode.
// Bit 4 (16) = hard edge: the shader cuts the rounded edge without alpha anti-aliasing (used for borders).
static float round_corner_mask(bool hardedge = false) {
    const bool *rv = mainprogram->roundnessverts;
    return (float)((rv[0] ? 1 : 0) | (rv[1] ? 2 : 0) | (rv[2] ? 4 : 0) | (rv[3] ? 8 : 0) |
                   ((hardedge || mainprogram->roundhardedge) ? 16 : 0));
}

void draw_direct(float* linec, float* areac, float x, float y, float wi, float he, float dx, float dy, float scale,
                 float opacity, int circle, GLuint tex, float smw, float smh, bool vertical, bool inverted, float scaley) {
    // Uniform variables no longer needed with UniformCache

	if (circle) {
		// Circle uniforms are handled inline

	}
	else if (tex != -1) {
		mainprogram->uniformCache->setBool("down", true);
	}
	else if (areac) {
		mainprogram->uniformCache->setBool("box", true);
	}

	if (linec) {
		mainprogram->uniformCache->setFloat4v("lcolor", linec);
        GLint m_viewport[4];
        glGetIntegerv(GL_VIEWPORT, m_viewport);
        // Cache viewport calculations
        float viewport_w = (float)(m_viewport[2] - m_viewport[0]);
        float viewport_h = (float)(m_viewport[3] - m_viewport[1]);
        mainprogram->uniformCache->setFloat("pixelw", 4.0f / (wi * viewport_w));
        mainprogram->uniformCache->setFloat("pixelh", 4.0f / (he * viewport_h));
	}
	else {
		mainprogram->uniformCache->setFloat("pixelw", 0.0f);
	}

	mainprogram->uniformCache->setFloat("opacity", opacity);

	if (areac) {
		float shx = -dx * 6.0f;
		float shy = -dy * 6.0f;
		GLfloat fvcoords2[12];
		if (!vertical) {
			fvcoords2[0] = x; fvcoords2[1] = y + he; fvcoords2[2] = 1.0;
			fvcoords2[3] = x; fvcoords2[4] = y; fvcoords2[5] = 1.0;
			fvcoords2[6] = x + wi; fvcoords2[7] = y + he; fvcoords2[8] = 1.0;
			fvcoords2[9] = x + wi; fvcoords2[10] = y; fvcoords2[11] = 1.0;
		}
		else {
			he /= 2.0f;
			wi *= 2.0f;
			fvcoords2[0] = x + he; fvcoords2[1] = y - wi; fvcoords2[2] = 1.0;
			fvcoords2[3] = x; fvcoords2[4] = y - wi; fvcoords2[5] = 1.0;
			fvcoords2[6] = x + he; fvcoords2[7] = y; fvcoords2[8] = 1.0;
			fvcoords2[9] = x; fvcoords2[10] = y; fvcoords2[11] = 1.0;
		}
		
		GLfloat tcoords[8];
        if (scale != 1.0f || scaley > 0.0f || dx != 0.0f || dy != 0.0f) {
            float sy_eff = (scaley > 0.0f) ? scaley : scale;
            float left   = 0.5f - scale  * 0.5f + shx;
            float right  = 0.5f + scale  * 0.5f + shx;
            float top    = 0.5f - sy_eff * 0.5f + shy;
            float bottom = 0.5f + sy_eff * 0.5f + shy;

            tcoords[0] = left;  tcoords[1] = top;
            tcoords[2] = left;  tcoords[3] = bottom;
            tcoords[4] = right; tcoords[5] = top;
            tcoords[6] = right; tcoords[7] = bottom;
        }
        else {
            tcoords[0] = 0.0f; tcoords[1] = 0.0f;
            tcoords[2] = 0.0f; tcoords[3] = 1.0f;
            tcoords[4] = 1.0f; tcoords[5] = 0.0f;
            tcoords[6] = 1.0f; tcoords[7] = 1.0f;
        }
        
        // Upload both buffers with reduced bind calls
        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bvbuf);
        glBufferSubData(GL_ARRAY_BUFFER, 0, 48, fvcoords2);
        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->btbuf);
        glBufferSubData(GL_ARRAY_BUFFER, 0, 32, tcoords);
        
        mainprogram->uniformCache->setFloat4v("color", areac);
		if (tex != -1) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, tex);
			mainprogram->uniformCache->setBool("box", false);
			mainprogram->uniformCache->setBool("down", true);
		}
		if (circle) {
			mainprogram->uniformCache->setBool("box", false);
			mainprogram->uniformCache->setInt("circle", circle);
			
			// Pre-calculate common circle values
			float half_wi = wi * 0.5f;
			float circle_center_x = x + half_wi;
			float circle_center_y = y + half_wi;
			float circle_radius = wi * 0.25f;
			
			if (mainprogram->insmall) {
				mainprogram->uniformCache->setFloat("circleradius", circle_radius * smh);
				mainprogram->uniformCache->setFloat("cirx", (circle_center_x * 0.5f + 0.5f) * smw);
				mainprogram->uniformCache->setFloat("ciry", (circle_center_y * 0.5f + 0.5f) * smh);
			}
			else {
				mainprogram->uniformCache->setFloat("circleradius", circle_radius * glob->h);
				mainprogram->uniformCache->setFloat("cirx", (circle_center_x * 0.5f + 0.5f) * glob->w);
				mainprogram->uniformCache->setFloat("ciry", (circle_center_y * 0.5f + 0.5f) * glob->h);
			}
		}
		glBindVertexArray(mainprogram->bvao);
		// rounded corners: attribute 2 is not enabled in bvao, so this constant (half width, half height,
		// roundness, corner mask) applies to all 4 vertices - the same data the batched path supplies per quad
		bool rounded = mainprogram->boxroundness > 0.0f && !circle && !vertical;
		if (rounded) glVertexAttrib4f(2, wi * 0.5f, he * 0.5f, mainprogram->boxroundness, round_corner_mask(linec != nullptr));  // linec: border drawn in shader
        glEnable(GL_BLEND);
        if (inverted) {
            glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ZERO);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        glDisable(GL_BLEND);
		if (rounded) glVertexAttrib4f(2, 0.0f, 0.0f, 0.0f, 0.0f);
		// border is drawn in shader
		if (tex != -1) mainprogram->uniformCache->setBool("down", false);
		if (circle) mainprogram->uniformCache->setInt("circle", 0);
	}

	if (areac) mainprogram->uniformCache->setBool("box", false);
	mainprogram->uniformCache->setFloat("opacity", 1.0f);
}

void draw_box(Boxx *box, GLuint tex) {
	draw_box(box->lcolor, box->acolor, box->vtxcoords->x1, box->vtxcoords->y1, box->vtxcoords->w, box->vtxcoords->h, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, 0);
}

void draw_box(float *linec, float *areac, Boxx *box, GLuint tex) {
    draw_box(linec, areac, box->vtxcoords->x1, box->vtxcoords->y1, box->vtxcoords->w, box->vtxcoords->h, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, 0);
}

void draw_box(float *linec, float *areac, std::unique_ptr <Boxx> const &box, GLuint tex) {
    draw_box(linec, areac, box->vtxcoords->x1, box->vtxcoords->y1, box->vtxcoords->w, box->vtxcoords->h, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, 0);
}

void draw_box(Boxx *box, float opacity, GLuint tex) {
	draw_box(box->lcolor, box->acolor, box->vtxcoords->x1, box->vtxcoords->y1, box->vtxcoords->w, box->vtxcoords->h, 0.0f, 0.0f, 1.0f, opacity, 0, tex, glob->w, glob->h, 0);
}

void draw_box(Boxx *box, float dx, float dy, float scale, GLuint tex) {
	draw_box(box->lcolor, box->acolor, box->vtxcoords->x1, box->vtxcoords->y1, box->vtxcoords->w, box->vtxcoords->h, dx, dy, scale, 1.0f, 0, tex, glob->w, glob->h, 0);
}

void draw_box(float* linec, float* areac, float x, float y, float wi, float he, GLuint tex) {
	draw_box(linec, areac, x, y, wi, he, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, 0);
}

void draw_box(float* linec, float* areac, float x, float y, float wi, float he, GLuint tex, bool text, bool vertical,
 bool inverted) {
	draw_box(linec, areac, x, y, wi, he, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, text, vertical, inverted);
}

void draw_box(float *color, float x, float y, float radius, int circle) {
	draw_box(nullptr, color, x - radius, y - radius, radius * 2.0f, (radius * 2.0f), 0.0f, 0.0f, 1.0f, 1.0f, circle, -1, glob->w, glob->h, 0);
}

void draw_box(float *color, float x, float y, float radius, int circle, float smw, float smh) {
	draw_box(nullptr, color, x - radius, y - radius, radius * 2.0f, (radius * 2.0f), 0.0f, 0.0f, 1.0f, 1.0f, circle, -1, smw, smh, 0);
}

void draw_box(float* linec, float* areac, float x, float y, float wi, float he, float dx, float dy, float scale, float opacity, int circle, GLuint tex, float smw, float smh, bool text) {
	draw_box(linec, areac, x, y, wi, he, dx, dy, scale, opacity, circle, tex, smw, smh, text, false, false);
}

void draw_box(float* linec, float* areac, float x, float y, float wi, float he, float dx, float dy, float scale,
              float opacity, int circle, GLuint tex, float smw, float smh, bool text, bool vertical, bool inverted) {
    // In the floating window (handle_binwin()) everything is drawn straight away, whatever a room does with directmode (the
    // gen room switches it off again after its prompt box): batched draws would be flushed onto the main window.  Only the
    // front batch is still queued there, for that window's own pass over it.
    if (((!mainprogram->startloop || mainprogram->directmode || (binsmain->inbin && !mainprogram->floatbatching)) && !(binsmain->inbin && mainprogram->frontbatch)) || (!mainprogram->frontbatch && 0)) {
		if (text && !circle) {
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			mainprogram->uniformCache->setBool("textmode", true);
		}
		// (a textured box without a colour is fine for the batched path, but draw_direct() draws only with one)
		draw_direct(linec, (!areac && tex != (GLuint)-1) ? black : areac, x, y, wi, he, dx, dy, scale, opacity, circle, tex, smw, smh, vertical, inverted);
		if (text && !circle) {
			mainprogram->uniformCache->setBool("textmode", false);
		}
		return;
	}

    if (circle || mainprogram->frontbatch) {
		gui_box *box = new gui_box;
		if (linec) {
			box->linec[0] = linec[0];
			box->linec[1] = linec[1];
			box->linec[2] = linec[2];
			box->linec[3] = linec[3];
		}
		if (areac) {
			box->areac[0] = areac[0];
			box->areac[1] = areac[1];
			box->areac[2] = areac[2];
			box->areac[3] = areac[3];
		}
		box->x = x;
		box->y = y;
		box->wi = wi;
		box->he = he;
		box->circle = circle;
		box->tex = tex;
		box->text = text;
		box->vertical = vertical;
		box->inverted = inverted;
		box->roundness = mainprogram->boxroundness;
		for (int i = 0; i < 4; i++) box->roundverts[i] = mainprogram->roundnessverts[i];
		GUI_Element *gelem = new GUI_Element;
		gelem->type = GUI_BOX;
		gelem->box = box;
		if (binsmain->inbin) mainprogram->binguielems.push_back(gelem);
		else mainprogram->guielems.push_back(gelem);
		return;
	}

	if (linec) {
		// draw border
		mainprogram->roundhardedge = true;  // rounded border: hard edge, no alpha anti-aliasing
		draw_box(nullptr, linec, x, y, wi, he, dx, dy, scale, opacity, false, -1, smw, smh, false);
		mainprogram->roundhardedge = false;
		x += 0.001f;
		y += 0.00185f;
		wi -= 0.002f;
		he -= 0.0037f;
	}

	// gather data for boxes drawn -> draw in batches
    if (text) {
        if (tex != -1) mainprogram->textcountingtexes[mainprogram->textcurrbatch]++;
        *mainprogram->textbdtnptr[mainprogram->textcurrbatch]++ = tex;
        
        *mainprogram->textbdtptr[mainprogram->textcurrbatch]++ =
                    mainprogram->textcountingtexes[mainprogram->textcurrbatch] - 1;

        mainprogram->boxz += 0.001f;
        if (!vertical) {
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y + he;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x + wi;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y + he;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x + wi;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
        } else {
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x - wi / 2.0f;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y + he * 2.0f;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = x - wi / 2.0f;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = y + he * 2.0f;
            *mainprogram->textbdvptr[mainprogram->textcurrbatch]++ = 0.5f - mainprogram->boxz;
        }

        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 0.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 0.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 0.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 1.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 1.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 0.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 1.0f;
        *mainprogram->textbdtcptr[mainprogram->textcurrbatch]++ = 1.0f;
        
        *mainprogram->textbdcptr[mainprogram->textcurrbatch]++ = (char) (areac[0] * 255.0f);
        *mainprogram->textbdcptr[mainprogram->textcurrbatch]++ = (char) (areac[1] * 255.0f);
        *mainprogram->textbdcptr[mainprogram->textcurrbatch]++ = (char) (areac[2] * 255.0f);
        *mainprogram->textbdcptr[mainprogram->textcurrbatch]++ = (char) (areac[3] * 255.0f);

        if (mainprogram->textcountingtexes[mainprogram->textcurrbatch] == mainprogram->maxboxtexes - 1) {
            mainprogram->textcurrbatch++;
            mainprogram->textbdvptr[mainprogram->textcurrbatch] = mainprogram->textbdcoords[mainprogram->textcurrbatch];
            mainprogram->textbdtcptr[mainprogram->textcurrbatch] = mainprogram->textbdtexcoords[mainprogram->textcurrbatch];
            mainprogram->textbdcptr[mainprogram->textcurrbatch] = mainprogram->textbdcolors[mainprogram->textcurrbatch];
            mainprogram->textbdtptr[mainprogram->textcurrbatch] = mainprogram->textbdtexes[mainprogram->textcurrbatch];
            mainprogram->textbdtnptr[mainprogram->textcurrbatch] = mainprogram->textboxtexes[mainprogram->textcurrbatch];
            mainprogram->textcountingtexes[mainprogram->textcurrbatch] = 0;
        }        
    }
    else {
        if (tex != -1) mainprogram->countingtexes[mainprogram->currbatch]++;
        *mainprogram->bdtnptr[mainprogram->currbatch]++ = tex;

        if (tex != -1) {
            *mainprogram->bdtptr[mainprogram->currbatch]++ = mainprogram->countingtexes[mainprogram->currbatch] - 1;
        } else {
            *mainprogram->bdtptr[mainprogram->currbatch]++ = 255;
        }

        mainprogram->boxz += 0.001f;
        // rounded corners: half size (NDC) + roundness + which corners are rounded (bitmask of
        // mainprogram->roundnessverts), expanded to the 4 vertices in OptimizedRenderer::render()
        *mainprogram->bdrptr[mainprogram->currbatch]++ = wi * 0.5f;
        *mainprogram->bdrptr[mainprogram->currbatch]++ = he * 0.5f;
        *mainprogram->bdrptr[mainprogram->currbatch]++ = mainprogram->boxroundness;
        *mainprogram->bdrptr[mainprogram->currbatch]++ = round_corner_mask();

        *mainprogram->bdvptr[mainprogram->currbatch]++ = x;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = y + he;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = 1.0f - mainprogram->boxz;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = x;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = y;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = 1.0f - mainprogram->boxz;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = x + wi;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = y + he;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = 1.0f - mainprogram->boxz;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = x + wi;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = y;
        *mainprogram->bdvptr[mainprogram->currbatch]++ = 1.0f - mainprogram->boxz;

        if (tex != -1 && (scale != 1.0f || dx != 0.0f || dy != 0.0f)) {
            float shx = -dx * 6.0f;
            float shy = -dy * 6.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((0.0f) - 0.5f) * scale + 0.5f + shx;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((0.0f) - 0.5f) * scale + 0.5f + shy;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((0.0f) - 0.5f) * scale + 0.5f + shx;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((1.0f) - 0.5f) * scale + 0.5f + shy;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((1.0f) - 0.5f) * scale + 0.5f + shx;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((0.0f) - 0.5f) * scale + 0.5f + shy;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((1.0f) - 0.5f) * scale + 0.5f + shx;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = ((1.0f) - 0.5f) * scale + 0.5f + shy;
        } else {
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 0.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 0.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 0.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 1.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 1.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 0.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 1.0f;
            *mainprogram->bdtcptr[mainprogram->currbatch]++ = 1.0f;
        }

        if (areac) {
            *mainprogram->bdcptr[mainprogram->currbatch]++ = (char) (areac[0] * 255.0f);
            *mainprogram->bdcptr[mainprogram->currbatch]++ = (char) (areac[1] * 255.0f);
            *mainprogram->bdcptr[mainprogram->currbatch]++ = (char) (areac[2] * 255.0f);
            *mainprogram->bdcptr[mainprogram->currbatch]++ = (char) (areac[3] * 255.0f);
        } else {
            *mainprogram->bdcptr[mainprogram->currbatch]++ = 0;
            *mainprogram->bdcptr[mainprogram->currbatch]++ = 0;
            *mainprogram->bdcptr[mainprogram->currbatch]++ = 0;
            *mainprogram->bdcptr[mainprogram->currbatch]++ = 0;
        }

        if (mainprogram->countingtexes[mainprogram->currbatch] == mainprogram->maxboxtexes - 1) {
            mainprogram->currbatch++;
            mainprogram->bdvptr[mainprogram->currbatch] = mainprogram->bdcoords[mainprogram->currbatch];
            mainprogram->bdtcptr[mainprogram->currbatch] = mainprogram->bdtexcoords[mainprogram->currbatch];
            mainprogram->bdcptr[mainprogram->currbatch] = mainprogram->bdcolors[mainprogram->currbatch];
            mainprogram->bdtptr[mainprogram->currbatch] = mainprogram->bdtexes[mainprogram->currbatch];
            mainprogram->bdrptr[mainprogram->currbatch] = mainprogram->bdround[mainprogram->currbatch];
            mainprogram->bdtnptr[mainprogram->currbatch] = mainprogram->boxtexes[mainprogram->currbatch];
            mainprogram->countingtexes[mainprogram->currbatch] = 0;
        }
    }
}

void register_triangle_draw(float* linec, float* areac, float x1, float y1, float xsize, float ysize, ORIENTATION orient, TRIANGLE_TYPE type) {
	register_triangle_draw(linec, areac, x1, y1, xsize, ysize, orient, type, false);
}

void register_triangle_draw(float* linec, float* areac, float x1, float y1, float xsize, float ysize, ORIENTATION orient, TRIANGLE_TYPE type, bool directdraw) {
    gui_triangle* triangle = new gui_triangle;
	triangle->linec[0] = linec[0];
	triangle->linec[1] = linec[1];
	triangle->linec[2] = linec[2];
	triangle->linec[3] = linec[3];
	triangle->areac[0] = areac[0];
	triangle->areac[1] = areac[1];
	triangle->areac[2] = areac[2];
	triangle->areac[3] = areac[3];
	triangle->x1 = x1;
	triangle->y1 = y1;
	triangle->xsize = xsize;
	triangle->ysize = ysize;
	triangle->orient = orient;
	triangle->type = type;
	GUI_Element* gelem = new GUI_Element;
	gelem->type = GUI_TRIANGLE;
	gelem->triangle = triangle;
	if (directdraw) {
        draw_triangle(gelem->triangle);
        delete gelem->triangle;
        delete gelem;
    }
    else if (binsmain->inbin) mainprogram->binguielems.push_back(gelem);
    else mainprogram->guielems.push_back(gelem);
}

void draw_triangle(gui_triangle *triangle) {

	mainprogram->uniformCache->setBool("linetriangle", true);

	if (triangle->linec) mainprogram->uniformCache->setFloat4v("color", triangle->linec);

	GLfloat fvcoords[9];
	GLfloat *p;
	switch (triangle->orient) {
		case RIGHT:
			p = fvcoords;
			*p++ = triangle->x1; *p++ = triangle->y1; *p++ = 1.0f;
			*p++ = triangle->x1; *p++ = triangle->y1 + triangle->ysize; *p++ = 1.0f;
			*p++ = triangle->x1 + 0.866f * triangle->xsize; *p++ = triangle->y1 + triangle->ysize / 2.0f; *p++ = 1.0f;
			break;
		case LEFT:
			p = fvcoords;
			*p++ = triangle->x1 + 0.866f * triangle->xsize; *p++ = triangle->y1; *p++ = 1.0f;
			*p++ = triangle->x1 + 0.866f * triangle->xsize; *p++ = triangle->y1 + triangle->ysize; *p++ = 1.0f;
			*p++ = triangle->x1; *p++ = triangle->y1 + triangle->ysize / 2.0f; *p++ = 1.0f;
			break;
		case DOWN:   // apex at the bottom
			p = fvcoords;
			*p++ = triangle->x1 + triangle->xsize / 2.0f; *p++ = triangle->y1; *p++ = 1.0f;
			*p++ = triangle->x1; *p++ = triangle->y1 + 0.866f * triangle->ysize; *p++ = 1.0f;
			*p++ = triangle->x1 + triangle->xsize; *p++ = triangle->y1 + 0.866f * triangle->ysize; *p++ = 1.0f;
			break;
		case UP:     // apex at the top
			p = fvcoords;
			*p++ = triangle->x1; *p++ = triangle->y1; *p++ = 1.0f;
			*p++ = triangle->x1 + triangle->xsize; *p++ = triangle->y1; *p++ = 1.0f;
			*p++ = triangle->x1 + triangle->xsize / 2.0f; *p++ = triangle->y1 + 0.866f * triangle->ysize; *p++ = 1.0f;
			break;
	}

    // Same reasoning as draw_line(): reuse one persistent buffer+VAO instead
    // of gen/delete-ing a fresh Metal object pair for every triangle.
    CtxVertexCache &cvc = ctx_vertex_cache(1);
    GLuint &fvbuf = cvc.buf, &fvao = cvc.vao;
    if (fvbuf == 0) {
        glGenBuffers(1, &fvbuf);
        glGenVertexArrays(1, &fvao);
        glBindVertexArray(fvao);
        glBindBuffer(GL_ARRAY_BUFFER, fvbuf);
        glBufferData(GL_ARRAY_BUFFER, 36, nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    }
    glBindVertexArray(fvao);
    glBindBuffer(GL_ARRAY_BUFFER, fvbuf);
    glBufferSubData(GL_ARRAY_BUFFER, 0, 36, fvcoords);
	if (triangle->type == CLOSED) {
		mainprogram->uniformCache->setFloat4v("color", triangle->areac);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 3);
	}
	if (triangle->type == OPEN) glDrawArrays(GL_LINE_LOOP, 0, 3);

	mainprogram->uniformCache->setBool("linetriangle", false);
}

void draw_triangle_row(float* areac, float x1, float ystart, float yend, float xsize, float ysize, float ystep, ORIENTATION orient) {
    // Draws a vertical repeating strip of same-size, same-color, closed
    // (filled) triangles - e.g. the wormgate chevron-arrow decorations - in
    // one GPU submission instead of one individual draw_triangle() call per
    // triangle in a tight loop. Profiling showed that loop (previously via
    // register_triangle_draw(..., true) per iteration in
    // Program::handle_wormgate()) as the single largest active-CPU cost in
    // the whole frame, dwarfing everything except the intentional frame-pacing
    // sleep. Triangles aren't representable as a single batched quad the way
    // draw_box() batches boxes, but a strip of identically-sized/colored
    // triangles at different Y offsets is just N independent triangles - all
    // fit fine into one GL_TRIANGLES draw call.
    if (yend <= ystart || ystep <= 0.0f) return;
    int n = (int)((yend - ystart) / ystep) + 1;
    if (n <= 0) return;

    mainprogram->uniformCache->setBool("linetriangle", true);
    mainprogram->uniformCache->setFloat4v("color", areac);

    std::vector<GLfloat> fvcoords;
    fvcoords.reserve(n * 9);
    for (int i = 0; i < n; i++) {
        float y = ystart + i * ystep;
        if (orient == RIGHT) {
            fvcoords.push_back(x1); fvcoords.push_back(y); fvcoords.push_back(1.0f);
            fvcoords.push_back(x1); fvcoords.push_back(y + ysize); fvcoords.push_back(1.0f);
            fvcoords.push_back(x1 + 0.866f * xsize); fvcoords.push_back(y + ysize / 2.0f); fvcoords.push_back(1.0f);
        } else { // LEFT
            fvcoords.push_back(x1 + 0.866f * xsize); fvcoords.push_back(y); fvcoords.push_back(1.0f);
            fvcoords.push_back(x1 + 0.866f * xsize); fvcoords.push_back(y + ysize); fvcoords.push_back(1.0f);
            fvcoords.push_back(x1); fvcoords.push_back(y + ysize / 2.0f); fvcoords.push_back(1.0f);
        }
    }

    CtxVertexCache &cvc = ctx_vertex_cache(2);
    GLuint &fvbuf = cvc.buf, &fvao = cvc.vao;
    size_t &fvbufCapacity = cvc.capacity;
    if (fvbuf == 0) {
        glGenBuffers(1, &fvbuf);
        glGenVertexArrays(1, &fvao);
        glBindVertexArray(fvao);
        glBindBuffer(GL_ARRAY_BUFFER, fvbuf);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    }
    glBindVertexArray(fvao);
    glBindBuffer(GL_ARRAY_BUFFER, fvbuf);
    size_t bytes = fvcoords.size() * sizeof(GLfloat);
    if (bytes > fvbufCapacity) {
        glBufferData(GL_ARRAY_BUFFER, bytes, fvcoords.data(), GL_DYNAMIC_DRAW);
        fvbufCapacity = bytes;
    } else {
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, fvcoords.data());
    }
    glDrawArrays(GL_TRIANGLES, 0, n * 3);

    mainprogram->uniformCache->setBool("linetriangle", false);
}


std::vector<float> render_text(const char* text, float* textc, float x, float y, float sx, float sy, const char* save) {
    const std::string dummy;
    std::vector<float> ret = render_text(dummy, text, textc, x, y, sx, sy, 0, 1, 0, save);
    return ret;
}

std::vector<float> render_text(const char* text, float* textc, float x, float y, float sx, float sy, int smflag) {
    const std::string dummy;
    std::vector<float> ret = render_text(dummy, text, textc, x, y, sx, sy, smflag, 1, 0);
    return ret;
}

std::vector<float> render_text(const char* text, float* textc, float x, float y, float sx, float sy, int smflag, bool vertical) {
    const std::string dummy;
    std::vector<float> ret = render_text(dummy, text, textc, x, y, sx, sy, smflag, 1, vertical);
    return ret;
}

std::vector<float> render_text(const char* text, float *textc, float x, float y, float sx, float sy, int smflag, bool display, bool vertical) {
    const std::string dummy;
    std::vector<float> ret = render_text(dummy, text, textc, x, y, sx, sy, smflag, display, vertical);
    return ret;
}

std::vector<float> render_text(const std::string& text, float* textc, float x, float y, float sx, float sy) {
    std::vector<float> ret = render_text(text, nullptr, textc, x, y, sx, sy, 0, 1, 0);
    return ret;
}

std::vector<float> render_text(const std::string& text, float* textc, float x, float y, float sx, float sy, int smflag) {
    std::vector<float> ret = render_text(text, nullptr, textc, x, y, sx, sy, smflag, 1, 0);
    return ret;
}

std::vector<float> render_text(const std::string& text, float* textc, float x, float y, float sx, float sy, int smflag, bool vertical) {
    std::vector<float> ret = render_text(text, nullptr, textc, x, y, sx, sy, smflag, 1, vertical);
    return ret;
}

std::vector<float> render_text(const std::string& stext, const char* ctext, float *textc, float x, float y, float sx, float sy, int smflag, bool display, bool vertical, const char* save) {
    //text.reserve(60);
    char* text;
    if (stext == "") {
        text = (char*)ctext;
    }
    else if (ctext == nullptr) {
        text = (char*)stext.c_str();
    }
    std::vector<float> textwsplay;
    if (text == nullptr) {
        //textwsplay.push_back(0.0f);
        return textwsplay;
    }
    if (smflag > 0) y -= 0.055f;
    float bux = x;
	float buy = y;
	if (text == "") return textwsplay;
    if (binsmain->inbin) y -= 0.012f * (2070.0f * glob->h / 2400.0f / mainprogram->globh);
	else if (smflag == 0) y -= 0.012f * (2070.0f * glob->h / 2400.0f / glob->h);
	else if (smflag > 0) y -= 0.02f * (2070.0f * glob->h / 2400.0f / glob->h);
	GLuint texture;
	float wfac;
	float textw = 0.0f;
	float texth = 0.0f;
	bool prepare = true;
    GUIString *gs = nullptr;
    int pos = 0;
    if (strcmp(save, "true") == 0) {
        if (smflag == 0) {
            gs = mainprogram->guitextmap[text];
            if (gs) {
                pos = std::find(gs->sxvec.begin(), gs->sxvec.end(), sx) - gs->sxvec.begin();
                if (pos != gs->sxvec.size()) {
                    prepare = false;
                    texture = gs->texturevec[pos];
                    textw = gs->textwvec[pos];
                    texth = gs->texthvec[pos];
                    textwsplay = gs->textwvecvec[pos];
                }
            }
        } else if (smflag == 1) {
            gs = mainprogram->prguitextmap[text];
            if (gs) {
                pos = std::find(gs->sxvec.begin(), gs->sxvec.end(), sx) - gs->sxvec.begin();
                if (pos != gs->sxvec.size()) {
                    prepare = false;
                    texture = gs->texturevec[pos];
                    textw = gs->textwvec[pos];
                    texth = gs->texthvec[pos];
                    textwsplay = gs->textwvecvec[pos];
                }
            }
        } else if (smflag == 2 || smflag == 3) {
            gs = mainprogram->tmguitextmap[text];
            if (gs) {
                pos = std::find(gs->sxvec.begin(), gs->sxvec.end(), sx) - gs->sxvec.begin();
                if (pos != gs->sxvec.size()) {
                    prepare = false;
                    texture = gs->texturevec[pos];
                    textw = gs->textwvec[pos];
                    texth = gs->texthvec[pos];
                    textwsplay = gs->textwvecvec[pos];
                }
            }
        }
    }

    if (prepare) {
	    bool bufb = mainprogram->frontbatch;
        mainprogram->frontbatch = false;
		// compose string texture for display all next times
		const char *t = text;
		const char *p;

		int w2 = 0;
		int h2 = 0;
        if (smflag == 0) {
			w2 = glob->w;
			h2 = glob->h;
		}
        else if (smflag != 3) {
            w2 = smw;
            h2 = smh;
        }
        else if (smflag == 3) {
            w2 = glob->h / 2.0f;
            h2 = glob->h / 2.0f;
        }
		int psize = h2 * 13.5f * sy * 1.1f;

        /*if (smflag == 1) SDL_GL_MakeCurrent(mainprogram->prefwindow, glc);
        else if (smflag == 2) SDL_GL_MakeCurrent(mainprogram->config_midipresetswindow, glc);
        else if (smflag == 3) SDL_GL_MakeCurrent(mainprogram->splashwindow, glc);
*/
        std::vector<float> textws;
		float pixelw = 2.0f / w2;
		float pixelh = 2.0f / h2;
		FT_Set_Pixel_Sizes(face, (int)(psize), psize * 1.33f);
		if (fallback_face) FT_Set_Pixel_Sizes(fallback_face, (int)(psize), psize * 1.33f);
		x = 0.0f;
		y = 0.0f;

        // Decode UTF-8 text into codepoints
        std::vector<uint32_t> codepoints;
        {
            const unsigned char *s = (const unsigned char *)t;
            int len = strlen(text);
            for (int i = 0; i < len; ) {
                uint32_t cp;
                if (s[i] < 0x80) {
                    cp = s[i]; i += 1;
                } else if ((s[i] & 0xE0) == 0xC0 && i + 1 < len) {
                    cp = (s[i] & 0x1F) << 6 | (s[i+1] & 0x3F); i += 2;
                } else if ((s[i] & 0xF0) == 0xE0 && i + 2 < len) {
                    cp = (s[i] & 0x0F) << 12 | (s[i+1] & 0x3F) << 6 | (s[i+2] & 0x3F); i += 3;
                } else if ((s[i] & 0xF8) == 0xF0 && i + 3 < len) {
                    cp = (s[i] & 0x07) << 18 | (s[i+1] & 0x3F) << 12 | (s[i+2] & 0x3F) << 6 | (s[i+3] & 0x3F); i += 4;
                } else {
                    cp = '?'; i += 1; // invalid UTF-8 byte
                }
                codepoints.push_back(cp);
            }
        }

        // Measure pass
        for (auto cp : codepoints) {
            FT_Face use_face = face;
            int glyph_index = FT_Get_Char_Index(face, cp);
            if (glyph_index == 0 && fallback_face) {
                glyph_index = FT_Get_Char_Index(fallback_face, cp);
                if (glyph_index != 0) use_face = fallback_face;
            }
            if (FT_Load_Glyph(use_face, glyph_index, FT_LOAD_DEFAULT))
                continue;
            FT_GlyphSlot g = use_face->glyph;
            textw += (g->advance.x/64.0f) * pixelw;
            textws.push_back((g->advance.x / 64.0f) * pixelw * ((smflag == 0) + 1) * 0.5f);
            texth = 64.0f * pixelh;
        }
        glGenTextures(1, &texture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexStorage2D(
                GL_TEXTURE_2D,
                1,
                GL_R8,
                textw / pixelw + 3,
                psize * 3
        );
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
#ifndef USE_GLES
        glClearTexImage(texture, 0, GL_RED, GL_UNSIGNED_BYTE, black);
#else
        {
            int tw = (int)(textw / pixelw) + 3;
            int th = psize * 3;
            std::vector<unsigned char> zeros(tw * th, 0);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tw, th, GL_RED, GL_UNSIGNED_BYTE, zeros.data());
        }
#endif


        // Render pass
        for (auto cp : codepoints) {
            FT_Face use_face = face;
            int glyph_index = FT_Get_Char_Index(face, cp);
            if (glyph_index == 0 && fallback_face) {
                glyph_index = FT_Get_Char_Index(fallback_face, cp);
                if (glyph_index != 0) use_face = fallback_face;
            }
            if (FT_Load_Glyph(use_face, glyph_index, FT_LOAD_DEFAULT))
                continue;
            FT_GlyphSlot g = use_face->glyph;
            FT_Render_Glyph(g, FT_RENDER_MODE_NORMAL);
#ifdef MACOS
            const float smoffset = 8 * glob->dpiscale * (smflag > 0);
#else
            // (the baseline has to follow the size of the text, which follows the canvas: 8 * dpiscale is 16 on the 2x
            // display this was tuned on, but 8 on a 4K display at scale 1, which cut the top off tall characters)
            const float smoffset = 16.0f * glob->h / 2400.0f * (smflag > 0);
#endif
            glTexSubImage2D(GL_TEXTURE_2D, 0, x, -g->bitmap_top + 60 * glob->h / 2400.0f + smoffset, g->bitmap.width, g->bitmap.rows, GL_RED, GL_UNSIGNED_BYTE, g->bitmap.buffer);
            x += (g->advance.x/64.0f);
        }

        if (strcmp(save, "true") == 0) {
            if (pos == 0) {
                gs = new GUIString;
                gs->text = text;
                if (smflag == 0) mainprogram->guitextmap[text] = gs;
                else if (smflag == 1) mainprogram->prguitextmap[text] = gs;
                else if (smflag == 2 || smflag == 3) mainprogram->tmguitextmap[text] = gs;
            }
            gs->texturevec.push_back(texture);
            gs->textwvec.push_back(textw);
            gs->texthvec.push_back(psize * 3);
            gs->textwvecvec.push_back(textws);
            gs->sxvec.push_back(sx);
        }

        mainprogram->frontbatch = bufb;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        //display
        if (display) {
            if (!mainprogram->stringcomputing)
                textws = render_text(text, textc, bux, buy, sx, sy, smflag, display, vertical);
        }
        return textws;
  	}

	else if (display) {
		// display string texture after first time preparation - fast!
		int w2 = 0;
		int h2 = 0;
        if (smflag == 0) {
            w2 = glob->w;
            h2 = glob->h;
        }
        else if (smflag != 3) {
            w2 = smw;
            h2 = smh;
        }
        else if (smflag == 3) {
            w2 = glob->h / 2.0f;
            h2 = glob->h / 2.0f;
        }
		float pixelw = 2.0f / w2;
		float pixelh = 2.0f / h2;
		float textw2 = textw;
		float texth2 = texth * pixelh;

		float wi = 0.0f;
		float he = 0.0f;
		if (vertical) {
			he = textw2;
			wi = -texth2;
		}
		else {
			wi = textw2;
			he = texth2;
		}
		wi /= (smflag > 0) + 1;
        he /= (smflag > 0) + 1;

		y -= he;
        //draw text shadow
		if (textw != 0) draw_box(nullptr, black, x + 0.001f, y - 0.00185f + 72 * pixelh * glob->h / 2400.0f, wi + pixelw, he, texture, true, vertical, false);
		// draw text
        if (textw != 0) draw_box(nullptr, textc, x, y + 72 * pixelh * glob->h / 2400.0f, wi, he, texture, true, vertical, false);	//draw text

		mainprogram->texth = texth2;
	}

	return textwsplay;
}

float textwvec_total(std::vector<float> textwvec) {
	return std::accumulate(textwvec.begin(), textwvec.end(), 0.0f);
}




void LockBuffer(GLsync& syncObj)
{
	if (syncObj)
		glDeleteSync(syncObj);

	syncObj = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

void WaitBuffer(GLsync& syncObj)
{
	if (syncObj) {
        GLbitfield waitFlags = GL_SYNC_FLUSH_COMMANDS_BIT;
        GLuint64 waitDuration = GL_TIMEOUT_IGNORED;
        GLenum waitReturn = GL_UNSIGNALED;
        while (waitReturn != GL_ALREADY_SIGNALED && waitReturn != GL_CONDITION_SATISFIED)
        {
            waitReturn = glClientWaitSync(syncObj, waitFlags, waitDuration);
            waitFlags = GL_SYNC_FLUSH_COMMANDS_BIT;
            waitDuration = UINT64_MAX;
        }
	}
}

void set_queueing(bool onoff) {
	if (onoff) {
		mainprogram->queueing = true;
	}
	else {
		for (int i = 0; i < 2; i++) {
		    std::vector<Layer*> &lvecpre = mainmix->editedmask[!mainprogram->prevmodus][i] ? mainmix->editedmask[!mainprogram->prevmodus][i]->masks : choose_layers(i);
		    std::vector<Layer*> &lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][i] ? mainmix->editedmaskeff[!mainprogram->prevmodus][i]->masks : lvecpre;
			for (int j = 0; j < lvec.size(); j++) {
				lvec[j]->queueing = false;
				mainprogram->queueing = false;
			}
		}
	}
}
	
	
void do_blur(bool stage, GLuint prevfbotex, int iter, bool notedgedetect) {
    // laststep handled inline with uniformCache
	glActiveTexture(GL_TEXTURE5);
	glBindTexture(GL_TEXTURE_2D, mainprogram->fbotex[stage * 2]);
	glActiveTexture(GL_TEXTURE6);
	glBindTexture(GL_TEXTURE_2D, mainprogram->fbotex[stage * 2 + 1]);
	if (iter == 0) return;
	GLboolean horizontal = false, first_iteration = true;
	GLuint *tex;
	mainprogram->uniformCache->setSampler("fboSampler", 0);
	glActiveTexture(GL_TEXTURE0);
	if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
	else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
	for (GLuint i = 0; i < iter; i++) {
		glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[stage * 2 + horizontal]);
		glDrawBuffer_FBO();
		if (first_iteration) tex = &prevfbotex;
		else tex = &mainprogram->fbotex[stage * 2 + !horizontal];
		glBindTexture(GL_TEXTURE_2D, *tex);
        if (notedgedetect && i == iter - 1) {
            mainprogram->uniformCache->setBool("laststep", true);
        }
		mainprogram->uniformCache->setBool("horizontal", horizontal);
		glBindVertexArray(mainprogram->fbovao);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		if (i % 2) glActiveTexture(GL_TEXTURE5);
		else glActiveTexture(GL_TEXTURE6);
		mainprogram->uniformCache->setSampler("fboSampler", !horizontal + 5);
		horizontal = !horizontal;
		if (first_iteration)
			first_iteration = false;
	}
    mainprogram->uniformCache->setSampler("fboSampler", 0);
    mainprogram->uniformCache->setBool("laststep", false);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, glob->w, glob->h);
}

void midi_set() {
    // applies the pending MIDI shelf/button/param change
    // a shelf launch waits while the previous one (midishelfelem) is still being handled
    if (!mainmix->midishelfbuttons.empty() && !mainprogram->midishelfelem) {
        Button *shelfbut = mainmix->midishelfbuttons.front();
        mainmix->midishelfbuttons.erase(mainmix->midishelfbuttons.begin());
        bool shelf = 0;
        int pos = std::find(mainprogram->shelves[0][0]->buttons.begin(), mainprogram->shelves[0][0]->buttons.end(), shelfbut) - mainprogram->shelves[0][0]->buttons.begin();
        if (pos == 16) {
            pos = std::find(mainprogram->shelves[1][0]->buttons.begin(), mainprogram->shelves[1][0]->buttons.end(), shelfbut) - mainprogram->shelves[1][0]->buttons.begin();
            shelf = 1;
        }
        if (pos < 16) {
            // the next elem is used in code somewhere at end of the_loop
            mainprogram->midishelfelem = mainprogram->shelves[shelf][mainmix->currbank[shelf]]->elements[pos];

            for (int i = 0; i < loopstation->elements.size(); i++) {
                if (loopstation->elements[i]->recbut->value) {
                    loopstation->elements[i]->add_button_automationentry(shelfbut);
                }
            }
        }
    }

	if (mainmix->midibutton) {
		Button *but = mainmix->midibutton;
        if (but->toggle > 1) {
            but->value++;
            if (but->value > but->toggle) but->value = 0;
        }
		if (but->toggle == 0) but->value = !but->value;
		if (but == mainprogram->wormgate1 || but == mainprogram->wormgate2) mainprogram->binsroom = but->value;
		
		if (but->name[0] != "lpstmaster") {  // (the loopstation selection master is not recordable)
			for (int i = 0; i < loopstation->elements.size(); i++) {
				if (loopstation->elements[i]->recbut->value) {
					loopstation->elements[i]->add_button_automationentry(mainmix->midibutton);
				}
			}
		}

		mainmix->midibutton = nullptr;
	}

	if (mainmix->midiparam) {
		Param *par = mainmix->midiparam;
		par->value = par->range[0] + mainmix->midi2 * ((par->range[1] - par->range[0]) / 127.0);
		if (par->shadervar == "ripple") {
			((RippleEffect*)par->effect)->speed = par->value;
		}
		else if (par->name == "Opacity") {
			par->value = (float)mainmix->midi2 / 127.0f;
		}
		else if (par->name == "Volume") {
			par->value = (float)mainmix->midi2 / 127.0f;
		}
		else if (mainmix->midiisspeed) {
			if (mainmix->midi2 >= 64.0f) {
				par->value = 1.0f + (5.0f / 64.0f) * (mainmix->midi2 - 64.0f);
			}
			else {
				par->value = 0.0f + (1.0f / 64.0f) * mainmix->midi2;
			}
		}
		else {
			mainprogram->uniformCache->setFloat(par->shadervar.c_str(), par->value);
		}
			
		if (par->name != "lpstmaster") {  // (the loopstation selection master is not recordable)
			for (int i = 0; i < loopstation->elements.size(); i++) {
				if (loopstation->elements[i]->recbut->value) {
					loopstation->elements[i]->add_param_automationentry(mainmix->midiparam);
				}
			}
		}

		mainmix->midiparam = nullptr;
	}
}

// Create (or grab from the pools) a stage-sized RGBA8 texture and an FBO with that texture attached.
// Replaces the per-node copies of the same allocate/attach/verify loop.
static void ensure_fbo_pair(GLuint &fbo, GLuint &fbotex, bool stage) {
    const int w = mainprogram->ow[stage];
    const int h = mainprogram->oh[stage];
    for (int attempt = 0; attempt < 8; attempt++) {
        if (fbo != -1) {
            glDeleteFramebuffers(1, &fbo);
        }
        if (fbotex != -1) {
            glDeleteTextures(1, &fbotex);
        }
        GLuint rettex = mainprogram->grab_from_texpool(w, h, mainprogram->texformat);
        if (rettex != -1) {
            fbotex = rettex;
        } else {
            glGenTextures(1, &fbotex);
            glBindTexture(GL_TEXTURE_2D, fbotex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
            glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, w, h);
            mainprogram->texintfmap[fbotex] = mainprogram->texformat;
            mainprogram->texsizemap[fbotex] = {w, h};
        }
        GLuint retfbo = mainprogram->grab_from_fbopool();
        if (retfbo != -1) {
            fbo = retfbo;
        } else {
            glGenFramebuffers(1, &fbo);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbotex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            return;
        }
    }
}

// Blending is switched off for the whole node walk and restored once by the outermost call
// (the state is queried only there, not in every recursive step, and early returns restore it too).
struct OneStepBlendGuard {
    static inline int depth = 0;
    static inline GLboolean saved = GL_FALSE;
    OneStepBlendGuard() {
        if (depth++ == 0) {
            saved = glIsEnabled(GL_BLEND);
            glDisable(GL_BLEND);
        }
    }
    ~OneStepBlendGuard() {
        if (--depth == 0 && saved) {
            glEnable(GL_BLEND);
        }
    }
};

void onestepfrom(bool stage, Node *node, Node *prevnode, GLuint prevfbotex, GLuint prevfbo) {
    OneStepBlendGuard blendGuard;

    mainprogram->uniformCache->setInt("interm", 0);
    mainprogram->uniformCache->setSampler("Sampler0", 0);
	//GLint blurswitch = glGetUniformLocation(mainprogram->ShaderProgram, "blurswitch");
	// fxid handled inline with uniformCache
		
	float div = 1.0f;
	if (mainprogram->ow[1] > mainprogram->oh[1]) {
		if (stage == 0) div = mainprogram->ow[0] / mainprogram->ow[1];
	}
	else {
		if (stage == 0) div = mainprogram->oh[0] / mainprogram->oh[1];
	}

    GLfloat fcdiv;
    if (stage == 0) {
        mainprogram->uniformCache->setFloat("fbowidth", (float)mainprogram->ow[0]);
        mainprogram->uniformCache->setFloat("fboheight", (float)mainprogram->oh[0]);
        mainprogram->uniformCache->setFloat("fcdiv", div);
    }
    else {
        mainprogram->uniformCache->setFloat("fbowidth", (float)mainprogram->ow[1]);
        mainprogram->uniformCache->setFloat("fboheight", (float)mainprogram->oh[1]);
        mainprogram->uniformCache->setFloat("fcdiv", div);
    }

    node->walked = true;
	
	if (node->type == EFFECT) {
		Effect *effect = ((EffectNode*)node)->effect;

		// Fence sync for AI style effect chaining - ensures previous AI effect's
		// GPU operations complete before next effect reads the texture
		static GLsync aiStyleFence = nullptr;
		if (aiStyleFence) {
			WaitBuffer(aiStyleFence);
			aiStyleFence = nullptr;
		}

		if (effect->onoffbutton->value) {
			mainprogram->uniformCache->setFloat("drywet", effect->drywet->value);
            GLuint effectProgram = 0;
			if (effect->onoffbutton->value) {
                mainprogram->uniformCache->setFloat("drywet", effect->drywet->value);
                for (int i = 0; i < effect->params.size(); i++) {
                    Param *par = effect->params[i];
                    float val;
                    val = par->value;
                    mainprogram->uniformCache->setFloat(par->shadervar.c_str(), val);
                }
				switch (effect->type) {
					case BLUR: {
                        mainprogram->uniformCache->setBool("ineffect", true);
                        mainprogram->uniformCache->setSampler("Sampler1", 1);
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glActiveTexture(GL_TEXTURE0);
						mainprogram->uniformCache->setInt("fxid", BLUR);
						mainprogram->uniformCache->setBool("interm", true);
						do_blur(stage, prevfbotex, ((BlurEffect*)effect)->times, true);
						glActiveTexture(GL_TEXTURE0);
                        if (((BlurEffect*)effect)->times > 1) {
                            prevfbotex = mainprogram->fbotex[stage * 2 + 1];
                        }
                        mainprogram->uniformCache->setBool("ineffect", false);
						break;
					 }

					case BOXBLUR: {
                        mainprogram->uniformCache->setBool("ineffect", true);
                        mainprogram->uniformCache->setSampler("Sampler1", 1);
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glActiveTexture(GL_TEXTURE0);
						mainprogram->uniformCache->setInt("fxid", BOXBLUR);
						mainprogram->uniformCache->setBool("interm", true);
						do_blur(stage, prevfbotex, 2, true);
						glActiveTexture(GL_TEXTURE0);
                        prevfbotex = mainprogram->fbotex[stage * 2 + 1];
                        mainprogram->uniformCache->setBool("ineffect", false);
						break;
					}

                    case CHROMASTRETCH: {
                        mainprogram->uniformCache->setInt("fxid", CHROMASTRETCH);
                        break;
                    }

                    case RADIALBLUR: {
                        mainprogram->uniformCache->setInt("fxid", RADIALBLUR);
                        break;
                    }

                    case GLOW: {
                        mainprogram->uniformCache->setBool("ineffect", true);
                        mainprogram->uniformCache->setSampler("Sampler1", 1);
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glActiveTexture(GL_TEXTURE0);
						mainprogram->uniformCache->setInt("fxid", GLOW);
						mainprogram->uniformCache->setBool("interm", true);
						do_blur(stage, prevfbotex, 2, true);
						glActiveTexture(GL_TEXTURE0);
						prevfbotex = mainprogram->fbotex[stage * 2 + 1];
                        mainprogram->uniformCache->setBool("ineffect", false);
						break;
					 }

					case CONTRAST: {
						mainprogram->uniformCache->setInt("fxid", CONTRAST);
						break;
					 }

					case BRIGHTNESS: {
						mainprogram->uniformCache->setInt("fxid", BRIGHTNESS);
						break;
					 }

					case SCALE: {
						mainprogram->uniformCache->setInt("fxid", SCALE);
						break;
					 }

					case SWIRL: {
						mainprogram->uniformCache->setInt("fxid", SWIRL);
						break;
					 }

					case CHROMAROTATE: {
						mainprogram->uniformCache->setInt("fxid", CHROMAROTATE);
						break;
					 }

					case DOT: {
						mainprogram->uniformCache->setInt("fxid", DOT);
						break;
					 }

					case SATURATION: {
						mainprogram->uniformCache->setInt("fxid", SATURATION);
						break;
					 }

					case OLDFILM: {
						mainprogram->uniformCache->setFloat("RandomValue", (float)(rand() % 100) / 100.0);
						mainprogram->uniformCache->setInt("fxid", OLDFILM);
						break;
					 }

					case RIPPLE: {
						mainprogram->uniformCache->setFloat("riptime", effect->get_ripplecount());
						mainprogram->uniformCache->setInt("fxid", RIPPLE);
						break;
					 }

					case FISHEYE: {
						mainprogram->uniformCache->setInt("fxid", FISHEYE);
						break;
					 }

					case TRESHOLD: {
						mainprogram->uniformCache->setInt("fxid", TRESHOLD);
						break;
					 }

					case STROBE: {
                        if (mainmix->oldstrobetime == 0.0f || mainmix->time - mainmix->oldstrobetime > 0.05f) {
                            mainmix->oldstrobetime = mainmix->time;
                            if (((StrobeEffect *) effect)->get_phase() == 0) ((StrobeEffect *) effect)->set_phase(1);
                            else ((StrobeEffect *) effect)->set_phase(0);
                        }
						mainprogram->uniformCache->setFloat("strobephase", ((StrobeEffect*)effect)->get_phase());
						mainprogram->uniformCache->setInt("fxid", STROBE);
						break;
					}

					case POSTERIZE: {
						mainprogram->uniformCache->setInt("fxid", POSTERIZE);
						break;
					 }

					case PIXELATE: {
						mainprogram->uniformCache->setInt("fxid", PIXELATE);
						break;
					 }

					case CROSSHATCH: {
						mainprogram->uniformCache->setInt("fxid", CROSSHATCH);
						break;
					 }

					case INVERT: {
						mainprogram->uniformCache->setInt("fxid", INVERT);
						break;
					 }

					case ROTATE: {
						mainprogram->uniformCache->setInt("fxid", ROTATE);
						break;
					}

					case EMBOSS: {
						mainprogram->uniformCache->setInt("fxid", EMBOSS);
						break;
					 }

					case ASCII: {
						mainprogram->uniformCache->setInt("fxid", ASCII);
						break;
					 }

					case SOLARIZE: {
						mainprogram->uniformCache->setInt("fxid", SOLARIZE);
						break;
					 }

					case VARDOT: {
						mainprogram->uniformCache->setInt("fxid", VARDOT);
						break;
					 }

					case CRT: {
						mainprogram->uniformCache->setInt("fxid", CRT);
						break;
					 }

					case EDGEDETECT: {
                        bool swits = 0;

                        mainprogram->uniformCache->setSampler("Sampler1", 1);
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        mainprogram->uniformCache->setBool("ineffect", true);
                        mainprogram->uniformCache->setInt("fxid", EDGEDETECT);
                        mainprogram->uniformCache->setBool("interm", true);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        // full-target quad with blending off: no clear needed
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        swits = !swits;

                        mainprogram->uniformCache->setInt("fxid", CUTOFF);
                        mainprogram->uniformCache->setFloat("cut", 0.9f);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        // full-target quad with blending off: no clear needed
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        swits = !swits;

                        if (((EdgeDetectEffect*)effect)->thickness > 1) {
                            mainprogram->uniformCache->setInt("fxid", BLUR);
                            do_blur(stage, prevfbotex, ((EdgeDetectEffect *) effect)->thickness, false);
                            prevfbotex = mainprogram->fbotex[stage * 2];
                            swits = true;
                        }
                        glActiveTexture(GL_TEXTURE0);

                        mainprogram->uniformCache->setInt("fxid", GAMMA);
                        mainprogram->uniformCache->setFloat("gammaval", 2.5f);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        swits = !swits;

                        mainprogram->uniformCache->setInt("fxid", CONTRAST);
                        mainprogram->uniformCache->setFloat("contrastamount", 8.0f);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        swits = !swits;

                        mainprogram->uniformCache->setInt("fxid", INVERT);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        swits = !swits;

                        mainprogram->uniformCache->setBool("interm", false);

                        mainprogram->uniformCache->setInt("mixmode", 0);
                        mainprogram->uniformCache->setBool("edgethickmode", true);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        swits = !swits;
                        mainprogram->uniformCache->setBool("interm", true);
                        mainprogram->uniformCache->setBool("edgethickmode", false);

                        mainprogram->uniformCache->setInt("fxid", INVERT);
                        mainprogram->uniformCache->setBool("laststep", true);
                        glActiveTexture(GL_TEXTURE0);
                        glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->frbuf[swits + stage * 2]);
                        glDrawBuffer_FBO();
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glBindVertexArray(mainprogram->fbovao);
                        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                        prevfbotex = mainprogram->fbotex[swits + stage * 2];
                        mainprogram->uniformCache->setBool("laststep", false);

                        mainprogram->uniformCache->setBool("interm", false);
                        mainprogram->uniformCache->setBool("ineffect", false);
                        glViewport(0, 0, glob->w, glob->h);
						break;
					}

					case KALEIDOSCOPE: {
						mainprogram->uniformCache->setInt("fxid", KALEIDOSCOPE);
						break;
					 }

					case HTONE: {
						mainprogram->uniformCache->setInt("fxid", HTONE);
						break;
					 }

					case CARTOON: {
						mainprogram->uniformCache->setInt("fxid", CARTOON);
						break;
					 }

					case CUTOFF: {
						mainprogram->uniformCache->setInt("fxid", CUTOFF);
						break;
					 }

					case GLITCH: {
						mainprogram->uniformCache->setInt("fxid", GLITCH);
						break;
					 }

					case COLORIZE: {
						mainprogram->uniformCache->setInt("fxid", COLORIZE);
						break;
					 }

					case NOISE: {
                        mainprogram->uniformCache->setFloat("RandomValue", (float)(rand() % 100) / 100.0);
						mainprogram->uniformCache->setInt("fxid", NOISE);
						break;
					 }

					case GAMMA: {
						mainprogram->uniformCache->setInt("fxid", GAMMA);
						break;
					 }

					case THERMAL: {
						mainprogram->uniformCache->setInt("fxid", THERMAL);
						break;
					 }

					case BOKEH: {
						mainprogram->uniformCache->setInt("fxid", BOKEH);
						break;
					 }

					case SHARPEN: {
						mainprogram->uniformCache->setInt("fxid", SHARPEN);
						break;
					 }

					case DITHER: {
						mainprogram->uniformCache->setInt("fxid", DITHER);
						break;
					 }

					case FLIP: {
						mainprogram->uniformCache->setInt("fxid", FLIP);
						break;
					 }

                    case MIRROR: {
                        mainprogram->uniformCache->setInt("fxid", MIRROR);
                        break;
                    }
				}
			}

            Layer *lay = effect->layer;

            // last enabled effect of the layer: scan from the back, stop at the first enabled one
            bool lasteffect = false;
            {
                std::vector<Effect*> &effs = lay->effects[0];
                for (int ei = (int)effs.size() - 1; ei >= 0; ei--) {
                    if (effs[ei]->onoffbutton->value) {
                        lasteffect = (effs[ei] == effect);
                        break;
                    }
                }
            }

            // The layer's first enabled MIRROR applies the layer shift/scale itself (rendering straight into
            // final, shifted space, so mirrored content is not clipped to the unshifted layer frame); every
            // effect after it then works in shifted space and no later step shifts again.
            const bool firstmirror = effect->type == MIRROR && effect->onoffbutton->value;
            bool shiftdone = false;
            {
                std::vector<Effect*> &effs = lay->effects[0];
                for (Effect *le : effs) {
                    if (le == effect) break;
                    if (le->type == MIRROR && le->onoffbutton->value) {
                        shiftdone = true;
                        break;
                    }
                }
            }
            const bool mirrorshift = firstmirror && !shiftdone;

            // The dry copy is only needed when dry/wet is not fully wet or the effect is masked
            // (see the interm==2 blend in shader.fs).
            const bool needsDrywetCopy = effect->drywet->value < 0.999f || effect->masked;
            // A plain shader effect that is not the layer's last one, unmasked and fully wet needs no
            // second (shift/mask/dry-wet) pass: it can render straight into effect->fbo.
            const bool foldTwoPass = !lasteffect && !needsDrywetCopy && effect->masktex == -1;
            const bool needsTemp = effect->ffglnr != -1 || effect->isfnr != -1 || effect->aistylnr != -1 ||
                                   effect->type == LUT || !foldTwoPass;

            glActiveTexture(GL_TEXTURE0);
            if (effect->fbo == -1) {
                ensure_fbo_pair(effect->fbo, effect->fbotex, stage);
            }
            if (needsTemp && effect->tempfbo == -1) {
                ensure_fbo_pair(effect->tempfbo, effect->tempfbotex, stage);
            }
            if (needsDrywetCopy && effect->drywetfbo == -1) {
                ensure_fbo_pair(effect->drywetfbo, effect->drywetfbotex, stage);
            }
            // texture for Sampler1; when no dry copy is made its contents are irrelevant (drywet == 1)
            const GLuint drywetTex = needsDrywetCopy ? effect->drywetfbotex : prevfbotex;

            if (effect->type == EDGEDETECT) {
                mainprogram->uniformCache->setBool("down", true);
            } else if (effect->onoffbutton->value) {
                mainprogram->uniformCache->setBool("interm", true);
            } else {
                mainprogram->uniformCache->setBool("down", true);
            }
            if (effect->node == (EffectNode *) (effect->layer->lasteffnode[0])) {
                mainprogram->uniformCache->setFloat("opacity", effect->layer->opacity->value);
            } else
                mainprogram->uniformCache->setFloat("opacity", 1.0f);


            int sw, sh;
            gl_get_tex_size(effect->fbotex, &sw, &sh);
            if (lay->aspectratio != RATIO_OUTPUT) {
                if (lasteffect) {
                    float mod1, mod2;
                    if (lay->aspectratio == RATIO_ORIGINAL_INSIDE) {
                        mod1 = lay->iw / (float) sw;
                        mod2 = lay->ih / (float) sh;
                    }
                    else {
                        mod2 = lay->iw / (float) sw;
                        mod1 = lay->ih / (float) sh;
                    }
                    if (lay->iw / lay->ih > (float) sw / (float) sh) {
                        sw = lay->iw / mod1;
                        sh = lay->ih / mod1;
                    } else {
                        sw = lay->iw / mod2;
                        sh = lay->ih / mod2;
                    }
                }
            }
            if (lay->isfsourcenr != -1 || lay->compsourcenr != -1) {
                sw = mainprogram->ow[stage];
                sh = mainprogram->oh[stage];
            }

            float sx = 0.0f;
            float sy = 0.0f;
            float sc = 1.0f;
            float op = 1.0f;
            if (lasteffect) {
                sx = lay->render_shiftx();
                sy = lay->render_shifty();
                sc = lay->render_scale();
                op = lay->opacity->value;
                if (lay->warp.active && !layerwarp_screenspace(lay)) {
                    // layer warp: shift and scale are applied after the warp (to the warped shape)
                    sx = 0.0f;
                    sy = 0.0f;
                    sc = 1.0f;
                }
            }

		    glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
		    glDrawBuffer_FBO();

		    bool umask = false;
            float sxs, sys, xss, yss, swidth, sheight;
            float tc_scale_eff = 1.0f, tc_scaley_eff = 1.0f, tc_dx_eff = 0.0f, tc_dy_eff = 0.0f;
            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
		    mainprogram->uniformCache->setBool("laymasked", lay->masked);
            if (lasteffect)
            {
                sxs = sw / 2.0f - (sw / 2.0f) * sc * lay->xss;
                sys = sh / 2.0f - (sh / 2.0f) * sc * lay->yss;
                xss = (sxs + sw * 12.0f * sx) / lay->xss;
                yss = (sys + sh * 12.0f * sy) / lay->yss;
                swidth = sw * sc;
                sheight = sh * sc;
                // Full-viewport approach: AR + user scale/shift via tc (no viewport growth)
                float xss_safe = (lay->xss > 0.001f) ? lay->xss : 1.0f;
                float yss_safe = (lay->yss > 0.001f) ? lay->yss : 1.0f;
                tc_scale_eff  = 1.0f / (xss_safe * sc);
                tc_scaley_eff = 1.0f / (yss_safe * sc);
                tc_dx_eff     = 2.0f * sx / sc;
                tc_dy_eff     = 2.0f * sy / sc;
                if (shiftdone) {
                    // an earlier MIRROR already applied the shift/scale
                    tc_scale_eff = 1.0f;
                    tc_scaley_eff = 1.0f;
                    tc_dx_eff = 0.0f;
                    tc_dy_eff = 0.0f;
                }
                // last effect is the layer's first MIRROR: look the layer mask up in screen space (see shader.fs);
                // with an earlier MIRROR the texcoord is already screen space
                if (mirrorshift) {
                    mainprogram->uniformCache->setFloat("maskax", tc_scale_eff);
                    mainprogram->uniformCache->setFloat("maskay", tc_scaley_eff);
                    mainprogram->uniformCache->setFloat("maskbx", 0.5f - 0.5f * tc_scale_eff - tc_dx_eff * 6.0f);
                    mainprogram->uniformCache->setFloat("maskby", 0.5f - 0.5f * tc_scaley_eff - tc_dy_eff * 6.0f);
                }
                mainprogram->uniformCache->setFloat("swidth", swidth);
                mainprogram->uniformCache->setFloat("sheight", sheight);
                mainprogram->uniformCache->setFloat("xss", xss);
                mainprogram->uniformCache->setFloat("yss", yss);
                glClearColor(0.f, 0.f, 0.f, 0.f);
                glClear(GL_COLOR_BUFFER_BIT);

                if (lay->ismask) {
                    mainprogram->uniformCache->setInt("ismask", 2);
                }
                GLuint tex = lay->masktex;
                if (tex != -1) {
                    // enable mask mode: masktex used as grayscale mask
                    mainprogram->uniformCache->setBool("usemask", true);
                    umask = true;
                    mainprogram->uniformCache->setSampler("Sampler2", 2);
                    glActiveTexture(GL_TEXTURE2);
                    glBindTexture(GL_TEXTURE_2D, tex);
                }
            }
            if (effect->masktex != -1) {
                // enable masking of effect influence: masktex used as grayscale mask
                mainprogram->uniformCache->setBool("usemask", true);
                umask = true;
                mainprogram->uniformCache->setSampler("Sampler3", 3);
                glActiveTexture(GL_TEXTURE3);
                glBindTexture(GL_TEXTURE_2D, effect->masktex);
            }

		    mainprogram->uniformCache->setBool("laymasked", lay->masked);
            if (effect->masked) {
                mainprogram->uniformCache->setBool("effmasked", true);
                mainprogram->uniformCache->setBool("usemask", true);
            }

		    // The interm==2 blend in shader.fs is
		    // rgb*drywet*effmaskopacity + rgb2*(1-drywet*effmaskopacity),
		    // where rgb2 is this dry copy (Sampler1) - at drywet==1.0 with no
		    // effect mask (effmaskopacity then stays at its default 1.0, see
		    // shader.fs), rgb2's coefficient is exactly 0, so its contents
		    // are mathematically irrelevant regardless of what's in the
		    // texture. In that case the dry texture isn't even allocated
		    // (drywetTex falls back to prevfbotex, which is always valid).
		    // Skips a full-screen copy draw and two full-size textures per
		    // effect for the common case (dry/wet left at its default
		    // fully-wet, unmasked).
		    if (needsDrywetCopy) {
		        glBindFramebuffer(GL_FRAMEBUFFER, effect->drywetfbo);
		        glDrawBuffer_FBO();
		        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
		        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
		        glClearColor(0.f, 0.f, 0.f, 0.f);
		        glClear(GL_COLOR_BUFFER_BIT);
		        mainprogram->uniformCache->setInt("interm", 4);
		        draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, prevfbotex, 0, 0, false);
		    }
		    mainprogram->uniformCache->setSampler("Sampler1", 1);
		    glActiveTexture(GL_TEXTURE1);
		    glBindTexture(GL_TEXTURE_2D, drywetTex);

		    if (effect->ffglnr != -1 && effect->onoffbutton->value) {
                FFGLEffect *eff = (FFGLEffect*)effect;
                FFGLFramebuffer infbo;
                infbo.fbo = prevfbo;
                infbo.colorTexture = prevfbotex;
                infbo.width = mainprogram->ow[stage];
                infbo.height = mainprogram->oh[stage];
                FFGLFramebuffer outfbo;
                outfbo.fbo = effect->tempfbo;
                outfbo.colorTexture = effect->tempfbotex;
                outfbo.width = mainprogram->ow[stage];
                outfbo.height = mainprogram->oh[stage];

                for (int i = 0; i < eff->instance->parameters.size(); i++) {
                    if (effect->params[i]->colslave) continue;
                    if (effect->params[i]->type == ISFLoader::PARAM_COLOR) {
                        eff->instance->setParameter(i,   effect->params[i]->colvalue[0]);
                        eff->instance->setParameter(i+1, effect->params[i]->colvalue[1]);
                        eff->instance->setParameter(i+2, effect->params[i]->colvalue[2]);
                    } else if (effect->params[i]->type == FF_TYPE_OPTION) {
                        eff->instance->setParameter(i, eff->instance->parameters[i].elements[effect->params[i]->value].value);
                    } else if (effect->params[i]->type == FF_TYPE_TEXT || effect->params[i]->type == FF_TYPE_FILE) {
                        eff->instance->setParameter(i, FFGLUtils::PointerToFFMixed((char*)(effect->params[i]->valuestr.c_str())));
                    } else {
                        eff->instance->setParameter(i, effect->params[i]->value);
                    }
                    if (effect->params[i]->type == FF_TYPE_EVENT) effect->params[i]->value = 0.0f;
                }

                eff->instance->applyStoredAudioData();

                bool ret = eff->instance->processFrame({infbo}, outfbo);

                if (!ret) {
                    glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
                    glDrawBuffer_FBO();
                    if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                    else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);

                    mainprogram->uniformCache->setInt("interm", 0);
                    mainprogram->uniformCache->setBool("down", false);
                    draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, prevfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                } else {
                    glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
                    glDrawBuffer_FBO();
                    if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                    else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);

                    mainprogram->uniformCache->setInt("interm", 2);
                    // FFGL plugins may change texture unit bindings; restore them before draw
                    if (umask) {
                        glActiveTexture(GL_TEXTURE2);
                        glBindTexture(GL_TEXTURE_2D, lay->masktex);
                    }
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D, drywetTex);
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, effect->tempfbotex);
                    draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, effect->tempfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                }
            } else if (effect->isfnr != -1 && effect->onoffbutton->value) {
                auto instance = mainprogram->isfinstances[effect->isfpluginnr][effect->isfinstancenr];

                mainprogram->uniformCache->setBool("usemask", false);
                glBindFramebuffer(GL_FRAMEBUFFER, effect->tempfbo);
                glDrawBuffer_FBO();
                if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                if (lasteffect) {
                    //glViewport(xss, yss, swidth, sheight);
                }
                glClearColor(0.f, 0.f, 0.f, 0.f);
                glClear(GL_COLOR_BUFFER_BIT);

                int pos = 0;
                for (int i = 0; i < instance->getParameterInfo().size(); i++) {
                    auto par = instance->getParameterInfo()[i];
                    int oldpos = pos;
                    if (par.type == ISFLoader::PARAM_COLOR) {
                        instance->setParameter(par.name, effect->params[pos]->colvalue[0], effect->params[pos]->colvalue[1], effect->params[pos]->colvalue[2], effect->params[pos + 1]->value);
                        pos += 2;
                    }
                    else if (effect->params[pos]->type == ISFLoader::PARAM_POINT2D) {
                        instance->setParameter(par.name, effect->params[pos]->value, effect->params[pos + 1]->value);
                        pos += 2;
                    }
                    else if (effect->params[pos]->type == ISFLoader::PARAM_BOOL || effect->params[i]->type == ISFLoader::PARAM_EVENT) {
                        instance->setParameter(par.name, (int)effect->params[pos]->value);
                        pos++;
                    }
                    else if (effect->params[pos]->type == ISFLoader::PARAM_LONG) {
                        instance->setParameter(par.name, (int)effect->params[pos]->value);
                        pos++;
                    }
                    else {
                        instance->setParameter(par.name, effect->params[pos]->value);
                        pos++;
                    }
                    if (effect->params[oldpos]->type == ISFLoader::PARAM_EVENT) {
                        effect->params[oldpos]->value = 0.0f;
                    }
                }

                instance->bindInputTexture(prevfbotex, 0);

                if (lasteffect) {
                    instance->render(mainmix->time, mainprogram->ow[stage], mainprogram->oh[stage]);
                }
                else {
                    instance->render(mainmix->time, mainprogram->ow[stage], mainprogram->oh[stage]);
                }

                glUseProgram(mainprogram->ShaderProgram);

                glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
                glDrawBuffer_FBO();
                glClearColor(0.f, 0.f, 0.f, 0.f);
                glClear(GL_COLOR_BUFFER_BIT);
                if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);

                mainprogram->uniformCache->setBool("usemask", umask);
                mainprogram->uniformCache->setInt("interm", 2);
                if (umask) {
                    glActiveTexture(GL_TEXTURE2);
                    glBindTexture(GL_TEXTURE_2D, lay->parentlayer->masktex);
                }
                // ISF multi-pass effects overwrite texture unit 1 with pass buffers;
                // restore Sampler1 = drywetTex (copy of prevfbotex) for dry/wet blend
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, drywetTex);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, effect->tempfbotex);

                if (!effect->masked || effect->layer->ffglsourcenr != -1 || effect->layer->isfsourcenr != -1 || effect->layer->compsourcenr != -1) {
                    draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, effect->tempfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                } else {
                    draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, effect->tempfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                }

            } else if (effect->type == LUT && effect->onoffbutton->value) {
                // 3D LUT: the LUT program (LUT.cpp) renders the layer into tempfbo, then the same step 2 as the standard
                // shader path (shift, mask, dry/wet) writes it into effect->fbo
                if (!lay->onhold) {
                    auto lutof = [](Param *par) -> const lut::Lut * {
                        int idx = (int)(par->value + 0.5f);
                        return idx >= 0 && idx < (int)par->options.size() ? lut::load_named(par->options[idx]) : nullptr;
                    };
                    const lut::Lut *lut1 = lutof(effect->params[0]);
                    const lut::Lut *lut2 = lutof(effect->params[1]);
                    glBindFramebuffer(GL_FRAMEBUFFER, effect->tempfbo);
                    glDrawBuffer_FBO();
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    lut::render(prevfbotex, mainprogram->ow[stage], mainprogram->oh[stage], lut1, lut2,
                                effect->params[2]->value, effect->params[3]->value, effect->params[4]->value);
                    glUseProgram(mainprogram->ShaderProgram);

                    mainprogram->uniformCache->setInt("interm", 2);
                    mainprogram->uniformCache->setBool("usemask", umask);
                    glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
                    glDrawBuffer_FBO();
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                    else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, effect->tempfbotex);
                    draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, effect->tempfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                }
            } else if (effect->aistylnr != -1 && effect->onoffbutton->value) {
                AIStyleEffect* aiEffect = dynamic_cast<AIStyleEffect*>(effect);
                if (aiEffect) {
                    // Update style and processing resolution if parameters changed
                    aiEffect->updateStyle();
                    //aiEffect->updateProcessingResolution(mainprogram->ow[stage], mainprogram->oh[stage]);

                    // Get input texture dimensions
                    int sw, sh;
                    gl_get_tex_size(prevfbotex, &sw, &sh);

                    // Get output texture dimensions (different from input!)
                    int ow, oh;
                    gl_get_tex_size(effect->tempfbotex, &ow, &oh);

                    // Run AI style transfer using ONNX Runtime async PBO pipeline
                    // Create FBOstructs with proper framebuffer parameters
                    FBOstruct inputFBO;
                    inputFBO.framebuffer = prevfbo;
                    inputFBO.texture = prevfbotex;
                    inputFBO.width = sw;
                    inputFBO.height = sh;
                    if (const SdrCopy *sdr = to_sdr(inputFBO.texture)) {    // HDR: the model gets SDR
                        inputFBO.texture = sdr->tex;
                        inputFBO.framebuffer = sdr->fbo;
                    }

                    FBOstruct outputFBO;
                    outputFBO.framebuffer = effect->tempfbo;
                    outputFBO.texture = effect->tempfbotex;
                    outputFBO.width = ow;
                    outputFBO.height = oh;

                    // Call render() directly with proper FBOs (not applyStyle)
                    bool success = aiEffect->styleTransfer->render(inputFBO, outputFBO);

                    // Check for out of memory error
                    if (aiEffect->styleTransfer->hadOutOfMemoryError()) {
                        aiEffect->styleTransfer->clearOutOfMemoryError();
                        mainprogram->infostr = "AI Style: Out of VRAM! Effect removed.";
                        // Queue effect for deletion (delete after frame processing)
                        mainprogram->effectsToDelete.push_back({lay, effect->pos});
                        success = false;
                    }

                    glUseProgram(mainprogram->ShaderProgram);

                    // Composite result with dry/wet mix
                    glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
                    glDrawBuffer_FBO();
                    if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                    else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    if (umask) {
                        glActiveTexture(GL_TEXTURE2);
                        glBindTexture(GL_TEXTURE_2D, lay->parentlayer->masktex);
                    }

                    if (success) {
                        mainprogram->uniformCache->setInt("interm", 2);
                        //mainprogram->uniformCache->setSampler("Sampler1", 1);
                        //glActiveTexture(GL_TEXTURE1);
                        //glBindTexture(GL_TEXTURE_2D, prevfbotex);
                        glActiveTexture(GL_TEXTURE0);
                        glBindTexture(GL_TEXTURE_2D, effect->tempfbotex);
                        draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, effect->tempfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);

                        // Reset shader state after AI style effect to avoid pollution for subsequent rendering
                        mainprogram->uniformCache->setInt("interm", 0);
                        mainprogram->uniformCache->setBool("down", false);
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, 0);
                        glActiveTexture(GL_TEXTURE0);

                        // Create fence sync to ensure GPU operations complete before
                        // next effect reads this texture (prevents flickering when chaining AI styles)
                        LockBuffer(aiStyleFence);
                    } else {
                        // Fallback: passthrough original
                        mainprogram->uniformCache->setInt("interm", 0);
                        mainprogram->uniformCache->setBool("down", false);
                        draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, prevfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                    }
                }
            } else {
                // standard shader path
                if (!lay->onhold) {
                    // foldTwoPass: step 2 would be an identity copy, so step 1 renders straight into effect->fbo
                    glBindFramebuffer(GL_FRAMEBUFFER, foldTwoPass ? effect->fbo : effect->tempfbo);
                    glDrawBuffer_FBO();
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                    else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                    // step 1 applies the effect only (no shift, no mask)
                    mainprogram->uniformCache->setInt("interm", 1);
                    mainprogram->uniformCache->setBool("usemask", false);
                    float mirA[2] = {1.0f, 1.0f}, mirB[2] = {0.0f, 0.0f};
                    if (mirrorshift) {
                        // The layer shift/scale is expressed as texcoord mapping q = a * p + b (same as
                        // draw_direct); the mirror folds in final shifted space p and samples at q.
                        // Last effect: step 2 then only samples the result back at the shifted texcoord
                        // (mask/dry-wet stay consistent with other effects). Inner: step 2 has no shift
                        // (shiftdone for all later effects) and the dry copy is mapped to shifted space.
                        float xss_safe = (lay->xss > 0.001f) ? lay->xss : 1.0f;
                        float yss_safe = (lay->yss > 0.001f) ? lay->yss : 1.0f;
                        float lsx = 0.0f, lsy = 0.0f, lsc = 1.0f;
                        if (!lay->warp.active || layerwarp_screenspace(lay)) {
                            lsx = lay->render_shiftx();
                            lsy = lay->render_shifty();
                            lsc = lay->render_scale();
                        }
                        mirA[0] = 1.0f / (xss_safe * lsc);
                        mirA[1] = 1.0f / (yss_safe * lsc);
                        mirB[0] = 0.5f - 0.5f * mirA[0] - (2.0f * lsx / lsc) * 6.0f;
                        mirB[1] = 0.5f - 0.5f * mirA[1] - (2.0f * lsy / lsc) * 6.0f;
                        mainprogram->uniformCache->setFloat("mirax", mirA[0]);
                        mainprogram->uniformCache->setFloat("miray", mirA[1]);
                        mainprogram->uniformCache->setFloat("mirbx", mirB[0]);
                        mainprogram->uniformCache->setFloat("mirby", mirB[1]);
                        mainprogram->uniformCache->setFloat("mirfin", 1.0f);
                    }
                    draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, prevfbotex, 0, 0, false, false, 1.0f);
                    const bool mirrorstep2 = mirrorshift && lasteffect;
                    // inner mirror: step 2 has no shift, so the dry copy (still unshifted) is sampled through the mapping
                    const bool drymap = mirrorshift && !lasteffect && !foldTwoPass;
                    if (mirrorshift && !mirrorstep2) {
                        if (drymap) {
                            mainprogram->uniformCache->setFloat("dryax", mirA[0]);
                            mainprogram->uniformCache->setFloat("dryay", mirA[1]);
                            mainprogram->uniformCache->setFloat("drybx", mirB[0]);
                            mainprogram->uniformCache->setFloat("dryby", mirB[1]);
                        }
                        mainprogram->uniformCache->setFloat("mirax", 1.0f);
                        mainprogram->uniformCache->setFloat("miray", 1.0f);
                        mainprogram->uniformCache->setFloat("mirbx", 0.0f);
                        mainprogram->uniformCache->setFloat("mirby", 0.0f);
                        mainprogram->uniformCache->setFloat("mirfin", 0.0f);
                    }
                    if (!foldTwoPass) {
                        // step 2 applies shift+mask
                        mainprogram->uniformCache->setInt("interm", 2);
                        mainprogram->uniformCache->setBool("usemask", umask);
                        glBindFramebuffer(GL_FRAMEBUFFER, effect->fbo);
                        glDrawBuffer_FBO();
                        glClearColor(0.f, 0.f, 0.f, 0.f);
                        glClear(GL_COLOR_BUFFER_BIT);
                        if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                        else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                        glActiveTexture(GL_TEXTURE0);
                        glBindTexture(GL_TEXTURE_2D, effect->tempfbotex);
                        draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, lasteffect ? tc_dx_eff : 0.0f, lasteffect ? tc_dy_eff : 0.0f, lasteffect ? tc_scale_eff : 1.0f, op, 0, effect->tempfbotex, 0, 0, false, false, lasteffect ? tc_scaley_eff : 1.0f);
                        if (mirrorstep2) {
                            mainprogram->uniformCache->setFloat("mirax", 1.0f);
                            mainprogram->uniformCache->setFloat("miray", 1.0f);
                            mainprogram->uniformCache->setFloat("mirbx", 0.0f);
                            mainprogram->uniformCache->setFloat("mirby", 0.0f);
                            mainprogram->uniformCache->setFloat("mirfin", 0.0f);
                        }
                        if (drymap) {
                            mainprogram->uniformCache->setFloat("dryax", 1.0f);
                            mainprogram->uniformCache->setFloat("dryay", 1.0f);
                            mainprogram->uniformCache->setFloat("drybx", 0.0f);
                            mainprogram->uniformCache->setFloat("dryby", 0.0f);
                        }
                    }
                }
            }

            GLuint layouttex = effect->fbotex;
            GLuint layoutfbo = effect->fbo;
            if (lasteffect && lay->warp.post()) {
                // layer warp: warp the finished layer texture and hand that on (also to the NDI output)
                GLuint wtex, wfbo;
                if (layerwarp_pass(lay, layouttex, stage, wtex, wfbo)) {
                    layouttex = wtex;
                    layoutfbo = wfbo;
                }
            }

            if (lasteffect) {
                if (lay->ndioutput != nullptr) {
                    lay->ndiouttex.setFromExistingTexture(layouttex, mainprogram->ow[stage], mainprogram->oh[stage]);
                    lay->ndioutput->sendFrame(lay->ndiouttex);
                }
            }

            if (lasteffect) {
                glViewport(0, 0, glob->w, glob->h);
            }

            prevfbotex = layouttex;
            prevfbo = layoutfbo;

		    int pos = 0;
		    if (lay->ismask && lasteffect)
		    {
		        for (auto mutelay : *lay->layers)
		        {
		            if (!mutelay->mutebut->value)
		            {
		                pos = mutelay->pos;
		                break;
		            }
		        }
		    }
		    if (lasteffect && lay->pos == pos && !lay->mutebut->value) {
                if (mainmix->maskeffect) {
                    mainmix->maskeffect->masktex = prevfbotex;
                }
                else {
                    lay->parentlayer->masktex = prevfbotex;
                }
            }

            mainprogram->uniformCache->setFloat("maskax", 1.0f);
            mainprogram->uniformCache->setFloat("maskay", 1.0f);
            mainprogram->uniformCache->setFloat("maskbx", 0.0f);
            mainprogram->uniformCache->setFloat("maskby", 0.0f);
            mainprogram->uniformCache->setBool("laymasked", false);
            mainprogram->uniformCache->setBool("usemask", false);
            mainprogram->uniformCache->setInt("ismask", 0);
            mainprogram->uniformCache->setBool("down", false);
            mainprogram->uniformCache->setInt("interm", 0);
            mainprogram->uniformCache->setBool("effmasked", false);
            glViewport(0, 0, glob->w, glob->h);
		}
	}






	else if (node->type == VIDEO) {
        Layer *lay = ((VideoNode*)node)->layer;

        if (lay->fbo == -1) {
            ensure_fbo_pair(lay->fbo, lay->fbotex, stage);
        }

        // size of the layer's target; looked up once and reused below
        int fbtw, fbth;
        gl_get_tex_size(lay->fbotex, &fbtw, &fbth);

	    if (lay->blendnode) {
            if (lay->blendnode->blendtype == 19 || lay->blendnode->blendtype == 20 || lay->blendnode->blendtype
            == 21) {
                mainprogram->uniformCache->setFloat("colortol", lay->chtol->value);
                mainprogram->uniformCache->setFloat("feather", lay->chfeather->value);
                mainprogram->uniformCache->setBool("chdir", lay->chdir->value);
                mainprogram->uniformCache->setBool("chinv", lay->chinv->value);
            }
        }
        float xs = 0.0f;
        float ys = 0.0f;
        float scw;
        float sch;
        float scix = 0.0f;
        float sciy = 0.0f;
        float frachd = 1920.0f / 1080.0f;
        float fraco = mainprogram->ow[1] / mainprogram->oh[1];
        float frac;
        if (lay->filename == "") {
            frac = frachd;
        }
        else if (lay->ffglsourcenr != -1 || lay->isfsourcenr != -1 || lay->compsourcenr != -1) {
            frac = (float)fbtw / (float)fbth;
        }
        else if (lay->ndisource != nullptr) {
            glActiveTexture(GL_TEXTURE0);
            int ndiw, ndih;
            gl_get_tex_size(lay->ndiintex.getTextureID(), &ndiw, &ndih);
            frac = (float)ndiw / (float)ndih;
        }
        else if (lay->type == ELEM_IMAGE) {
            if (lay->loadedImage) {
                frac = (float)lay->loadedImage->getFrameWidth((int)lay->frame) /
                       (float)lay->loadedImage->getFrameHeight((int)lay->frame);
            }
        }
        else if (lay->type == ELEM_NDI) {
            glActiveTexture(GL_TEXTURE0);
            int ndiw, ndih;
            gl_get_tex_size(lay->ndiparentlay->ndiintex.getTextureID(), &ndiw, &ndih);
            frac = (float)ndiw / (float)ndih;
        }
        else {
            if (lay->decresult->height == 0) {
                return;
            }
            frac = (float)(lay->decresult->width) / (float)(lay->decresult->height) * lay->sarfactor();
        }
        /*if (lay->dummy) {
            frac = (float)(lay->video_dec_ctx->width) / (float)(lay->video_dec_ctx->height);
        }*/
        if (fraco > frachd) {
            ys = 0.0f;
            sciy = ys;
        }
        else {
            xs = 0.0f;
            scix = xs;
        }
        if (lay->aspectratio == RATIO_ORIGINAL_INSIDE) {
            if (frac > fraco) {
                ys = 1.0f - (((1.0f - xs) * frachd) / frac);
            }
            else {
                xs = 1.0f - (((1.0f - ys) / frachd) * frac);
            }
        }
        else if (lay->aspectratio == RATIO_ORIGINAL_OUTSIDE) {
            if (frac < fraco) {
                ys = 1.0f - (((1.0f - xs) * frachd) / frac);
            }
            else {
                xs = 1.0f - (((1.0f - ys) / frachd) * frac);
            }
        }
        xs = 1.0f - xs;
        ys = 1.0f - ys;

        glActiveTexture(GL_TEXTURE0);
        int sw = fbtw, sh = fbth;
        scw = sw * xs;
        sch = sh * ys;
        int sxs = sw / 2.0f;
        int sys = sh / 2.0f;
        float sx = 0.0f;
        float sy = 0.0f;
        float sc = 1.0f;
        float op = 1.0f;
        bool effectspresent = false;
        for (auto eff : lay->effects[0]) {
            if (eff->onoffbutton->value) {
                effectspresent = true;
                break;
            }
        }
        if (!effectspresent && lay->trans && !lay->trans->finished && lay->trans->sharedeff && lay->trans->from) {
            // the new layer of a transition: the shared effects of the old layer follow the wipe node and apply the shift
            // and scale to the wipe result, so the layer itself must not apply them as well
            for (auto eff : lay->trans->from->effects[0]) {
                if (eff->onoffbutton->value) {
                    effectspresent = true;
                    break;
                }
            }
        }
        // layer warp PRE without effects: the raw layer is warped first, mask and opacity follow the warp
        const bool prewarp = lay->warp.active && lay->warp.pre;
        const bool prefin = prewarp && !effectspresent;
        float finop = 1.0f;
        if (!effectspresent) {
            sx = lay->render_shiftx();
            sy = lay->render_shifty();
            sc = lay->render_scale();
            if (lay->node == lay->lasteffnode[0]) {
                op = lay->opacity->value;
            } else {
                op = 1.0f;
            }
            if (lay->isfsourcenr != -1 || lay->compsourcenr != -1) {
                sy = -sy;
            }
            if (lay->warp.active) {
                // layer warp: shift and scale are applied after the warp (to the warped shape)
                sx = 0.0f;
                sy = 0.0f;
                sc = 1.0f;
            }
            if (prefin) {
                finop = op;
                op = 1.0f;
            }
        }
        sxs = sw / 2.0f - (sw / 2.0f) * sc * xs;
        sys = sh / 2.0f - (sh / 2.0f) * sc * ys;
        float xss = sxs + sw * 12.0f * sx;
        float yss = sys + sh * 12.0f * sy;
        // (ISF/compute sources generate at output resolution: no aspect correction, as for the shift/scale below.  The
        // effects use these to apply the layer's shift and scale)
        const bool genfullres = lay->isfsourcenr != -1 || lay->compsourcenr != -1;
        lay->xss = genfullres ? 1.0f : xs;
        lay->yss = genfullres ? 1.0f : ys;
        layerwarp_note_render(lay);   // (the layer warp editor shows this render: it needs the transform it was made with)
        float swidth = scw * sc;
        float sheight = sch * sc;
        mainprogram->uniformCache->setFloat("swidth", sw);
        mainprogram->uniformCache->setFloat("sheight", sh);
        sw = sw;
        lay->sheight = sh;
        lay->scw = scw;
        lay->sch = sch;
        float tc_dx = 2.0f * sx / sc;
        float tc_dy = 2.0f * sy / sc;
        // ISF sources generate at output resolution - no aspect ratio correction needed
        if (lay->isfsourcenr != -1 || lay->compsourcenr != -1) {
            xs = 1.0f;
            ys = 1.0f;
        }
        // Full-viewport approach: AR + scale + shift via tc (no viewport growth, no GL_MAX_VIEWPORT_DIMS issue)
        float xs_safe = (xs > 0.001f) ? xs : 1.0f;
        float ys_safe = (ys > 0.001f) ? ys : 1.0f;
        float src_tc_scale_x = effectspresent ? 1.0f : (1.0f / (xs_safe * sc));
        float src_tc_scale_y = effectspresent ? 1.0f : (1.0f / (ys_safe * sc));
        float src_tc_dx = effectspresent ? 0.0f : tc_dx;
        float src_tc_dy = effectspresent ? 0.0f : tc_dy;
        // When no effects: apply aspect ratio + shift + scale via texture coords
        // When effects exist: apply only aspect ratio (shift/scale applied at last effect)
        if (!effectspresent && !prefin) {
            if (lay->ismask) {
                //lay->blendnode->blendtype = MASK;
                // turn mask into grayscale
                mainprogram->uniformCache->setInt("ismask", 1);
            }
            if (lay->masktex != -1) {
                // enable mask mode: masktex from layer's own mask stack used as grayscale mask
                mainprogram->uniformCache->setBool("usemask", true);
                mainprogram->uniformCache->setSampler("Sampler2", 2);
                glActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, lay->masktex);
            }
        }

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, lay->texture);
        if (!effectspresent && !prefin) {
            mainprogram->uniformCache->setBool("laymasked", lay->masked);
        }
        else {
            mainprogram->uniformCache->setBool("laymasked", false);
        }

	    lay->yflipped = false;

        // (the mask itself is never drawn flipped for this: the ISF draw of a parent flips the mask LOOKUP instead, see
        // masklookupflip below, so the mask looks right on its own and is applied right)
        const bool vflip = false;
        // An ISF / compute layer without effects draws with the other way round quad, so its mask is looked up upside down.
        // Every mask (video, image or ISF source, with or without effects) has the orientation of the normal layers,
        // so the lookup is flipped for all of them.
        const bool masklookupflip = !effectspresent && !prefin && lay->masked && lay->masktex != -1 &&
                                    (lay->isfsourcenr != -1 || lay->compsourcenr != -1);
        const float vy = vflip ? -1.0f : 1.0f;
        const float vh = vflip ? 2.0f : -2.0f;
        const float vdy = vflip ? -src_tc_dy : src_tc_dy;
        if (vflip) lay->yflipped = true;

        if (lay->ndisource != nullptr) {
            if (lay->ndisource->isRemoteDisconnected()) {
                mainprogram->ndiDisconnectedLayers.push_back(lay);
            } else if (lay->ndisource->hasNewFrame()) {
                if (!lay->ndisource->getLatestFrame(lay->ndiintex)) {
                    std::cout << "Failed to get frame!" << std::endl;
                } else if (!lay->ndiaspected && lay->ndiintex.getWidth() > 0) {
                    lay->ndiaspected = true;
                    lay->iw = lay->ndiintex.getWidth();
                    lay->ih = lay->ndiintex.getHeight();
                    lay->set_aspectratio(lay->iw, lay->ih);
                }
            }
            //lay->filename = "";

            glBindFramebuffer(GL_FRAMEBUFFER, lay->fbo);
            glDrawBuffer_FBO();
            glViewport(0, 0, sw, sh);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            mainprogram->uniformCache->setInt("interm", 4);
            draw_direct(nullptr, black, -1.0f, vy, 2.0f, vh, src_tc_dx, vdy, src_tc_scale_x, op, 0, lay->ndiintex.getTextureID(), 0, 0, false, false, src_tc_scale_y);
        }
        else if (lay->ffglsourcenr != -1) {
            FFGLFramebuffer infbo;
            infbo.fbo = prevfbo;
            infbo.colorTexture = prevfbotex;
            infbo.width = mainprogram->ow[stage];
            infbo.height = mainprogram->oh[stage];
            FFGLFramebuffer outfbo;
            outfbo.fbo = lay->tempfbo;
            outfbo.colorTexture = lay->tempfbotex;
            outfbo.width = mainprogram->ow[stage];
            outfbo.height = mainprogram->oh[stage];

            for (int i = 0; i < lay->instance->parameters.size(); i++) {
                if (lay->ffglparams[i]->colslave) continue;
                if (lay->ffglparams[i]->type == ISFLoader::PARAM_COLOR) {
                    lay->instance->setParameter(i,   lay->ffglparams[i]->colvalue[0]);
                    lay->instance->setParameter(i+1, lay->ffglparams[i]->colvalue[1]);
                    lay->instance->setParameter(i+2, lay->ffglparams[i]->colvalue[2]);
                } else if (lay->ffglparams[i]->type == FF_TYPE_BUFFER) {
                    // nothing
                } else if (lay->ffglparams[i]->type == FF_TYPE_OPTION) {
                    lay->instance->setParameter(i, lay->ffglparams[i]->value);
                } else if (lay->ffglparams[i]->type == FF_TYPE_TEXT || lay->ffglparams[i]->type == FF_TYPE_FILE) {
                    lay->instance->setParameter(i, FFGLUtils::PointerToFFMixed((char*)(lay->ffglparams[i]->valuestr.c_str())));
                } else if (lay->ffglparams[i]->type == FF_TYPE_EVENT) {
                    if (lay->ffglparams[i]->value == 1.0f) lay->instance->setParameter(i, lay->ffglparams[i]->value);
                    lay->ffglparams[i]->value = 0.0f;
                } else {
                    lay->instance->setParameter(i, lay->ffglparams[i]->value);
                }
            }

            bool hasBufferParams = false;
            for (const auto &param: lay->instance->getParameters()) {
                if (param.isBufferParameter()) {
                    hasBufferParams = true;
                    break;
                }
            }

            // Don't call setTime for source plugins - they use internal timing
            // and may not properly implement FF_SET_TIME, causing crashes
            // if (!hasBufferParams) {
            //     lay->instance->setTime(0.0f);
            // }

            lay->instance->applyStoredAudioData();

            lay->instance->processFrame({infbo}, outfbo);

            glBindFramebuffer(GL_FRAMEBUFFER, lay->fbo);
            glDrawBuffer_FBO();
            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            mainprogram->uniformCache->setInt("interm", 4);
            draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, src_tc_dx, src_tc_dy, src_tc_scale_x, op, 0, lay->tempfbotex, 0, 0, false, false, src_tc_scale_y);
        }
        else if (lay->isfsourcenr != -1)
        {
            auto instance = mainprogram->isfinstances[lay->isfpluginnr][lay->isfinstancenr];

            glBindFramebuffer(GL_FRAMEBUFFER, lay->tempfbo);
            glDrawBuffer_FBO();
            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
            glClearColor(0.f, 0.f, 0.f, 0.f);
            glClear(GL_COLOR_BUFFER_BIT);

            int pos = 0;
            for (int i = 0; i < instance->getParameterInfo().size(); i++) {
                auto par = instance->getParameterInfo()[i];
                int oldpos = pos;
                if (par.type == ISFLoader::PARAM_COLOR) {
                    instance->setParameter(par.name, lay->isfparams[pos]->colvalue[0], lay->isfparams[pos]->colvalue[1], lay->isfparams[pos]->colvalue[2], lay->isfparams[pos + 1]->value);
                    pos += 2;
                }
                else if (lay->isfparams[pos]->type == ISFLoader::PARAM_POINT2D) {
                    instance->setParameter(par.name, lay->isfparams[pos]->value, lay->isfparams[pos + 1]->value);
                    pos += 2;
                }
                else if (lay->isfparams[pos]->type == ISFLoader::PARAM_BOOL || lay->isfparams[i]->type == ISFLoader::PARAM_EVENT) {
                    instance->setParameter(par.name, (int)lay->isfparams[pos++]->value);
                }
                else if (lay->isfparams[pos]->type == ISFLoader::PARAM_LONG) {
                    instance->setParameter(par.name, (int)lay->isfparams[pos++]->value);
                }
                else {
                    instance->setParameter(par.name, lay->isfparams[pos++]->value);
                }
                if (lay->isfparams[oldpos]->type == ISFLoader::PARAM_EVENT) {
                    lay->isfparams[oldpos]->value = 0.0f;
                }
            }

            instance->render(mainmix->time, mainprogram->ow[stage], mainprogram->oh[stage]);

            glUseProgram(mainprogram->ShaderProgram);

            glBindFramebuffer(GL_FRAMEBUFFER, lay->fbo);
            glDrawBuffer_FBO();
            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            mainprogram->uniformCache->setInt("interm", 5);  // like 4, but un-premultiplies ISF output that leaves alpha at 0
            mainprogram->uniformCache->setBool("masklookupflip", masklookupflip);
            // (an ISF mask is drawn like any ISF layer: all masks have the same orientation, the parent decides how to look it up)
            draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, src_tc_dx, src_tc_dy, src_tc_scale_x, op, 0, lay->tempfbotex, 0, 0, false, false, src_tc_scale_y);
            mainprogram->uniformCache->setBool("masklookupflip", false);
        }
#ifndef USE_GLES
        else if (lay->compsourcenr != -1 && lay->compinstance)
        {
            // compute-shader generator (see ComputeGen.h): push the Param values, run the passes, blit the output
            auto instance = lay->compinstance;
            auto &infos = instance->getParameterInfo();
            size_t pos = 0;
            for (size_t i = 0; i < infos.size() && pos < lay->compparams.size(); i++) {
                const auto &par = infos[i];
                Param *p0 = lay->compparams[pos];
                if (par.type == ISFLoader::PARAM_COLOR && pos + 1 < lay->compparams.size()) {
                    instance->setParameter(par.name, p0->colvalue[0], p0->colvalue[1], p0->colvalue[2], lay->compparams[pos + 1]->value);
                    pos += 2;
                }
                else if (par.type == ISFLoader::PARAM_POINT2D && pos + 1 < lay->compparams.size()) {
                    instance->setParameter(par.name, p0->value, lay->compparams[pos + 1]->value);
                    pos += 2;
                }
                else if (par.type == ISFLoader::PARAM_BOOL || par.type == ISFLoader::PARAM_EVENT || par.type == ISFLoader::PARAM_LONG) {
                    instance->setParameter(par.name, (float)(int)(p0->value + 0.5f));
                    pos++;
                }
                else {
                    instance->setParameter(par.name, p0->value);
                    pos++;
                }
                if (par.type == ISFLoader::PARAM_EVENT) {
                    p0->value = 0.0f;
                }
            }

            instance->render(mainmix->time, mainprogram->ow[stage], mainprogram->oh[stage]);

            glUseProgram(mainprogram->ShaderProgram);

            glBindFramebuffer(GL_FRAMEBUFFER, lay->fbo);
            glDrawBuffer_FBO();
            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            mainprogram->uniformCache->setInt("interm", 4);
            mainprogram->uniformCache->setBool("masklookupflip", masklookupflip);
            draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, src_tc_dx, src_tc_dy, src_tc_scale_x, op, 0, instance->getOutputTexture(), 0, 0, false, false, src_tc_scale_y);
            mainprogram->uniformCache->setBool("masklookupflip", false);
        }
#endif
        else {
            glBindFramebuffer(GL_FRAMEBUFFER, lay->fbo);
            glDrawBuffer_FBO();
            glViewport(0, 0, sw, sh);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            if (lay->upscale->value) {
                int sw, sh;
                gl_get_tex_size(lay->texture, &sw, &sh);
                mainprogram->uniformCache->setInt("lanczosinw", sw);
                mainprogram->uniformCache->setInt("lanczosinh", sh);
                mainprogram->uniformCache->setFloat("lanczosSharpness", lay->rcassharpness->value);
                mainprogram->uniformCache->setInt("interm", 3);
            }
            else {
                mainprogram->uniformCache->setInt("interm", 4);
            }
            if (!lay->onhold && lay->filename != "") {
                if (lay->changeinit == 2) {
                    draw_direct(nullptr, black, -1.0f, vy, 2.0f, vh, src_tc_dx, vdy, src_tc_scale_x, op, 0, lay->texture, 0, 0, false, false, src_tc_scale_y);
                } else {
                    draw_direct(nullptr, black, -1.0f, vy, 2.0f, vh, src_tc_dx, vdy, src_tc_scale_x, op, 0, lay->oldtexture, 0, 0, false, false, src_tc_scale_y);
                }
            }
            mainprogram->uniformCache->setInt("interm", 0);
        }

        // layer warp: warp the finished layer texture (before it goes to the NDI output and on to the mix)
        GLuint warptex = -1, warpfbo = -1;
        bool warped = false;
        if (lay->warp.post() && !effectspresent) {
            warped = layerwarp_pass(lay, lay->fbotex, stage, warptex, warpfbo);
        }
        else if (prewarp) {
            // PRE: the mesh carries shift/scale (the warped shape is what the layer monitor shows, so nothing is
            // cropped); effects then work on that whole image, without non-identity shift/scale of their own.
            // Without effects mask + opacity are applied below
            warped = layerwarp_pass(lay, lay->fbotex, stage, warptex, warpfbo);
            if (warped && prefin) {
                glBindFramebuffer(GL_FRAMEBUFFER, lay->fbo);
                glDrawBuffer_FBO();
                glViewport(0, 0, fbtw, fbth);
                glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                mainprogram->uniformCache->setInt("interm", 4);
                mainprogram->uniformCache->setInt("ismask", lay->ismask ? 1 : 0);
                if (lay->masktex != -1) {
                    mainprogram->uniformCache->setBool("usemask", true);
                    mainprogram->uniformCache->setSampler("Sampler2", 2);
                    glActiveTexture(GL_TEXTURE2);
                    glBindTexture(GL_TEXTURE_2D, lay->masktex);
                }
                mainprogram->uniformCache->setBool("laymasked", lay->masked);
                glActiveTexture(GL_TEXTURE0);
                draw_direct(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, finop, 0, warptex, 0, 0, false, false, 1.0f);
                mainprogram->uniformCache->setInt("interm", 0);
                mainprogram->uniformCache->setInt("ismask", 0);
                mainprogram->uniformCache->setBool("usemask", false);
                mainprogram->uniformCache->setBool("laymasked", false);
                warped = false;   // the finished layer is in lay->fbo again
            }
        }

        if (!effectspresent) {
            if (lay->ndioutput != nullptr && lay->initialized && !lay->ndioutput->wantsFrame()) {
                // no new NDI frame due: only send downloads that finished, skip the blit
                lay->ndioutput->pump();
            }
            else if (lay->ndioutput != nullptr && lay->initialized) {
                int ow = mainprogram->ow[stage], oh = mainprogram->oh[stage];
                if (lay->ndi_blit_tex == 0 || lay->ndi_blit_w != ow || lay->ndi_blit_h != oh) {
                    if (lay->ndi_blit_tex) glDeleteTextures(1, &lay->ndi_blit_tex);
                    if (lay->ndi_blit_fbo) glDeleteFramebuffers(1, &lay->ndi_blit_fbo);
                    glGenTextures(1, &lay->ndi_blit_tex);
                    glBindTexture(GL_TEXTURE_2D, lay->ndi_blit_tex);
                    glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, ow, oh);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glGenFramebuffers(1, &lay->ndi_blit_fbo);
                    glBindFramebuffer(GL_FRAMEBUFFER, lay->ndi_blit_fbo);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lay->ndi_blit_tex, 0);
                    lay->ndi_blit_w = ow;
                    lay->ndi_blit_h = oh;
                }
                int fbw = fbtw, fbh = fbth;
                GLint saved_draw, saved_read;
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &saved_draw);
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved_read);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, warped ? warpfbo : lay->fbo);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, lay->ndi_blit_fbo);
                glBlitFramebuffer(0, 0, fbw, fbh, 0, 0, ow, oh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved_draw);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, saved_read);
                lay->ndiouttex.setFromExistingTexture(lay->ndi_blit_tex, ow, oh);
                lay->ndioutput->sendFrame(lay->ndiouttex);
            }
        }

        if (!effectspresent) {
            glViewport(0, 0, glob->w, glob->h);
        }

        prevfbotex = warped ? warptex : lay->fbotex;
        prevfbo = warped ? warpfbo : lay->fbo;

	    int pos = 0;
	    if (lay->ismask)
	    {
	        for (auto mutelay : *lay->layers)
	        {
	            if (!mutelay->mutebut->value)
	            {
	                pos = mutelay->pos;
	                break;
	            }
	        }
	    }
        if (!effectspresent && lay->pos == pos && !lay->mutebut->value) {
            if (mainmix->maskeffect) {
                mainmix->maskeffect->masktex = prevfbotex;
            }
            else {
                lay->parentlayer->masktex = prevfbotex;
            }
        }

        mainprogram->uniformCache->setBool("laymasked", false);
	    mainprogram->uniformCache->setBool("usemask", false);
	    mainprogram->uniformCache->setInt("ismask", 0);
	    mainprogram->uniformCache->setInt("interm", 0);

        lay->newtexdata = false;
    }


	else if (node->type == BLEND) {
		BlendNode *bnode = (BlendNode*)node;
		if (bnode->in == prevnode) {
			bnode->intex = prevfbotex;
		}
		if (bnode->in2 == prevnode) {
			bnode->in2tex = prevfbotex;
		}
		if (bnode->in && bnode->in2) {
            if (bnode->fbo == -1) {
                ensure_fbo_pair(bnode->fbo, bnode->fbotex, stage);
            }

            if (bnode->intex != -1 && bnode->in2tex != -1) {
                if (1) {
                    if (1) {
                        if (bnode->ffglmixernr != -1) {
                            FFGLFramebuffer infbo1;
                            infbo1.fbo = 0;
                            infbo1.colorTexture = bnode->intex;
                            infbo1.width = mainprogram->ow[stage];
                            infbo1.height = mainprogram->oh[stage];
                            FFGLFramebuffer infbo2;
                            infbo2.fbo = 0;
                            infbo2.colorTexture = bnode->in2tex;
                            infbo2.width = mainprogram->ow[stage];
                            infbo2.height = mainprogram->oh[stage];
                            FFGLFramebuffer outfbo;
                            outfbo.fbo = bnode->fbo;
                            outfbo.colorTexture = bnode->fbotex;
                            outfbo.width = mainprogram->ow[stage];
                            outfbo.height = mainprogram->oh[stage];

                            glActiveTexture(GL_TEXTURE0);
                            glBindTexture(GL_TEXTURE_2D, infbo1.colorTexture);
                            glActiveTexture(GL_TEXTURE1);
                            glBindTexture(GL_TEXTURE_2D, infbo2.colorTexture);

                            for (int i = 0; i < bnode->instance->parameters.size(); i++) {
                                if (bnode->ffglparams[i]->colslave) continue;
                                if (bnode->ffglparams[i]->type == ISFLoader::PARAM_COLOR) {
                                    bnode->instance->setParameter(i,   bnode->ffglparams[i]->colvalue[0]);
                                    bnode->instance->setParameter(i+1, bnode->ffglparams[i]->colvalue[1]);
                                    bnode->instance->setParameter(i+2, bnode->ffglparams[i]->colvalue[2]);
                                } else {
                                    bnode->instance->setParameter(i, bnode->ffglparams[i]->value);
                                }
                            }

                            // Don't call setTime - blend plugins use internal timing
                            // and may not properly implement FF_SET_TIME, causing crashes
                            // bnode->instance->setTime(0.0f);

                            bnode->instance->applyStoredAudioData();

                            bnode->instance->processFrame({infbo1, infbo2}, outfbo);
                        } else if (bnode->isfmixernr != -1) {
                            auto instance = mainprogram->isfinstances[bnode->isfpluginnr][bnode->isfinstancenr];

                            if (bnode->tempfbo == (GLuint)-1) {
                                GLuint rettex = mainprogram->grab_from_texpool(mainprogram->ow[stage], mainprogram->oh[stage], mainprogram->texformat);
                                if (rettex != (GLuint)-1) {
                                    bnode->tempfbotex = rettex;
                                } else {
                                    glGenTextures(1, &(bnode->tempfbotex));
                                    glBindTexture(GL_TEXTURE_2D, bnode->tempfbotex);
                                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
                                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
                                    glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[stage], mainprogram->oh[stage]);
                                    mainprogram->texintfmap[bnode->tempfbotex] = mainprogram->texformat;
                                    mainprogram->texsizemap[bnode->tempfbotex] = {mainprogram->ow[stage], mainprogram->oh[stage]};
                                }
                                GLuint retfbo = mainprogram->grab_from_fbopool();
                                if (retfbo != (GLuint)-1) {
                                    bnode->tempfbo = retfbo;
                                } else {
                                    glGenFramebuffers(1, &(bnode->tempfbo));
                                }
                                glBindFramebuffer(GL_FRAMEBUFFER, bnode->tempfbo);
                                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bnode->tempfbotex, 0);
                            }

                            glBindFramebuffer(GL_FRAMEBUFFER, bnode->tempfbo);
                            glDrawBuffer_FBO();
                            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                            glClearColor(0.f, 0.f, 0.f, 0.f);
                            glClear(GL_COLOR_BUFFER_BIT);

                            int pos = 0;
                            for (int i = 0; i < instance->getParameterInfo().size(); i++) {
                                auto par = instance->getParameterInfo()[i];
                                int oldpos = pos;
                                if (i == 0 && mainprogram->is_isfwipemixer(bnode->isfmixernr)) {
                                    // wipe: PROGRESS is driven by the layer's Factor slider
                                    instance->setParameter(par.name, bnode->mixfac->value);
                                    pos++;
                                    continue;
                                }
                                if (par.type == ISFLoader::PARAM_COLOR) {
                                    instance->setParameter(par.name, bnode->isfparams[pos]->colvalue[0],
                                                           bnode->isfparams[pos]->colvalue[1],
                                                           bnode->isfparams[pos]->colvalue[2],
                                                           bnode->isfparams[pos + 1]->value);
                                    pos += 2;
                                } else if (bnode->isfparams[pos]->type == ISFLoader::PARAM_POINT2D) {
                                    instance->setParameter(par.name, bnode->isfparams[pos]->value,
                                                           bnode->isfparams[pos + 1]->value);
                                    pos += 2;
                                } else if (bnode->isfparams[pos]->type == ISFLoader::PARAM_BOOL ||
                                           bnode->isfparams[i]->type == ISFLoader::PARAM_EVENT) {
                                    instance->setParameter(par.name, (int) bnode->isfparams[pos++]->value);
                                } else if (bnode->isfparams[pos]->type == ISFLoader::PARAM_LONG) {
                                    instance->setParameter(par.name, (int) par.values[bnode->isfparams[pos++]->value]);
                                } else {
                                    instance->setParameter(par.name, bnode->isfparams[pos++]->value);
                                }
                                if (bnode->isfparams[oldpos]->type == ISFLoader::PARAM_EVENT) {
                                    bnode->isfparams[oldpos]->value = 0.0f;
                                }
                            }

                            auto inputs = instance->getInputInfo();
                            instance->bindInputTexture(bnode->intex, 0);
                            instance->bindInputTexture(bnode->in2tex, 1);
                            instance->render(mainmix->time, mainprogram->ow[stage], mainprogram->oh[stage]);

                            glUseProgram(mainprogram->ShaderProgram);
                            glBindFramebuffer(GL_FRAMEBUFFER, bnode->fbo);
                            glDrawBuffer_FBO();
                            if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                            else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                            glClearColor(0.f, 0.f, 0.f, 0.f);
                            glClear(GL_COLOR_BUFFER_BIT);
                            mainprogram->uniformCache->setInt("interm", 4);
                            glActiveTexture(GL_TEXTURE0);
                            glBindTexture(GL_TEXTURE_2D, bnode->tempfbotex);
                            if (1) {
                                draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, bnode->tempfbotex, 0, 0, false);
                            } else {
                                draw_box(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, bnode->tempfbotex, 0, 0, false);
                            }
                        } else {
                            glBindFramebuffer(GL_FRAMEBUFFER, bnode->fbo);
                            glDrawBuffer_FBO();
                            if (stage) {
                                glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                            } else {
                                glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                            }
                            glClearColor(0.f, 0.f, 0.f, 0.f);
                            glClear(GL_COLOR_BUFFER_BIT);

                            mainprogram->uniformCache->setFloat("mixfac", bnode->mixfac->value);
                            glActiveTexture(GL_TEXTURE1);
                            glBindTexture(GL_TEXTURE_2D, bnode->intex);

                            if (stage) mainprogram->uniformCache->setFloat("cf", mainmix->crossfadecomp->value);

                            mainprogram->uniformCache->setInt("mixmode", bnode->blendtype);
                            if (bnode->blendtype == 19 || bnode->blendtype == 20 || bnode->blendtype == 21) {
                                mainprogram->uniformCache->setFloat("chred", bnode->chred);
                                mainprogram->uniformCache->setFloat("chgreen", bnode->chgreen);
                                mainprogram->uniformCache->setFloat("chblue", bnode->chblue);
                            }
                            if (bnode->blendtype == 25) {
                                mainprogram->uniformCache->setBool("inlayer", true);
                                if (bnode->wipetype > -1) {
                                    mainprogram->uniformCache->setBool("wipe", true);
                                }
                                mainprogram->uniformCache->setInt("wkind", bnode->wipetype);
                                mainprogram->uniformCache->setInt("dir", bnode->wipedir);
                                if (bnode->wipex) {
                                    mainprogram->uniformCache->setFloat("xpos", bnode->wipex->value);
                                }
                                if (bnode->wipey) {
                                    mainprogram->uniformCache->setFloat("ypos", bnode->wipey->value);
                                }
                            }
                            glActiveTexture(GL_TEXTURE2);
                            glBindTexture(GL_TEXTURE_2D, bnode->in2tex);
                            glActiveTexture(GL_TEXTURE0);
                            glBindVertexArray(mainprogram->fbovao);
                            mainprogram->uniformCache->setFloat("opacity", 1.0f);
                            //glEnable(GL_BLEND);
                            draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, -1);
  // glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                            //glDisable(GL_BLEND);

                            mainprogram->uniformCache->setBool("inlayer", false);
                            mainprogram->uniformCache->setBool("wipe", false);
                            mainprogram->uniformCache->setInt("mixmode", 0);
                            if (mainprogram->prevmodus) {
                                mainprogram->uniformCache->setFloat("cf", mainmix->crossfade->value);
                            } else {
                                mainprogram->uniformCache->setFloat("cf", mainmix->crossfadecomp->value);
                            }
                        }

                        prevfbotex = bnode->fbotex;
                        prevfbo = bnode->fbo;
                        mainmix->masktex = prevfbotex;

                        glViewport(0, 0, glob->w, glob->h);
                    }
                }
            }
            else {
                if (prevnode == bnode->in2) {
                    node->walked = true;            //for when first layer is muted
                    glBindFramebuffer(GL_FRAMEBUFFER, bnode->fbo);
                    glDrawBuffer_FBO();
                    if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                    else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                    glClearColor(0.f, 0.f, 0.f, 0.f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glBindTexture(GL_TEXTURE_2D, prevfbotex);
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                    glViewport(0, 0, glob->w, glob->h);
                } else {
                    node->walked = false;
                    return;
                }
            }
		}
	}


	else if (node->type == MIX) {
        MixNode *mnode = (MixNode*)node;
        if (mnode->mixfbo == -1) {
            mnode->newmixfbo = false;
            glGenTextures(1, &(mnode->mixtex));
            glBindTexture(GL_TEXTURE_2D, mnode->mixtex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
            glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[stage], mainprogram->oh[stage]);
            mainprogram->texintfmap[mnode->mixtex] = mainprogram->texformat;
            mainprogram->texsizemap[mnode->mixtex] = {mainprogram->ow[stage], mainprogram->oh[stage]};

            glGenFramebuffers(1, &(mnode->mixfbo));
            glBindFramebuffer(GL_FRAMEBUFFER, mnode->mixfbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mnode->mixtex, 0);
        }
        // the temp target is only used by the AI style path
        if (mnode->aistylnr != -1 && mnode->tempmixfbo == -1) {
            glGenTextures(1, &(mnode->tempmixtex));
            glBindTexture(GL_TEXTURE_2D, mnode->tempmixtex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
            glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, mainprogram->ow[stage], mainprogram->oh[stage]);
            mainprogram->texintfmap[mnode->tempmixtex] = mainprogram->texformat;
            mainprogram->texsizemap[mnode->tempmixtex] = {mainprogram->ow[stage], mainprogram->oh[stage]};

            glGenFramebuffers(1, &(mnode->tempmixfbo));
            glBindFramebuffer(GL_FRAMEBUFFER, mnode->tempmixfbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mnode->tempmixtex, 0);
        }
		glBindFramebuffer(GL_FRAMEBUFFER, mnode->mixfbo);
		glDrawBuffer_FBO();
		if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
		else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
	    //mainprogram->uniformCache->setInt("interm", 0);
	    mainprogram->uniformCache->setFloat("opacity", 1.0f);
        draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, prevfbotex);

	    if (mnode->aistylnr != -1) {
            AIStyleEffect *aiEffect = dynamic_cast<AIStyleEffect *>(mnode->aieffect);
            if (aiEffect) {
                // Update style and processing resolution if parameters changed
                aiEffect->updateStyle();
                //aiEffect->updateProcessingResolution(mainprogram->ow[stage], mainprogram->oh[stage]);

                // Run AI style transfer using ONNX Runtime async PBO pipeline
                // Create FBOstructs with proper framebuffer parameters
                FBOstruct inputFBO;
                inputFBO.framebuffer = mnode->mixfbo;
                inputFBO.texture = mnode->mixtex;
                inputFBO.width = mainprogram->ow[stage];
                inputFBO.height = mainprogram->oh[stage];
                if (const SdrCopy *sdr = to_sdr(inputFBO.texture)) {    // HDR: the model gets SDR
                    inputFBO.texture = sdr->tex;
                    inputFBO.framebuffer = sdr->fbo;
                }

                FBOstruct outputFBO;
                outputFBO.framebuffer = mnode->tempmixfbo;
                outputFBO.texture = mnode->tempmixtex;
                outputFBO.width = mainprogram->ow[stage];
                outputFBO.height = mainprogram->oh[stage];

                // Call render() directly with proper FBOs (not applyStyle)
                bool success = aiEffect->styleTransfer->render(inputFBO, outputFBO);

                // Check for out of memory error
                if (aiEffect->styleTransfer->hadOutOfMemoryError()) {
                    aiEffect->styleTransfer->clearOutOfMemoryError();
                    mainprogram->infostr = "AI Style: Out of VRAM! Style disabled.";
                    mnode->aistylnr = -1;
                    success = false;
                }

                glUseProgram(mainprogram->ShaderProgram);

                // Reset shader uniforms that may have been set by layer effects
                mainprogram->uniformCache->setInt("interm", 0);
                mainprogram->uniformCache->setBool("down", false);

                // Reset texture units that may have been set by layer effects
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, 0);
                glActiveTexture(GL_TEXTURE0);

                // Output result
                glBindFramebuffer(GL_FRAMEBUFFER, mnode->mixfbo);
                glDrawBuffer_FBO();
                if (stage) glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
                else glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
                glClearColor(0.f, 0.f, 0.f, 0.f);
                glClear(GL_COLOR_BUFFER_BIT);

                if (success) {
                    draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, mnode->tempmixtex, 0, 0,
                             false);
                } else {
                    // Fallback: passthrough original
                    draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, prevfbotex, 0, 0, false);
                }
            }
        }

        prevfbotex = mnode->mixtex;
		prevfbo = mnode->mixfbo;

        mainmix->inmixphase = true;

		glViewport(0, 0, glob->w, glob->h);
    }

	for (int i = 0; i < node->out.size(); i++) {
		if (node->out[i]->calc && !node->out[i]->walked) onestepfrom(stage, node->out[i], node, prevfbotex, prevfbo);
	}
}

void walk_back(Node* node) {
	while (node->in && !node->calc) {
		if (node->type == BLEND) {
			if (((BlendNode*)node)->in2) walk_back(((BlendNode*)node)->in2);
		}
		node->calc = true;
		node = node->in;
		//try { Node* n = node->in; }
		//catch (...) { return; }
	}
}

void walk_forward(Node* node) {
	do {
		node->calc = true;
		node->walked = false;
		if (node->out.size() == 0) {
            break;
        }
		node = node->out[0];
	} while (1);
}

void get_mask_fromnodes(Layer *lay, std::unordered_set<Node*> &fromnodes)
{
    for (auto mlay : lay->masks)
    {
        if (mlay->masks.size()) {
            if (mlay->masks.size() > 1) {
                fromnodes.emplace(mlay->masks.back()->blendnode);
            }
            else {
                fromnodes.emplace(mlay->masks.back()->node);
            }
        }
        for (int m = 0; m < 2; m++) {
            for (auto eff: mlay->effects[m]) {
                if (eff->masks.size()) {
                    if (eff->masks.size() > 1) {
                        fromnodes.emplace(eff->masks.back()->blendnode);
                    }
                    else {
                        fromnodes.emplace(eff->masks.back()->node);
                    }
                }
            }
        }
        get_mask_fromnodes(mlay, fromnodes);
    }
    for (int m = 0; m < 2; m++)
    {
        for (auto meff: lay->effects[m])
        {
            for (auto mefflay : meff->masks)
            {
                get_mask_fromnodes(mefflay, fromnodes);
            }
        }
    }
}

void step_through_masks(Layer *lay, bool stage)
{
    // masktex is used as a communication channel: BLEND nodes set it, and this function reads it
    // to assign lay->masktex / eff->masktex. Save and restore so nested recursive calls don't
    // contaminate the outer call's capture.
    GLuint saved_masktex = mainmix->masktex;
    mainmix->masktex = -1;

    // recursive mask traversal
    lay->masktex = -1;
    mainmix->masktex = -1;
    for (auto masklay : lay->masks) {
        //if (!masklay->mutebut->value)
        {
            step_through_masks(masklay, stage);
            if (LayerTransition *tr = masklay->active_transition()) {
                // content loaded into a mask being edited wipes in: render the new mask layer up to the wipe node
                step_through_masks(tr->to, stage);
                walk_forward(tr->to->node);
                onestepfrom(stage, tr->to->node, nullptr, -1, -1);
            }
            walk_forward(masklay->node);
            onestepfrom(stage, masklay->node, nullptr, -1, -1);
        }
    }
    if (mainmix->masktex != -1)
    {
        lay->masktex = mainmix->masktex;
    }
    for (int m = 0; m < 2; m++) {
        for (auto eff : lay->effects[m]) {
            mainmix->masktex = -1;
            for (auto masklay : eff->masks)
            {
                {
                    step_through_masks(masklay, stage);
                    mainmix->maskeffect = eff;
                    if (LayerTransition *tr = masklay->active_transition()) {
                        step_through_masks(tr->to, stage);
                        mainmix->maskeffect = eff;   // (reset by the nested call)
                        walk_forward(tr->to->node);
                        onestepfrom(stage, tr->to->node, nullptr, -1, -1);
                    }
                    walk_forward(masklay->node);
                    onestepfrom(stage, masklay->node, nullptr, -1, -1);
                    mainmix->maskeffect = nullptr;
                }
            }
            if (eff->masks.size() && mainmix->masktex != -1) {
                eff->masktex = mainmix->masktex;
            }
        }
    }

    mainmix->masktex = saved_masktex;
}

void walk_nodes(bool stage) {
    // first build all mask textures
    mainprogram->directmode = true;
    // Every draw here writes into a just-cleared (0,0,0,0) target - force overwrite,
    // else GL_SRC_ALPHA re-premultiplies rgb by alpha at every node, cascading rgb*op^n.
    glBlendFunc(GL_ONE, GL_ZERO);

     // then walk through the main node structure
	std::unordered_set<Node*> fromnodes;
	if (stage == 0) {
		for (int i = 0; i < mainprogram->nodesmain->mixnodes[0].size(); i++) {
			fromnodes.emplace(mainprogram->nodesmain->mixnodes[0][i]);
		}
	}
	else {
		for (int i = 0; i < mainprogram->nodesmain->mixnodes[1].size(); i++) {
			fromnodes.emplace(mainprogram->nodesmain->mixnodes[1][i]);
		}
	}
	for (int i = 0; i < mainprogram->nodesmain->pages.size(); i++) {
		std::vector<Node*> nvec;
		if (stage == 0) nvec = mainprogram->nodesmain->pages[i]->nodes;
		else nvec = mainprogram->nodesmain->pages[i]->nodescomp;
		for (int j = 0; j < nvec.size(); j++) {
		    // reset all nodes
			Node *node = nvec[j];
			node->calc = false;
			node->walked = false;
			if (node->type == BLEND) {
				((BlendNode*)node)->intex = -1;
				((BlendNode*)node)->in2tex = -1;
			}
			if (mainprogram->nodesmain->linked) {
				if (node->monitor != -1) {
					if (node->monitor / 6 == mainmix->currscene[0]) {
						fromnodes.emplace(node);
					}
				}
			}
		}
	}

    for (int d = 0; d < 2; d++) {
        for (auto lay : mainmix->layers[stage * 2 + d]) {
            if (lay->masks.size())
            {
                if (lay->masks.size() > 1) {
                    fromnodes.emplace(lay->masks.back()->blendnode);
                }
                else {
                    fromnodes.emplace(lay->masks.back()->node);
                }
            }
            for (int m = 0; m < 2; m++) {
                for (auto eff: lay->effects[m]) {
                    if (eff->masks.size()) {
                        if (eff->masks.size() > 1) {
                            fromnodes.emplace(eff->masks.back()->blendnode);
                        }
                        else {
                            fromnodes.emplace(eff->masks.back()->node);
                        }
                    }
                }
            }
            get_mask_fromnodes(lay, fromnodes);
            if (LayerTransition *tr = lay->active_transition()) {
                // the new layer of a running transition has its own masks (shared or not)
                Layer *tlay = tr->to;
                if (tlay->masks.size()) {
                    if (tlay->masks.size() > 1) {
                        fromnodes.emplace(tlay->masks.back()->blendnode);
                    }
                    else {
                        fromnodes.emplace(tlay->masks.back()->node);
                    }
                }
                for (int m = 0; m < 2; m++) {
                    for (auto eff: tlay->effects[m]) {
                        if (eff->masks.size()) {
                            if (eff->masks.size() > 1) {
                                fromnodes.emplace(eff->masks.back()->blendnode);
                            }
                            else {
                                fromnodes.emplace(eff->masks.back()->node);
                            }
                        }
                    }
                }
                get_mask_fromnodes(tlay, fromnodes);
            }
        }
    }

    for (auto node : fromnodes) {
		if (node) walk_back(node);
	}

    for (int d = 0; d < 2; d++) {
        for (auto lay : mainmix->layers[stage * 2 + d]) {
            step_through_masks(lay, stage);
        }
    }

    // layer transitions: render the new layer (with its effects[0] and masks) up to the wipe node; the old layer follows
    // in the normal walk below and completes the wipe node, whose output goes on into the old layer's blendnode
    for (int d = 0; d < 2; d++) {
        for (auto lay : mainmix->layers[stage * 2 + d]) {
            if (LayerTransition *tr = lay->active_transition()) {
                Layer *tlay = tr->to;
                step_through_masks(tlay, stage);
                // shared masks stay on the old layer.  When no shared effects[0] follow the wipe (they would apply the
                // mask to the wipe result), the mask is applied to the new layer's video as well, so the wipe is masked
                bool enabledeffs = false;
                for (auto eff : lay->effects[0]) {
                    if (eff->onoffbutton->value) enabledeffs = true;
                }
                bool sharemask = tr->sharedmask && lay->masktex != (GLuint)-1 && !(tr->sharedeff && enabledeffs);
                GLuint bumasktex = tlay->masktex;
                bool bumasked = tlay->masked;
                if (sharemask) {
                    tlay->masktex = lay->masktex;
                    tlay->masked = lay->masked;
                }
                walk_forward(tlay->node);
                onestepfrom(stage, tlay->node, nullptr, -1, -1);
                if (sharemask) {
                    tlay->masktex = bumasktex;
                    tlay->masked = bumasked;
                }
            }
        }
    }

    for (int i = 0; i < 4; i = i + 2) {
        if (stage == i / 2) {
            for (int j = 0; j < mainmix->layers[i].size(); j++) {
                Layer *lay = mainmix->layers[i][j];
                walk_forward(lay->node);
                onestepfrom(i / 2, lay->node, nullptr, -1, -1);
            }
            mainmix->inmixphase = false;
            for (int j = 0; j < mainmix->layers[i + 1].size(); j++) {
                Layer *lay = mainmix->layers[i + 1][j];
                walk_forward(lay->node);
                onestepfrom(i / 2, lay->node, nullptr, -1, -1);
            }
            mainmix->inmixphase = false;
        }
    }
    onestepfrom(0, mainmix->emptylayer[stage][0]->node, nullptr, -1, -1);
    onestepfrom(1, mainmix->emptylayer[stage][1]->node, nullptr, -1, -1);

    mainmix->masktex = -1;
    std::vector<Node*> testvec;
    if (stage)
    {
        testvec = mainprogram->nodesmain->pages[0]->nodescomp;
    }
    else
    {
        testvec = mainprogram->nodesmain->pages[0]->nodes;
    }
    for (int i = 0; i < mainprogram->nodesmain->pages.size(); i++)
    {
        for (int j = 0; j < testvec.size(); j++)
        {
            Node *node = testvec[j];

            if (mainprogram->nodesmain->linked)
            {
                if (node->type == VIDEO)
                {
                    VideoNode *vnode = (VideoNode*)node;
                    vnode->layer->masktex = -1;
                }
                if (node->type == EFFECT)
                {
                    EffectNode *vnode = (EffectNode*)node;
                    vnode->effect->masktex = -1;
                }
            }
        }
    }

	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	mainprogram->directmode = false;
}


static void render_mix_isfwipe(int comp, float progress) {
    // render the two deck mixtexes of main mix 'comp' through the chosen ISF PROGRESS mixer
    // into the mixfbo of the main mix node, driven by the crossfade slider
    int nr = mainmix->mixwipeisf[comp];
    if (nr < 0 || nr >= mainprogram->isfmixernames.size()) return;
    auto shader = mainprogram->isfloader.findShader(mainprogram->isfmixernames[nr]);
    if (!shader || shader->getParameterInfo().empty()) return;
    if (!mainmix->mixwipeinst[comp]) {
        mainmix->mixwipeinst[comp] = shader->createInstance();
        if (!mainmix->mixwipeinst[comp]) return;
    }
    ISFShaderInstance *instance = mainmix->mixwipeinst[comp];

    int w = mainprogram->ow[comp];
    int h = mainprogram->oh[comp];
    if (mainmix->mixwipefbo[comp] == (GLuint)-1 || mainmix->mixwipew[comp] != w || mainmix->mixwipeh[comp] != h) {
        if (mainmix->mixwipefbo[comp] != (GLuint)-1) {
            glDeleteFramebuffers(1, &mainmix->mixwipefbo[comp]);
            glDeleteTextures(1, &mainmix->mixwipetex[comp]);
        }
        glGenTextures(1, &mainmix->mixwipetex[comp]);
        glBindTexture(GL_TEXTURE_2D, mainmix->mixwipetex[comp]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
        glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, w, h);
        mainprogram->texintfmap[mainmix->mixwipetex[comp]] = mainprogram->texformat;
        mainprogram->texsizemap[mainmix->mixwipetex[comp]] = {w, h};
        glGenFramebuffers(1, &mainmix->mixwipefbo[comp]);
        glBindFramebuffer(GL_FRAMEBUFFER, mainmix->mixwipefbo[comp]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainmix->mixwipetex[comp], 0);
        mainmix->mixwipew[comp] = w;
        mainmix->mixwipeh[comp] = h;
    }

    // render the ISF mixer into the temporary fbo
    glBindFramebuffer(GL_FRAMEBUFFER, mainmix->mixwipefbo[comp]);
    glDrawBuffer_FBO();
    glViewport(0, 0, w, h);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);

    // user editable parameters (shown over the monitor); the first one, PROGRESS, is driven by the crossfade slider
    auto &parinfo = shader->getParameterInfo();
    int pos = 0;
    for (int i = 0; i < parinfo.size() && pos < mainmix->isfparams.size(); i++) {
        auto &par = parinfo[i];
        Param *p = mainmix->isfparams[pos];
        if (i == 0) {
            instance->setParameter(par.name, progress);
            pos++;
        } else if (par.type == ISFLoader::PARAM_COLOR) {
            if (pos + 1 >= mainmix->isfparams.size()) break;
            instance->setParameter(par.name, p->colvalue[0], p->colvalue[1], p->colvalue[2],
                                   mainmix->isfparams[pos + 1]->value);
            pos += 2;
        } else if (par.type == ISFLoader::PARAM_POINT2D) {
            if (pos + 1 >= mainmix->isfparams.size()) break;
            instance->setParameter(par.name, p->value, mainmix->isfparams[pos + 1]->value);
            pos += 2;
        } else if (par.type == ISFLoader::PARAM_BOOL || par.type == ISFLoader::PARAM_EVENT) {
            instance->setParameter(par.name, (int) p->value);
            if (par.type == ISFLoader::PARAM_EVENT) p->value = 0.0f;
            pos++;
        } else if (par.type == ISFLoader::PARAM_LONG) {
            int idx = (int) p->value;
            if (idx >= 0 && idx < par.values.size()) instance->setParameter(par.name, (int) par.values[idx]);
            pos++;
        } else {
            instance->setParameter(par.name, p->value);
            pos++;
        }
    }
    if (mainmix->isfparams.empty()) {
        instance->setParameter(parinfo[0].name, progress);
    }
    instance->bindInputTexture(((MixNode*)mainprogram->nodesmain->mixnodes[comp][0])->mixtex, 0);
    instance->bindInputTexture(((MixNode*)mainprogram->nodesmain->mixnodes[comp][1])->mixtex, 1);
    instance->render(mainmix->time, w, h);

    // draw the result into the main mix node, like a layer ISF mixer does in onestepfrom()
    MixNode *node = (MixNode*)mainprogram->nodesmain->mixnodes[comp][2];
    glUseProgram(mainprogram->ShaderProgram);
    glBindFramebuffer(GL_FRAMEBUFFER, node->mixfbo);
    glDrawBuffer_FBO();
    glViewport(0, 0, w, h);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    mainprogram->uniformCache->setInt("interm", 4);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mainmix->mixwipetex[comp]);
    draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, mainmix->mixwipetex[comp], 0, 0, false);
    mainprogram->uniformCache->setInt("interm", 0);
}

bool display_mix() {
    mainprogram->directmode = true;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();

	float xs = 0.0f;
	float ys = 0.0f;
	float fraco = mainprogram->ow[1] / mainprogram->oh[1];
	float frachd = 1920.0f / 1080.0f;
	fraco = frachd;
	if (fraco > frachd) {
		ys = 0.15f * (1.0f - frachd / fraco);
	}
	else {
		xs = 0.15f * (1.0f - fraco / frachd);
	}
	MixNode* node;
	Boxx *box;
	if (mainprogram->prevmodus) {
		mainprogram->uniformCache->setFloat("cf", mainmix->crossfade->value);
	}
	else {
		mainprogram->uniformCache->setFloat("cf", mainmix->crossfadecomp->value);
	}
    mainprogram->uniformCache->setBool("wipe", false);
    mainprogram->uniformCache->setInt("mixmode", 0);


    if (mainprogram->prevmodus) {
		if (mainmix->wipe[0] > -1) {
			mainprogram->uniformCache->setInt("mixmode", 25);
			mainprogram->uniformCache->setBool("wipe", true);
			mainprogram->uniformCache->setInt("wkind", mainmix->wipe[0]);
			mainprogram->uniformCache->setInt("dir", mainmix->wipedir[0]);
			mainprogram->uniformCache->setFloat("xpos", mainmix->wipex[0]->value);
			mainprogram->uniformCache->setFloat("ypos", mainmix->wipey[0]->value);
		}
        // bottom monitor in preview modus
		node = (MixNode*)mainprogram->nodesmain->mixnodes[0][0];
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, node->mixtex);
		node = (MixNode*)mainprogram->nodesmain->mixnodes[0][1];
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, node->mixtex);
		glActiveTexture(GL_TEXTURE0);
		node = (MixNode*)mainprogram->nodesmain->mixnodes[0][2];
		box = mainprogram->mainmonitor;
        box->vtxcoords->x1 = -0.15f;
        box->vtxcoords->y1 = -1.0f;
        box->vtxcoords->w = 0.3f;
        box->vtxcoords->h = mainprogram->monh;
        box->upvtxtoscr();
        if (mainmix->wipe[0] > -1) {
            glBindFramebuffer(GL_FRAMEBUFFER, node->mixfbo);
            glDrawBuffer_FBO();
            glViewport(0, 0, mainprogram->ow[0], mainprogram->oh[0]);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, -1);
        }
        else if (mainmix->mixwipeisf[0] != -1) {
            render_mix_isfwipe(0, mainmix->crossfade->value);
        }
        mainprogram->uniformCache->setBool("wipe", false);
        mainprogram->uniformCache->setInt("mixmode", 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            draw_box(darkred1, black, box->vtxcoords->x1 + xs * 2.0f, box->vtxcoords->y1 + ys * 2.0f,
                     box->vtxcoords->w - xs * 4.0f, box->vtxcoords->h - ys * 4.0f, node->mixtex);
            mainprogram->mainmonitor->in();
        }

        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }

		if (mainmix->wipe[1] > -1) {
			mainprogram->uniformCache->setFloat("cf", mainmix->crossfadecomp->value);
			mainprogram->uniformCache->setInt("mixmode", 25);
			mainprogram->uniformCache->setBool("wipe", true);
			mainprogram->uniformCache->setInt("wkind", mainmix->wipe[1]);
			mainprogram->uniformCache->setInt("dir", mainmix->wipedir[1]);
			mainprogram->uniformCache->setFloat("xpos", mainmix->wipex[1]->value);
			mainprogram->uniformCache->setFloat("ypos", mainmix->wipey[1]->value);
			node = (MixNode*)mainprogram->nodesmain->mixnodes[1][0];
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, node->mixtex);
			node = (MixNode*)mainprogram->nodesmain->mixnodes[1][1];
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, node->mixtex);
			glActiveTexture(GL_TEXTURE0);
		}
        // top monitor in preview modus
		node = (MixNode*)mainprogram->nodesmain->mixnodes[1][2];
		box = mainprogram->outputmonitor;
        if (mainmix->wipe[1] > -1) {
            glBindFramebuffer(GL_FRAMEBUFFER, node->mixfbo);
            glDrawBuffer_FBO();
            glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, -1);
        }
        else if (mainmix->mixwipeisf[1] != -1) {
            render_mix_isfwipe(1, mainmix->crossfadecomp->value);
        }
        mainprogram->uniformCache->setBool("wipe", false);
        mainprogram->uniformCache->setInt("mixmode", 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            draw_box(darkred1, black, box->vtxcoords->x1 + xs, box->vtxcoords->y1 + ys, box->vtxcoords->w - xs * 2.0f,
                     box->vtxcoords->h - ys * 2.0f, node->mixtex);
            mainprogram->outputmonitor->in();
        }

        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }
    }
	else {
		mainprogram->uniformCache->setBool("wipe", false);
		mainprogram->uniformCache->setInt("mixmode", 0);
		if (mainmix->wipe[1] > -1) {
			mainprogram->uniformCache->setFloat("cf", mainmix->crossfadecomp->value);
			mainprogram->uniformCache->setInt("mixmode", 25);
			mainprogram->uniformCache->setBool("wipe", true);
			mainprogram->uniformCache->setInt("wkind", mainmix->wipe[1]);
			mainprogram->uniformCache->setInt("dir", mainmix->wipedir[1]);
			mainprogram->uniformCache->setFloat("xpos", mainmix->wipex[1]->value);
			mainprogram->uniformCache->setFloat("ypos", mainmix->wipey[1]->value);
			node = (MixNode*)mainprogram->nodesmain->mixnodes[1][0];
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, node->mixtex);
			node = (MixNode*)mainprogram->nodesmain->mixnodes[1][1];
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, node->mixtex);
			glActiveTexture(GL_TEXTURE0);
		}
        // main monitor in performance modus
		node = (MixNode*)mainprogram->nodesmain->mixnodes[1][2];
		box = mainprogram->mainmonitor;
        box->vtxcoords->x1 = -0.3f;
        box->vtxcoords->y1 = -1.0f;
        box->vtxcoords->w = 0.6f;
        box->vtxcoords->h = mainprogram->monh * 2.0f;
        box->upvtxtoscr();
        if (mainmix->wipe[1] > -1) {
            glBindFramebuffer(GL_FRAMEBUFFER, node->mixfbo);
            glDrawBuffer_FBO();
            glViewport(0, 0, mainprogram->ow[1], mainprogram->oh[1]);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_box(nullptr, black, -1.0f, 1.0f, 2.0f, -2.0f, -1);
        }
        else if (mainmix->mixwipeisf[1] != -1) {
            render_mix_isfwipe(1, mainmix->crossfadecomp->value);
        }
        mainprogram->uniformCache->setBool("wipe", false);
        mainprogram->uniformCache->setInt("mixmode", 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom && !mainprogram->timecodeview) {
            draw_box(darkred1, black, box->vtxcoords->x1 + xs * 2.0f, box->vtxcoords->y1 + ys * 2.0f,
                     box->vtxcoords->w - xs * 4.0f, box->vtxcoords->h - ys * 4.0f, node->mixtex);
            mainprogram->mainmonitor->in();
        }

        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }
	}

    // draw deck monitors
    if (mainprogram->prevmodus) {
        node = (MixNode *) mainprogram->nodesmain->mixnodes[0][0];
        box = mainprogram->deckmonitor[0];
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            draw_box(darkred1, box->acolor, box->vtxcoords->x1 + xs, box->vtxcoords->y1 + ys, box->vtxcoords->w - xs * 2.0f,
                     box->vtxcoords->h - ys * 2.0f, node->mixtex);
            box->in();
        }
        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }
        node = (MixNode *) mainprogram->nodesmain->mixnodes[0][1];
        box = mainprogram->deckmonitor[1];
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            draw_box(darkred1, black, box->vtxcoords->x1 + xs, box->vtxcoords->y1 + ys, box->vtxcoords->w - xs * 2.0f,
                     box->vtxcoords->h - ys * 2.0f, node->mixtex);
            box->in();
        }
        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }
    } else {
        node = (MixNode *) mainprogram->nodesmain->mixnodes[1][0];
        box = mainprogram->deckmonitor[0];
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom && !mainprogram->timecodeview) {
            draw_box(darkred1, black, box->vtxcoords->x1 + xs, box->vtxcoords->y1 + ys, box->vtxcoords->w - xs * 2.0f,
                     box->vtxcoords->h - ys * 2.0f, node->mixtex);
            box->in();
        }
        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }
        node = (MixNode *) mainprogram->nodesmain->mixnodes[1][1];
        box = mainprogram->deckmonitor[1];
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom && !mainprogram->timecodeview) {
            draw_box(darkred1, black, box->vtxcoords->x1 + xs, box->vtxcoords->y1 + ys,
                     box->vtxcoords->w - xs * 2.0f,
                     box->vtxcoords->h - ys * 2.0f, node->mixtex);
            box->in();
        }
        if (node->ndioutput != nullptr) {
            node->ndiouttex.setFromExistingTexture(node->mixtex, mainprogram->ow[!mainprogram->prevmodus], mainprogram->oh[!mainprogram->prevmodus]);
            node->ndioutput->sendFrame(node->ndiouttex);
        }
    }

    if (mainprogram->timecodeview && !mainprogram->prevmodus) {
        // the timecode table covers the monitors: small copies of them go under the loopstation
        timecode_view_minimonitors(xs, ys);
    }

    mainprogram->directmode = false;

    mainmix->dontprintname = false;
    if (mainmix->mixwipeisf[!mainprogram->prevmodus] != -1 && !mainprogram->timecodeview &&
        (mainmix->wipeparsvisible || (!mainprogram->prevmodus && mainprogram->mainmonitor->in()) || (mainprogram->prevmodus && mainprogram->outputmonitor->in())))
    {
        mainmix->wipeparsvisible = false;
        float x1 = -0.285 + 0.15f * mainprogram->prevmodus;
        float y1 = mainprogram->mainmonitor->vtxcoords->y1 + mainprogram->mainmonitor->vtxcoords->h - 0.1f + mainprogram->prevmodus * 0.3f;
        for (int j = 1; j < mainmix->isfparams.size(); j++) {
            Param *par = mainmix->isfparams[j];
            par->box->lcolor[0] = 0.6;
            par->box->lcolor[1] = 0.6;
            par->box->lcolor[2] = 0.6;
            par->box->lcolor[3] = 1.0;
            if (par->nextrow) {
                x1 = -0.285 + 0.15f * mainprogram->prevmodus;
                y1 -= 0.075f;
            }
            par->box->vtxcoords->w = 0.128f;
            par->box->vtxcoords->x1 = x1;
            x1 += par->box->vtxcoords->w + 0.015f;
            par->box->vtxcoords->y1 = y1;
            par->box->vtxcoords->h = 0.075f;
            par->box->upvtxtoscr();

            par->handle();
            if (par == mainmix->prepadaptparam || par == mainmix->adaptparam)
            {
                mainmix->wipeparsvisible = true;
            }
            mainmix->dontprintname = true;
        }
    }


	return true;
}


void drag_into_layerstack(std::vector<Layer*>& layers, bool deck) {
	Layer* lay;
	auto itlayers = layers;
    for (int i = 0; i < itlayers.size(); i++) {
		lay = itlayers[i];
        int *scrollpos = nullptr;
        if (lay->ismask) {
            scrollpos = &lay->parentlayer->maskscrollpos;
            if (lay->parenteffect)
            {
                scrollpos = &lay->parenteffect->maskscrollpos;
            }
        }
        else {
            scrollpos = &mainmix->scenes[deck][mainmix->currscene[deck]]->scrollpos;
        }
		if (lay->pos < *scrollpos || lay->pos > *scrollpos + 2) {
            continue;
        }
		Boxx* box = lay->node->vidbox;
        box->upvtxtoscr();
		int endx = false;
		if ((i == itlayers.size() - 1 || i == mainmix->scenes[deck][mainmix->currscene[deck]]->scrollpos + 2)) {
			endx = true;
		}

		if (!mainmix->moving) {
			bool no = false;
			if (mainprogram->dragbinel) {
				if (mainprogram->dragbinel->type == ELEM_DECK || mainprogram->dragbinel->type == ELEM_MIX) {
					no = true;
				}
			}
            if ((box->scrcoords->x1 - mainprogram->xvtxtoscr(0.075f) < mainprogram->mx && mainprogram->mx < box->scrcoords->x1 + mainprogram->xvtxtoscr(0.075f))) {
                endx = 0;
            }
			if (!no) {
				bool cond1 = (box->scrcoords->y1 < mainprogram->my + box->scrcoords->h && mainprogram->my < box->scrcoords->y1);
				bool cond2 = (box->scrcoords->x1 + box->scrcoords->w * 0.25f < mainprogram->mx && mainprogram->mx < box->scrcoords->x1 + box->scrcoords->w * 0.75f);
				if (cond1 && cond2) {
					// handle dragging things into layer monitors of deck
					lay->queueing = true;
				    lay->tempqueue = true;
					mainprogram->queueing = true;
					mainmix->currlay[!mainprogram->prevmodus] = lay;
					if (mainprogram->lmover || mainprogram->middlemouse || mainprogram->laymenu1->state > 1 || mainprogram->laymenu2->state > 1 || mainprogram->newlaymenu->state > 1) {
						set_queueing(false);
                        bool clipup = false;
						if (mainprogram->dragbinel) {
							mainprogram->laymenu1->state = 0;
							mainprogram->laymenu2->state = 0;
							mainprogram->newlaymenu->state = 0;
                            int pos = std::find(mainmix->currlays[!mainprogram->prevmodus].begin(), mainmix->currlays[!mainprogram->prevmodus].end(), lay) - mainmix->currlays[!mainprogram->prevmodus].begin();
                            if (pos == mainmix->currlays[!mainprogram->prevmodus].size()) {
                                pos = -1;
                            }
                            mainmix->open_dragbinel(lay, pos);

                            if (mainprogram->dragclip) {
                                if (lay == mainprogram->draglay) {
                                    mainprogram->draglay->clips->erase(std::find(mainprogram->draglay->clips->begin(),
                                                                                mainprogram->draglay->clips->end(),
                                                                                mainprogram->dragclip));
                                    delete mainprogram->dragclip;
                                    mainprogram->dragclip = nullptr;
                                    clipup = true;
                                }
                            }
                            mainprogram->leftmouse = false;
						}
						mainprogram->rightmouse = true;
						binsmain->handle(0);
						enddrag();
                        mainprogram->rightmouse = false;
                        if (clipup) {
                            lay->queueing = true;
                            mainprogram->queueing = true;
                        }
                        mainprogram->recundo = true;
						return;
					}
				}
				else if (cond1 && ((endx && box->scrcoords->x1 + box->scrcoords->w - mainprogram->xvtxtoscr(0.075f) < mainprogram->mx && mainprogram->mx < box->scrcoords->x1 + box->scrcoords->w) || ((box->scrcoords->x1 - mainprogram->xvtxtoscr(0.075f) < mainprogram->mx && mainprogram->mx < box->scrcoords->x1 + mainprogram->xvtxtoscr(0.075f))))) {
					// handle dragging things to the end of a layer monitor
					if (mainprogram->lmover) {
						Layer* inlay = mainmix->add_layer(layers, lay->pos + endx);
						if (inlay->pos == *scrollpos + 3) (*scrollpos)++;
						if (mainprogram->dragbinel) {
                            mainmix->open_dragbinel(inlay, -1);
                        }
                        mainprogram->lmover = false;
                        mainprogram->leftmouse = false;
						mainprogram->rightmouse = true;
						binsmain->handle(0);
						enddrag();
                        mainprogram->rightmouse = false;
                        mainprogram->recundo = true;
						return;
					}
				}
			    if (!cond1 || !cond2)
			    {
			        if (lay->tempqueue)
			        {
			            if (!lay->cliploopbox->in() && !(mainprogram->my <= mainprogram->yvtxtoscr(mainprogram->layh + 0.05f) && mainprogram->my >= mainprogram->yvtxtoscr(mainprogram->layh)))
			            {
			                bool inclip = false;
			                for (auto clip : *lay->clips)
			                {
			                    if (clip->box->in())
			                    {
			                        inclip = true;
			                        break;
			                    }
			                }
			                if (!inclip)
			                {
			                    lay->queueing = false;
			                    lay->tempqueue = false;
			                }
			            }
			        }
			    }

				int numonscreen = itlayers.size() - *scrollpos;
				if (0 <= numonscreen && numonscreen <= 2) {
				    if (mainprogram->xvtxtoscr(mainprogram->numw + deck * 1.0f + numonscreen * mainprogram->layw) < mainprogram->mx && mainprogram->mx > deck * (glob->w / 2.0f) && mainprogram->mx < (deck + 1) * (glob->w / 2.0f)) {
						if (0 < mainprogram->my && mainprogram->my < mainprogram->yvtxtoscr(mainprogram->layh)) {
							float blue[] = { 0.5, 0.5 , 1.0, 1.0 };
							draw_box(nullptr, blue, -1.0f + mainprogram->numw + deck * 1.0f + numonscreen * mainprogram->layw, 1.0f - mainprogram->layh, mainprogram->layw, mainprogram->layh, -1);
							if (mainprogram->lmover) {
								// handle draggingndropping into black space to the right of deck layer monitors
								lay = mainmix->add_layer(layers, layers.size());
                                if (mainprogram->dragbinel) {
                                    mainmix->open_dragbinel(lay, -1);
								}
								mainprogram->rightmouse = true;
								binsmain->handle(0);
								enddrag();
                                mainprogram->rightmouse = false;
                                mainprogram->recundo = true;
								return;
							}
						}
					}
				}
			}
		}
	}
}


bool get_imagetex(Layer *lay, std::string path) {
	lay->dummy = 1;
    lay->transfered = true;
	lay->open_image(path);
	if (lay->filename == "") {
        return false;
    }
    lay->texprocessed = true;

    return true;
}


bool get_videotex(Layer *lay, std::string path) {

    // get the first frame of this video and put it in a GL texture, as representation for the video

    GLenum err;
    lay->dummy = 1;

    lay->transfered = true;
    lay->open_video(0, path, true, true);
    if (mainprogram->openerr) {
        mainprogram->openerr = false;
        mainprogram->errlays.push_back(lay);
        lay->close();
        return false;
    }
    std::unique_lock<std::mutex> olock(lay->endopenlock);
    lay->endopenvar.wait(olock, [&] { return lay->opened; });
    lay->opened = false;
    olock.unlock();
    if (mainprogram->openerr) {
        printf("error loading video texture!\n");
        mainprogram->errlays.push_back(lay);
        mainprogram->openerr = false;
        lay->close();
        return false;
    }
    lay->frame = 0.0f;
    lay->prevframe = -1.0f;
    lay->initialized = true;
    lay->keyframe = true;
    lay->ready = true;
    lay->keyframe = false;
    while (lay->ready) {
        lay->startdecode.notify_all();
    }
    std::unique_lock<std::mutex> lock(lay->enddecodelock);
    lay->enddecodevar.wait(lock, [&] {return lay->processed; });
    lay->processed = false;
    lock.unlock();
    lay->texprocessed = true;

    return true;
}

void iterate_masks(Layer *lay, bool open)
{
    if (lay->filename != "") {
        if (lay->ismask)
        {
            if (mainprogram->frameinc == 0.0f)
            {
                mainprogram->frameinc = (lay->endframe->value - lay->startframe->value) / 32.0f;
            }
            lay->frame += mainprogram->frameinc * lay->speed->value;
            if (lay->frame < lay->startframe->value) {
                lay->frame = lay->endframe->value;
            }
            else if (lay->frame > lay->endframe->value) {
                lay->frame = 0.0f;
            }
        }
        if (lay->type == ELEM_IMAGE)
        {
            int frameIdx = lay->frame;
            int w = lay->loadedImage->getFrameWidth(frameIdx);
            int h = lay->loadedImage->getFrameHeight(frameIdx);

            glBindTexture(GL_TEXTURE_2D, lay->texture);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);

            auto svec = lay->get_inside_offsets(w, h);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE,
                            lay->loadedImage->getFrameData(frameIdx));
        }
        else
        {
            if (open)
            {
                std::unique_lock<std::mutex> olock(lay->endopenlock);
                lay->endopenvar.wait(olock, [&] { return lay->opened; });
                lay->opened = false;
                olock.unlock();
            }
            else
            {
                {
                    std::lock_guard<std::mutex> lock(lay->decresult_mutex);
                    lay->decresult->newdata = false;
                }
            }

            //lay->frame = lay->numf / 2.0f;
            lay->prevframe = lay->frame - 1;
            lay->initialized = true;
            lay->keyframe = true;
            lay->ready = true;
            lay->keyframe = false;
            while (lay->ready) {
                lay->startdecode.notify_all();
            }
            std::unique_lock<std::mutex> lock(lay->enddecodelock);
            lay->enddecodevar.wait(lock, [&] {return lay->processed; });
            lay->processed = false;
            lock.unlock();
            if (open)
            {
                lay->initialize(lay->decresult->width, lay->decresult->height);
            }
            
            lay->node->layer = lay;
            lay->node->calc = true;
            lay->node->walked = false;
            lay->playbut->value = false;
            lay->revbut->value = false;
            lay->bouncebut->value = false;
            for (int k = 0; k < lay->effects[0].size(); k++) {
                lay->effects[0][k]->node->calc = true;
                lay->effects[0][k]->node->walked = false;
            }

            int compression, width, height;
            size_t size;
            char* data;
            {
                std::lock_guard<std::mutex> lock(lay->decresult_mutex);
                compression = lay->decresult->compression;
                width = lay->decresult->width;
                height = lay->decresult->height;
                size = lay->decresult->size;
                data = lay->decresult->data;
            }

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, lay->texture);
            if (yuv_to_texture(lay, lay->texture)) {
                // GPU converted picture (including the Hap variants that need a shader)
            }
            else if (lay->vidformat == AV_CODEC_ID_HAP) {
                if (compression == 187 || compression == 171) {
                    glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width,
                                              height,
                                              GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
                                              size, data);
                } else if (compression == 190 || compression == 174) {
                    glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width,
                                              height,
                                              GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                                              size, data);
                }
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA,
                                GL_UNSIGNED_BYTE,
                                data);
            }
        }
        lay->changeinit = 2;
    }
    for (auto masklay : lay->masks)
    {
        iterate_masks(masklay, open);
    }
    if (lay->masks.size())
    {
        mainmix->reconnect_all(lay->masks);
    }
    for (int m = 0; m < 2; m++)
    {
        for (auto eff : lay->effects[m])
        {
            for (auto effmasklay : eff->masks)
            {
                iterate_masks(effmasklay, open);
            }
            if (eff->masks.size())
            {
                mainmix->reconnect_all(eff->masks);
            }
        }
    }
}

bool get_layertex(Layer *lay, std::string path) {
    // get the middle frame of this layer files' video and put it in a GL texture, as representation for the video
    lay->dummy = true;
    lay->pos = 0;
    lay->node = mainprogram->nodesmain->currpage->add_videonode(2);
    lay->node->layer = lay;
    lay->transfered = true;
    lay->keepeffbut->value = false;
    lay->keepmaskbut->value = false;
    Layer *l = mainmix->open_layerfile(path, lay, false, false);
    if (l->isfsourcenr == -1 && l->ffglsourcenr == -1)
    {
    }
    mainprogram->getvideotexlayers[std::find(mainprogram->getvideotexlayers.begin(), mainprogram->getvideotexlayers.end(), lay) - mainprogram->getvideotexlayers.begin()] = l;
    lay->close();
    lay = l;
    //if (lay->filename == "") return -1;
    lay->dummy = true;
    lay->pos = 0;
    lay->deck = 1;
    lay->blendnode = mainprogram->nodesmain->currpage->add_blendnode(MIXING, !mainprogram->prevmodus);

    iterate_masks(l);

    std::vector<Layer*> layers;
    layers.push_back(lay);
    lay->layers = &layers;
    mainmix->reconnect_all(layers);

    lay->keyframe = false;
    lay->texprocessed = true;

    return true;
}

bool get_deckmixtex(Layer *lay, std::string path) {
    // get the representational jpeg of this deck/mix that was saved with/in the deck/mix file and put it in a GL
    // texture

	std::string result = mainprogram->deconcat_files(path);
	bool concat = (result != "");
	std::ifstream rfile;
	if (concat) rfile.open(result);
	else rfile.open(path);
	std::string istring;

	int32_t num;
	if (concat) {
		std::fstream bfile;
		bfile.open(path, ios::in | ios::binary);
        bfile.read((char*)& num, 4); // 20011975
		bfile.read((char*)& num, 4);
        mainprogram->result = result;
        mainprogram->resnum = num;
        if (lay) lay->texprocessed = true;
	}
	else {
        mainprogram->resnum = -1;
        return false;
    }

    return true;
}


void handle_scenes(Scene* scene) {
	// Draw scene boxes
	float red[] = { 1.0, 0.5, 0.5, 1.0 };
    if (!mainmix->editedmask[1][scene->deck] && !mainmix->editedmaskeff[1][scene->deck]) {
        for (int i = 3; i > -1; i--) {
            Boxx *box = mainmix->scenes[scene->deck][i]->box;
            if (i == mainmix->currscene[scene->deck]) {
                box->acolor[0] = 1.0f;
                box->acolor[1] = 0.5f;
                box->acolor[2] = 0.5f;
                box->acolor[3] = 1.0f;
            } else {
                box->acolor[0] = 0.0f;
                box->acolor[1] = 0.0f;
                box->acolor[2] = 0.0f;
                box->acolor[3] = 1.0f;
            }
            draw_box(box, -1);
        }
        // Handle sceneboxes
        bool found = false;
        for (int i = 0; i < 4; i++) {
            Boxx *box = mainmix->scenes[scene->deck][i]->box;
            Button *but = mainmix->scenes[scene->deck][i]->button;
            box->acolor[0] = 0.0;
            box->acolor[1] = 0.0;
            box->acolor[2] = 0.0;
            box->acolor[3] = 1.0;
            if (box->in()) {
                found = true;
                if (((mainprogram->leftmouse) && !mainprogram->menuondisplay && !mainprogram->swappingscene)) {
                    mainprogram->recundo = false;
                    // switch scenes
                    Scene *si = mainmix->scenes[scene->deck][i];
                    //if (i == mainmix->currscene[scene->deck]) continue;

                    mainprogram->swappingscene = true;

                    if (mainprogram->shift) {
                        bool dck = 0;
                        if (si == mainmix->scenes[0][i]) {
                            dck = 1;
                        }
                        mainmix->scenes[dck][i]->switch_to(true);
                        mainmix->currscene[dck] = i;

                        if (mainmix->currscene[0] == mainmix->currscene[1]) {
                            mainmix->scenes[0][mainmix->currscene[0]]->crossfade = mainmix->crossfadecomp->value;
                            mainmix->scenes[1][mainmix->currscene[1]]->crossfade = mainmix->crossfadecomp->value;
                        }
                        mainmix->crossfadecomp->value = si->crossfade;
                    }
                    si->switch_to(true);

                    mainmix->currscene[scene->deck] = i;
                    mainmix->setscene = -1;
                    si->loaded = false;
                    mainprogram->leftmouse = false;
                }

                box->acolor[0] = 0.5;
                box->acolor[1] = 0.5;
                box->acolor[2] = 1.0;
                box->acolor[3] = 1.0;
            }

            std::string s = std::to_string(i + 1);
            std::string pchar;
            pchar = s;
            if (mainmix->learnbutton == but && mainmix->learn) pchar = "M";
            render_text(pchar, white, box->vtxcoords->x1 + 0.01f, box->vtxcoords->y1 + 0.025f, 0.0006f, 0.001f);
        }
    }
}



// Records every string do_text_input()/do_text_input_multiple_lines() render, so end_input()
// can free the textures render_text() cached for them (Program::delete_text()) once the edit
// session ends - otherwise every distinct substring/line typed leaves a cached texture behind.
static std::vector<float> render_text_tracked(const std::string& stext, const char* ctext, float *textc, float x, float y, float sx, float sy, int smflag, bool display, bool vertical, const char* save = "true") {
    mainprogram->inputtexttracker.insert({stext, smflag});
    return render_text(stext, ctext, textc, x, y, sx, sy, smflag, display, vertical, save);
}

// The cursor and selection are positions in mainprogram->inputtext: a selection left over from an earlier, longer text
// would make the substr() calls on it throw
static void clamp_text_cursor() {
    const int len = (int)mainprogram->inputtext.length();
    if (mainprogram->cursorpos0 > len) mainprogram->cursorpos0 = len;
    if (mainprogram->cursorpos1 > len || mainprogram->cursorpos2 > len) {
        mainprogram->cursorpos1 = -1;
        mainprogram->cursorpos2 = -1;
    }
}

// Undo/redo of the text being edited (single line and multiline alike).  While a text is being edited, ctrl/cmd+Z and
// ctrl/cmd+Y (or +shift+Z) act on this, not on the program-wide undo.
struct TextUndoStep {
    std::string text;
    int cursor;
};
static std::vector<TextUndoStep> textUndoStack;
static std::vector<TextUndoStep> textRedoStack;
static std::string textUndoLast;     // what the text was after the last change we saw: anything else is a new edit
static int textUndoLastCursor = -1;
static int textUndoLastKind = 0;     // 1: a run of typed characters, 2: a run of deletions (these are one step each)

static void text_undo_reset() {
    textUndoStack.clear();
    textRedoStack.clear();
    textUndoLast.clear();
    textUndoLastCursor = -1;
    textUndoLastKind = 0;
}

void do_text_input(float x, float y, float sx, float sy, int mx, int my, float width, int smflag, PrefItem* item) {
    do_text_input(x, y, sx, sy, mx, my, width, smflag, item, false);
}

void do_text_input(float x, float y, float sx, float sy, int mx, int my, float width, int smflag, PrefItem *item, bool directdraw) {
		// handle display and mouse selection of keyboard input
	bool bufb = mainprogram->frontbatch;
    mainprogram->tooltipmilli = 0.0f;
    clamp_text_cursor();
	float textw;
	std::vector<float> textwvec;
	std::vector<float> totvec = render_text_tracked(mainprogram->inputtext, nullptr, white, x, y, sx, sy, smflag, 0, 0, "true");
	float cps = textwvec_total(totvec);
	if (mainprogram->cursorpixels == -1) {
		// initialize: cursor at end, shift string if bigger than space
		mainprogram->cursorpixels = mainprogram->xvtxtoscr(cps);
		mainprogram->startcursor = 0;
		mainprogram->endcursor = totvec.size();
		float total2 = 0.0f;
		for (int j = 0; j < totvec.size(); j++) {
			total2 += mainprogram->xvtxtoscr(totvec[j]);
			if (total2 + width > mainprogram->cursorpixels) {
				mainprogram->startcursor = j + 1;
				std::string part = mainprogram->inputtext.substr(mainprogram->startcursor, mainprogram->inputtext.length() - mainprogram->startcursor);
				std::vector<float> parttextvec = render_text_tracked(part, nullptr, white, x, y, sx, sy, smflag, 0, 0, "true");
				float parttextw = textwvec_total(parttextvec);
				mainprogram->startpos = mainprogram->xvtxtoscr(cps - parttextw);
				break;
			}
		}
	}
	float distin = 0.0f;
	if (mainprogram->leftmousedown || mainprogram->leftmouse || mainprogram->orderleftmousedown || mainprogram->orderleftmouse) {
		// clicking inside the edited string
        bool found = false;
		if (totvec.size()) {
		    for (int j = 0; j < totvec.size() + 1; j++) {
		        if (my < mainprogram->yvtxtoscr(1.0f - (y - 0.005f)) && my > mainprogram->yvtxtoscr(1.0f - (y + (mainprogram->texth)
		        / (2070.0f / glob->h)))) {
                    float maxx;
                    if (j == totvec.size()) {
                        maxx = glob->w;
                    }
                    else {
                        maxx = mainprogram->xvtxtoscr(x + 1.0f + distin
                                                      + (j > 0) * totvec[j - 1 + (j == 0)] / 2.0f + totvec[j] / 2.0f);
                    }
		            if (mx >= mainprogram->xvtxtoscr(x + 1.0f + distin) * (j != 0) - mainprogram->startpos && mx <= maxx - mainprogram->startpos) {
		                // click or drag inside path moves edit cursor
		                found = true;
		                if (mainprogram->leftmousedown || mainprogram->orderleftmousedown) {
		                    if (!mainprogram->cursorreset) {
		                        if (mainprogram->cursorpos1 == -1) {
		                            mainprogram->cursorpos1 = j;
		                            mainprogram->cursorpos2 = j;
	
		                        }
		                        else {
		                            mainprogram->cursorpos2 = j;
		                        }
		                    }
		                    else {
		                        if (mainprogram->cursortemp1 == -1) {
		                            mainprogram->cursortemp1 = j;
		                            mainprogram->cursortemp2 = j;
		                        }
		                        else mainprogram->cursortemp2 = j;
		                        if (mainprogram->cursortemp1 != mainprogram->cursortemp2) {
		                            mainprogram->cursorpos1 = mainprogram->cursortemp1;
		                            mainprogram->cursorpos2 = mainprogram->cursortemp2;
		                            mainprogram->cursorreset = false;
		                        }
		                    }
		                }
		                if (mainprogram->leftmouse || mainprogram->orderleftmouse) {
		                    mainprogram->cursorpos0 = j;
		                    if (mainprogram->cursorreset) {
		                        mainprogram->cursorpos1 = -1;
		                        mainprogram->cursorpos2 = -1;
		                    }
		                    mainprogram->cursorreset = true;
		                    mainprogram->cursortemp1 = -1;
		                    mainprogram->cursortemp2 = -1;
		                }
		                mainprogram->leftmouse = false;
		                break;
		            }
		        }
		        if (j > 0) distin += totvec[j - 1] / 2.0f;
		    	if (j != totvec.size()) {
		    		distin += totvec[j] / 2.0f;
		    	}
		    }
		}
		if (found == false) {
			//when clicked outside path, cancel edit
            if (mainprogram->renaming == EDIT_BINNAME) {
                for (BinElement *elem: binsmain->currbin->elements) {
                    if (elem->path != "") {
                        elem->autosavejpegsaved = false;
                    }
                }
            }
            mainmix->adaptnumparam = nullptr;
            mainmix->adapttextparam = nullptr;
			if (item) item->renaming = false;
			if (mainmix->retargeting) {
                mainmix->renaming = false;
			}
			mainprogram->renaming = EDIT_NONE;
			end_input();
		}
        mainprogram->recundo = false;
	}
	if (mainprogram->renaming != EDIT_NONE) {
		std::string part = mainprogram->inputtext.substr(0, mainprogram->cursorpos0);
		textwvec = render_text_tracked(part, nullptr, white, x, y, sx, sy, smflag, 0, 0, "true");
		textw = textwvec_total(textwvec);
		mainprogram->cursorpixels = mainprogram->xvtxtoscr(textw);
		if (mainprogram->cursorpixels < mainprogram->startpos) {
			// cursor goes beyond left space border
			float total1 = 0.0f;
			for (int i = 0; i < totvec.size(); i++) {
				if (total1 > mainprogram->cursorpixels) {
					mainprogram->startpos = mainprogram->cursorpixels;
					mainprogram->startcursor = i - 1;
					break;
				}
				total1 += mainprogram->xvtxtoscr(totvec[i]);
			}
			float total2 = 0.0f;
			for (int i = 0; i < totvec.size(); i++) {
				total2 += mainprogram->xvtxtoscr(totvec[i]);
				if (total2 > mainprogram->startpos + width) {
					mainprogram->endcursor = i + 1;
					break;
				}
			}
		}
		else if (mainprogram->cursorpixels - mainprogram->startpos > width) {
			// cursor goes beyond right space border
			float total1 = 0.0f;
			for (int i = 0; i < totvec.size(); i++) {
				total1 += mainprogram->xvtxtoscr(totvec[i]);
				if (total1 > mainprogram->startpos + width) {
					mainprogram->endcursor = i + 1;
					float total2 = 0.0f;
					for (int j = 0; j < totvec.size(); j++) {
						total2 += mainprogram->xvtxtoscr(totvec[j]);
						if (total2 + width > mainprogram->cursorpixels) {
							mainprogram->startcursor = j + 1;
							part = mainprogram->inputtext.substr(mainprogram->startcursor, mainprogram->inputtext.length() - mainprogram->startcursor);
							std::vector<float> parttextvec = render_text_tracked(part, nullptr, white, x, y, sx, sy, smflag, 0, 0, "true");
							float parttextw = textwvec_total(parttextvec);
							mainprogram->startpos = mainprogram->xvtxtoscr(cps - parttextw);
							break;
						}
					}
					break;
				}
			}
		}
		if (mainprogram->xvtxtoscr(cps) < width) {
			mainprogram->startcursor = 0;
			mainprogram->endcursor = mainprogram->inputtext.length();
			mainprogram->startpos = 0;
		}
		mainprogram->startcursor = std::clamp(mainprogram->startcursor, 0, (int)mainprogram->inputtext.length());
		mainprogram->endcursor = std::clamp(mainprogram->endcursor, 0, (int)mainprogram->inputtext.length());
		part = mainprogram->inputtext.substr(mainprogram->startcursor, mainprogram->endcursor - mainprogram->startcursor);
		render_text_tracked(part, nullptr, white, x, y, sx, sy, smflag, 1, 0);

	    if (mainprogram->cursorpos1 == -1) {
			// draw cursor line
			if (mainprogram->inputtext == "") {
                int w2 = 0;
                int h2 = 0;
                if (binsmain->inbin) {
                    w2 = mainprogram->globw;
                    h2 = mainprogram->globh;
                }
                else if (smflag == 0) {
                    w2 = glob->w;
                    h2 = glob->h;
                }
                else {
                    w2 = smw;
                    h2 = smh;
                }
                int psize = (int)((sy * 24000.0f * h2 / 1346.0f) * (0.5625f / ((float)h2 / (float)w2)));
                mainprogram->texth = mainprogram->yscrtovtx(psize * 3);
			}
			else mainprogram->buth = mainprogram->texth;
			register_line_draw(white, x + textw - mainprogram->xscrtovtx(mainprogram->startpos) - sx * 4.0f / (float)((smflag > 0) + 1), y - 0.005f - (smflag
			> 0) * 0.005f, x + textw - mainprogram->xscrtovtx(mainprogram->startpos) - sx * 4.0f / (float)((smflag > 0) + 1), y + ((mainprogram->texth / 2.6f)
			/ (2070.0f / glob->h)) / (float)((smflag > 0) + 1), directdraw);
		}
		else {
			// draw cursor block
			int c1 = mainprogram->cursorpos1;
			int c2 = mainprogram->cursorpos2;
			if (c2 < c1) {
				// when selecting from right to left
				std::swap(c1, c2);
			}
			std::string part = mainprogram->inputtext.substr(mainprogram->startcursor, c1 - mainprogram->startcursor);
			textwvec = render_text_tracked(part, nullptr, white, x, y, sx, sy, smflag, 0, 0, "true");
			float textw1 = textwvec_total(textwvec) - sx / 8.0f;
			part = mainprogram->inputtext.substr(c1, c2 - c1);
			textwvec = render_text_tracked(part, nullptr, white, x + textw1, y, sx, sy, smflag, 0, 0, "true");
			float textw2 = textwvec_total(textwvec);

            float box_y = y - 0.005f - (smflag > 0) * 0.005f;
            float box_height = 0.005f + (mainprogram->texth / 2.6f) / (2070.0f / glob->h) - (smflag > 0) * (mainprogram->texth / 4.2f) + 0.005f + (smflag > 0) * 0.005f;
            mainprogram->frontbatch = true;
		    draw_box(white, white, x + textw1, box_y, textw2, box_height, -1, false, false, true); // last parameter: graphic inversion
            mainprogram->frontbatch = bufb;
		}
	}
}


// Helper struct for multi-line text input
struct TextLine {
    int startIdx;      // Start index in original string
    int endIdx;        // End index in original string (exclusive)
    float width;       // Rendered width of this line
};

// Word-wrap text into lines that fit within maxWidth
static std::vector<TextLine> wrap_text_to_lines(const std::string& text, float x, float y, float sx, float sy, int smflag, float maxWidthPixels) {
    std::vector<TextLine> lines;
    if (text.empty()) {
        lines.push_back({0, 0, 0.0f});
        return lines;
    }

    // Decode UTF-8 once, tracking each codepoint's byte offset - mirrors render_text()'s own
    // decode loop so the per-codepoint widths below line up with byte offsets into `text`.
    struct Cp { int byteStart; uint32_t cp; };
    std::vector<Cp> cps;
    {
        const unsigned char* s = (const unsigned char*)text.c_str();
        int len = (int)text.length();
        for (int i = 0; i < len; ) {
            uint32_t cp; int blen;
            if (s[i] < 0x80) { cp = s[i]; blen = 1; }
            else if ((s[i] & 0xE0) == 0xC0 && i + 1 < len) { cp = (s[i] & 0x1F) << 6 | (s[i+1] & 0x3F); blen = 2; }
            else if ((s[i] & 0xF0) == 0xE0 && i + 2 < len) { cp = (s[i] & 0x0F) << 12 | (s[i+1] & 0x3F) << 6 | (s[i+2] & 0x3F); blen = 3; }
            else if ((s[i] & 0xF8) == 0xF0 && i + 3 < len) { cp = (s[i] & 0x07) << 18 | (s[i+1] & 0x3F) << 12 | (s[i+2] & 0x3F) << 6 | (s[i+3] & 0x3F); blen = 4; }
            else { cp = '?'; blen = 1; }
            cps.push_back({i, cp});
            i += blen;
        }
    }
    int n = (int)cps.size();

    // Measure every character's width with a single render_text() call instead of
    // re-rendering a growing substring per character - no kerning is applied between glyphs
    // (each glyph's advance only depends on the font/size, not its neighbors), so a single
    // full-string pass gives identical per-character widths to the old per-substring calls,
    // for a fraction of the FreeType/GL work (that O(n) loop of calls each re-did the full,
    // uncached glyph-texture build render_text() does when save="true").
    std::vector<float> charWidths = render_text_tracked(text, nullptr, white, x, y, sx, sy, smflag, 0, 0, "true");
    std::vector<float> cum(n + 1, 0.0f);
    for (int i = 0; i < n; i++) {
        cum[i + 1] = cum[i] + (i < (int)charWidths.size() ? charWidths[i] : 0.0f);
    }
    auto byteAt = [&](int cpIdx) { return cpIdx < n ? cps[cpIdx].byteStart : (int)text.length(); };
    auto lineWidth = [&](int startCp, int endCp) { return cum[endCp] - cum[startCp]; };

    int lineStart = 0;      // codepoint index
    int lastSpace = -1;     // codepoint index

    for (int i = 0; i <= n; i++) {
        uint32_t c = (i < n) ? cps[i].cp : 0;
        if (i == n || c == '\n') {
            // End of text or explicit newline
            int endByte = (i == n) ? (int)text.length() : cps[i].byteStart;
            lines.push_back({byteAt(lineStart), endByte, lineWidth(lineStart, i)});
            lineStart = i + 1;
            lastSpace = -1;
            continue;
        }

        float currentWidth = mainprogram->xvtxtoscr(lineWidth(lineStart, i + 1));

        if (c == ' ') {
            lastSpace = i;
        }

        if (currentWidth > maxWidthPixels && i > lineStart) {
            // Line too long, need to wrap
            int wrapAt = (lastSpace > lineStart) ? lastSpace : i;

            lines.push_back({byteAt(lineStart), byteAt(wrapAt), lineWidth(lineStart, wrapAt)});

            // Skip the space if we wrapped at a space
            lineStart = (cps[wrapAt].cp == ' ') ? wrapAt + 1 : wrapAt;
            lastSpace = -1;
        }
    }

    // Handle any remaining text
    if (lineStart < n) {
        lines.push_back({byteAt(lineStart), (int)text.length(), lineWidth(lineStart, n)});
    }

    if (lines.empty()) {
        lines.push_back({0, 0, 0.0f});
    }

    return lines;
}

// Find which line and position within line for an absolute cursor position
static void cursor_to_line_pos(int cursorPos, const std::vector<TextLine>& lines, int& lineIdx, int& posInLine) {
    for (int i = 0; i < (int)lines.size(); i++) {
        if (cursorPos <= lines[i].endIdx) {
            lineIdx = i;
            posInLine = cursorPos - lines[i].startIdx;
            return;
        }
    }
    // Cursor at end
    lineIdx = (int)lines.size() - 1;
    posInLine = lines[lineIdx].endIdx - lines[lineIdx].startIdx;
}

std::vector<std::string> wrap_text_lines(const std::string& text, float x, float y, float sx, float sy, int smflag, float maxWidthPixels) {
    std::vector<std::string> result;
    for (const TextLine& line : wrap_text_to_lines(text, x, y, sx, sy, smflag, maxWidthPixels)) {
        result.push_back(text.substr(line.startIdx, line.endIdx - line.startIdx));
    }
    return result;
}

// Static scroll offset for multi-line text input (persists between frames)
static int multilineScrollOffset = 0;
// cursor and text as of the last frame: the view only follows the cursor when one of them changed, so that it stays
// where the mousewheel put it
static int multilineLastCursor = -1;
static std::string multilineLastText;
static float multilineWheel = 0.0f;     // not yet scrolled part of fractional (touchpad) wheel steps

void render_scrolled_lines(const std::vector<std::string> &lines, Boxx *box, int &scroll, int maxLines, float x, float y, float sx, float sy, float lineHeight) {
    const int maxscroll = std::max(0, (int)lines.size() - maxLines);
    if (maxscroll > 0 && mainprogram->mousewheel && box->in()) {
        multilineWheel += mainprogram->mousewheel;
        int steps = (int)multilineWheel;
        multilineWheel -= steps;
        scroll = std::clamp(scroll - steps, 0, maxscroll);
        mainprogram->mousewheel = 0.0f;
    }
    const int first = std::clamp(scroll, 0, maxscroll);
    for (int i = 0; i < maxLines && first + i < (int)lines.size(); i++) {
        render_text(lines[first + i], white, x, y - lineHeight * i, sx, sy);
    }
}

// The end of the last paragraph above line lineIdx (of lineIdx == lines.size() for below the text), or -1
static int paragraph_end_before(const std::vector<TextLine>& lines, int lineIdx) {
    for (int k = lineIdx - 1; k >= 0; k--) {
        if (lines[k].endIdx > lines[k].startIdx) return lines[k].endIdx;
    }
    return -1;
}

std::vector<std::string> do_text_input_multiple_lines(float x, float y, float sx, float sy, int mx, int my, float width, float lineHeight, int maxLines, int smflag, PrefItem* item, int *scroll) {
    return do_text_input_multiple_lines(x, y, sx, sy, mx, my, width, lineHeight, maxLines, smflag, item, false, scroll);
}

std::vector<std::string> do_text_input_multiple_lines(float x, float y, float sx, float sy, int mx, int my, float width, float lineHeight, int maxLines, int smflag, PrefItem* item, bool directdraw, int *scroll) {
    // Multi-line text input with word wrapping and vertical scrolling
    bool budm = mainprogram->directmode;

    mainprogram->tooltipmilli = 0.0f;
    clamp_text_cursor();

    // Word-wrap text into lines
    std::vector<TextLine> lines = wrap_text_to_lines(mainprogram->inputtext, x, y, sx, sy, smflag, width);

    // Initialize cursor position if needed
    if (mainprogram->cursorpixels == -1) {
        mainprogram->cursorpos0 = mainprogram->inputtext.length();
        mainprogram->cursorpixels = 0;
        mainprogram->startcursor = 0;
        mainprogram->startpos = 0;
        // continue at the box's remembered scroll position: the view only moves once the cursor or the text changes
        multilineScrollOffset = scroll ? *scroll : 0;
        multilineLastCursor = scroll ? mainprogram->cursorpos0 : -1;
        multilineLastText = mainprogram->inputtext;
        multilineWheel = 0.0f;
    }

    // Calculate line height in GL coordinates
    float glLineHeight = lineHeight;

    // Determine visible line range
    int totalLines = (int)lines.size();
    int visibleLines = (maxLines > 0) ? std::min(maxLines, totalLines) : totalLines;

    // Find cursor line for auto-scrolling
    int cursorLine = 0, cursorPosInLine = 0;
    cursor_to_line_pos(mainprogram->cursorpos0, lines, cursorLine, cursorPosInLine);

    // Handle arrow up/down navigation
    if (mainprogram->arrowup && cursorLine > 0) {
        // Move to previous line at same character position
        int targetLine = cursorLine - 1;
        int lineLength = lines[targetLine].endIdx - lines[targetLine].startIdx;
        int newPosInLine = std::min(cursorPosInLine, lineLength);
        mainprogram->cursorpos0 = lines[targetLine].startIdx + newPosInLine;
        mainprogram->arrowup = false;
        // Recalculate cursor position
        cursor_to_line_pos(mainprogram->cursorpos0, lines, cursorLine, cursorPosInLine);
    } else {
        mainprogram->arrowup = false;
    }

    if (mainprogram->arrowdown && cursorLine < (int)lines.size() - 1) {
        // Move to next line at same character position
        int targetLine = cursorLine + 1;
        int lineLength = lines[targetLine].endIdx - lines[targetLine].startIdx;
        int newPosInLine = std::min(cursorPosInLine, lineLength);
        mainprogram->cursorpos0 = lines[targetLine].startIdx + newPosInLine;
        mainprogram->arrowdown = false;
        // Recalculate cursor position
        cursor_to_line_pos(mainprogram->cursorpos0, lines, cursorLine, cursorPosInLine);
    } else {
        mainprogram->arrowdown = false;
    }

    auto cursor_moved = [&]() {
        return mainprogram->cursorpos0 != multilineLastCursor || mainprogram->inputtext != multilineLastText;
    };

    // Mousewheel over the text area scrolls the lines (one line per notch)
    if (maxLines > 0 && totalLines > maxLines && mainprogram->mousewheel) {
        float left = mainprogram->xvtxtoscr(x + 1.0f);
        // screen y grows downwards: from the top of the first line to the bottom of the last visible one
        float top = mainprogram->yvtxtoscr(1.0f - (y + (mainprogram->texth / 2.6f) / (2070.0f / glob->h)));
        float bottom = mainprogram->yvtxtoscr(1.0f - (y - (maxLines - 1) * glLineHeight - 0.005f));
        if (mx >= left && mx <= left + width && my >= top && my <= bottom) {
            multilineWheel += mainprogram->mousewheel;
            int steps = (int)multilineWheel;
            multilineWheel -= steps;
            multilineScrollOffset = std::clamp(multilineScrollOffset - steps, 0, totalLines - maxLines);
            mainprogram->mousewheel = 0.0f;
        }
    }

    // Auto-scroll to keep cursor visible
    if (maxLines > 0 && totalLines > maxLines) {
        if (cursor_moved()) {
            if (cursorLine < multilineScrollOffset) {
                // Cursor above visible area - scroll up
                multilineScrollOffset = cursorLine;
            } else if (cursorLine >= multilineScrollOffset + maxLines) {
                // Cursor below visible area - scroll down
                multilineScrollOffset = cursorLine - maxLines + 1;
            }
        }
        // Clamp scroll offset
        multilineScrollOffset = std::clamp(multilineScrollOffset, 0, totalLines - maxLines);
    } else {
        multilineScrollOffset = 0;
    }

    // Drag selection: the drag keeps going when the pointer leaves the text, and above or below it the view scrolls
    const bool release = mainprogram->textdragrelease;
    mainprogram->textdragrelease = false;
    int hity = my;
    if ((mainprogram->textdragging || release) && totalLines > 0) {
        const int shown = std::min(visibleLines, totalLines - multilineScrollOffset);
        auto line_screen_y = [&](int visIdx) {   // screen y of the middle of a shown line
            float lineY = y - visIdx * glLineHeight;
            return (mainprogram->yvtxtoscr(1.0f - (lineY - 0.005f)) +
                    mainprogram->yvtxtoscr(1.0f - (lineY + (mainprogram->texth / 2.6f) / (2070.0f / glob->h)))) / 2.0f;
        };
        const float firsty = line_screen_y(0);
        const float lasty = line_screen_y(shown - 1);
        static Uint64 lastdragscroll = 0;
        if (!release && maxLines > 0 && totalLines > maxLines && (my < firsty || my > lasty) &&
            SDL_GetTicks() - lastdragscroll > 80) {
            multilineScrollOffset = std::clamp(multilineScrollOffset + (my < firsty ? -1 : 1), 0, totalLines - maxLines);
            lastdragscroll = SDL_GetTicks();
        }
        hity = (int)std::clamp((float)my, firsty, std::max(firsty, lasty));
    }

    int firstVisibleLine = multilineScrollOffset;
    int lastVisibleLine = std::min(firstVisibleLine + visibleLines, totalLines);

    // Handle mouse clicks
    // (textclickplace: the click that started this edit also puts the cursor where it landed)
    const bool placeclick = mainprogram->textclickplace;
    mainprogram->textclickplace = false;
    const bool dragheld = mainprogram->textdragging && !release;
    if (mainprogram->leftmousedown || mainprogram->leftmouse || mainprogram->orderleftmousedown || mainprogram->orderleftmouse || placeclick || dragheld || release) {
        bool found = false;

        // Check each visible line for click
        for (int visIdx = 0; visIdx < visibleLines && (firstVisibleLine + visIdx) < totalLines; visIdx++) {
            int lineIdx = firstVisibleLine + visIdx;
            float lineY = y - visIdx * glLineHeight;  // Use visIdx for screen position
            float lineTop = mainprogram->yvtxtoscr(1.0f - (lineY - 0.005f));
            // (reaching up to the line above, so that a click between two lines doesn't miss both)
            float lineBottom = mainprogram->yvtxtoscr(1.0f - (lineY + std::max((mainprogram->texth / 2.6f) / (2070.0f / glob->h),
                                                                               glLineHeight - 0.005f)));

            if (hity <= lineTop && hity > lineBottom) {
                // Click is on this line, find character position
                const TextLine& line = lines[lineIdx];
                std::string lineText = mainprogram->inputtext.substr(line.startIdx, line.endIdx - line.startIdx);
                std::vector<float> charWidths = render_text_tracked(lineText, nullptr, white, x, lineY, sx, sy, smflag, 0, 0, "true");

                float distin = 0.0f;
                for (int j = 0; j <= (int)charWidths.size(); j++) {
                    float corrx = sx / 2.0f;
                    if (j > 0)
                    {
                        corrx = charWidths[j - 1] / 2.0f;
                    }
                    float charX = mainprogram->xvtxtoscr(x + 1.0f + distin - corrx);
                    float nextCharX;
                    if (j == (int)charWidths.size()) {
                        nextCharX = glob->w;
                    } else {
                        // up to the middle of the next character, where the next position's range starts (no gaps
                        // after a narrow character that follows a wide one)
                        nextCharX = mainprogram->xvtxtoscr(x + 1.0f + distin + charWidths[j] / 2.0f);
                    }

                    if (mx >= (j == 0 ? 0 : charX) && mx < nextCharX) {
                        int absPos = line.startIdx + j;
                        found = true;

                        // a press on the text itself starts a drag (not one elsewhere on the same row)
                        const float textleft = mainprogram->xvtxtoscr(x + 1.0f);
                        if (mainprogram->leftmousedown && mx >= textleft - 10.0f && mx <= textleft + width + 10.0f) {
                            if (!mainprogram->textdragging) {
                                // a new press: whatever an earlier click or drag left behind is dropped
                                mainprogram->cursorpos1 = -1;
                                mainprogram->cursorpos2 = -1;
                                mainprogram->cursortemp1 = -1;
                                mainprogram->cursortemp2 = -1;
                                mainprogram->cursorreset = true;
                            }
                            mainprogram->textdragging = true;
                        }

                        if (mainprogram->leftmousedown || mainprogram->orderleftmousedown || dragheld) {
                            if (!mainprogram->cursorreset) {
                                if (mainprogram->cursorpos1 == -1) {
                                    mainprogram->cursorpos1 = absPos;
                                    mainprogram->cursorpos2 = absPos;
                                } else {
                                    mainprogram->cursorpos2 = absPos;
                                }
                            } else {
                                if (mainprogram->cursortemp1 == -1) {
                                    mainprogram->cursortemp1 = absPos;
                                    mainprogram->cursortemp2 = absPos;
                                } else {
                                    mainprogram->cursortemp2 = absPos;
                                }
                                if (mainprogram->cursortemp1 != mainprogram->cursortemp2) {
                                    mainprogram->cursorpos1 = mainprogram->cursortemp1;
                                    mainprogram->cursorpos2 = mainprogram->cursortemp2;
                                    mainprogram->cursorreset = false;
                                }
                            }
                        }
                        if (mainprogram->leftmouse || mainprogram->orderleftmouse || placeclick || release) {
                            mainprogram->cursorpos0 = absPos;
                            if (mainprogram->cursorreset) {
                                mainprogram->cursorpos1 = -1;
                                mainprogram->cursorpos2 = -1;
                            }
                            mainprogram->cursorreset = true;
                            mainprogram->cursortemp1 = -1;
                            mainprogram->cursortemp2 = -1;
                        }
                        mainprogram->leftmouse = false;
                        break;
                    }

                    if (j < (int)charWidths.size()) {
                        distin += charWidths[j];
                    }
                }
                if (found) break;
            }
        }

        // a click on the empty space below the text puts the cursor at the end of the last paragraph.  (The click is
        // not consumed: ending the edit on a click outside the box is done by the box's owner.)
        if (!found && (mainprogram->leftmouse || mainprogram->orderleftmouse || placeclick) && lastVisibleLine > firstVisibleLine) {
            const float textleft = mainprogram->xvtxtoscr(x + 1.0f);
            const float lasty = y - (lastVisibleLine - firstVisibleLine - 1) * glLineHeight;
            if (mx >= textleft - 10.0f && mx <= textleft + width + 10.0f &&
                my >= mainprogram->yvtxtoscr(1.0f - (lasty - 0.005f))) {
                const int before = paragraph_end_before(lines, lastVisibleLine);
                if (before != -1) {
                    mainprogram->cursorpos0 = before;
                    mainprogram->cursorpos1 = -1;
                    mainprogram->cursorpos2 = -1;
                }
            }
        }
        mainprogram->recundo = false;
    }
    // a selection of nothing is a cursor (a selection is drawn instead of the cursor, and this one is invisible)
    if ((release || mainprogram->leftmouse || !mainprogram->leftmousedown) && !mainprogram->textdragging &&
        mainprogram->cursorpos1 != -1 && mainprogram->cursorpos1 == mainprogram->cursorpos2) {
        mainprogram->cursorpos1 = -1;
        mainprogram->cursorpos2 = -1;
    }
    if (release) {
        mainprogram->textdragging = false;
        if (mainprogram->cursorpos1 == mainprogram->cursorpos2) {
            mainprogram->cursorpos1 = -1;
            mainprogram->cursorpos2 = -1;
        }
    }
    // while dragging a selection, nothing the pointer passes over reacts to the held button
    if (mainprogram->textdragging) mainprogram->leftmousedown = false;

    // Render text and cursor if still editing
    if (mainprogram->renaming != EDIT_NONE) {
        // Re-wrap in case text changed
        lines = wrap_text_to_lines(mainprogram->inputtext, x, y, sx, sy, smflag, width);
        totalLines = (int)lines.size();

        // Re-calculate cursor position after re-wrap
        cursor_to_line_pos(mainprogram->cursorpos0, lines, cursorLine, cursorPosInLine);

        // Re-apply auto-scroll after re-wrap
        if (maxLines > 0 && totalLines > maxLines) {
            if (cursor_moved()) {
                if (cursorLine < multilineScrollOffset) {
                    multilineScrollOffset = cursorLine;
                } else if (cursorLine >= multilineScrollOffset + maxLines) {
                    multilineScrollOffset = cursorLine - maxLines + 1;
                }
            }
            multilineScrollOffset = std::clamp(multilineScrollOffset, 0, std::max(0, totalLines - maxLines));
        } else {
            multilineScrollOffset = 0;
        }
        multilineLastCursor = mainprogram->cursorpos0;
        multilineLastText = mainprogram->inputtext;
        if (scroll) *scroll = multilineScrollOffset;

        firstVisibleLine = multilineScrollOffset;
        lastVisibleLine = std::min(firstVisibleLine + (maxLines > 0 ? maxLines : totalLines), totalLines);

        // Render visible lines only
        for (int visIdx = 0; visIdx < (lastVisibleLine - firstVisibleLine); visIdx++)
        {
            int lineIdx = firstVisibleLine + visIdx;
            float lineY = y - visIdx * glLineHeight;
            const TextLine& line = lines[lineIdx];
            std::string lineText = mainprogram->inputtext.substr(line.startIdx, line.endIdx - line.startIdx);
            render_text_tracked(lineText, nullptr, white, x, lineY, sx, sy, smflag, 1, 0);
        }
        bool bufb = mainprogram->frontbatch;
        mainprogram->frontbatch = true;
        if (mainprogram->cursorpos1 == -1) {
            // Draw cursor line (only if cursor is in visible area)
            if (cursorLine >= firstVisibleLine && cursorLine < lastVisibleLine) {
                int visIdx = cursorLine - firstVisibleLine;
                float cursorY = y - visIdx * glLineHeight;
                const TextLine& line = lines[cursorLine];
                std::string beforeCursor = mainprogram->inputtext.substr(line.startIdx, cursorPosInLine);
                std::vector<float> widthVec = render_text_tracked(beforeCursor, nullptr, white, x, cursorY, sx, sy, smflag, 0, 0, "true");
                float textw = textwvec_total(widthVec);

                if (mainprogram->inputtext == "") {
                    // no text to take the text height from: measure a letter of this size (a computed height came out too
                    // tall, with these multi-line sizes)
                    render_text_tracked("I", nullptr, white, x, cursorY, sx, sy, smflag, 0, 0, "true");
                } else {
                    mainprogram->buth = mainprogram->texth;
                }

                register_line_draw(white, x + textw - sx * 4.0f, cursorY - 0.005f - (smflag > 0) * 0.005f,
                                  x + textw - sx * 4.0f, cursorY + (mainprogram->texth / 2.6f) / (2070.0f / glob->h) - (smflag > 0) * (mainprogram->texth / 4.2f),
                                  directdraw);
            }
        } else {
            // Draw selection highlight across potentially multiple visible lines
            int c1 = mainprogram->cursorpos1;
            int c2 = mainprogram->cursorpos2;
            if (c2 < c1) std::swap(c1, c2);

            for (int visIdx = 0; visIdx < (lastVisibleLine - firstVisibleLine); visIdx++)
            {
                int lineIdx = firstVisibleLine + visIdx;
                const TextLine& line = lines[lineIdx];
                float lineY = y - visIdx * glLineHeight;

                // Check if selection intersects this line
                if (c2 <= line.startIdx || c1 >= line.endIdx) continue;

                // Calculate selection bounds on this line
                int selStart = std::max(c1, line.startIdx) - line.startIdx;
                int selEnd = std::min(c2, line.endIdx) - line.startIdx;

                std::string beforeSel = mainprogram->inputtext.substr(line.startIdx, selStart);
                std::vector<float> beforeVec = render_text_tracked(beforeSel, nullptr, white, x, lineY, sx, sy, smflag, 0, 0, "true");
                float textw1 = textwvec_total(beforeVec) - sx * 4.0f;

                std::string selText = mainprogram->inputtext.substr(line.startIdx + selStart, selEnd - selStart);
                std::vector<float> selVec = render_text_tracked(selText, nullptr, white, x + textw1, lineY, sx, sy, smflag, 0, 0, "true");
                float textw2 = textwvec_total(selVec);

                float box_y = lineY - 0.005f - (smflag > 0) * 0.005f;
                float box_height = 0.005f + (mainprogram->texth / 2.6f) / (2070.0f / glob->h) - (smflag > 0) * (mainprogram->texth / 4.2f) + 0.005f + (smflag > 0) * 0.005f;
                draw_box(white, white, x + textw1, box_y, textw2, box_height, -1, false, false, true);
            }
        }
        mainprogram->frontbatch = bufb;
    }

    // Build and return vector of line strings
    std::vector<std::string> result;
    for (const auto& line : lines) {
        result.push_back(mainprogram->inputtext.substr(line.startIdx, line.endIdx - line.startIdx));
    }

    mainprogram->directmode = budm;

    return result;
}


void enddrag() {
    bool found = false;
    for (int d = 0; d < 2; d++)
    {
        std::vector<Layer*> &lvecpre = mainmix->editedmask[!mainprogram->prevmodus][d] ? mainmix->editedmask[!mainprogram->prevmodus][d]->masks : choose_layers(d);
        std::vector<Layer*> &lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][d] ? mainmix->editedmaskeff[!mainprogram->prevmodus][d]->masks : lvecpre;
        for (Layer *lay : lvec) {
            if (lay->queueing) {
                found = true;
                break;
            }
        }
    }
    if (!found) mainprogram->queueing = false;

	BinElement* dragged = mainprogram->dragbinel;
	if (mainprogram->dragbinel) {
		//if (mainprogram->dragbinel->path.rfind, ".layer", nullptr != std::string::npos) {
		//	if (mainprogram->dragbinel->path.find("cliptemp_") != std::string::npos) {
		//		mainprogram->remove(mainprogram->dragbinel->path);
		//	}
		//}
		if (mainprogram->shelfdragelem) {
			mainprogram->shelfdragelem = nullptr;
		}
		mainprogram->shelfdragelem = nullptr;

		mainprogram->dragbinel = nullptr;
		if (mainprogram->draglay) {
            mainprogram->draglay->vidmoving = false;
        }
        mainprogram->draglay = nullptr;
        mainprogram->draglaypos = -1;
        mainprogram->draglaydeck = -1;
		mainprogram->dragclip = nullptr;
		mainprogram->dragpath = "";
		mainprogram->dragout[0] = true;
		mainprogram->dragout[1] = true;
        mainprogram->draggingrec = false;
        mainvideogenroom->dragging = false;
        mainsegmentationroom->dragging = false;
		//glDeleteTextures(1, mainprogram->dragbinel->tex);  maybe needs implementing in one case, check history
	}
    if (dragged) {
        // dragbinel->tex is normally an alias of the texture of whatever is being dragged (shelf element, bin
        // element...), which ~BinElement would delete: detach it.  (The pointer was nulled above, so the former
        // "delete mainprogram->dragbinel" deleted nothing and every drag leaked its BinElement.)
        dragged->tex = (GLuint)-1;
        delete dragged;
    }
    mainmix->moving = nullptr;

	if (0) {
		bool temp = binsmain->currbinel->full;
		binsmain->currbinel->full = binsmain->movingbinel->full;
		binsmain->movingbinel->full = temp;
		binsmain->currbinel->tex = binsmain->movingbinel->oldtex;
		binsmain->movingbinel->tex = binsmain->movingtex;
		binsmain->currbinel = nullptr;
		binsmain->movingbinel = nullptr;
		binsmain->movingtex = -1;
	}
}

void end_input() {
	text_undo_reset();
	// Called from both main-window and prefs-window edit flows with no way
	// to tell which one was actually active - stop both. Stopping text
	// input on a window where it was never started is a harmless no-op.
	if (SDL_IsMainThread()) {
		SDL_StopTextInput(mainprogram->mainwindow);
		SDL_StopTextInput(mainprogram->prefwindow);
	}
	else {
		// (the floating window's thread: SDL does this on the main thread, which is waiting for this very thread at that
		// point of its frame - a deadlock.  The main loop does it at the start of its next frame.)
		mainprogram->stoptextinputpending = true;
	}
	mainprogram->cursorpos0 = -1;
	mainprogram->cursorpos1 = -1;
	mainprogram->cursorpos2 = -1;
	mainprogram->cursorpixels = -1;
	mainprogram->textdragging = false;
	mainprogram->textdragrelease = false;

	// Free the textures render_text() cached for every string rendered during this edit
	// session (do_text_input()/do_text_input_multiple_lines(), via render_text_tracked()) -
	// otherwise every distinct substring/line typed while editing leaves a texture behind.
	for (const auto &entry : mainprogram->inputtexttracker) {
		mainprogram->delete_text(entry.first, entry.second);
	}
	mainprogram->inputtexttracker.clear();
}

void swap_deck(Layer *lay)
{
    for (auto masklay : lay->masks)
    {
        masklay->deck = !masklay->deck;
        swap_deck(masklay);
    }
    for (int m = 0; m < 2; m++)
    {
        for (auto eff : lay->effects[m])
        {
            for (auto effmasklay : eff->masks)
            {
                effmasklay->deck = !effmasklay->deck;
                swap_deck(effmasklay);
            }
        }
    }
}


// Shared with the render-pump used to keep video flowing during native
// macOS menu tracking (see EWOCMenuActions::pumpFrameDuringMenuTracking
// below) — must be the SAME epoch main() uses for mainmix->time, or
// iGlobalTime would jump when a menu opens/closes.
static std::chrono::high_resolution_clock::time_point g_mainLoopBeginTime;

// Set for the duration of a menu-tracking pump call (see
// EWOCMenuActions::pumpFrameDuringMenuTracking below) so the_loop()'s own
// adaptive frame-pacing sleep is skipped - it's tuned for the outer
// while(!quit) loop calling the_loop() back-to-back as fast as possible and
// self-throttling via SDL_Delay; during menu tracking, the NSTimer driving
// the pump already provides that cadence, so the two were stacking and
// roughly halving the achieved framerate.
static bool g_suppressFrameDelay = false;

// The optional AI install screen (set up by the main loop, which owns the installers).  Opened from the edit menu it
// is drawn over the main window by the_loop(), while everything else keeps running underneath.
static std::function<void()> aiInstallScreen;
static bool aiInstallInProgram = false;

// Draws a queue of GUI elements (lines, triangles, boxes, circles) in order, with runs of boxes and straight lines
// drawn together in one batch pass.  For the main window's front batch and for the floating window's ('vao' = the vertex
// array of the batch buffers in the current context).  Uses batch slots above those in use.
void draw_queued_elements(std::vector<GUI_Element*> &frontElems, GLuint vao) {
    static int bs[2048];
    static bool bs_initialized = false;
    if (!bs_initialized) {
        std::iota(bs, bs + mainprogram->maxboxtexes, 0);
        bs_initialized = true;
    }
    bool haveFrontBoxes = false;

    // Start frontbatch's accumulation in batch slots the main scene's own
    // render() call (just above) never touched this frame, instead of
    // rewinding the write pointer back into batch 0 and reusing it. Reusing
    // an already-filled slot relies on every read in render() staying
    // exactly bounded to the freshly-written portion - true today, but a
    // landmine for the next person to touch that code. A genuinely unused
    // slot has no such dependency. Each flush below claims the next fresh
    // slot in turn (nextFrontBatch), rather than resetting back to the same
    // one every time - the same reasoning applies between one frontbatch
    // run and the next as it does between the main scene and frontbatch.
    int nextFrontBatch = std::max(mainprogram->currbatch, mainprogram->textcurrbatch) + 1;
    int currFrontBatch = nextFrontBatch;

    auto resetFrontBoxBatch = [&]() {
        currFrontBatch = nextFrontBatch++;
        mainprogram->bdvptr[currFrontBatch] = mainprogram->bdcoords[currFrontBatch];
        mainprogram->bdtcptr[currFrontBatch] = mainprogram->bdtexcoords[currFrontBatch];
        mainprogram->bdcptr[currFrontBatch] = mainprogram->bdcolors[currFrontBatch];
        mainprogram->bdtptr[currFrontBatch] = mainprogram->bdtexes[currFrontBatch];
        mainprogram->bdrptr[currFrontBatch] = mainprogram->bdround[currFrontBatch];
        mainprogram->bdtnptr[currFrontBatch] = mainprogram->boxtexes[currFrontBatch];
        mainprogram->countingtexes[currFrontBatch] = 0;
        mainprogram->currbatch = currFrontBatch;
        mainprogram->boxz = 0.0f;
        mainprogram->textbdvptr[currFrontBatch] = mainprogram->textbdcoords[currFrontBatch];
        mainprogram->textbdtcptr[currFrontBatch] = mainprogram->textbdtexcoords[currFrontBatch];
        mainprogram->textbdcptr[currFrontBatch] = mainprogram->textbdcolors[currFrontBatch];
        mainprogram->textbdtptr[currFrontBatch] = mainprogram->textbdtexes[currFrontBatch];
        mainprogram->textbdtnptr[currFrontBatch] = mainprogram->textboxtexes[currFrontBatch];
        mainprogram->textcountingtexes[currFrontBatch] = 0;
        mainprogram->textcurrbatch = currFrontBatch;
        haveFrontBoxes = false;
    };

    auto flushFrontBoxBatch = [&]() {
        if (!haveFrontBoxes) return;
        glBindVertexArray(vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mainprogram->bdibo);
#ifdef USE_GLES
        glUseProgram(mainprogram->boxShaderProgram);
        glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
        glBindTexture(GL_TEXTURE_2D, mainprogram->bdcoltex);
        glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
        glBindTexture(GL_TEXTURE_2D, mainprogram->bdtextex);
#else
        mainprogram->uniformCache->setSamplerArray("boxSampler", bs, mainprogram->maxboxtexes);
        glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
        glBindTexture(GL_TEXTURE_BUFFER, mainprogram->bdcoltex);
        glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
        glBindTexture(GL_TEXTURE_BUFFER, mainprogram->bdtextex);
        mainprogram->uniformCache->setBool("glbox", true);
#endif
        // enableBlend=true: these elements used to draw via the always-blend-on
        // direct path (translucent overlays, drag preview) - unlike the main
        // scene's opaque GUI batch, this pass must not disable blending.
        // startBatchIndex=currFrontBatch: only scan/draw the slot this
        // specific run just filled, not the main scene's batches below it,
        // nor any earlier frontbatch run's slot.
        mainprogram->renderer->render(true, currFrontBatch);
        mainprogram->renderer->text_render(currFrontBatch);
#ifndef USE_GLES
        mainprogram->uniformCache->setBool("glbox", false);
#else
        glUseProgram(mainprogram->ShaderProgram);
#endif
        glEnable(GL_BLEND);
        mainprogram->uniformCache->setBool("textmode", false);
        resetFrontBoxBatch();
    };

    resetFrontBoxBatch();
    mainprogram->directmode = false;
    // draw_box()'s queueing check is `if (circle || mainprogram->frontbatch)`
    // - the same flag used earlier this frame to defer elements into
    // guielems in the first place. We're now flushing that queue, not
    // populating it, so force it off: left true here, every "batched" box
    // draw below would just get re-queued into guielems instead of actually
    // landing in the batch arrays - nothing would render, and growing the
    // vector we're iterating mid-loop besides.
    mainprogram->frontbatch = false;
    for (int i = 0; i < frontElems.size(); i++) {
        GUI_Element *elem = frontElems[i];
        if (elem == nullptr) continue;
        if (elem->type == GUI_LINE) {
            // Every line() call site in the live (non-node-graph) UI is
            // strictly horizontal or vertical - only the dormant node-graph
            // editor draws diagonals. Axis-aligned ones are just thin
            // rectangles, so batch them straight in with the boxes (no
            // flush needed) instead of paying for a separate draw call.
            // A genuine diagonal (if that code ever wakes up) falls back
            // to the old immediate draw_line() path unchanged.
            gui_line *line = elem->line;
            float dx = line->x2 - line->x1;
            float dy = line->y2 - line->y1;
            const float eps = 0.00001f;
            if (fabsf(dy) < eps || fabsf(dx) < eps) {
                GLint vp[4];
                glGetIntegerv(GL_VIEWPORT, vp);
                float thickx = 4.0f / (float)vp[2];  // 2px total, NDC units
                float thicky = 4.0f / (float)vp[3];
                float x, y, wi, he;
                if (fabsf(dy) < eps) {
                    x = std::min(line->x1, line->x2);
                    wi = std::max(fabsf(dx), thickx);
                    y = line->y1 - thicky * 0.5f;
                    he = thicky;
                } else {
                    y = std::min(line->y1, line->y2);
                    he = std::max(fabsf(dy), thicky);
                    x = line->x1 - thickx * 0.5f;
                    wi = thickx;
                }
                haveFrontBoxes = true;
                draw_box(nullptr, line->linec, x, y, wi, he, -1);
            } else {
                flushFrontBoxBatch();
                draw_line(line);
            }
            delete line;
        }
        else if (elem->type == GUI_TRIANGLE) {
            flushFrontBoxBatch();
            draw_triangle(elem->triangle);
            delete elem->triangle;
        } else {
            // restore the roundness this box was queued with (draw_box/draw_direct read it from mainprogram)
            mainprogram->boxroundness = elem->box->roundness;
            for (int rv = 0; rv < 4; rv++) mainprogram->roundnessverts[rv] = elem->box->roundverts[rv];
            if (elem->box->circle) {
                // not representable as a batched quad - draw immediately,
                // but only after any boxes queued ahead of it have landed
                flushFrontBoxBatch();
                mainprogram->directmode = true;
                draw_box(elem->box->linec, elem->box->areac, elem->box->x, elem->box->y, elem->box->wi,
                         elem->box->he, 0.0f, 0.0f, 1.0f, 1.0f, elem->box->circle, elem->box->tex, glob->w, glob->h,
                         elem->box->text, elem->box->vertical, elem->box->inverted);
                mainprogram->directmode = false;
            } else if (elem->box->inverted) {
                flushFrontBoxBatch();
                mainprogram->directmode = true;
                draw_box(elem->box->linec, elem->box->areac, elem->box->x, elem->box->y, elem->box->wi,
                         elem->box->he, 0.0f, 0.0f, 1.0f, 1.0f, elem->box->circle, elem->box->tex, glob->w, glob->h,
                         elem->box->text, elem->box->vertical, elem->box->inverted);
                mainprogram->directmode = false;
            } else {
                haveFrontBoxes = true;
                draw_box(elem->box->linec, elem->box->areac, elem->box->x, elem->box->y, elem->box->wi,
                         elem->box->he, 0.0f, 0.0f, 1.0f, 1.0f, elem->box->circle, elem->box->tex, glob->w, glob->h,
                         elem->box->text, elem->box->vertical, elem->box->inverted);
            }
            mainprogram->boxroundness = 0.0f;
            for (int rv = 0; rv < 4; rv++) mainprogram->roundnessverts[rv] = true;
            delete elem->box;
        }
        delete elem;
    }
    flushFrontBoxBatch();
}

void the_loop() {
    // Frame start time for training mode fps cap
    auto frameStart = std::chrono::high_resolution_clock::now();

    // while the AI install screen covers the main window, the mouse belongs to it: hide it from everything else
    const bool aiblock = mainprogram->displayplugins && mainprogram->infostr == "" &&
                         SDL_GetMouseFocus() == mainprogram->mainwindow;
    const int aimx = mainprogram->mx;
    const int aimy = mainprogram->my;
    const bool aileftmouse = mainprogram->leftmouse;
    const bool aileftmousedown = mainprogram->leftmousedown;
    const float aimousewheel = mainprogram->mousewheel;
    if (aiblock) {
        mainprogram->mx = -1;
        mainprogram->my = 100;
        mainprogram->leftmouse = false;
        mainprogram->leftmousedown = false;
        mainprogram->doubleleftmouse = false;
        mainprogram->rightmouse = false;
        mainprogram->middlemouse = false;
        mainprogram->middlemousedown = false;
        mainprogram->menuactivation = false;
        mainprogram->mousewheel = 0.0f;
    }

    // ComfyUI throttle: if fps was below target last frame and generation is running,
    // suspend the ComfyUI process now so our OpenGL render gets exclusive GPU access.
    // It will be resumed just before SDL_Delay so it can progress during our idle time.
    bool comfyGenRunning = mainvideogenroom && mainvideogenroom->comfyManager &&
                            mainvideogenroom->comfyManager->isGenerating();
    bool comfyThrottleNow = comfyUIThrottleEnabled && comfyGenRunning &&
                             mainmix->fps[24] != 0 &&
                             (float)mainmix->rate < mainprogram->project->targetframerate * 0.95f;
    if (comfyThrottleNow) {
        throttleComfyUIProcess(true);
    }

#ifndef USE_GLES
    // VRAM eviction diagnostic (GL_NVX_gpu_memory_info, NVIDIA only): logs whenever the driver
    // evicts video memory, e.g. when ComfyUI fills VRAM during a generation. Allocations that
    // get evicted can stay in system memory afterwards, costing fps until restart.
    {
        static auto lastEvictCheck = frameStart;
        static GLint lastEvictCount = -1;
        if (frameStart - lastEvictCheck > std::chrono::seconds(1)) {
            lastEvictCheck = frameStart;
            GLint evictCount = 0, evictedKB = 0, freeKB = 0, totalKB = 0;
            glGetIntegerv(0x904A /*GL_GPU_MEMORY_INFO_EVICTION_COUNT_NVX*/, &evictCount);
            glGetIntegerv(0x904B /*GL_GPU_MEMORY_INFO_EVICTED_MEMORY_NVX*/, &evictedKB);
            glGetIntegerv(0x9049 /*GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX*/, &freeKB);
            glGetIntegerv(0x9048 /*GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX*/, &totalKB);
            if (glGetError() == GL_NO_ERROR && evictCount != lastEvictCount) {
                fprintf(stderr, "[VRAM] evictions: %d, evicted total: %d MB, free: %d / %d MB, fps: %d\n",
                        evictCount, evictedKB / 1024, freeKB / 1024, totalKB / 1024, (int)mainmix->rate);
                lastEvictCount = evictCount;
            }
        }
    }
#endif

    //printf("concatting %d\n", mainprogram->concatting);
    float halfwhite[] = {1.0f, 1.0f, 1.0f, 0.5f};
    float deepred[] = {1.0, 0.0, 0.0, 1.0};
    float red[] = {1.0f, 0.5f, 0.5f, 1.0f};
    float green[] = {0.0f, 0.75f, 0.0f, 1.0f};
    float orange[] = {1.0f, 0.5f, 0.0f, 1.0f};
    float blue[] = {0.5f, 0.5f, 1.0f, 1.0f};
    float grey[] = {0.5f, 0.5f, 0.5f, 1.0f};
    float darkgrey[] = {0.2f, 0.2f, 0.2f, 1.0f};
    float lightblue[] = {0.5f, 0.5f, 1.0f, 1.0f};

    // prepare gathering of box data
    mainprogram->bdvptr[0] = mainprogram->bdcoords[0];
    mainprogram->bdtcptr[0] = mainprogram->bdtexcoords[0];
    mainprogram->bdcptr[0] = mainprogram->bdcolors[0];
    mainprogram->bdtptr[0] = mainprogram->bdtexes[0];
    mainprogram->bdrptr[0] = mainprogram->bdround[0];
    mainprogram->bdtnptr[0] = mainprogram->boxtexes[0];
    mainprogram->countingtexes[0] = 0;
    mainprogram->currbatch = 0;
    mainprogram->textbdvptr[0] = mainprogram->textbdcoords[0];
    mainprogram->textbdtcptr[0] = mainprogram->textbdtexcoords[0];
    mainprogram->textbdcptr[0] = mainprogram->textbdcolors[0];
    mainprogram->textbdtptr[0] = mainprogram->textbdtexes[0];
    mainprogram->textbdtnptr[0] = mainprogram->textboxtexes[0];
    mainprogram->textcountingtexes[0] = 0;
    mainprogram->textcurrbatch = 0;
    mainprogram->boxz = 0.0f;
    mainprogram->guielems.clear();
    // draw_box()'s batched-append path is gated on `!mainprogram->frontbatch`
    // (see its `if (circle || mainprogram->frontbatch) { queue into
    // guielems; return; }` check) - true here means every batched box draw
    // this frame (shelves, buttons, everything using the normal path) gets
    // silently diverted into guielems instead of actually rendering. It's
    // only ever meant to be true for the brief, paired true/false windows
    // around specific deferred-draw call sites; if any of those pairings
    // don't reliably reset it (or it carries over from a previous frame),
    // that dependency breaks. Force a known-good state at the very start of
    // the frame, before anything (including Shelf::handle()) draws.
    mainprogram->frontbatch = false;

    //SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();
    glClearColor(0.2f, 0.2f, 0.2f, 0.2f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

#ifdef MACOS
    // Diagnostic: setWindowLevelNormal() is called once at startup right
    // after creating mainwindow, but the Dock/menu-bar popups still don't
    // render above it. Testing whether SDL's Cocoa backend is continuously
    // resetting the level back to CGShieldingWindowLevel() on its own (e.g.
    // on window-became-key or other internal bookkeeping) rather than the
    // one-time set simply not having worked. Logging (throttled) so this is
    // visible without spamming every single frame.
    {
        static int mismatchCount = 0;
        bool neededReset = MacWindowUtils::setWindowLevelNormal(mainprogram->mainwindow);
        if (neededReset && mismatchCount < 10) {
            mismatchCount++;
            printf("[window-level] mainwindow was NOT at NSNormalWindowLevel this frame (reset #%d) - something is resetting it\n", mismatchCount);
            fflush(stdout);
        }
    }
#endif

    if (mainprogram->stoptextinputpending.exchange(false)) {
        SDL_StopTextInput(mainprogram->mainwindow);
        SDL_StopTextInput(mainprogram->prefwindow);
    }

    // check if user changed the screen resolution
    SDL_Rect rc;
#ifdef MACOS
    // mainwindow is a genuine fullscreen window covering the entire screen
    // (not just the menu-bar/Dock-excluding "usable" area) - must use the
    // full display bounds here to match, not SDL_GetDisplayUsableBounds().
    // Using usable bounds made glob->w/h (the rendering/hit-testing canvas)
    // smaller than the real window every single frame, on top of throwing
    // off mouse-Y correction that assumed glob->h already matched.
    // (of the display the main window is on: it can be moved to the secondary screen, see Program::apply_screen_layout())
    SDL_DisplayID maindisplay = SDL_GetDisplayForWindow(mainprogram->mainwindow);
    SDL_GetDisplayBounds(maindisplay ? maindisplay : SDL_GetPrimaryDisplay(), &rc);
#endif
    float oldw = glob->w;
    float oldh = glob->h;
#ifdef MACOS
    // rc.w/rc.h are logical points (same call used at startup) — re-derive
    // physical pixels the same way startup did (see the [glob-size] fix),
    // instead of assigning them directly, which would reset glob->w/h to
    // half the correct size on every frame this runs (this block executes
    // continuously in the_loop(), not once). Re-query the scale factor too
    // in case the window moved to a display with a different one since
    // startup.
    glob->dpiscale = MacWindowUtils::getBackingScaleFactor(mainprogram->mainwindow);
    glob->w = (float)rc.w * glob->dpiscale;
    glob->trueH = (float)rc.h * glob->dpiscale;
    glob->h = glob->trueH - MARGIN_TOP_WEBCAM_POINTS * glob->dpiscale;
    glob->logicalW = (float)rc.w;
    glob->logicalH = (float)rc.h;
#else
    // Measure the actual window rather than re-querying the display: this
    // video subsystem runs under SDL's normal choice of backend (native
    // Wayland on a GNOME/Wayland session - see the throwaway X11 probe used
    // only to size mainwindow correctly at SDL_Init, in main()), under which
    // SDL_GetDisplayUsableBounds() doesn't exclude the panel. Also re-derives
    // dpiscale in case the window moved to a different-scale monitor since
    // startup.
    int logicalW = 0, logicalH = 0, pixW = 0, pixH = 0;
    SDL_GetWindowSize(mainprogram->mainwindow, &logicalW, &logicalH);
    SDL_GetWindowSizeInPixels(mainprogram->mainwindow, &pixW, &pixH);
    if (logicalW > 0) {
        glob->dpiscale = (float) pixW / (float) logicalW;
    }
    glob->w = (float) pixW;
    glob->h = (float) pixH - 1.0f;
    glob->trueH = glob->h;
    glob->logicalW = (float) logicalW;
    glob->logicalH = (float) logicalH;
#endif
    mainprogram->set_ow3oh3();
#ifdef MACOS
    // SDL_GetDisplayUsableBounds() excludes the menu bar/dock area, whose
    // reported size can jitter for a single frame as macOS shows/hides the
    // menu bar around key-window changes (e.g. opening prefwindow while
    // mainwindow is SDL_WINDOW_FULLSCREEN_DESKTOP) — even though nothing
    // about the actual screen resolution changed. Comparing only against
    // the previous frame (oldw/oldh) treated that jitter as a genuine
    // resolution change, destroying and recreating prefwindow /
    // config_midipresetswindow / requesterwindow right after they'd been
    // shown. Require the new size to hold for several consecutive frames
    // against a stable baseline before treating it as real.
    static float stableW = -1.0f, stableH = -1.0f;
    static int resChangeStreak = 0;
    if (stableW < 0.0f) {
        stableW = glob->w;
        stableH = glob->h;
    }
    bool changedFromBaseline = (glob->w != stableW || glob->h != stableH);
    resChangeStreak = changedFromBaseline ? (resChangeStreak + 1) : 0;
    bool resolutionChanged = resChangeStreak > 15;
    if (resolutionChanged) {
        stableW = glob->w;
        stableH = glob->h;
        resChangeStreak = 0;
    }
#else
    bool resolutionChanged = (glob->w != oldw || glob->h != oldh);
#endif
    if (resolutionChanged) {
        // SDL_CreateWindow/SetWindowSize take logical points, never
        // physical pixels — use logicalW/logicalH, not w/h (see Globals).
        SDL_SetWindowSize(mainprogram->mainwindow, glob->logicalW, glob->logicalH);
        SDL_DestroyWindow(mainprogram->prefwindow);
        SDL_DestroyWindow(mainprogram->config_midipresetswindow);
        SDL_DestroyWindow(mainprogram->requesterwindow);
        mainprogram->requesterwindow = SDL_CreateWindow("Quit EWOCvj2", glob->logicalW / 2,
                                                        glob->logicalH / 2, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                                                     SDL_WINDOW_HIGH_PIXEL_DENSITY);
        mainprogram->place_on_main_display(mainprogram->requesterwindow);
        mainprogram->config_midipresetswindow = SDL_CreateWindow("Tune MIDI", glob->logicalW / 2,
                                                                 glob->logicalH / 2, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                                                              SDL_WINDOW_HIGH_PIXEL_DENSITY);
        mainprogram->place_on_main_display(mainprogram->config_midipresetswindow);
        mainprogram->prefwindow = SDL_CreateWindow("Preferences", glob->logicalW / 2, glob->logicalH / 2,
                                                   SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        mainprogram->place_on_main_display(mainprogram->prefwindow);

        int wi, he;
        SDL_GetWindowSizeInPixels(mainprogram->prefwindow, &wi, &he);
        smw = (float) wi;
        smh = (float) he;
#ifndef MACOS
        // (the size of these windows is half of the main canvas by construction, on the display they are meant for: a
        // hidden window that was just made can report the scale of another display under Wayland, and the text of the
        // dialogs is made for smw/smh while it is drawn on a viewport of half the main canvas)
        smw = std::floor(glob->w / 2.0f);
        smh = std::floor(glob->trueH / 2.0f);
#endif

        for (auto gs : mainprogram->guitextmap) {
            delete gs.second;
        }
        mainprogram->guitextmap.clear();
        // (the text of the dialogs was made for the old smw/smh)
        for (auto gs : mainprogram->prguitextmap) {
            delete gs.second;
        }
        mainprogram->prguitextmap.clear();
        for (auto gs : mainprogram->tmguitextmap) {
            delete gs.second;
        }
        mainprogram->tmguitextmap.clear();
    }

    for (int i = 0; i < mainprogram->menulist.size(); i++) {
        // set menuondisplay: is there a menu active (state > 1)?
        if (mainprogram->menulist[i]->state > 1) {
            mainprogram->leftmousedown = false;
            mainprogram->menuondisplay = true;
            break;
        } else {
            mainprogram->menuondisplay = false;
        }
    }

    // Throttle MIDI device scanning to once per second
    auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<float>(now - mainprogram->lastMidiDeviceInit).count() >= 1.0f) {
        mainprogram->prefs->init_midi_devices();
        mainprogram->lastMidiDeviceInit = now;
    }

    for (int m = 0; m < 2; m++) {
        for (auto scn : mainmix->scenes[m]) {
            if (scn->pos == mainmix->currscene[m]) continue;
            if (scn->button->toggled()) {
                mainprogram->swappingscene = true;
                scn->switch_to(true);
                mainmix->currscene[m] = scn->pos;
                mainmix->setscene = -1;
                scn->loaded = false;
            }
        }
    }

    if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
        // draw background graphic
        if (mainprogram->logotext && !mainmix->retargeting && !((mainprogram->layerwarp || mainprogram->projmap || mainprogram->mapview) && mainprogram->mixroom))
        {
            draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, mainprogram->bgtex, glob->w,
                        glob->h, false, false);
        }
    }

    if (mainprogram->blocking) {
        // when waiting for some activity spread out per loop
        mainprogram->mx = -1;
        mainprogram->my = 100;
        mainprogram->menuactivation = false;
    }
    if (mainprogram->oldmy <= mainprogram->yvtxtoscr(0.075f) &&
        mainprogram->oldmx > glob->w - mainprogram->xvtxtoscr(0.05f)) {
        // for exit while midi learn
        mainprogram->eXit = true;
    } else mainprogram->eXit = false;
    if (mainmix->learn) {
        // when waiting MIDI learn, can't click anywhere else
        mainprogram->mx = -1;
        mainprogram->my = 100;
    }
    {
        // dragging a loopstation curve knot / handle: nothing else may react to the mouse meanwhile
        LoopCurveEditor *curveeditor = lpcurveeditor();
        curveeditor->hid = false;
        if (curveeditor->active && curveeditor->dragging) {
            curveeditor->hid = true;
            curveeditor->rmx = mainprogram->mx;
            curveeditor->rmy = mainprogram->my;
            curveeditor->rdown = mainprogram->leftmousedown;
            curveeditor->rleft = mainprogram->leftmouse;
            mainprogram->mx = -1;
            mainprogram->my = 100;
            mainprogram->leftmousedown = false;
            mainprogram->leftmouse = false;
        }
    }

    if ((mainprogram->leftmouse || mainprogram->lmover) && mainprogram->renaming == EDIT_NONE) {
        mainprogram->recundo = true;
    }

    bool brk = false;
    bool laywiping = false;
    for (auto sm : mainmix->layers) {
        for (auto lay : sm) {
            if (lay->wiping) {
                laywiping = true;
                brk = true;
                break;
            }
        }
        if (brk) break;
    }
    if (binsmain->selboxing && !mainprogram->leftmousedown) {
        // a box select that is still on without the button held (its release went to the other window: the bins room
        // that started it never saw it) is over: it would swallow every click and make the next ones count as releases
        SDL_Window *owner = (binsmain->floating && binsmain->floatroom == 0) ? binsmain->win : mainprogram->mainwindow;
        if (mainprogram->mouse_focus() != owner) binsmain->selboxing = false;
    }
    if (mainprogram->leftmouse &&
        (laywiping || mainprogram->cwon || mainprogram->menuondisplay || mainprogram->wiping || mainmix->adaptparam ||
         mainmix->scrollon || binsmain->dragbin || mainmix->moving || mainprogram->dragbinel || mainprogram->drageff ||
         mainprogram->shelfdragelem || mainprogram->wiping || mainprogram->inbetween || binsmain->selboxing)) {
        // special cases when mouse can be released over element that should not be triggered
        mainprogram->lmover = true;
        mainprogram->fsmouse = true;
        mainprogram->leftmouse = false;
    } else if (mainprogram->doubleleftmouse && (mainmix->adaptparam || mainmix->scrollon || binsmain->selboxing)) {
        // (the same goes for the layer stack scrollbar and the bins box select: without this a doubleclick leaves
        // them dragging)
        // the second click of a doubleclick can itself get promoted to a real
        // adaptparam drag if a motion event lands between its own down and up
        // (routine jitter with real mouse hardware). A doubleclick-up sets
        // doubleleftmouse rather than leftmouse, so the branch above never
        // fires for it and handle_adaptparam() never gets the lmover signal
        // it needs to finalize the drag - leaving the Param stuck in relative-
        // mouse delta-tweak mode after the button is released. Finalize it here.
        mainprogram->lmover = true;
        mainprogram->fsmouse = true;
    } else {
        mainprogram->lmover = false;
    }

    mainprogram->mousewin = nullptr;
    if (binsmain->floating && binsmain->floatset && binsmain->win) {
        // Holding a mouse button (a drag) captures the mouse for the window it was pressed in: SDL then keeps reporting
        // that window as the one with the mouse, with coordinates outside it, also when the mouse is over the other one.
        // Dragging from one window to the other (and dropping there) needs the real window and position: from the
        // global mouse position.
        float gx = 0.0f, gy = 0.0f;
        SDL_GetGlobalMouseState(&gx, &gy);
        auto contains = [&](SDL_Window *w) {
            int wx, wy, ww, wh;
            SDL_GetWindowPosition(w, &wx, &wy);
            SDL_GetWindowSize(w, &ww, &wh);
            return gx >= wx && gx < wx + ww && gy >= wy && gy < wy + wh;
        };
        SDL_Window *foc = SDL_GetMouseFocus();
        SDL_Window *target = nullptr;
        if ((foc == mainprogram->mainwindow || foc == binsmain->win) && contains(foc)) target = foc;
        else if (contains(binsmain->win)) target = binsmain->win;
        else if (contains(mainprogram->mainwindow)) target = mainprogram->mainwindow;
        // (only for these two windows: over a dialog - preferences, quit, MIDI - that lies on top of one of them, the click
        // is the dialog's, and taking it for the window underneath let that one's controls swallow it)
        if (target && target != foc && (foc == mainprogram->mainwindow || foc == binsmain->win)) {
            mainprogram->mousewin = target;
            int wx, wy;
            SDL_GetWindowPosition(target, &wx, &wy);
            mainprogram->mx = (int)((gx - wx) * glob->dpiscale);
            mainprogram->my = (int)((gy - wy) * glob->dpiscale);
            mainprogram->binmx = mainprogram->mx;
            mainprogram->binmy = mainprogram->my;
        }
    }

    if (binsmain->floating) {
        // (the enter/leave events of the windows can get lost, which left the main window with the other window's size
        // for its boxes: clicks missed, menus appeared in the wrong place)
        if (binsmain->floatset && binsmain->win) binsmain->inbinwin = (mainprogram->mouse_focus() == binsmain->win);
        if (mainprogram->mouse_focus() == binsmain->win) {
            mainprogram->binmenuactivation = mainprogram->menuactivation;
            if (mainprogram->lmover) {
                mainprogram->lmover = false;
                mainprogram->binlmover = true;
            }
        }
    }
    // a right click in another window is not for the rooms of this one (the bins room shows the overlay of every filled
    // element for it, for instance): the floating window's frame gets it back
    mainprogram->floatrightmouse = (mainprogram->mouse_focus() != mainprogram->mainwindow) && mainprogram->rightmouse;
    if (mainprogram->floatrightmouse) mainprogram->rightmouse = false;
    if (mainprogram->mouse_focus() != mainprogram->mainwindow) {
        // when in prefs or config_midipresets_init windows
        mainprogram->mx = -100;
        mainprogram->my = 100;
        mainprogram->menuactivation = false;
    }

    if (mainmix->adaptparam && !mainprogram->selectingparcol && !mainprogram->parcoltrackon) {
        // no hovering while adapting param
        mainprogram->my = 999999;
    }
    mainprogram->iemy = mainprogram->my;  // allow Insert effect click on border of parameter box

    // set mouse button values to enable blocking when item ordering overlay is on
    if (mainprogram->orderondisplay || mainmix->retargeting) {
        mainprogram->orderleftmouse = mainprogram->leftmouse;
        mainprogram->orderleftmousedown = mainprogram->leftmousedown;
        mainprogram->orderrightmouse = mainprogram->rightmouse;
        mainprogram->leftmousedown = false;
        mainprogram->leftmouse = false;
        mainprogram->rightmouse = false;
        mainprogram->menuactivation = false;
    }

    // when info dialog is showing, route leftmouse to orderleftmouse so background UI doesn't consume it
    if (mainprogram->infostr != "") {
        mainprogram->orderleftmouse = mainprogram->leftmouse;
        mainprogram->leftmouse = false;
    }

    // set active loopstation
    if (mainprogram->prevmodus) {
        loopstation = lp;
    } else {
        loopstation = lpc;
    }

    // currfilesdir existence is checked when a file dialog opens (Program::currfilesdir_checked())

    // Track if server thread has been started to prevent duplicate server threads
    static bool serverThreadStarted = false;

    if (!mainprogram->server) {
        if (mainprogram->connected == 0) {
            // Auto-connect to first seat or become server
            std::vector<Program::DiscoveredSeat> seatsCopy;
            while (1) {
                std::unique_lock<std::mutex> lock(mainprogram->discoveryMutex, std::try_to_lock);
                if (lock.owns_lock()) {
                    seatsCopy = mainprogram->discoveredSeats;
                    break;
                }
            }

            // Check if we should auto-connect to the first discovered seat
            if (!seatsCopy.empty() && !mainprogram->autoConnectAttempted) {
                mainprogram->autoConnectAttempted = true;
                mainprogram->serverip = seatsCopy[0].ip;
                if (inet_pton(AF_INET, mainprogram->serverip.c_str(), &mainprogram->serv_addr_client.sin_addr) > 0) {
                    std::cout << "Auto-connecting to first seat: " << seatsCopy[0].name << " (" << seatsCopy[0].ip
                              << ")" << std::endl;
                    int opt = 1;
                    std::thread sockclient(&Program::socket_client, mainprogram, mainprogram->serv_addr_client, opt);
                    sockclient.detach();
                }
            }
                // Check if we should become server (no seats found after timeout)
            else if (seatsCopy.empty() && !mainprogram->autoServerAttempted) {
                auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::seconds>(now - mainprogram->discoveryStartTime).count() >=
                    5) {
                    // Final check: re-acquire lock and verify seats list is STILL empty
                    // This prevents split-brain if another server appeared during the wait
                    std::unique_lock<std::mutex> finalLock(mainprogram->discoveryMutex);
                    if (mainprogram->discoveredSeats.empty()) {
                        mainprogram->autoServerAttempted = true;
                        finalLock.unlock();

                        std::cout << "No seats found after 5 seconds, becoming server" << std::endl;
                        mainprogram->serverip = mainprogram->localip;

                        // Fetch public IP for remote connections
                        std::thread publicIPThread(&Program::fetch_public_ip, mainprogram);
                        publicIPThread.detach();

                        if (inet_pton(AF_INET, mainprogram->localip.c_str(), &mainprogram->serv_addr_server.sin_addr) > 0) {
                            int opt = 1;
                            mainprogram->server = true;
                            serverThreadStarted = true;  // Mark that server thread is starting to prevent duplicate thread creation
                            std::thread sockserver(&Program::socket_server, mainprogram, mainprogram->serv_addr_server,
                                                   opt);
                            sockserver.detach();
                            std::thread broadcastThread(&Program::discovery_broadcast, mainprogram);
                            broadcastThread.detach();
                        }
                    } else {
                        // Another server appeared! Connect to it instead
                        std::cout << "DEBUG: Server appeared during promotion wait, connecting instead" << std::endl;
                        mainprogram->autoServerAttempted = true;
                        mainprogram->autoConnectAttempted = true;
                        mainprogram->serverip = mainprogram->discoveredSeats[0].ip;
                        finalLock.unlock();

                        if (inet_pton(AF_INET, mainprogram->serverip.c_str(), &mainprogram->serv_addr_client.sin_addr) > 0) {
                            int opt = 1;
                            std::thread sockclient(&Program::socket_client, mainprogram, mainprogram->serv_addr_client, opt);
                            sockclient.detach();
                        }
                    }
                }
            }
        }
    }

    // check if general video resolution changed, and reinitialize all textures concerned
    mainprogram->handle_changed_owoh();

    // Check if we were prFomoted to server during failover and need to start server thread
    if (mainprogram->server && !serverThreadStarted) {
        serverThreadStarted = true;
        std::cout << "DEBUG: Starting server thread after promotion" << std::endl;
        int opt = 1;
        std::thread sockserver(&Program::socket_server, mainprogram, mainprogram->serv_addr_server, opt);
        sockserver.detach();
        if (!mainprogram->discoveryRunning) {
            std::thread broadcastThread(&Program::discovery_broadcast, mainprogram);
            broadcastThread.detach();
        }
    } else if (!mainprogram->server && serverThreadStarted) {
        // Reset flag if we transition back to client
        serverThreadStarted = false;
    }

    // if not server then try to connect the client
    if (!mainprogram->server && !mainprogram->connfailed) mainprogram->startclient.notify_all();

    // calculate and visualize fps
    // Skip while a native menu/file-dialog tracking pump is driving the_loop() -
    // those calls happen back-to-back at up to 60Hz with no real frame pacing
    // between them, so (mainmix->time - mainmix->oldtime) is tiny and yields
    // wildly inflated instantaneous fps readings that then poison the rolling
    // average and the adaptive fpsDelayMs correction below for seconds afterward.
    if (!mainmix->retargeting && !g_suppressFrameDelay) {
        mainmix->fps[mainmix->fpscount] = (int) (1.0f / (mainmix->time - mainmix->oldtime));
        if (mainmix->fps[24] != 0) {
            int total = 0;
            for (int i = 0; i < 25; i++) total += mainmix->fps[i];
            mainmix->rate = total / 25;
            std::string s = std::to_string(mainmix->rate) + " fps";
            if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                // right-aligned, just left of the crossfade slider
                Boxx* cfbox = mainmix->crossfade->box;
                auto wvec = render_text(s, white, 2.0f, 0.0f, 0.0006f, 0.001f);   // off-screen, to measure
                float totalw = std::accumulate(wvec.begin(), wvec.end(), 0.0f);
                render_text(s, white, cfbox->vtxcoords->x1 - 0.015f - totalw, cfbox->vtxcoords->y1 + 0.02f, 0.0006f, 0.001f);
            } else {
                render_text(s, white, 0.91f, 0.37f, 0.0006f, 0.001f);
            }
        }
        mainmix->fpscount++;
        if (mainmix->fpscount > 24) mainmix->fpscount = 0;
    }

    // keep advancing non-displayed scenes but dont load frames
    if (1) {
        for (int j = 0; j < 2; j++) {
            for (int i = 0; i < 4; i++) {
                for (int k = 0; k < mainmix->scenes[j][i]->scnblayers.size(); k++) {
                    if (i == mainmix->currscene[j]) break;
                    if (mainmix->scenes[j][i]->scnblayers[k]->filename == "") continue;

                    Layer* blay = mainmix->scenes[j][i]->scnblayers[k];
                    blay->layers = &mainmix->scenes[j][i]->scnblayers;
                    blay->progress(0, 0, true);

                    mainprogram->now = std::chrono::high_resolution_clock::now();
                    LoopStation *l = mainmix->scenes[j][i]->lpst;
                    for (int k = 0; k < l->elements.size(); k++) {
                        if (l->elements[k]->loopbut->value || l->elements[k]->playbut->value) l->elements[k]->set_values();
                    }
                }
            }
        }
    }



    // MIDI stuff
    process_midi_queue();
    midi_set();
    timecode_update();      // timecode cues that were passed since the last frame run their OSC message (live modus)
    osc_process();
    mainprogram->process_shelf_quantize();  // quantized shelf launches that have reached their beat
    {
        // (an OSC / timecode trigger can name the layer that the element goes to, and can ask for timecode chase)
        Layer *destlay = nullptr;
        int destdeck = -1;
        if (mainprogram->midishelfelem && mainprogram->midishelfdeck >= 0) {
            destdeck = mainprogram->midishelfdeck;
            std::vector<Layer *> &lv = mainmix->layers[!mainprogram->prevmodus * 2 + destdeck];
            const int n = mainprogram->midishelflay - 1;
            if (n >= 0 && n < (int)lv.size()) destlay = lv[n];
        }
        mainprogram->shelf_triggering_chased(mainprogram->midishelfelem, destdeck, destlay, mainprogram->midishelfchase);
        if (!mainprogram->midishelfelem) {
            // (taken over, or waiting for its beat: the chase went with it)
            mainprogram->midishelfchase = CHASE_NONE;
            mainprogram->midishelfdeck = -1;
            mainprogram->midishelflay = -1;
        }
    }
    mainprogram->lpstelem = mainprogram->midishelfelem;


    if (!mainprogram->binsroom && !mainmix->retargeting && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
        //handle shelves
        // This whole block used to run under directmode=true, forcing every
        // draw_box()/render_text() call in it (the 8 bank-selector boxes,
        // their "Bank N" labels, and - until the fix below - the full
        // contents of the active shelf) through the slow, unbatched
        // draw_direct() path. box.in() hit-testing doesn't depend on
        // directmode at all, so there's nothing here that actually needs
        // it; batched works fine for all of it (already proven for the
        // shelf handle() call).
        mainprogram->directmode = false;
        mainprogram->inshelf = -1;
        bool found = false;
        for (int m = 0; m < 2; m++)
        {
            for (int b = 0; b < 4; b++)
            {
                Boxx box;
                box.vtxcoords->x1 = -1.0f + m * 1.68f + b * 0.08f;;
                box.vtxcoords->y1 = -1.0f + 4.0f * (0.1f * (glob->w / glob->h) / (1920.0f / 1080.0f));
                box.vtxcoords->w = 0.08f;
                box.vtxcoords->h = 0.05f;
                box.upvtxtoscr();
                if (box.in())
                {
                    if (box.vtxcoords->x1 != mainprogram->overboxx1)
                    {
                        mainprogram->overbank = 0;
                        mainprogram->timeoverbank = 0.0f;
                    }
                    mainprogram->overboxx1 = box.vtxcoords->x1;
                    found = true;
                    if ((mainmix->moving || mainprogram->dragbinel))
                    {
                        if (mainprogram->overbank == 0 || (mainprogram->overbank != m * 4 + b && mainprogram->overbank < 8))
                        {
                            mainprogram->overbank = m * 4 + b;
                            mainprogram->timeoverbank = mainmix->time;
                        }
                        if (mainprogram->overbank > 0 && mainprogram->overbank < 8)
                        {
                            if (mainmix->time - mainprogram->timeoverbank > 1.0f)
                            {
                                mainmix->currbank[mainprogram->overbank / 4] = mainprogram->overbank % 4;
                                mainprogram->overbank = 8;
                                mainprogram->timeoverbank = 0.0f;
                            }
                        }
                    }
                    else
                    {
                        if (mainprogram->leftmouse)
                        {
                            mainmix->currbank[m] = b;
                            mainprogram->leftmouse = false;
                        }
                        mainprogram->overbank = 0;
                        mainprogram->timeoverbank = 0.0f;
                        mainprogram->handle_button(mainprogram->modusbut, false, false, true);
                    }
                }

                if (mainmix->currbank[m] == b)
                {
                    if (b == 0)
                    {
                        BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
                        draw_box(white, darkgreen1, &box, -1);
                    }
                    else if (b == 3)
                    {
                        BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
                        draw_box(white, darkgreen1, &box, -1);
                    }
                    else {
                        draw_box(white, darkgreen1, &box, -1);
                    }
                    mainprogram->shelves[m][b]->handle();
                }
                else
                {
                    if (b == 0)
                    {
                        BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
                        draw_box(white, black, &box, -1);
                    }
                    else if (b == 3)
                    {
                        BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
                        draw_box(white, black, &box, -1);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                    }
                }
                render_text("Bank " + std::to_string(b + 1), white, box.vtxcoords->x1 + 0.01f, box.vtxcoords->y1 + 0.01f, 0.0006f, 0.00096f);
            }
        }
        if (!found)
        {
            mainprogram->overbank = 0;
            mainprogram->timeoverbank = 0.0f;
            mainprogram->overboxx1 = -1.0f;
        }

        mainprogram->directmode = false;
    }


    if (!mainprogram->binsroom && !mainmix->retargeting && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
        mainprogram->preview_modus_buttons();
        if (mainprogram->uiinput)
        {
            make_layboxes();
        }
    }


    // swap layers with newlrs when all newlrs have a decoded frame
    int done = -1;
    bool holdmap[12] = {};      // swapmaps that wait for their layer transition to finish (the other maps swap on)
    std::vector<std::vector<Layer*>> *tempmap;
    for (int i = 0; i < 12; i++) {
        if (i < 4) {
            tempmap = &mainmix->swapmap[i];
        } else if (i < 8){
            tempmap = &mainmix->swapmaskmap[i - 4];
        } else {
            tempmap = &mainmix->swapmaskeffmap[i - 8];
        }
        if (!mainmix->retargeting) {
            if (tempmap->size()) {
                int prevdone = done;
                done = i;
                bool brk = false;
                bool transhold = false;
                // the wipes of all layers in this swapmap (deck/mix layers, clones included) start in the same frame, when
                // every one of them is ready
                mainmix->transgroupready = true;
                if (!mainprogram->swappingscene) {
                    for (std::vector<Layer *> lv: *tempmap) {
                        if (!lv[0] || !lv[1] || lv[1]->singleswap || lv[1]->chasehold || lv[1]->chased) continue;
                        if (!lv[1]->trans) mainmix->prepare_transition(lv[0], lv[1]);
                        if (lv[1]->trans && !lv[1]->trans->started && !lv[1]->trans->finished && !lv[1]->trans->reached) {
                            if (!mainmix->transready(lv[1])) mainmix->transgroupready = false;
                        }
                    }
                }
                for (std::vector<Layer *> lv: *tempmap) {
                    if (lv[1]) {
                        Layer *testlay = lv[1];
                        if (testlay->chasehold) {
                            // timecode pre-roll: the layer was launched ahead of its cue.  It stays here, loading and
                            // decoding its first frame, while the old layers stay on screen, until the cue time (the
                            // nearest display frame gets it).  Let go when the timecode is gone or does not get there.
                            Program *mp = mainprogram;
                            if (!mp->tcchasevalid || mp->tcchasesecs + mp->tcframelead >= testlay->chasestart ||
                                ++testlay->chaseholdcount > 600) {
                                testlay->chasehold = false;
                            } else {
                                testlay->progress(testlay->comp, true);
                                testlay->load_frame();
                                transhold = true;   // only this swapmap waits
                                break;
                            }
                        }
                        if (testlay->chased && !testlay->liveinput && !testlay->isclone && testlay->filename != "" &&
                            testlay->chasewait < 120 &&
                            std::fabs((float)testlay->prevframe.load() - testlay->frame.load()) > 1.0f) {
                            // timecode layer chase: the layer is swapped in when its decoder has reached the frame that the
                            // timecode asks for (progress() sets that frame), not when it has just any first frame; it
                            // gives up after 2 seconds, so a layer that can not decode does not hold up the swap
                            testlay->chasewait++;
                            testlay->progress(testlay->comp, true);
                            testlay->load_frame();
                            transhold = true;   // only this swapmap waits
                            break;
                        }
                        if (lv[0] && !mainprogram->swappingscene && !testlay->singleswap && !testlay->notrans) {
                            // layer transition: the swap waits until the wipe from the old to the new layer has run
                            if (!testlay->trans) mainmix->prepare_transition(lv[0], testlay);
                            if (testlay->trans && !testlay->trans->finished) {
                                if (!mainmix->transition_step(lv[0], testlay)) {
                                    // only this swapmap waits for its wipe; the other ones carry on.  The other pairs of
                                    // this swapmap (the layers of a deck/mix) are stepped as well, so all wipes run together
                                    transhold = true;
                                    continue;
                                }
                            }
                        }
                        if (!testlay->liveinput && !testlay->isclone &&
                            (testlay->changeinit < 1 && testlay->filename != "" &&
                             !(testlay->type == ELEM_IMAGE && testlay->numf == 0))) {
                            if (testlay->type != ELEM_IMAGE && testlay->vidformat != AV_CODEC_ID_HAP) {
                                break;
                            }
                            testlay->progress(testlay->comp, true);
                            testlay->load_frame();
                            if (testlay->changeinit != 2)
                            {
                                transhold = true;   // only this swapmap waits
                                break;
                            }
                        }
                    }
                }
                if (transhold && !brk) {
                    holdmap[i] = true;
                    done = prevdone;
                }
                if (brk) break;
            }
        }
        else {
            done = -1;
        }
        /*if (done != -1) {
            break;
        }*/
    }
    if (done != -1 || mainprogram->swappingscene) {
        for (int i = 0; i <= done; i++)
        {
            if (holdmap[i]) continue;   // still wiping
            if (i < 4) {
                tempmap = &mainmix->swapmap[i];
            } else if (i < 8){
                tempmap = &mainmix->swapmaskmap[i - 4];
            } else {
                tempmap = &mainmix->swapmaskeffmap[i - 8];
            }
            bool brk = false;
            for (std::vector<Layer *> lv: *tempmap) {
                if (lv[1]) {
                    Layer *testlay = lv[1];
                    if (testlay->trans) {
                        // layer transition is over: the new layer takes over the shared effects/masks, the wipe node goes
                        if (lv[0]) mainmix->end_transition(lv[0], testlay);
                        delete testlay->trans;
                        testlay->trans = nullptr;
                    }
                    testlay->nonewpbos = false;  // get new pbos
                    // (the layer is a normal layer of its stack now: a later source load must transition again)
                    testlay->viatransfer = false;
                    testlay->transloaded = false;
                    if (testlay->filename != "") testlay->progress(1, 1);
                    if (!testlay->maskloading)
                    {
                        testlay->initdeck = false;
                    }
                    if (lv[1]->singleswap) {
                        std::vector<Layer *> &lvecpre = i > 3 ? mainmix->parentlay[mainmix->newmasks[i - 4][0]]->masks : mainmix->layers[i];
                        std::vector<Layer *> &lvec = i > 7 ? mainmix->parenteff[mainmix->neweffmasks[i - 8][0]]->masks : lvecpre;
                        lvec[lv[1]->pos] = lv[1];
                        lv[1]->layers = &lvec;
                        if (i > 7) {
                            for (auto masklay: lvec) {
                                masklay->ismask = true;
                                masklay->parentlayer = mainmix->parenteff[mainmix->neweffmasks[i - 8][0]]->layer;
                            }
                        } else if (i > 3) {
                            for (auto masklay: lvec) {
                                masklay->ismask = true;
                                masklay->parentlayer = mainmix->parentlay[mainmix->newmasks[i - 4][0]];
                            }
                        }
                        // Same deferred step as the multi-layer swap below (this path skips it): transfer()
                        // shallow-copied the masks and left their parent pointing at the old layer, which is
                        // closed right after this.  Re-parent them to the new layer, or they stop rendering.
                        Layer *new_lay = lv[1];
                        for (Layer *mask : new_lay->masks) {
                            mask->parentlayer = new_lay;
                        }
                        for (int m = 0; m < 2; m++) {
                            for (auto eff : new_lay->effects[m]) {
                                for (Layer *mask : eff->masks) {
                                    mask->parenteffect = eff;
                                    mask->parentlayer = new_lay;
                                }
                            }
                        }
                        tempmap->erase(std::find(tempmap->begin(), tempmap->end(), lv));
                        // transfer current layer settings to new layer
                        mainmix->change_currlay(lv[0], lv[1]);

                        lv[1]->singleswap = false;
                        mainmix->bulayers.push_back(lv[0]);
                        mainmix->reconnect_all(lvec);
                        brk = true;
                        break;
                    }
                }
            }
            if (brk)
            {
                break;
            }
            std::vector<Layer *> oldlayers;
            if (tempmap->size()) {
                std::vector<Layer *> &lvecpre = i > 3 ? mainmix->parentlay[mainmix->newmasks[i - 4][0]]->masks : mainmix->layers[i];
                std::vector<Layer *> &lvec = i > 7 ? mainmix->parenteff[mainmix->neweffmasks[i - 8][0]]->masks : lvecpre;
                int maxpos = -1;
                for (int j = 0; j < tempmap->size(); j++) {
                    std::vector<Layer *> lv = (*tempmap)[j];
                    if (lv[0] && !lv[1] && maxpos == -1) {
                        maxpos = lv[0]->pos;
                        break;
                    } else {
                        maxpos = -1;
                    }
                }
                for (int j = 0; j < tempmap->size(); j++) {
                    std::vector<Layer *> lv = (*tempmap)[j];
                    bool nothing = false;

                    if (!mainmix->tempmapislayer) {
                        if (!lv[1]) {
                            if (!lv[0])
                            {
                                nothing = true;
                            }
                            else if (lv[0]->pos >= maxpos) {
                                // don't add anything
                                nothing = true;
                            }
                        }
                    }
                    if (lv[1]) {
                        oldlayers.push_back(lv[1]);
                        lv[1]->pos = j;
                    } else if (lv[0] && (!nothing || lv[0]->keeplay)) {
                        oldlayers.push_back(lv[0]);
                        lv[0]->pos = j;
                        lv[0]->keeplay = false;
                    }
                    if (lv[0] && lv[1]) {
                        if (!mainprogram->swappingscene) {
                            if (!lv[0]->tagged) {
                                mainmix->bulayers.push_back(lv[0]);
                            }
                            if (lv[0]->clonesetnr != -1 && !lv[0]->tagged) {
                                int clnr = lv[0]->clonesetnr;
                                lv[0]->clonesetnr = -1;
                                if (!lv[0]->wipefirst) lv[0]->texture = -1;   // (an old first layer still feeds the old clones that wipe out)
                                if (mainmix->clonesets[clnr]->count(lv[0])) {
                                    mainmix->clonesets[clnr]->erase(lv[0]);
                                }
                                if (mainmix->clonesets[clnr]->size() == 1) {
                                    mainmix->cloneset_destroy(clnr);
                                }
                            }
                        }
                        lv[1]->currclipjpegpath = lv[0]->currclipjpegpath;
                        lv[1]->currcliptexpath = lv[0]->currcliptexpath;
                        lv[1]->compswitched = lv[0]->compswitched;
                        // if old layer is active webcam connection: look to activate a mimiclayer
                        {
                            std::lock_guard<std::recursive_mutex> lk(mainprogram->busylayers_mutex);
                            int pos = std::find(mainprogram->busylayers.begin(), mainprogram->busylayers.end(), lv[0]) -
                                      mainprogram->busylayers.begin();
                            if (pos != mainprogram->busylayers.size()) {
                                bool found = lv[0]->find_new_live_base(pos);
                                if (!found) {
                                    mainprogram->busylayers.erase(mainprogram->busylayers.begin() + pos);
                                    mainprogram->busylist.erase(mainprogram->busylist.begin() + pos);
                                }
                            }
                        }
                    }
                }

                lvec = oldlayers;
                if (i > 7) {
                    for (auto masklay: lvec) {
                        masklay->ismask = true;
                        masklay->parentlayer = mainmix->parenteff[mainmix->neweffmasks[i - 8][0]]->layer;
                    }
                } else if (i > 3) {
                    for (auto masklay: lvec) {
                        masklay->ismask = true;
                        masklay->parentlayer = mainmix->parentlay[mainmix->newmasks[i - 4][0]];
                    }
                } else {
                    // For main-layer swaps: update mask->parentlayer and effect mask
                    // parenteffect/parentlayer from old_layer to new_layer now that the swap
                    // is actually happening. This was intentionally deferred from transfer()
                    // to avoid leaving old_layer without a mask in the frame before the swap.
                    for (std::vector<Layer*>& lv_entry : *tempmap) {
                        if (lv_entry[0] && lv_entry[1]) {
                            Layer* new_lay = lv_entry[1];
                            for (Layer* mask : new_lay->masks) {
                                mask->parentlayer = new_lay;
                            }
                            for (int m = 0; m < 2; m++) {
                                for (auto eff : new_lay->effects[m]) {
                                    for (Layer* mask : eff->masks) {
                                        mask->parenteffect = eff;
                                        mask->parentlayer = new_lay;
                                    }
                                }
                            }
                        }
                    }
                }
                mainmix->reconnect_all(lvec);
                // transfer current layer settings to new layer
                for (int p = 0; p < mainmix->currlays[!mainprogram->prevmodus].size(); p++) {
                    auto cl = mainmix->currlays[!mainprogram->prevmodus][p];
                    if (!mainprogram->prevmodus == lvec[0]->comp && cl->deck == i % 2) {
                        Layer *newcl;
                        if (cl->pos < lvec.size())
                        {
                            newcl = lvec[cl->pos];
                        }
                        else
                        {
                            newcl = lvec.back();
                        }
                        if (mainmix->editedmaskeff[newcl->comp][newcl->deck]) {
                            mainmix->currlays[!mainprogram->prevmodus][p] = mainmix->editedmaskeff[newcl->comp][newcl->deck]->masks[0];
                        }
                        else if (mainmix->editedmask[newcl->comp][newcl->deck]) {
                            mainmix->currlays[!mainprogram->prevmodus][p] = mainmix->editedmask[newcl->comp][newcl->deck]->masks[0];
                        }
                        else {
                            mainmix->currlays[!mainprogram->prevmodus][p] = newcl;
                        }
                        if (newcl == cl) {
                            mainprogram->effcat[newcl->deck]->value = newcl->effcat;
                        }
                    }
                }
                if (mainmix->currlays[!mainprogram->prevmodus].size()) {
                    mainmix->currlay[!mainprogram->prevmodus] = mainmix->currlays[!mainprogram->prevmodus][0];
                }
            }
            tempmap->clear();
            if (i > 7) {
                mainmix->neweffmasks[i - 8].clear();
            }
            else if (i > 3) {
                mainmix->newmasks[i - 4].clear();
            }
            else {
                mainmix->newlrs[i].clear();
            }
        }
    }

    if (mainprogram->swappingscene) {
        mainmix->bulayers.clear();
    }
    if (done != -1) {
        // Only clear swappingscene when no more scene swaps are pending.
        // SHIFT+click initiates two simultaneous swaps (swapmap[2] and swapmap[3]);
        // clearing after the first would cause the second swap to delete old layers
        // that are still referenced in scnblayers, causing use-after-free.
        bool morePending = false;
        for (int k = 0; k < 4; k++) {
            if (mainmix->swapmap[k].size()) { morePending = true; break; }
        }
        if (!morePending) mainprogram->swappingscene = false;

        // reassign pars and buts after undo project open
        if (mainprogram->undopbpos != 0 && mainprogram->waitfortempmap) {
            mainprogram->waitfortempmap = false;
            std::unordered_set<Param *> params;
            std::unordered_set<Button *> buttons;
            for (int i = mainprogram->undomapvec[mainprogram->undopos - 1].size() - 1;
                 i >= 0; i--) {
                auto tup1 = mainprogram->undomapvec[mainprogram->undopos - 1][i];
                auto tup2 = std::get<0>(tup1);
                Param *par = std::get<0>(tup2);
                Button *but = std::get<1>(tup2);
                if (par && !params.contains(par)) {
                    auto tup = mainprogram->newparam(i - mainprogram->undomapvec[
                            mainprogram->undopos - 1].size());
                    Param *newpar = std::get<0>(tup);
                    if (par->type == FF_TYPE_TEXT || par->type == FF_TYPE_FILE) {
                        newpar->valuestr = std::get<std::string>(std::get<1>(tup1));
                    }
                    else {
                        newpar->value = std::get<float>(std::get<1>(tup1));
                    }
                    params.emplace(par);
                }
                if (but && !buttons.contains(but)) {
                    auto tup = mainprogram->newbutton(i - mainprogram->undomapvec[
                            mainprogram->undopos - 1].size());
                    Button *newbut = std::get<0>(tup);
                    newbut->value = std::get<float>(std::get<1>(tup1));
                    buttons.emplace(but);
                }
            }
        }
    }

    if (mainmix->bulayers.size() && !mainprogram->newproject2 && !mainprogram->swappingscene) { //
        // done switching to new layers -> delete old ones
        std::vector<Layer *> &lvec = mainmix->bulayers;
        // an old first layer of a cloneset stays alive while old clones that still wipe out show its content
        std::unordered_set<Layer *> clonesrcs;
        for (int m = 0; m < 12; m++) {
            std::vector<std::vector<Layer *>> &pend = m < 4 ? mainmix->swapmap[m] : (m < 8 ? mainmix->swapmaskmap[m - 4] : mainmix->swapmaskeffmap[m - 8]);
            for (std::vector<Layer *> &lv : pend) {
                if (lv.size() > 1 && lv[0] && lv[0]->clonesrc) clonesrcs.emplace(lv[0]->clonesrc);
            }
        }
        std::vector<Layer *> retained;
        for (int i = 0; i < lvec.size(); i++) {
            if (lvec[i]->wipefirst) {
                if (clonesrcs.count(lvec[i])) {
                    lvec[i]->progress(lvec[i]->comp, true);
                    lvec[i]->load_frame();
                    retained.push_back(lvec[i]);
                    continue;
                }
                for (auto it = mainmix->oldfirsts.begin(); it != mainmix->oldfirsts.end();) {
                    if (it->second == lvec[i]) it = mainmix->oldfirsts.erase(it);
                    else ++it;
                }
            }
            if (lvec[i]->clonesetnr != -1) {
                int clnr = lvec[i]->clonesetnr;
                lvec[i]->clonesetnr = -1;
                lvec[i]->texture = -1;
                if (mainmix->clonesets.contains(clnr) && mainmix->clonesets[clnr]) {
                    mainmix->clonesets[clnr]->erase(lvec[i]);
                    if (mainmix->firstlayers.contains(clnr) && mainmix->firstlayers[clnr] == lvec[i]) {
                        // (must not stay registered: the clones read its texture and mutex)
                        mainmix->firstlayers.erase(clnr);
                    }
                    if (mainmix->clonesets[clnr]->size() == 1) {
                        mainmix->cloneset_destroy(clnr);
                    }
                }
            }
            // nothing may keep pointing at the layer that is closed here
            for (auto it = mainmix->firstlayers.begin(); it != mainmix->firstlayers.end();) {
                if (it->second == lvec[i]) it = mainmix->firstlayers.erase(it);   // (the clones then promote a new first)
                else ++it;
            }
            for (auto it = mainmix->oldfirsts.begin(); it != mainmix->oldfirsts.end();) {
                if (it->second == lvec[i]) it = mainmix->oldfirsts.erase(it);
                else ++it;
            }
            for (auto &cs : mainmix->clonesets) {
                if (!cs.second) continue;
                for (Layer *cl : *cs.second) {
                    if (cl->clonesrc == lvec[i]) cl->clonesrc = nullptr;
                }
            }
            for (int m = 0; m < 12; m++) {
                std::vector<std::vector<Layer *>> &pend = m < 4 ? mainmix->swapmap[m] : (m < 8 ? mainmix->swapmaskmap[m - 4] : mainmix->swapmaskeffmap[m - 8]);
                for (std::vector<Layer *> &lv : pend) {
                    if (lv.size() > 1 && lv[0] && lv[0]->clonesrc == lvec[i]) lv[0]->clonesrc = nullptr;
                }
            }
            lvec[i]->close();
        }
        mainmix->bulayers = retained;
    }

    if (!mainprogram->prevmodus) {
		//when in performance mode: keep advancing frame counters for preview layer stacks (alive = 0)
        mainprogram->bupm = mainprogram->prevmodus;
        mainprogram->prevmodus = true;
        for (int i = 0; i < mainmix->layers[0].size(); i++) {
            Layer *testlay = mainmix->layers[0][i];
            testlay->layers = &mainmix->layers[0];
            testlay->progress(0, 0);
            if (!testlay->initialized) testlay->load_frame();
            //testlay->load_frame();
        }
        for (int i = 0; i < mainmix->layers[1].size(); i++) {
            Layer *testlay = mainmix->layers[1][i];
            testlay->layers = &mainmix->layers[1];
            testlay->progress(0, 0);
            if (!testlay->initialized) testlay->load_frame();
            //testlay->load_frame();
        }
        mainprogram->prevmodus = false;

        // performance mode frame calc and load
        for (int i = 0; i < mainmix->layers[2].size(); i++) {
            Layer *testlay = mainmix->layers[2][i];
            testlay->layers = &mainmix->layers[2];
            testlay->progress(1, 1);
            testlay->load_frame();
            /*for (auto lay: testlay->masks) {
                lay->progress(1, 0);
                if (!lay->initialized) lay->load_frame();
            }*/
        }
        for (int i = 0; i < mainmix->layers[3].size(); i++) {
            Layer *testlay = mainmix->layers[3][i];
            testlay->layers = &mainmix->layers[3];
            testlay->progress(1, 1);
            testlay->load_frame();
            /*for (auto lay: testlay->masks) {
                lay->progress(1, 0);
                if (!lay->initialized) lay->load_frame();
            }*/
        }
	}

    // when in preview modus, do frame texture load for both mixes (preview and output)
	if (mainprogram->prevmodus) {
        for (int i = 0; i < mainmix->layers[0].size(); i++) {
            Layer *testlay = mainmix->layers[0][i];
            testlay->layers = &mainmix->layers[0];
            testlay->progress(0, 1);
            testlay->load_frame();
            /*for (auto lay: testlay->masks) {
                lay->progress(0, 0);
                if (!lay->initialized) lay->load_frame();
            }*/
        }
        for (int i = 0; i < mainmix->layers[1].size(); i++) {
            Layer *testlay = mainmix->layers[1][i];
            testlay->layers = &mainmix->layers[1];
            testlay->progress(0, 1);
            testlay->load_frame();
            /*for (auto lay: testlay->masks) {
                lay->progress(0, 0);
                if (!lay->initialized) lay->load_frame();
            }*/
        }
	}
	if (mainprogram->prevmodus) {
        mainprogram->prevmodus = false;
        for (int i = 0; i < mainmix->layers[2].size(); i++) {
            Layer *testlay = mainmix->layers[2][i];
            testlay->layers = &mainmix->layers[2];
            testlay->progress(1, 1);
            testlay->load_frame();
            /*for (auto lay: testlay->masks) {
                lay->progress(1, 0);
                if (!lay->initialized) lay->load_frame();
            }*/
        }
        for (int i = 0; i < mainmix->layers[3].size(); i++) {
            Layer *testlay = mainmix->layers[3][i];
            testlay->layers = &mainmix->layers[3];
            testlay->progress(1, 1);
            testlay->load_frame();
            /*for (auto lay: testlay->masks) {
                lay->progress(1, 0);
                if (!lay->initialized) lay->load_frame();
            }*/
        }
        mainprogram->prevmodus = true;
	}

    // mask progress – recurse into masks-of-masks and effect-masks-of-masks
    // so that every layer rendered by step_through_masks() also gets load_frame().
    std::function<void(Layer*, int)> progress_mask_layers = [&](Layer* mlay, int c) {
        mlay->progress(c, 1);
        mlay->load_frame();
        for (auto sublay : mlay->masks) {
            progress_mask_layers(sublay, c);
        }
        for (int m = 0; m < 2; m++) {
            for (auto eff : mlay->effects[m]) {
                for (auto effmasklay : eff->masks) {
                    progress_mask_layers(effmasklay, c);
                }
            }
        }
    };
    for (int c = 0; c < 2; c++) {
        for (int d = 0; d < 2; d++) {
            for (auto lay: mainmix->layers[c * 2 + d]) {
                for (auto masklay : lay->masks) {
                    progress_mask_layers(masklay, c);
                }
                for (int m = 0; m < 2; m++) {
                    for (auto eff : lay->effects[m]) {
                        for (auto masklay : eff->masks) {
                            progress_mask_layers(masklay, c);
                        }
                    }
                }
            }
        }
    }


    // Crawl web
	if (mainprogram->prevmodus) walk_nodes(0);
	walk_nodes(1);
    make_layboxes(true);



#ifdef LINUX
    mainprogram->stream_to_v4l2loopbacks();
#endif



    // when encoded, exchange original for hap version everywhere (layerstacks, shelves, bins)
    for (int j = 0; j < 12; j++) {
        for (int i = 0; i < 12; i++) {
            // handle elements, row per row
            Boxx* box = binsmain->elemboxes[i * 12 + j];
            box->upvtxtoscr();
            BinElement* binel = binsmain->currbin->elements[i * 12 + j];
            // show if element encoding/awaiting encoding
            if (!binel->encoding && binel->encodingend != "") {    // exchange original for hap version everywhere (layerstacks, shelves, bins)
                for (int k = 0; k < 4; k++) {
                    for (int m = 0; m < mainmix->layers[k].size(); m++) {
                        Layer *lay = mainmix->layers[k][m];
                        if (lay->isclone) continue;
                        if (lay == binel->otflay) continue;
                        if (lay->filename != binel->encodingend) continue;
                        bool bukeb = lay->keepeffbut->value;
                        bool bukmb = lay->keepmaskbut->value;
                        lay->keepeffbut->value = 1;
                        lay->keepmaskbut->value = 1;
                        lay->dontcloseeffs = 2;
                        lay->dontclosemasks = 1;
                        lay->tagged = true;
                        std::vector<Layer*> *bulrs = lay->layers;
                        std::vector<Layer*> templrs = {lay};
                        lay->layers = &templrs;
                        Layer *lay2 = lay->open_video(lay->frame, binel->path, false);
                        lay->layers = bulrs;
                        lay2->layers = bulrs;
                        lay2->singleswap = true;
                        lay2->startframe->value = lay->startframe->value;
                        lay2->endframe->value = lay->endframe->value;
                        lay2->numf = lay->numf;
                        lay2->pos = lay->pos;
                        // transfer current layer settings back to old layer
                        if (lay2 == mainmix->currlay[!mainprogram->prevmodus]) mainmix->currlay[!mainprogram->prevmodus] = lay;
                        if (std::find(mainmix->currlays[!mainprogram->prevmodus].begin(), mainmix->currlays[!mainprogram->prevmodus].end(),
                                      lay2) != mainmix->currlays[!mainprogram->prevmodus].end()) {
                            mainmix->currlays[!mainprogram->prevmodus].erase(std::find(mainmix->currlays[!mainprogram->prevmodus].begin(),
                                                                                       mainmix->currlays[!mainprogram->prevmodus].end(),
                                                                                       lay2));
                            mainmix->currlays[!mainprogram->prevmodus].push_back(lay);
                        }
                        lay2->initdeck = true;
                        lay2->keepeffbut->value = bukeb;
                        lay2->keepmaskbut->value = bukmb;
                        lay2->set_clones();
                    }
                }

                for (int m = 0; m < 2; m++) {
                    for (int b = 0; b < 4; b++)
                    {
                        for (auto elem : mainprogram->shelves[m][b]->elements) {
                            if (elem->path != binel->encodingend) continue;
                            elem->path = binel->path;
                        }
                    }
                }

                {
                    std::lock_guard<std::recursive_mutex> bins_lock(binsmain->binsmutex);
                    for (int i = 0; i < binsmain->bins.size(); i++) {
                        for (int j = 0; j < binsmain->bins[i]->elements.size(); j++) {
                            BinElement *elem = binsmain->bins[i]->elements[j];
                            if (elem->path != binel->encodingend) continue;
                            elem->path = binel->path;
                        }
                    }
                }

                binel->encodingend = "";
            }
        }
    }

    binsmain->receive_shared();






    /////////////// STUFF THAT BELONGS TO EITHER BINS OR MIX OR FULL SCREEN OR RETARGETING

    if (mainmix->retargeting) {
        if (mainmix->retargetenter) {
            retarget->searchdirs = retarget->globalsearchdirs;
        }
        mainmix->retargetenter = false;
        // handle searching for lost media files when loading a file
        if (mainmix->retargetingdone) {
            do_retarget();

            for (int i = 0; i < retarget->searchdirs.size(); i++) {
                if (retarget->searchglobalbuttons[i]->value == 1) {
                    if (std::find(retarget->globalsearchdirs.begin(), retarget->globalsearchdirs.end(), retarget->searchdirs[i]) == retarget->globalsearchdirs.end()) {
                        retarget->globalsearchdirs.push_back(retarget->searchdirs[i]);
                    }
                }
                else {
                    if (std::find(retarget->localsearchdirs.begin(), retarget->localsearchdirs.end(),
                                  retarget->searchdirs[i]) == retarget->localsearchdirs.end()) {
                        retarget->localsearchdirs.push_back(retarget->searchdirs[i]);
                    }
                }
            }

            mainprogram->pathscroll = 0;
            mainprogram->prefs->save();  // save global search dirs

            mainmix->retargetingdone = false;
            mainmix->retargetstage = 0;
            retarget->searchall = false;
            retarget->pathmemory.clear();
            mainmix->newpathlayers.clear();
            mainmix->newpathclips.clear();
            mainmix->newpathcliplays.clear();
            mainmix->newpathshelfelems.clear();
            mainmix->newpathbinels.clear();
            mainmix->newpathpos = 0;
            mainmix->skipall = false;
            mainmix->retargetenter = true;
            mainmix->retargeting = false;
        }
        else {
            // retargeting lost videos/images
            mainprogram->frontbatch = true;

            draw_box(nullptr, deepred, 1.0f - 0.05f, 1.0f - 0.075f, 0.05f, 0.075f, -1);
            render_text("x", white, 0.966f, 1.019f - 0.075f, 0.0012f, 0.002f);
            if (mainprogram->my <= mainprogram->yvtxtoscr(0.075f) &&
                mainprogram->mx > glob->w - mainprogram->xvtxtoscr(0.05f)) {
                if (mainprogram->orderleftmouse) {
                    printf("stopped\n");
                    if (mainsegmentationroom && mainsegmentationroom->samBackend)
                        mainsegmentationroom->samBackend->cleanupSam3Outputs();
                    stopComfyUIServer();
                    osc_stop(); mainprogram->stop_audio_thread();
                    SDL_Quit();
                    exit(0);
                }
            }

            std::function<void()> load_data = [&load_data]() {
                if (mainmix->retargetstage == 0) {
                    mainmix->newpaths = &mainmix->newlaypaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                    } else {
                        mainmix->newpaths = &mainmix->newlaypaths;
                        retarget->lay = mainmix->newpathlayers[mainmix->newpathpos];
                        retarget->tex = retarget->lay->jpegtex;
                        retarget->filesize = retarget->lay->filesize;
                    }
                }
                if (mainmix->retargetstage == 1) {
                    mainmix->newpaths = &mainmix->newclippaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                    } else {
                        mainmix->newpaths = &mainmix->newclippaths;
                        retarget->clip = mainmix->newpathclips[mainmix->newpathpos];
                        retarget->tex = retarget->clip->tex;
                        retarget->filesize = retarget->clip->filesize;
                    }
                }
                if (mainmix->retargetstage == 2) {
                    mainmix->newpaths = &mainmix->newcliplaypaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                    } else {
                        mainmix->newpaths = &mainmix->newcliplaypaths;
                        retarget->clip = mainmix->newpathlayclips[mainmix->newpathpos];
                        retarget->tex = retarget->clip->tex;
                        retarget->filesize = retarget->clip->filesize;
                    }
                }
                if (mainmix->retargetstage == 3) {
                    mainmix->newpaths = &mainmix->newshelfpaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                    } else {
                        mainmix->newpaths = &mainmix->newshelfpaths;
                        retarget->shelem = mainmix->newpathshelfelems[mainmix->newpathpos];
                        retarget->tex = retarget->shelem->tex;
                        retarget->filesize = retarget->shelem->filesize;
                    }
                }
                if (mainmix->retargetstage == 4) {
                    mainmix->newpaths = &mainmix->newbinelpaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                        if (!mainmix->retargeting) {
                            mainprogram->frontbatch = false;
                            return;
                        }
                    } else {
                        retarget->binel = mainmix->newpathbinels[mainmix->newpathpos];
                        retarget->tex = retarget->binel->tex;
                        retarget->filesize = retarget->binel->filesize;
                    }
                }
                if (mainmix->retargetstage == 5) {
                    mainmix->newpaths = &mainmix->newbineljpegpaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                        if (!mainmix->retargeting) {
                            mainprogram->frontbatch = false;
                            return;
                        }
                    } else {
                        retarget->binel = mainmix->newpathbinels[mainmix->newpathpos];
                        retarget->tex = retarget->binel->tex;
                        retarget->filesize = retarget->binel->filesize;
                    }
                }
                if (mainmix->retargetstage == 6) {
                    mainmix->newpaths = &mainmix->newstyleimagepaths;
                    if (mainmix->newpathpos >= (*(mainmix->newpaths)).size()) {
                        check_stage(1);
                        if (!mainmix->retargeting) {
                            mainprogram->frontbatch = false;
                            return;
                        }
                    } else {
                        retarget->stylelem = mainmix->newpathstylelems[mainmix->newpathpos];
                        retarget->tex = retarget->stylelem->tex;
                        retarget->filesize = retarget->stylelem->filesize;
                    }
                }
                if (!(*(mainmix->newpaths)).empty()) {
                    if (exists((*(mainmix->newpaths))[mainmix->newpathpos])) {
                        mainprogram->currfilesdir = dirname((*(mainmix->newpaths))[mainmix->newpathpos]);
                        check_stage(1);
                    }
                }
            };
            load_data();

            // if this exact missing path was already retargeted earlier in this
            // pass (on a layer, clip, shelf element, bin element, ...), reuse
            // that same resolution here instead of asking the user again
            if (!(*(mainmix->newpaths)).empty()) {
                auto memit = retarget->pathmemory.find((*(mainmix->newpaths))[mainmix->newpathpos]);
                if (memit != retarget->pathmemory.end()) {
                    (*(mainmix->newpaths))[mainmix->newpathpos] = memit->second;
                    check_stage(1);
                }
            }

            if (retarget->searchall && !(*(mainmix->newpaths)).empty()) {
                bool ret = retarget_search();
                if (!ret) {
                    retarget->notfound = true;
                    retarget->searchall = false;
                }
            }

            draw_box(white, black, -0.4, 0.1f, 0.8f, 0.1f, -1);
            render_text("THIS FILE WASN'T FOUND, THIS IS YOUR CHANCE TO RETARGET IT", white, -0.4f + 0.015f,
                        0.1f + 0.075f - 0.045f, 0.00045f,
                        0.00075f);
            draw_box(white, black, retarget->valuebox, -1);
            draw_box(white, black, retarget->skipbox, -1);
            render_text("SKIP", white, 0.13f, 0.1f + 0.075f - 0.045f, 0.0009f,
                        0.0015f);
            draw_box(white, black, retarget->skipallbox, -1);
            render_text("SKIP", white, 0.23f, 0.125f + 0.075f - 0.045f, 0.00045f,
                        0.00075f);
            render_text("ALL", white, 0.23f, 0.1f + 0.075f - 0.045f, 0.00045f,
                        0.00075f);
            draw_box(white, black, 0.3f, retarget->valuebox->vtxcoords->y1, 0.2f, 0.2f, retarget->tex);
            //draw_box(white, nullptr, 0.3f, retarget->valuebox->vtxcoords->y1, 0.2f, 0.2f, -1);
            if (retarget->skipbox->in() && mainprogram->orderleftmouse) {
                (*(mainmix->newpaths))[mainmix->newpathpos] = "";
                if (retarget->binel)
                {
                    retarget->binel->type = ELEM_FILE;
                }
                check_stage(1);
            }
            if ((retarget->skipallbox->in() && mainprogram->orderleftmouse) || mainmix->skipall) {
                mainmix->skipall = true;
                (*(mainmix->newpaths))[mainmix->newpathpos] = "";
                if (retarget->binel)
                {
                    retarget->binel->type = ELEM_FILE;
                }
                check_stage(1);
            }
            if (retarget->iconbox->in() && mainprogram->orderleftmouse) {
                mainprogram->pathto = "RETARGETFILE";
                mainprogram->get_inname("Find file", "",
                                    mainprogram->currfilesdir_checked());
                if (mainprogram->path != "") {
                    retarget->pathmemory[(*(mainmix->newpaths))[mainmix->newpathpos]] = mainprogram->path;
                    (*(mainmix->newpaths))[mainmix->newpathpos] = mainprogram->path;
                    check_stage(1);
                    mainprogram->currfilesdir = dirname(mainprogram->path);
                }
            }
            if (!(*(mainmix->newpaths)).empty()) {
                if (mainmix->renaming == false) {
                    render_text((*(mainmix->newpaths))[mainmix->newpathpos], white, -0.4f + 0.015f,
                                retarget->valuebox->vtxcoords->y1 + 0.075f - 0.045f,
                                0.00045f,
                                0.00075f);

                } else {
                    if (mainprogram->renaming == EDIT_NONE) {
                        mainmix->renaming = false;
                        std::string oldpath = (*(mainmix->newpaths))[mainmix->newpathpos];
                        (*(mainmix->newpaths))[mainmix->newpathpos] = mainprogram->inputtext;
                        if (exists((*(mainmix->newpaths))[mainmix->newpathpos])) {
                            retarget->pathmemory[oldpath] = mainprogram->inputtext;
                            mainprogram->currfilesdir = dirname((*(mainmix->newpaths))[mainmix->newpathpos]);
                            check_stage(1);
                        }
                    } else if (mainprogram->renaming == EDIT_CANCEL) {
                        mainmix->renaming = false;
                    } else {
                        do_text_input(-0.4f + 0.015f, retarget->valuebox->vtxcoords->y1 + 0.075f - 0.045f, 0.00045f,
                                      0.00075f, mainprogram->mx, mainprogram->my, mainprogram->xvtxtoscr(0.55f), 0,
                                      nullptr, false);
                    }
                }
                if (retarget->valuebox->in() && mainprogram->orderleftmouse) {
                    mainmix->renaming = true;
                    mainprogram->renaming = EDIT_STRING;
                    mainprogram->inputtext = (*(mainmix->newpaths))[mainmix->newpathpos];
                    mainprogram->cursorpos0 = mainprogram->inputtext.length();
                    SDL_StartTextInput(mainprogram->mainwindow);
                }
            }
            draw_box(white, black, retarget->iconbox, -1);
            draw_box(white, black, retarget->iconbox->vtxcoords->x1 + 0.035f, retarget->iconbox->vtxcoords->y1 + 0.035f, 0.03f, 0.035f, -1);
            draw_box(white, black, retarget->iconbox->vtxcoords->x1 + 0.05f, retarget->iconbox->vtxcoords->y1 + 0.060f, 0.0125f, 0.015f, -1);

            draw_box(white, black, retarget->searchbox, -1);
            render_text("OR CLICK HERE TO SET A SEARCH LOCATION", white, -0.4f + 0.015f,
                        -0.1f + 0.075f - 0.045f, 0.00045f,
                        0.00075f);
            draw_box(white, black, retarget->searchbox->vtxcoords->x1 + 0.635f, retarget->searchbox->vtxcoords->y1 + 0.035f, 0.03f, 0.035f, -1);
            draw_box(white, black, retarget->searchbox->vtxcoords->x1 + 0.65f, retarget->searchbox->vtxcoords->y1 + 0.060f, 0.0125f, 0.015f, -1);
            if (retarget->searchbox->in() && mainprogram->orderleftmouse) {
                mainprogram->pathto = "SEARCHDIR";
                mainprogram->get_dir("Add a search location",
                                    mainprogram->currfilesdir_checked());
                retarget->notfound = false;
                if (mainprogram->path != "") {
                    retarget->searchdirs.push_back(mainprogram->path);
                    make_searchbox(0);
                }
            }
            if (retarget->searchdirs.size()) {
                // mousewheel scroll
                mainprogram->pathscroll -= mainprogram->mousewheel;
                if (mainprogram->pathscroll < 0) mainprogram->pathscroll = 0;
                int totalsize = std::min(mainprogram->pathscroll + 7, (int)retarget->searchdirs.size());
                if (totalsize > 6 && totalsize - mainprogram->pathscroll < 7) mainprogram->pathscroll = totalsize - 6;

                // GUI arrow scroll
                mainprogram->pathscroll = mainprogram->handle_scrollboxes(*mainprogram->searchscrollup, *mainprogram->searchscrolldown, totalsize, mainprogram->pathscroll, 6);

                std::vector<Boxx> boxes;
                short count = 0;
                int size = std::min(6, int(retarget->searchdirs.size()));
                for (int j = 0; j < size - (mainprogram->pathscroll); j++) {
                    draw_box(white, black, retarget->searchboxes[count], -1);
                    render_text(retarget->searchdirs[count + mainprogram->pathscroll], white, -0.4f + 0.015f,
                                retarget->searchboxes[count]->vtxcoords->y1 + 0.075f - 0.045f,
                                0.00045f,
                                0.00075f);
                    mainprogram->handle_button(retarget->searchglobalbuttons[count], false, false, true);
                    render_text("X", white, retarget->searchclearboxes[count]->vtxcoords->x1 + 0.003f,
                                retarget->searchclearboxes[count]->vtxcoords->y1, 0.001125f,
                                0.001875f);
                    if (!retarget->searchglobalbuttons[count]->box->in()) {
                        if (retarget->searchclearboxes[count]->in() && mainprogram->orderleftmouse) {

                            (retarget->searchdirs).erase((retarget->searchdirs).begin() + j - (mainprogram->pathscroll));
                            retarget->searchboxes.erase(retarget->searchboxes.begin() + count);
                            retarget->searchglobalbuttons.erase(retarget->searchglobalbuttons.begin() + count);
                            retarget->searchclearboxes.erase(retarget->searchclearboxes.begin() + count);
                            for (int k = count; k < retarget->searchboxes.size(); k++) {
                                retarget->searchboxes[k]->vtxcoords->y1 += 0.1f;
                                retarget->searchglobalbuttons[k]->box->vtxcoords->y1 += 0.1f;
                                retarget->searchclearboxes[k]->vtxcoords->y1 += 0.1f;
                                retarget->searchboxes[k]->upvtxtoscr();
                                retarget->searchglobalbuttons[k]->box->upvtxtoscr();
                                retarget->searchclearboxes[k]->upvtxtoscr();
                            }
                            mainprogram->orderleftmouse = false;
                            count--;
                        }
                    }
                    count++;
                    if (count == 6) {
                        break;
                    }
                }

                float y2 = -0.2f - std::min(6, totalsize) * 0.1f;
                std::unique_ptr <Boxx> box = std::make_unique <Boxx> ();;
                box->vtxcoords->x1 = -0.15f;
                box->vtxcoords->y1 = y2;
                box->vtxcoords->w = 0.15f;
                box->vtxcoords->h = 0.1f;
                box->upvtxtoscr();
                draw_box(white, black, box, -1);
                render_text("SEARCH ONE", white, -0.15f + 0.015f, y2 + 0.075f - 0.045f,
                            0.00045f,
                            0.00075f);
                if (box->in()) {
                    if (mainprogram->orderleftmouse) {
                        bool ret = retarget_search();
                        if (ret) {
                            check_stage(1);
                            retarget->notfound = false;
                        }
                        else retarget->notfound = true;
                    }
                }
                box->vtxcoords->x1 = 0.0f;
                box->vtxcoords->y1 = y2;
                box->vtxcoords->w = 0.15f;
                box->vtxcoords->h = 0.1f;
                box->upvtxtoscr();
                draw_box(white, black, box, -1);
                render_text("SEARCH ALL", white, 0.0f + 0.015f, y2 + 0.075f - 0.045f,
                            0.00045f,
                            0.00075f);
                if (box->in()) {
                    if (mainprogram->orderleftmouse) {
                        retarget->searchall = true;
                        retarget->notfound = false;
                    }
                }

                if (retarget->notfound) {
                    box->vtxcoords->x1 = -0.075f;
                    box->vtxcoords->y1 = y2 - 0.1f;
                    box->vtxcoords->w = 0.15f;
                    box->vtxcoords->h = 0.1f;
                    box->upvtxtoscr();
                    draw_box(white, black, box, -1);
                    render_text("NOT FOUND!", white, -0.075f + 0.015f, y2 -0.1f + 0.075f - 0.045f,
                                0.00045f,
                                0.00075f);
                }
            }

            mainprogram->frontbatch = false;
        }
    }

    else if (mainprogram->binsroom && !(binsmain->floating && binsmain->floatroom == 0)) {
        // big one this: this if decides if code for bins or mix screen is executed
        // the following statement is defined in bins.cpp
        // the 'true' value triggers the full version of this function: it draws the screen also
        // 'false' does a dummy run, used to rightmouse cancel things initiated in code (not the mouse)

        binsmain->handle(true);
        display_mix();   // for NDI throughput of output monitors
    }

    else if (mainprogram->styleroom && !(binsmain->floating && binsmain->floatroom == 2)) {
        // big one this: this if decides if code for bins or mix screen is executed
        // the following statement is defined in bins.cpp
        // the 'true' value triggers the full version of this function: it draws the screen also
        // 'false' does a dummy run, used to rightmouse cancel things initiated in code (not the mouse)
        mainstyleroom->handle();
        // Handle parameter adaptation
        if (mainmix->adaptparam) {
            mainmix->handle_adaptparam();
        }

        display_mix();   // for NDI throughput of output monitors
    }

    else if (mainprogram->genroom && !(binsmain->floating && binsmain->floatroom == 1)) {
        // Video generation room for ComfyUI integration
        if (mainprogram->fullscreen == FULLSCREEN_GENPREVIEW) {
            // the preview is shown fullscreen (drawn at the end of the frame): a click leaves it, and the room
            // underneath keeps running (video playback) without getting any mouse input
            if (mainprogram->leftmouse || mainprogram->rightmouse) {
                mainprogram->fullscreen = -1;
            }
            mainprogram->leftmouse = false;
            mainprogram->leftmousedown = false;
            mainprogram->rightmouse = false;
            mainprogram->menuactivation = false;
            mainprogram->mousewheel = 0.0f;
            mainprogram->tooltipmilli = 0.0f;
        }
        mainvideogenroom->handle();
        // Handle parameter adaptation
        if (mainmix->adaptparam) {
            mainmix->handle_adaptparam();
        }

        display_mix();   // for NDI throughput of output monitors
    }

    else if (mainprogram->segmentationroom && !(binsmain->floating && binsmain->floatroom == 3)) {
        // Segmentation room for SAM 3 masking
        mainsegmentationroom->handle();
        if (mainmix->adaptparam) {
            mainmix->handle_adaptparam();
        }

        display_mix();   // for NDI throughput of output monitors
    }

    else if (mainprogram->fullscreen > -1) {
        // part of the mix is showed fullscreen, so no bins or mix specifics self-understandingly
       // mainprogram->handle_fullscreen();
        if (mainprogram->leftmouse || mainprogram->rightmouse) {
            mainprogram->fullscreen = -1;
 		    mainprogram->fullscreenlay = nullptr;
            mainprogram->leftmouse = false;
            mainprogram->rightmouse = false;
            mainprogram->menuactivation = false;
        }
    }



        // Handle node view someday     reminder
	//else if (mainmix->mode == 1) {
	//	mainprogram->nodesmain->currpage->handle_nodes();
	//}



	else {  // this is MIX screen specific stuff
        // Stop ComfyUI server when entering mix room (save resources)
        mainprogram->mixroom = true;

		if (mainmix->learn && mainprogram->rightmouse) {
			// MIDI learn cancel
			mainmix->learn = false;
			mainprogram->rightmouse = false;
		}

        // shelf element renaming
        if (mainprogram->renamingshelfelem) {
            if (mainprogram->renaming == EDIT_NONE) {
                mainprogram->renamingshelfelem = nullptr;
            }
            if (mainprogram->leftmousedown && !mainprogram->renamingbox->in()) {
                mainprogram->renaming = EDIT_NONE;
                mainprogram->renamingshelfelem = nullptr;
                SDL_StopTextInput(mainprogram->mainwindow);
                mainprogram->leftmousedown = false;
            }
            if (mainprogram->rightmouse) {
                mainprogram->renaming = EDIT_NONE;
                SDL_StopTextInput(mainprogram->mainwindow);
                mainprogram->renamingshelfelem->name = mainprogram->renamingshelfelem->oldname;
                mainprogram->renamingshelfelem = nullptr;
                mainprogram->rightmouse = false;
                mainprogram->menuactivation = false;
            }
        }
        if (mainprogram->renaming != EDIT_NONE && mainprogram->renamingshelfelem) {
            // bin element renaming with keyboard
            mainprogram->frontbatch = true;
            draw_box(white, black, mainprogram->renamingbox, -1);
            do_text_input(-0.5f + 0.1f, -0.2f + 0.05f, 0.0009f, 0.0015f, mainprogram->mx, mainprogram->my,
                          mainprogram->xvtxtoscr(0.8f), 0, nullptr);
            mainprogram->frontbatch = false;
        }
        
        
        // color wheel stuff
		if (mainprogram->cwon) {
			if (mainprogram->leftmousedown) {
				mainprogram->cwmouse = 1;
				mainprogram->leftmousedown = false;
			}
		}


		// Draw and handle crossfade->box
		Param* par;
        int type;
		if (mainprogram->prevmodus) {
            par = mainmix->crossfade;
            type = mainmix->wipe[0];
        }
		else {
            par = mainmix->crossfadecomp;
            type = mainmix->wipe[1];
        }
        std::string typestr;
        switch (type) {
            case -1:
                typestr = "Crossfade";
                break;
            case 0:
                typestr = "Classic";
                break;
            case 1:
                typestr = "Push/Pull";
                break;
            case 2:
                typestr = "Squashed";
                break;
            case 3:
                typestr = "Ellipse";
                break;
            case 4:
                typestr = "Rectangle";
                break;
            case 5:
                typestr = "Zoomed Rectangle";
                break;
            case 6:
                typestr = "Clock";
                break;
            case 7:
                typestr = "Double Clock";
                break;
            case 8:
                typestr = "Bars";
                break;
            case 9:
                typestr = "Pattern";
                break;
            case 10:
                typestr = "Dot";
                break;
            case 11:
                typestr = "Repel";
                break;
        }
        if (type == -1 && mainmix->mixwipeisf[!mainprogram->prevmodus] != -1) {
            typestr = mainprogram->isfmixernames[mainmix->mixwipeisf[!mainprogram->prevmodus]];
        }
        mainmix->crossfadename[!mainprogram->prevmodus] = typestr;
        par->handle();

        // draw and handle layer stacks, effect stacks and params
        // without user input nothing in the display loop changes the layout: lay out all boxes once
        // instead of once per Layer::display()
        mainprogram->layboxesvalid = false;
        if (!mainprogram->uiinput) {
            make_layboxes();
            mainprogram->layboxesvalid = true;
        }
		if (mainprogram->prevmodus) {
			// when previewing
            if (!mainmix->editedmask[0][0]) {
                for (int i = 0; i < mainmix->layers[0].size(); i++) {
                    Layer *testlay = mainmix->layers[0][i];
                    testlay->display();
                }
            }
            if (!mainmix->editedmask[0][1]) {
                for (int i = 0; i < mainmix->layers[1].size(); i++) {
                    Layer *testlay = mainmix->layers[1][i];
                    testlay->display();
                }
            }
		}
		else {
			// when performing
            if (!mainmix->editedmask[1][0]) {
                for (int i = 0; i < mainmix->layers[2].size(); i++) {
                    Layer *testlay = mainmix->layers[2][i];
                    testlay->display();
                }
            }
            if (!mainmix->editedmask[1][1]) {
                for (int i = 0; i < mainmix->layers[3].size(); i++) {
                    Layer *testlay = mainmix->layers[3][i];
                    testlay->display();
                }
            }
		}
        mainprogram->layboxesvalid = false;
        // when in mask editing mode, show mask stack view instead of layer stack view
        Boxx *box = nullptr;
        Layer *lay = nullptr;
        for (int c = 0; c < 2; c++) {
            for (int d = 0; d < 2; d++) {
                if (mainmix->editedmaskeff[c][d]) {
                    auto masks = mainmix->editedmaskeff[c][d]->masks;
                    for (auto masklay : masks) {
                        masklay->display();
                    }
                    if (mainmix->editedmask[c][d] && mainmix->editedmaskeff[c][d]) {  // if not deleted
                        box = mainmix->editedmask[c][d]->node->vidbox;
                        mainmix->editedmask[c][d]->node->vidbox->vtxcoords->x1 =
                                -1.0f + 2.0f * mainprogram->layw + mainprogram->numw + mainmix->editedmask[c][d]->deck;
                        lay = mainmix->editedmask[c][d];
                        mainprogram->directmode = true;  // allow alpha
                        //draw_box(box, -1);
                        draw_box(box, box->tex);
                        mainprogram->directmode = false;  // allow alpha
                    }
                }
                else if (mainmix->editedmask[c][d]) {
                    auto masks = mainmix->editedmask[c][d]->masks;
                    for (auto masklay : masks) {
                        masklay->display();
                    }
                    if (mainmix->editedmask[c][d]) {  // if not deleted
                        box = mainmix->editedmask[c][d]->node->vidbox;
                        mainmix->editedmask[c][d]->node->vidbox->vtxcoords->x1 =
                                -1.0f + 2.0f * mainprogram->layw + mainprogram->numw + mainmix->editedmask[c][d]->deck;
                        lay = mainmix->editedmask[c][d];
                        mainprogram->directmode = true;  // allow alpha
                        //draw_box(box, -1);
                        draw_box(box, box->tex);
                        mainprogram->directmode = false;  // allow alpha
                    }
                }

                if (box && box->in() && !lay->transforming) {
                    mainprogram->frontbatch = true;

                    lay->panbox->vtxcoords->x1 = box->vtxcoords->x1 + (box->vtxcoords->w / 2.0f) - 0.015f;
                    lay->panbox->vtxcoords->y1 = box->vtxcoords->y1 + (box->vtxcoords->h / 2.0f) - 0.025f;
                    lay->panbox->vtxcoords->w = 0.03f;
                    lay->panbox->vtxcoords->h = 0.05f;
                    lay->panbox->upvtxtoscr();
                    draw_box(black, lay->shiftx->box->acolor, lay->panbox, -1);
                    if (lay->panbox->in()) {
                        draw_box(black, lightblue, lay->panbox, -1);
                        if (mainprogram->leftmousedown) {
                            // layer view pan
                            mainprogram->leftmousedown = false;
                            mainprogram->transforming = true;
                            lay->transforming = 1;
                            lay->oldshx = lay->shiftx->value;
                            lay->oldshy = lay->shifty->value;
                            lay->oldmx = mainprogram->mx;
                            lay->oldmy = mainprogram->my;
                            lay->transmx = mainprogram->mx - (lay->shiftx->value * (float) glob->w / 2.0f);
                            lay->transmy = mainprogram->my - (lay->shifty->value * (float) glob->w / 2.0f);
                        }
                    }
                }
                if (box && box->in()) {
                    if (mainprogram->mousewheel) {
                        // scaling layer view - keep viewport center fixed
                        float old_sc = lay->scale->value;
                        lay->scale->value += mainprogram->mousewheel * lay->scale->value / 10.0f;
                        float ratio = lay->scale->value / old_sc;
                        lay->shiftx->value *= ratio;
                        lay->shifty->value *= ratio;
                        if (lay->type == ELEM_IMAGE || lay->type == ELEM_LIVE) {
                            std::lock_guard<std::mutex> lock(lay->decresult_mutex);
                            lay->decresult->newdata = true;
                        }
                        lay->set_clones();
                    }
                }
                if (lay && lay->transforming == 1) {
                    if (mainprogram->shift) {
                        // kick-in of straight line pan
                        if (abs((float) (mainprogram->mx - lay->oldmx)) > glob->h / 80.0f &&
                            (abs((float) (mainprogram->mx - lay->oldmx) / (float) (mainprogram->my - lay->oldmy)) > 1.2f) &&
                            !lay->straighty && !lay->straightx) {
                            lay->straightx = true;
                            lay->transmx = mainprogram->mx - (lay->shiftx->value * (float) glob->w / 2.0f);
                        } else if (abs((float) (mainprogram->my - lay->oldmy)) > glob->h / 80.0f &&
                                   (abs((float) (mainprogram->my - lay->oldmy) / (float) (mainprogram->mx - lay->oldmx)) >
                                    1.2f) && !lay->straightx && !lay->straighty) {
                            lay->straighty = true;
                            lay->transmy = mainprogram->my - (lay->shifty->value * (float) glob->w / 2.0f);
                        }
                    }
                    if (lay->straightx) {
                        // straight x pan
                        lay->shiftx->value = (float) (mainprogram->mx - lay->transmx) / ((float) glob->w / 2.0f);
                        lay->shifty->value = lay->oldshy;
                    } else if (lay->straighty) {
                        // straight x pan
                        lay->shifty->value = (float) (mainprogram->my - lay->transmy) / ((float) glob->w / 2.0f);
                        lay->shiftx->value = lay->oldshx;
                    } else if (!mainprogram->shift && !lay->straightx && !lay->straighty) {
                        // free pan
                        lay->shiftx->value = (float) (mainprogram->mx - lay->transmx) / ((float) glob->w / 2.0f);
                        lay->shifty->value = (float) (mainprogram->my - lay->transmy) / ((float) glob->w / 2.0f);
                    }

                    for (int i = 0; i < loopstation->elements.size(); i++) {
                        if (loopstation->elements[i]->recbut->value) {
                            loopstation->elements[i]->add_param_automationentry(lay->shiftx);
                        }
                    }
                    if (mainprogram->doubleleftmouse || mainprogram->leftmouse || mainprogram->rightmouse) {
                        lay->straightx = false;
                        lay->straighty = false;
                        lay->transforming = 0;
                        mainprogram->transforming = false;
                    }
                    if (lay->type == ELEM_IMAGE || lay->type == ELEM_LIVE) {
                        std::lock_guard<std::mutex> lock(lay->decresult_mutex);
                        lay->decresult->newdata = true;
                    }
                    lay->set_clones();
                }
            }
        }



        // handle scenes
        render_text("A", red, mainmix->decknamebox[0]->vtxcoords->x1 + 0.01f, mainmix->decknamebox[0]->vtxcoords->y1 + 0.025f, 0.0006f, 0.001f);
        render_text("B", red, mainmix->decknamebox[1]->vtxcoords->x1 + 0.01f, mainmix->decknamebox[1]->vtxcoords->y1 + 0.025f, 0.0006f, 0.001f);
		if (!mainprogram->prevmodus) {
            handle_scenes(mainmix->scenes[0][mainmix->currscene[0]]);
            handle_scenes(mainmix->scenes[1][mainmix->currscene[1]]);
        }
	    else
	    {
	        if (mainprogram->swapdeckbox->in())
	        {
	            draw_box(white, lightblue, mainprogram->swapdeckbox, -1);
	            if (mainprogram->leftmouse)
	            {
	                for (int m = 0; m < 2; m++)
	                {
	                    for (auto lay : mainmix->layers[m])
	                    {
	                        lay->deck = !lay->deck;
	                        swap_deck(lay);
	                    }
	                }
	                auto lrs0 = mainmix->layers[0];
	                mainmix->layers[0] = mainmix->layers[1];
	                mainmix->layers[1] = lrs0;
	                mainprogram->leftmouse = false;
	            }
	        }
	        else
	        {
	            draw_box(mainprogram->swapdeckbox, -1);
	        }
	        float transpcol[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	        register_triangle_draw(transpcol, white, mainprogram->swapdeckbox->vtxcoords->x1 + 0.003f,
                          mainprogram->swapdeckbox->vtxcoords->y1 + 0.0624f - 0.042f, 0.016f,
                          0.031f, LEFT, CLOSED);
	        register_triangle_draw(transpcol, white, mainprogram->swapdeckbox->vtxcoords->x1 + 0.025f,
                          mainprogram->swapdeckbox->vtxcoords->y1 + 0.0624f - 0.042f, 0.016f,
                          0.031f, RIGHT, CLOSED);
	    }

	    // allow going up a level in the mask hierarchy
	    for (int m = 0; m <2; m++)
	    {
	        if (mainmix->editedmask[!mainprogram->prevmodus][m]) {
	            render_text("Mask edit", white, -1.0f + m, 1.0f - 4.2f * mainprogram->numh, 0.00045f, 0.001f, 0, 1);
	            // right beneath and touching the EM box of the first layer of this deck (same x and width)
		            const float emw = 0.0375f;
		            const float emx1 = -1.0f + mainprogram->numw + m * (1.0f - 0.2f) - emw;
		            const float emy1 = 1.0f - mainprogram->layh * 1.5f - 0.425f;
		            mainprogram->masksback[m]->vtxcoords->x1 = emx1;
		            mainprogram->masksback[m]->vtxcoords->w = emw;
		            mainprogram->masksback[m]->vtxcoords->y1 = emy1 - mainprogram->masksback[m]->vtxcoords->h;
		            mainprogram->masksback[m]->upvtxtoscr();
		            draw_box(mainprogram->masksback[m], -1);
	            if (mainprogram->masksback[m]->in())
	            {
	                draw_box(white, lightblue, mainprogram->masksback[m], -1);
	                if (mainprogram->leftmouse)
	                {
	                    mainmix->currlay[!mainprogram->prevmodus] = mainmix->editedmask[!mainprogram->prevmodus][m]->parentlayer;
	                    mainmix->currlays[!mainprogram->prevmodus] = {mainmix->currlay[!mainprogram->prevmodus]};
	                    if (mainmix->editedmask[!mainprogram->prevmodus][m] == mainmix->editedmask[!mainprogram->prevmodus][m]->parentlayer)
	                    {
	                        mainmix->editedmask[!mainprogram->prevmodus][m] = nullptr;
	                        mainmix->editedmaskeff[!mainprogram->prevmodus][m] = nullptr;
	                    }
	                    else
	                    {
	                        mainmix->editedmaskeff[!mainprogram->prevmodus][m] = mainmix->editedmask[!mainprogram->prevmodus][m]->parenteffect;
	                        mainmix->editedmask[!mainprogram->prevmodus][m] = mainmix->editedmask[!mainprogram->prevmodus][m]->parentlayer;
	                        mainprogram->leftmouse = false;
	                    }
	                }
	            }
	            register_triangle_draw(white, white, mainprogram->masksback[m]->vtxcoords->x1 + 0.0117f,
                              mainprogram->masksback[m]->vtxcoords->y1 + 0.0624f - 0.045f, 0.016f,
                              0.0312f, LEFT, CLOSED);
	        }
	    }

	    if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            // draw and handle overall genmidi button
            mainmix->handle_genmidibuttons();
        }


		//draw and handle global deck speed sliders (they lie under the timecode table)
	    for (int m = 0; m < 2 && !mainprogram->timecodeview; m++)
	    {
	        if (mainmix->editedmaskeff[!mainprogram->prevmodus][m])
	        {
	            par = mainmix->editedmaskeff[!mainprogram->prevmodus][m]->deckspeed[!mainprogram->prevmodus][m];
	            par->handle();
	        }
	        else if (mainmix->editedmask[!mainprogram->prevmodus][m])
	        {
	            par = mainmix->editedmask[!mainprogram->prevmodus][m]->deckspeed[!mainprogram->prevmodus][m];
	            par->handle();
	        }
	        else
	        {
	            par = mainmix->deckspeed[!mainprogram->prevmodus][m];
	            par->handle();
	        }
	    }

        // do replace of layer after record
        if (mainmix->recswitch[0]) {
            mainmix->recswitch[0] = false;
            if (mainmix->recrep) {
                // replace recorded layer by recorded video
                mainmix->reclay->speed->value = 1.0f;
                int bukebv = mainmix->reclay->keepeffbut->value;
                mainmix->reclay->keepeffbut->value = 0;
                int bukmbv = mainmix->reclay->keepmaskbut->value;
                mainmix->reclay->keepmaskbut->value = 0;
                mainmix->reclay = mainmix->reclay->open_video(0.0f, mainmix->reclay->filename, true, false);
                mainmix->reclay->keepeffbut->value = bukebv;
                mainmix->reclay->keepmaskbut->value = bukmbv;
                mainmix->reclay->type = ELEM_FILE;
                mainmix->reclay->shiftx->value = 0.0f;
                mainmix->reclay->shifty->value = 0.0f;
                mainmix->reclay->scale->value = 1.0f;
                if (mainmix->reclay->revbut->value) {
                    mainmix->reclay->playbut->value = true;
                    mainmix->reclay->revbut->value = false;
                }
                if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->reclay->deck]) {
                    mainmix->reclay->speed->value /= mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->reclay->deck]->deckspeed[!mainprogram->prevmodus][mainmix->reclay->deck]->value;
                }
                else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->reclay->deck]) {
                    mainmix->reclay->speed->value /= mainmix->editedmask[!mainprogram->prevmodus][mainmix->reclay->deck]->deckspeed[!mainprogram->prevmodus][mainmix->reclay->deck]->value;
                }
                else {
                    mainmix->reclay->speed->value /= mainmix->deckspeed[!mainprogram->prevmodus][mainmix->reclay->deck]->value;
                }
                mainmix->recrep = false;
            }
        }
        
		//draw and handle recbuts
	    {
	        BoxRoundness round(mainprogram->paramroundness);
            mainprogram->handle_button(mainmix->recbutQ, 1, 0);
	    }
	    if (mainmix->recbutQ->toggled()) {
            if (!mainmix->recording[1]) {
                // start recording
                mainmix->reccodec = "hap";
                mainmix->reckind = 1;
                mainmix->start_recording();
             }
            else {
                mainmix->recording[1] = false;
            }
            mainprogram->recundo = false;
        }
        // draw and handle lastly recorded video snippets
        if (mainmix->recswitch[1]) {
            mainmix->recswitch[1] = false;
            mainmix->recQthumbshow = copy_tex(mainmix->recQthumb);
        }

        if (mainmix->recQthumbshow != -1) {
            int sw, sh;
            gl_get_tex_size(mainmix->recQthumbshow, &sw, &sh);
            Boxx box;
            box.vtxcoords->x1 = 0.15f + 0.0465f;
            box.vtxcoords->y1 = -1.0f + mainprogram->monh * 2.0f;
            box.vtxcoords->w = 0.040f * ((float)sw / (float)sh);
            box.vtxcoords->h = 0.075f;
            box.upvtxtoscr();
            draw_box(&box, mainmix->recQthumbshow);
            if (box.in() && mainprogram->leftmousedown) {
                mainprogram->leftmousedown = false;
                mainprogram->draggingrec = true;
                mainprogram->dragbinel = new BinElement;
                mainprogram->dragbinel->tex = mainmix->recQthumbshow;
                mainprogram->dragbinel->path = mainmix->recpath[1];
                mainprogram->dragbinel->name = remove_extension(basename(mainmix->recpath[1]));
                mainprogram->dragbinel->relpath = safe_relative(mainmix->recpath[1], mainprogram->project->binsdir);
                mainprogram->dragbinel->type = ELEM_FILE;
                for (int m = 0; m < 2; m++)
                {
                    for (int b = 0; b < 4; b++)
                    {
                        mainprogram->shelves[m][b]->prevnum = -1;
                    }
                }
            }
        }



		mainprogram->layerstack_scrollbar_handle();



        //handle dragging into layerstack
		if (mainprogram->dragbinel && !mainmix->moving) {
			if (mainprogram->dragbinel->type != ELEM_DECK && mainprogram->dragbinel->type != ELEM_MIX) {
				if (mainprogram->prevmodus) {
                    if (mainmix->editedmaskeff[0][0]) {
                        drag_into_layerstack(mainmix->editedmaskeff[0][0]->masks, 0);
                    }
                    else if (mainmix->editedmask[0][0]) {
                        drag_into_layerstack(mainmix->editedmask[0][0]->masks, 0);
                    }
                    else {
                        drag_into_layerstack(mainmix->layers[0], 0);
                    }
                    if (mainmix->editedmaskeff[0][1]) {
                        drag_into_layerstack(mainmix->editedmaskeff[0][1]->masks, 1);
                    }
                    else if (mainmix->editedmask[0][1]) {
                        drag_into_layerstack(mainmix->editedmask[0][1]->masks, 1);
                    }
                    else {
                        drag_into_layerstack(mainmix->layers[1], 1);
                    }
				}
				else {
                    if (mainmix->editedmaskeff[1][0]) {
                        drag_into_layerstack(mainmix->editedmaskeff[1][0]->masks, 0);
                    }
                    else if (mainmix->editedmask[1][0]) {
                        drag_into_layerstack(mainmix->editedmask[1][0]->masks, 0);
                    }
                    else {
                        drag_into_layerstack(mainmix->layers[2], 0);
                    }
                    if (mainmix->editedmaskeff[1][1]) {
                        drag_into_layerstack(mainmix->editedmaskeff[1][1]->masks, 1);
                    }
                    else if (mainmix->editedmask[1][1]) {
                        drag_into_layerstack(mainmix->editedmask[1][1]->masks, 1);
                    }
                    else {
                        drag_into_layerstack(mainmix->layers[3], 1);
                    }
				}
			}
		}


		// draw "layer insert into stack" blue boxes
		if (!mainprogram->menuondisplay && mainprogram->dragbinel) {
		    if (mainprogram->dragbinel->type != ELEM_DECK && mainprogram->dragbinel->type != ELEM_MIX)
		    {
		        mainprogram->frontbatch = true;
		        mainprogram->dragpos = -1;
		        for (int j = 0; j < 2; j++) {
		            bool comp = !mainprogram->prevmodus;
		            std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][j] ? mainmix->editedmask[comp][j]->masks : choose_layers(j);
		            std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][j] ? mainmix->editedmaskeff[comp][j]->masks : lvecpre;
		            for (int i = 0; i < lvec.size(); i++) {
		                Layer* lay = lvec[i];
		                if (lay->pos < mainmix->scenes[j][mainmix->currscene[j]]->scrollpos || lay->pos > mainmix->scenes[j][mainmix->currscene[j]]->scrollpos + 2) continue;
		                Boxx* box = lay->node->vidbox;
		                box->upvtxtoscr();
		                float thick = mainprogram->xvtxtoscr(0.075f);
		                if (box->scrcoords->y1 - box->scrcoords->h < mainprogram->my && mainprogram->my < box->scrcoords->y1) {
		                    if (box->scrcoords->x1 - thick + (i - mainmix->scenes[j][mainmix->currscene[j]]->scrollpos == 0) * thick < mainprogram->mx && mainprogram->mx < box->scrcoords->x1 + thick) {
		                        // this block handles the first boxes, just not the last
		                        mainprogram->leftmousedown = false;
		                        float blue[] = { 0.5, 0.5, 1.0, 1.0 };
		                        mainprogram->dragpos = lay->pos;
		                        // draw broad blue boxes when inserting layers
		                        draw_box(blue, blue, box->vtxcoords->x1 - mainprogram->xscrtovtx(thick) + (i - mainmix->scenes[j][mainmix->currscene[j]]->scrollpos == 0) * mainprogram->xscrtovtx(thick), box->vtxcoords->y1, mainprogram->xscrtovtx(thick * (2.0f - (i - mainmix->scenes[j][mainmix->currscene[j]]->scrollpos == 0))), mainprogram->layh, -1);
		                    }
		                    else if (box->scrcoords->x1 + box->scrcoords->w - thick < mainprogram->mx && mainprogram->mx < box->scrcoords->x1 + box->scrcoords->w) {
		                        mainprogram->leftmousedown = false;
		                        if (lay->pos == lvec.size() - 1 || lay->pos == mainmix->scenes[j][mainmix->currscene[j]]->scrollpos + 2) {
		                            // this block handles the last box
		                            float blue[] = { 0.5, 0.5 , 1.0, 1.0 };
		                            // draw broad blue boxes when inserting layers
		                            mainprogram->dragpos = lvec.size();
		                            draw_box(blue, blue, box->vtxcoords->x1 + box->vtxcoords->w - mainprogram->xscrtovtx(thick), box->vtxcoords->y1, mainprogram->xscrtovtx(thick * (1.0f + (i - mainmix->scenes[j][mainmix->currscene[j]]->scrollpos != 2))), mainprogram->layh, -1);
		                        }
		                    }
		                }
		            }
		        }
		        mainprogram->frontbatch = false;
		    }
		}


        mainmix->vidbox_handle();

		if (!mainprogram->timecodeview) mainmix->outputmonitors_handle();   // (the timecode table covers the monitors)


        mainmix->deckmixdrag_handle();

        // Handle parameter adaptation
        if (mainmix->adaptparam && mainmix->adaptparam->type != ISFLoader::PARAM_COLOR)
        {
            mainmix->handle_adaptparam();
        }
    }



    // handle the layer clips queue
    mainmix->handle_clips();

    // draw and handle loopstation
    if (!mainmix->retargeting) {
        mainprogram->now = std::chrono::high_resolution_clock::now();
        if (mainprogram->prevmodus) {
            loopstation = lp;
            if (!((mainprogram->layerwarp || mainprogram->projmap || mainprogram->mapview) && mainprogram->mixroom)) {
                lp->handle();
            }
            else {
                // (layer warp mode hides the loopstation, but its playback keeps running)
                for (int i = 0; i < lp->elements.size(); i++) {
                    if ((lp->elements[i]->loopbut->value || lp->elements[i]->playbut->value) && !lp->elements[i]->eventlist.empty())
                        lp->elements[i]->set_values();
                }
            }
            for (int i = 0; i < lpc->elements.size(); i++) {
                if (lpc->elements[i]->loopbut->value || lpc->elements[i]->playbut->value)
                    lpc->elements[i]->set_values();
            }
        } else {
            loopstation = lpc;
            if (!((mainprogram->layerwarp || mainprogram->projmap || mainprogram->mapview) && mainprogram->mixroom)) {
                lpc->handle();
            }
            else {
                for (int i = 0; i < lpc->elements.size(); i++) {
                    if ((lpc->elements[i]->loopbut->value || lpc->elements[i]->playbut->value) && !lpc->elements[i]->eventlist.empty())
                        lpc->elements[i]->set_values();
                }
            }
            for (int i = 0; i < lp->elements.size(); i++) {
                if (lp->elements[i]->loopbut->value || lp->elements[i]->playbut->value) lp->elements[i]->set_values();
            }
            for (int i = 0; i < 2; i++) {
                for (int j = 0; j < 4; j++) {
                    if (j == mainmix->currscene[i]) continue;
                    for (auto *elem: mainmix->scenes[i][j]->lpst->elements) {
                        if ((elem->loopbut->value || elem->playbut->value) && !elem->eventlist.empty())
                        {
                            elem->set_values();
                        }
                    }
                }
            }
        }
        if (!((mainprogram->layerwarp || mainprogram->projmap || mainprogram->mapview) && mainprogram->mixroom) && !mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            const bool linkon = mainprogram->linkenabled && mainprogram->linkmanager;
            const bool midion = mainprogram->midiclockin && mainprogram->midiclock;
            {
                // Status of the beat source instead of the beat detection threshold slider (which only applies to the
                // audio): tempo, number of peers (Link), and the beat of the bar that is playing, with the latency
                // slider to its right (the beat threshold slider for the audio).  Always shown.  Clicking the box steps
                // through LINK -> MIDI -> AUDIO, skipping Link and MIDI clock when they are off.
                const int src = mainprogram->effective_beatsource();
                const bool showmidi = src == 1;
                BeatInfo bi = mainprogram->get_beat_info();
                Boxx *sb = mainprogram->beatthres->box;
                const float totalw = sb->vtxcoords->w;  // (the same room as the threshold slider)
                const float latw = 0.12f;
                float sx = sb->vtxcoords->x1, sy = sb->vtxcoords->y1, sw = totalw - latw, sh = sb->vtxcoords->h;
                {
                    BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
                    draw_box(grey, black, sx, sy, sw, sh, -1);
                }
                // (timecode is not a beat source: the box always shows the beat source)
                char linkstr[64];
                if (src == 2) {
                    if (!mainprogram->auinitialized) snprintf(linkstr, sizeof(linkstr), "NO AUDIO INPUT");
                    else if (bi.valid) snprintf(linkstr, sizeof(linkstr), "AUDIO %.1f bpm", bi.bpm);
                    else snprintf(linkstr, sizeof(linkstr), "AUDIO --- bpm");
                }
                else if (showmidi) {
                    if (bi.frommidiclock) snprintf(linkstr, sizeof(linkstr), "MIDI %.1f bpm", bi.bpm);
                    else snprintf(linkstr, sizeof(linkstr), "MIDI --- bpm");
                }
                else {
                    snprintf(linkstr, sizeof(linkstr), "LINK %.1f bpm  %d peer%s", bi.bpm, (int)bi.peers, bi.peers == 1 ? "" : "s");
                }
                render_text(linkstr, white, sx + 0.01f, sy + 0.04f, 0.0004f, 0.00065f);
                {
                    // (the click area, which also carries the tooltip)
                    static Boxx *statusbox = nullptr;
                    if (!statusbox) statusbox = new Boxx;
                    statusbox->vtxcoords->x1 = sx;
                    statusbox->vtxcoords->y1 = sy;
                    statusbox->vtxcoords->w = sw;
                    statusbox->vtxcoords->h = sh;
                    statusbox->upvtxtoscr();
                    statusbox->tooltiptitle = src == 2 ? "Audio beat detection status " :
                                              (showmidi ? "MIDI clock status " : "Ableton Link status ");
                    statusbox->tooltip = src == 2
                        ? "Tempo found by the beat detection of the audio input and the beat of the bar that is playing. "
                        : (showmidi
                            ? "Tempo received as MIDI clock and the beat of the bar that is playing. "
                            : "Tempo and number of peers of the Ableton Link session and the beat of the bar that is playing. ");
                    if (linkon || midion) statusbox->tooltip +="Leftclick to step through the beat sources: Ableton Link, MIDI clock and audio beat detection. ";
                    const bool instatus = statusbox->in();

                    // AUDIO: the detection finds the tempo but not the bar start; this small red box at the right end
                    // sets the beat that is playing now as the first of the bar
                    bool inreset = false;
                    if (src == 1 || (src == 2 && mainprogram->auinitialized)) {
                        static Boxx *resetbox = nullptr;
                        if (!resetbox) resetbox = new Boxx;
                        resetbox->vtxcoords->x1 = sx + sw - 0.035f;
                        resetbox->vtxcoords->y1 = sy + sh - 0.0425f;
                        resetbox->vtxcoords->w = 0.02f;
                        resetbox->vtxcoords->h = 0.03f;
                        resetbox->upvtxtoscr();
                        resetbox->tooltiptitle = "Reset bar phase ";
                        resetbox->tooltip = src == 1
                            ? "Leftclick on the first beat of a bar to set it as the start of the bar (MIDI clock only knows where the bar starts when the sender sends a Start message). The beat nearest to the click is taken, so a click just after the beat still counts. Beat switching and loop beatmatching follow it. "
                            : "Leftclick on the first beat of a bar to set it as the start of the bar (the beat detection finds the tempo, but cannot know where the bar starts). The beat nearest to the click is taken, so a click just after the beat still counts. Beat switching and loop beatmatching follow it. ";
                        inreset = resetbox->in();  // (after the status box, so this tooltip wins)
                        draw_box(white, inreset ? lightblue : red, resetbox->vtxcoords->x1, resetbox->vtxcoords->y1,
                                 resetbox->vtxcoords->w, resetbox->vtxcoords->h, -1);
                    }

                    if (inreset) {
                        if (mainprogram->leftmouse && bi.valid) {
                            // (beatpos is raw - origin + the baseline, see get_beat_info())
                            // The bar starts at the beat nearest to the click, not the next one, so a click that
                            // just misses the beat still picks it.  The synced things jump to where they are with
                            // that bar start: clicked after the beat, a little past their start; clicked before it,
                            // just before their end (they restart when the beat comes).
                            double &origin = (src == 1) ? mainprogram->midibarorigin : mainprogram->audiobarorigin;
                            double raw = bi.beatpos - 1024.0 * 4.0 + origin;
                            origin = std::round(raw);
                            mainprogram->beatsyncreset = true;
                        }
                        if (mainprogram->leftmouse) mainprogram->leftmouse = false;
                    }
                    else if (instatus && mainprogram->leftmouse) {
                        // next available source (Link and MIDI clock need to be on, the audio needs an input device)
                        const bool avail[3] = {linkon, midion, (bool)mainprogram->auinitialized};
                        int next = src;
                        for (int k = 0; k < 3; k++) {
                            next = (next + 1) % 3;
                            if (avail[next]) {
                                mainprogram->beatsource = next;
                                break;
                            }
                        }
                        mainprogram->leftmouse = false;
                    }
                }
                const int nbeats = 4;  // (the Link quantum)
                int curbeat = bi.valid ? std::min(nbeats - 1, (int)(bi.barphase * nbeats)) : -1;
                float segw = (sw - 0.02f) / (float)nbeats;
                for (int b = 0; b < nbeats; b++) {
                    draw_box(white, b == curbeat ? green : grey, sx + 0.01f + b * segw, sy + 0.008f, segw * 0.85f, 0.014f, -1);
                }
                if (src == 2) {
                    // the beat threshold slider in the room of the latency slider (moved and narrowed for the
                    // handle() only, then put back: the box is also the full width slider when no status box shows)
                    const float bux1 = sb->vtxcoords->x1;
                    const float buw = sb->vtxcoords->w;
                    sb->vtxcoords->x1 = sx + sw;
                    sb->vtxcoords->w = latw;
                    sb->upvtxtoscr();
                    {
                        BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
                        mainprogram->beatthres->handle();
                    }
                    sb->vtxcoords->x1 = bux1;
                    sb->vtxcoords->w = buw;
                    sb->upvtxtoscr();
                }
                else {
                    // latency slider: the Link or MIDI clock beat is looked ahead (+) or behind (-) by this many milliseconds
                    Param *lat = mainprogram->linklatency;
                    lat->box->vtxcoords->x1 = sx + sw;
                    lat->box->vtxcoords->y1 = sy;
                    lat->box->vtxcoords->w = latw;
                    lat->box->vtxcoords->h = sh;
                    lat->box->upvtxtoscr();
                    {
                        BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
                        lat->handle();
                    }
                    // the slider is shared: reload its value when it changes over to the other source
                    if (mainprogram->latsrc != (int)showmidi) {
                        lat->value = showmidi ? mainprogram->midiclockoffset : mainprogram->linkoffset;
                        mainprogram->latsrc = (int)showmidi;
                    }
                    if (showmidi) {
                        mainprogram->midiclockoffset = lat->value;
                        mainprogram->midiclock->set_offset_ms(lat->value);
                    }
                    else {
                        mainprogram->linkoffset = lat->value;
                        mainprogram->linkmanager->set_offset_ms(lat->value);
                    }
                }
            }
        }
    }


    // layer warp canvas
    if (mainprogram->layerwarp && mainprogram->mixroom && !mainmix->retargeting) {
        layerwarp_ui();
    }

    // projection mapping: the UI (mapping mode only), and every frame the beamer steering + beamer image
    if (mainprogram->projmap && mainprogram->mixroom && !mainmix->retargeting) {
        projmap_ui();
    }
    projmap_tick();

    // the Mapping view (layers / mix monitors on stored beamer masks): the UI (mapping view only), and every frame the projection
    if (mainprogram->mapview && mainprogram->mixroom && !mainmix->retargeting) {
        maskmap_ui();
    }
    maskmap_tick();

    // the timecode table (live modus only): covers the monitors and their buttons, drawn on top of them
    // (leaving the mixroom, entering retargeting or switching to preview modus closes it, but it opens again on return)
    if (mainprogram->timecodeview) {
        if (mainprogram->prevmodus || !mainprogram->mixroom || mainmix->retargeting) {
            timecode_view_leave();
            mainprogram->timecoderesume = true;
        }
        else timecode_view_ui();
    }
    else if (mainprogram->timecoderesume) {
        // (waits while preview modus is on)
        if (!mainprogram->prevmodus && mainprogram->mixroom && !mainmix->retargeting) {
            if (!mainprogram->layerwarp && !mainprogram->projmap && !mainprogram->mapview) timecode_view_enter();   // (clears timecoderesume)
            else mainprogram->timecoderesume = false;
        }
    }

    mainmix->layerdrag_handle();


    if (mainprogram->rightmouse) {
		if (mainprogram->dragclip) {
			// cancel clipdragging
            mainprogram->dragclip->insert(mainprogram->draglay, mainprogram->draglay->clips->begin() + mainprogram->dragpos);
			mainprogram->dragclip = nullptr;
			mainprogram->draglay = nullptr;
			mainprogram->dragpos = -1;
			enddrag();
			mainprogram->rightmouse = false;
		}
	}


	// multi opening of files, handle one per loop
	if (mainprogram->openfileslayers) {
		// load one item from mainprogram->paths into layer and clips, one each loop not to slowdown output stream
		mainprogram->fileslay->open_files_layers();
	}
	if (mainprogram->openfilesqueue) {
		// load one item from mainprogram->paths into layer and clips, one each loop not to slowdown output stream
		mainprogram->fileslay->open_files_queue();
	}

	if (mainprogram->openclipfiles) {
		// load one item from mainprogram->paths into clips, one each loop not to slowdown output stream
		// (open_clipfiles() works on mainprogram->clipfilesclip/clipfileslay, mouseclip is not necessarily set)
		mainprogram->clipfilesclip->open_clipfiles();
	}

    if (mainprogram->openfilesshelf) {
        // load one item from mainprogram->paths into shelf, one each loop not to slowdown output stream
        (mainmix->tempmouseshelf ? mainmix->tempmouseshelf : mainmix->mouseshelf)->open_files_shelf();
    }
    else {
        mainmix->tempmouseshelf = nullptr;
    }

    // prepare deck / mix shelf elements for triggering (parsed file, media probes) in the background
    shelf_cache_service();

    if (mainprogram->openjpegpathsshelf) {
        // load a few shelf thumbnails per shelf each loop, not to slowdown output stream:
        // the banks on screen (currbank) first, the other banks only when those are done
        bool onscreenpending = false;
        for (int m = 0; m < 2; m++)
        {
            Shelf *shelf = mainprogram->shelves[m][mainmix->currbank[m]];
            shelf->open_jpegpaths_shelf();
            if (mainprogram->shelfjpegpaths[shelf]) onscreenpending = true;
        }
        if (!onscreenpending)
        {
            for (int m = 0; m < 2; m++)
            {
                for (int b = 0; b < 4; b++)
                {
                    if (b != mainmix->currbank[m]) mainprogram->shelves[m][b]->open_jpegpaths_shelf();
                }
            }
        }
        // stay active until every shelf is done (shelves finish independently)
        bool pending = false;
        for (int m = 0; m < 2; m++)
        {
            for (int b = 0; b < 4; b++)
            {
                if (mainprogram->shelfjpegpaths[mainprogram->shelves[m][b]]) pending = true;
            }
        }
        mainprogram->openjpegpathsshelf = pending;
    }

    if (binsmain->importbins) {
		// load one item from mainprogram->paths into binslist, one each loop not to slowdown output stream
		binsmain->import_bins();
	}

	// implementation of a basic top menu when the mouse is at the top of the screen
    // exitedtop and pendingexittop cater for linux graphical environments with a top bar
    // On macOS this whole custom top-bar strip (File/Configure/Rooms/Help +
    // the red "x" quit button) is superseded by the native menu bar
    // (MacMenuBar.mm) and the OS's own window/quit controls, so it's disabled
    // there entirely rather than popping up alongside the native one.
#ifndef MACOS
    if (mainprogram->pendingexittop) {
        mainprogram->pendingexittop = false;
        // the mouse left the main window through its top edge: only count it as exiting into the
        // desktop's top bar when it isn't now over another of our own windows (prefwindow, bins window, ...)
        if (SDL_GetMouseFocus() == nullptr) {
            mainprogram->exitedtop = true;
        }
    }
    if (mainprogram->floatpendingexittop) {
        // (the same for the floating window's top bar)
        mainprogram->floatpendingexittop = false;
        if (SDL_GetMouseFocus() == nullptr) mainprogram->floatexitedtop = true;
    }
    if ((mainprogram->my <= 0 || mainprogram->exitedtop) && !mainprogram->transforming) {
	    if (!mainprogram->prefon && !mainprogram->midipresets && mainprogram->quitting == "") {
            mainprogram->intopmenu = true;
        }
	}
	if (mainprogram->intopmenu) {
        // display and set drop down visualisation values of main topmenu bar
		float lc[] = { 0.0, 0.0, 0.0, 1.0 };
		float ac1[] = { 0.3, 0.3, 0.3, 1.0 };
		float ac2[] = { 0.6, 0.6, 0.6, 1.0 };
		float deepred[] = { 1.0, 0.0, 0.0, 1.0 };
		mainprogram->frontbatch = true;
		draw_box(lc, ac1, -1.0f, 1.0f - 0.075f, 0.156f, 0.075f, -1);
		draw_box(lc, ac1, -1.0f + 0.156f, 1.0f - 0.075f, 0.156f, 0.075f, -1);
		// the room boxes are wider with a secondary screen (PRIMARY ROOM / SECONDARY ROOM); HELP follows them
		const bool twoscreens = mainprogram->has_secondary();
		const float roomw = 0.2f;
		const float helpx = 0.312f + roomw * (twoscreens ? 2.0f : 1.0f);
		draw_box(lc, ac1, -1.0f + 0.312f, 1.0f - 0.075f, roomw, 0.075f, -1);
		if (twoscreens) draw_box(lc, ac1, -1.0f + 0.312f + roomw, 1.0f - 0.075f, roomw, 0.075f, -1);
		draw_box(lc, ac1, -1.0f + helpx, 1.0f - 0.075f, 0.156f, 0.075f, -1);
		draw_box(lc, ac2, -1.0f + helpx + 0.156f, 1.0f - 0.075f, 2.0f - helpx - 0.156f, 0.075f, -1);
		draw_box(nullptr, deepred, 1.0f - 0.05f, 1.0f - 0.075f, 0.05f, 0.075f, -1);
		render_text("x", white, 0.966f, 1.019f - 0.075f, 0.0012f, 0.002f);
		render_text("FILE", white, -1.0f + 0.0117f, 1.0f - 0.075f + 0.0225f, 0.00045f, 0.00075f);
		render_text("CONFIGURE", white, -1.0f + 0.156f + 0.0117f, 1.0f - 0.075f + 0.0225f, 0.00045f, 0.00075f);
		render_text("PRIMARY ROOM", white, -1.0f + 0.312f + 0.0117f, 1.0f - 0.075f + 0.0225f, 0.00045f, 0.00075f);
		if (twoscreens) render_text("SECONDARY ROOM", white, -1.0f + 0.312f + roomw + 0.0117f, 1.0f - 0.075f + 0.0225f, 0.00045f, 0.00075f);
		render_text("HELP", white, -1.0f + helpx + 0.0117f, 1.0f - 0.075f + 0.0225f, 0.00045f, 0.00075f);
        mainprogram->frontbatch = false;
        // (a bar menu that was open in the floating window gives way to this one)
        if ((mainprogram->leftmouse || mainprogram->lmover) && mainprogram->my <= mainprogram->yvtxtoscr(0.075f)) {
            mainprogram->topmenufloat = false;
        }
        if (mainprogram->my > mainprogram->yvtxtoscr(0.075f)) {
            if (!mainprogram->exitedtop && mainprogram->filemenu->state != 2 && mainprogram->editmenu->state != 2 && mainprogram->roommenu->state != 2 && mainprogram->room2menu->state != 2 && mainprogram->helpmenu->state != 2) {
                mainprogram->intopmenu = false;
            }
        }
		else if (mainprogram->mx < mainprogram->xvtxtoscr(0.156f)) {
			if (mainprogram->leftmouse || mainprogram->lmover) {
				mainprogram->filemenu->menux = 0;
				mainprogram->filemenu->menuy = mainprogram->yvtxtoscr(0.075f);
                mainprogram->filenewmenu->menux = 0;
                mainprogram->filenewmenu->menuy = mainprogram->yvtxtoscr(0.075f);
                mainprogram->fileopenmenu->menux = 0;
                mainprogram->fileopenmenu->menuy = mainprogram->yvtxtoscr(0.075f);
                mainprogram->filesavemenu->menux = 0;
                mainprogram->filesavemenu->menuy = mainprogram->yvtxtoscr(0.075f);
				mainprogram->laylistmenu1->menux = 0;
				mainprogram->laylistmenu1->menuy = mainprogram->yvtxtoscr(0.075f);
				mainprogram->laylistmenu2->menux = 0;
				mainprogram->laylistmenu2->menuy = mainprogram->yvtxtoscr(0.075f);
                mainprogram->editmenu->state = 3;
                mainprogram->filemenu->state = 2;
		        mainprogram->roommenu->state = 3;
		        mainprogram->room2menu->state = 3;
		        mainprogram->helpmenu->state = 3;
			}
		}
		else if (mainprogram->mx < mainprogram->xvtxtoscr(0.312f)) {
		    if (mainprogram->leftmouse || mainprogram->lmover) {
		        mainprogram->editmenu->menux = mainprogram->xvtxtoscr(0.156f);
		        mainprogram->editmenu->menuy = mainprogram->yvtxtoscr(0.075f);
		        mainprogram->filemenu->state = 3;
		        mainprogram->editmenu->state = 2;
		        mainprogram->roommenu->state = 3;
		        mainprogram->room2menu->state = 3;
		        mainprogram->helpmenu->state = 3;
		    }
		}
		else if (mainprogram->mx < mainprogram->xvtxtoscr(0.312f + roomw)) {
		    if (mainprogram->leftmouse || mainprogram->lmover) {
		        mainprogram->roommenu->menux = mainprogram->xvtxtoscr(0.312f);
		        mainprogram->roommenu->menuy = mainprogram->yvtxtoscr(0.075f);
		        mainprogram->filemenu->state = 3;
		        mainprogram->editmenu->state = 3;
		        mainprogram->roommenu->state = 2;
		        mainprogram->room2menu->state = 3;
		        mainprogram->helpmenu->state = 3;
		    }
		}
		else if (twoscreens && mainprogram->mx < mainprogram->xvtxtoscr(0.312f + roomw * 2.0f)) {
		    if (mainprogram->leftmouse || mainprogram->lmover) {
		        mainprogram->room2menu->menux = mainprogram->xvtxtoscr(0.312f + roomw);
		        mainprogram->room2menu->menuy = mainprogram->yvtxtoscr(0.075f);
		        mainprogram->filemenu->state = 3;
		        mainprogram->editmenu->state = 3;
		        mainprogram->roommenu->state = 3;
		        mainprogram->room2menu->state = 2;
		        mainprogram->helpmenu->state = 3;
		    }
		}
		else if (mainprogram->mx < mainprogram->xvtxtoscr(helpx + 0.156f)) {
		    if (mainprogram->leftmouse || mainprogram->lmover) {
		        mainprogram->helpmenu->menux = mainprogram->xvtxtoscr(helpx);
		        mainprogram->helpmenu->menuy = mainprogram->yvtxtoscr(0.075f);
		        mainprogram->filemenu->state = 3;
		        mainprogram->editmenu->state = 3;
		        mainprogram->roommenu->state = 3;
		        mainprogram->room2menu->state = 3;
		        mainprogram->helpmenu->state = 2;
		    }
		}
		else if (mainprogram->mx > glob->w - mainprogram->xvtxtoscr(0.05f)) {
			if (mainprogram->leftmouse || mainprogram->lmover || mainprogram->orderleftmouse) {
				mainprogram->quitting = "closed window";
			}
		}
	}
#endif // !MACOS

	if (mainmix->learn && !mainprogram->prefon && !mainprogram->midipresets) {
        //displaying "MIDI learn active" message box
        mainprogram->frontbatch = true;
		draw_box(red, blue, -0.3f, -0.0f, 0.6f, 0.3f, -1);
        render_text("Awaiting MIDI input.", white, -0.1f, 0.2f, 0.001f, 0.0016f);
        render_text("Rightclick cancels.", white, -0.1f, 0.06f, 0.001f, 0.0016f);
        mainprogram->frontbatch = false;
#ifndef MACOS
		// allow exiting with x icon during MIDI learn (superseded on macOS
		// by the native menu bar's Quit item / Cmd+Q, see above).
		draw_box(nullptr, deepred, 1.0f - 0.05f, 1.0f - 0.075f, 0.05f, 0.075f, -1);
		render_text("x", white, 0.966f, 1.019f - 0.075f, 0.0012f, 0.002f);
		if (mainprogram->eXit) {
			if (mainprogram->leftmouse) {
				mainprogram->quitting = "closed window";
			}
		}
#endif // !MACOS
	}

	if ((mainprogram->lmover || mainprogram->doubleleftmouse) && mainprogram->dragbinel && mainprogram->layerdragmenu->state != 2) {
		enddrag();
	}

	if (!mainprogram->prefon && !mainprogram->midipresets && mainprogram->tooltipbox && mainprogram->quitting == "") {
		if (mainprogram->tooltipbox->tooltip != "") mainprogram->tooltips_handle(0);
	}



    // Menu block

    mainprogram->frontbatch = true;

    mainprogram->handle_clipmenu();

    mainprogram->handle_mixenginemenu();

    mainprogram->handle_globeffectmenu();

    // (the floating window handles the menu it opened itself: the mouse position it was opened with is that window's)
    if (!(mainprogram->layerdragmenu->state == 2 && mainprogram->layerdragmenufloat)) mainprogram->handle_layerdragmenu();

    mainprogram->handle_parammenu1();

    mainprogram->handle_parammenu2();

    mainprogram->handle_parammenu1b();

    mainprogram->handle_parammenu2b();

    mainprogram->handle_parammenu3();

    mainprogram->handle_parammenu4();

    mainprogram->handle_parammenu5();

    mainprogram->handle_parammenu6();

    mainprogram->handle_loopmenu();

    mainprogram->handle_genmidimenu();

    mainprogram->handle_monitormenu();

    mainprogram->handle_wipemenu();

    mainprogram->handle_transmenu();

    mainprogram->handle_laymenu1();

    mainprogram->handle_newlaymenu();

    mainprogram->handle_mainmenu();

    mainprogram->handle_shelfmenu();

    mainprogram->handle_filemenu();

    mainprogram->handle_editmenu();

    mainprogram->handle_roommenu();

    mainprogram->handle_room2menu();

    mainprogram->handle_helpmenu();

    // the screens or their rooms changed (menus), or the first frame: the windows follow
    // (not from a frame pumped during native menu tracking: the run loop is in its tracking mode then, in which the fullscreen
    // transitions of the main window never finish, and every SDL call that waits for one times out - 2.5 s each.  The next
    // normal frame does it.)
    if ((mainprogram->layoutdirty && !g_suppressFrameDelay) || !mainprogram->screenprefsapplied) mainprogram->apply_screen_layout();

    mainprogram->handle_lpstmenu();

    mainprogram->handle_beatmenu();

    mainprogram->handle_sourcemenu();

    mainprogram->handle_mixmodemenu();

    if (mainprogram->optionmenu) {
        mainprogram->handle_optionmenu();
    }

    //mainprogram->mainbox->in();  // trigger main menu tooltip
    mainprogram->frontbatch = false;

    if (mainprogram->menuactivation == true) {
        // main menu triggered
        mainprogram->mainmenu->state = 2;
        mainprogram->menuactivation = false;
    }


    /*for (Bin *bin : binsmain->bins) {
        // every loop iteration, save one bin element jpeg if there are any unsaved ones
        bool brk = false;
        for (int i = 0; i < 12; i++) {
            for (int j = 0; j < 12; j++) {
                if (bin->elements[i * 12 + j]->name != "") {
                    if (!exists(bin->elements[i * 12 + j]->jpegpath)) {
                        bin->elements[i * 12 + j]->jpegpath = find_unused_filename(bin->name,
                                                                                   mainprogram->temppath,
                                                                                   ".jpg");
                        save_thumb(bin->elements[i * 12 + j]->jpegpath,
                                   bin->elements[i * 12 + j]->tex);
                    }
                    brk = true;
                    break;
                }
            }
            if (brk) break;
        }
        if (brk) break;
    }*/


    // saving bin jpegs in background
    binsmain->save_binjpegs();


    //autosave
    if (mainmix->retargeting) mainprogram->astimestamp = (int) mainmix->time;  // postpone autosave
    if (mainprogram->autosave && (mainmix->time > mainprogram->astimestamp + mainprogram->asminutes * 60)) {
        mainprogram->project->autosave();
	}


    // sync with output views
    for (int i = 0; i < mainprogram->outputentries.size(); i++) {
        EWindow *win = mainprogram->outputentries[i]->win;

        // Copy render data for thread-safe access in output_video()
        if (win->mixid == 4) {
            win->renderData.tex = layerwarp_tex(win->lay, win->lay->fbotex);
            win->renderData.useWipe = false;
        }
        else if (win->mixid == 5) {
            // projection mapping beamer image
            win->renderData.tex = projmap_beam_tex();
            win->renderData.useWipe = false;
        }
        else if (win->mixid == 6) {
            // Mapping view: layers / mix monitors on stored beamer masks
            win->renderData.tex = maskmap_beam_tex(win);
            win->renderData.useWipe = false;
        }
        else if (win->mixid == 3) {
            win->renderData.tex = ((MixNode*)(mainprogram->nodesmain->mixnodes[1][2]))->mixtex;
            if (mainmix->wipe[1] > -1) {
                win->renderData.useWipe = true;
                win->renderData.cf = mainmix->crossfadecomp->value;
                win->renderData.tex1 = ((MixNode*)(mainprogram->nodesmain->mixnodes[1][0]))->mixtex;
                win->renderData.tex2 = ((MixNode*)(mainprogram->nodesmain->mixnodes[1][1]))->mixtex;
                win->renderData.wipeKind = mainmix->wipe[1];
                win->renderData.wipeDir = mainmix->wipedir[1];
                win->renderData.wipeX = mainmix->wipex[1]->value;
                win->renderData.wipeY = mainmix->wipey[1]->value;
            } else {
                win->renderData.useWipe = false;
            }
        }
        else if (win->mixid == 2) {
            win->renderData.tex = ((MixNode*)(mainprogram->nodesmain->mixnodes[0][2]))->mixtex;
            if (mainmix->wipe[0] > -1) {
                win->renderData.useWipe = true;
                win->renderData.cf = mainmix->crossfade->value;
                win->renderData.tex1 = ((MixNode*)(mainprogram->nodesmain->mixnodes[0][0]))->mixtex;
                win->renderData.tex2 = ((MixNode*)(mainprogram->nodesmain->mixnodes[0][1]))->mixtex;
                win->renderData.wipeKind = mainmix->wipe[0];
                win->renderData.wipeDir = mainmix->wipedir[0];
                win->renderData.wipeX = mainmix->wipex[0]->value;
                win->renderData.wipeY = mainmix->wipey[0]->value;
            } else {
                win->renderData.useWipe = false;
            }
        }
        else {
            if (mainprogram->prevmodus) {
                win->renderData.tex = ((MixNode*)(mainprogram->nodesmain->mixnodes[0][win->mixid]))->mixtex;
            }
            else {
                win->renderData.tex = ((MixNode*)(mainprogram->nodesmain->mixnodes[1][win->mixid]))->mixtex;
            }
            win->renderData.useWipe = false;
        }

        // calibration LUT of the display this window is on
        win->renderData.lut = mainprogram->output_lut(mainprogram->outputentries[i]->screen);

        // timecode latency calibration: the outputs flash instead of showing the mix
        if (GLuint caltex = timecode_calibration_tex()) {
            win->renderData.tex = caltex;
            win->renderData.useWipe = false;
        }

        win->syncnow = true;
        while (win->syncnow) {
            win->sync.notify_all();
        }
        std::unique_lock<std::mutex> lock(win->syncendmutex);
        win->syncend.wait(lock, [&]{return win->syncendnow;});
        win->syncendnow = false;
        lock.unlock();
    }

    // sync with bins window
#ifdef MACOS
    // (its frame runs here, on the main thread: see binwin_frame() in program.cpp)
    if (binsmain->floatingsync) {
        mainprogram->run_float_inline();
    }
    if (false) {
#else
    if (binsmain->floatingsync) {
#endif
        // what the main thread queued so far (uniform values the floating window's thread relies on) must be executed first
        glFlush();
        const auto floatsync0 = std::chrono::steady_clock::now();
        {
            std::unique_lock<std::mutex> lock2(binsmain->syncmutex);
            binsmain->syncnow = true;
        }
        binsmain->sync.notify_all();
        std::unique_lock<std::mutex> lock(binsmain->syncendmutex);
        // (also ends when the thread left its loop meanwhile, e.g. right after CLOSE: nobody would signal then)
        while (!binsmain->syncend.wait_for(lock, std::chrono::seconds(2), [&]{return binsmain->syncendnow || !binsmain->floatingsync;})) {
            printf("[floating window] main thread still waiting for it: room %d, stage %d (1 = waiting for sync, 2 = room, 3 = queued elements, 4 = glFinish, 5 = swap)\n",
                   binsmain->floatroom, (int)binsmain->floatstage);
            fflush(stdout);
        }
        binsmain->syncendnow = false;
        {
            std::unique_lock<std::mutex> lock3(binsmain->syncmutex);
            if (!binsmain->floatingsync) binsmain->syncnow = false;
        }
        lock.unlock();
        {
            // diagnostics for the flashing main window: a slow frame of the floating window shows up in the console
            const int ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - floatsync0).count();
            if (ms > 30) printf("[floating window] its frame took %d ms (room %d)\n", ms, binsmain->floatroom);
        }

        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    }


    if (mainprogram->lmover || mainprogram->binlmover) {
        // left mouse outside menu cancels all menus
        mainprogram->menuondisplay = false;
        if (mainprogram->binselmenu->state > 1) {
            // reset selection of bin elements to false when nothing chosen
            for (int i = 0; i < 12; i++) {
                for (int j = 0; j < 12; j++) {
                    binsmain->currbin->elements[i * 12 + j]->select = false;
                }
            }
        }
        // (a click on the top bar sets the states of FILE, CONFIGURE and the room menus: one 2, the others 3)
        const bool topbarclick = mainprogram->filemenu->state >= 2 && mainprogram->editmenu->state >= 2 && mainprogram->roommenu->state >= 2 && mainprogram->room2menu->state >= 2;
        for (int i = 0; i < mainprogram->menulist.size(); i++) {
            if (topbarclick && (mainprogram->menulist[i] == mainprogram->filemenu || mainprogram->menulist[i] == mainprogram->editmenu ||
                                mainprogram->menulist[i] == mainprogram->roommenu || mainprogram->menulist[i] == mainprogram->room2menu)) {
                continue;
            }
            mainprogram->menulist[i]->state = 0;
            mainprogram->menulist[i]->currsub = -1;  // Reset all submenu states
            mainprogram->menulist[i]->splitColumnsOnLeft = -1;  // Reset split positioning
            mainprogram->menulist[i]->splitScrollOffset = 0;  // Reset scroll
            mainprogram->menulist[i]->splitNeedsScrolling = false;  // Reset scrolling flag
        }
        if (topbarclick) {
            // the one that was clicked stays (state 2), the others of the bar (state 3) are closed
            Menu *bar[4] = {mainprogram->filemenu, mainprogram->editmenu, mainprogram->roommenu, mainprogram->room2menu};
            bool oneopen = false;
            for (Menu *m : bar) if (m->state == 2) oneopen = true;
            if (oneopen) {
                for (Menu *m : bar) {
                    if (m->state != 3) continue;
                    m->state = 0;
                    m->currsub = -1;  // Reset all submenu states
                    m->splitColumnsOnLeft = -1;  // Reset split positioning
                    m->splitScrollOffset = 0;  // Reset scroll
                    m->splitNeedsScrolling = false;  // Reset scrolling flag
                }
            }
        }
        mainprogram->prevmenuchoices.clear();  // Clear submenu tracking
        binsmain->menuactbinel = nullptr;
        if (mainprogram->layerdragshelfelem) {
            mainprogram->add_to_texpool(mainprogram->layerdragshelfelem->tex);
            mainprogram->layerdragshelfelem->tex = mainprogram->layerdragshelfelem->oldtex;
            mainprogram->layerdragshelfelem->oldtex = (GLuint)-1;
            if (mainprogram->layerdragshelf) {
                mainprogram->layerdragshelf->prevnum = -1;
                mainprogram->layerdragshelf = nullptr;
            }
            mainprogram->layerdragshelfelem = nullptr;
        }
        enddrag();
        //mainprogram->recundo = false;
    }

    // a ComfyUI of the user's own that an AI module install/launch refused (too old, no python env)
    if (mainprogram->infostr == "") {
        std::string comfyRejection = ComfyUILocation::takeRejection();
        if (!comfyRejection.empty()) mainprogram->infostr = comfyRejection;
    }
    if (mainprogram->infostr != "") {
        // showing an info dialog
        mainprogram->directmode = true;
        SDL_ShowWindow(mainprogram->requesterwindow);
        SDL_RaiseWindow(mainprogram->requesterwindow);
        SDL_GL_MakeCurrent(mainprogram->requesterwindow, glc);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        // trueH, not h: requesterwindow is a separate, full-size SDL window,
        // not shrunk for the webcam margin like mainwindow's own canvas is.
        mainprogram->set_dialog_viewport(mainprogram->requesterwindow);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

        mainprogram->show_info();

        SDL_GL_SwapWindow(mainprogram->requesterwindow);
        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        mainprogram->directmode = false;
    }

    bool prret = false;
	GLuint tex, fbo;
	if (mainprogram->quitting != "") {
        // exiting the program
	    printf("%s\n", mainprogram->quitting.c_str());
		mainprogram->directmode = true;
        SDL_ShowWindow(mainprogram->requesterwindow);
        SDL_RaiseWindow(mainprogram->requesterwindow);
		SDL_GL_MakeCurrent(mainprogram->requesterwindow, glc);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
		// trueH, not h: requesterwindow is a separate, full-size SDL window,
		// not shrunk for the webcam margin like mainwindow's own canvas is.
		mainprogram->set_dialog_viewport(mainprogram->requesterwindow);
		glEnable(GL_BLEND);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		int ret = mainprogram->quit_requester();
		if (ret == 1 || ret == 2) {
            mainprogram->shutdown = true;

            mainprogram->project->wait_for_copyover(false);
            while (mainprogram->concatting) {
                Sleep (5);
            }

            // remove unsaved bins
            {
                std::lock_guard<std::recursive_mutex> bins_lock(binsmain->binsmutex);
                std::vector<Bin *> bins = binsmain->bins;
                int correct = 0;
                for (int i = 0; i < bins.size(); i++) {
                    if (ret == 2) {
                        if (bins[i]->oldname != "") {
                            bins[i]->name = bins[i]->oldname;
                        }
                    }
                    if (!bins[i]->saved) {
                        binsmain->bins.erase(binsmain->bins.begin() + i - correct);
                        mainprogram->remove(bins[i]->path);
                        safe_remove_all(mainprogram->project->bubd + bins[i]->name);
                        correct++;
                    }
                }
                binsmain->save_binslist();
                if (binsmain->bins.size() == 0) {
                    mainprogram->remove(mainprogram->project->bubd + "bins.list");
                }
            }

            //remove redundant bin files
            for (std::filesystem::recursive_directory_iterator end_dir_it, it(mainprogram->project->binsdir); it != end_dir_it; ++it) {
                std::string p = it->path().string();
                if (p.rfind(".") != std::string::npos) {
                    if (p.substr(p.rfind(".")) == ".list") continue;
                    if (p.substr(p.rfind(".")) == ".bin") continue;
                }
                if (std::filesystem::is_directory(it->path())) continue;
                if (!mainprogram->project->pathsinbins.contains(pathtoplatform(p))) {
                    mainprogram->remove(p);
                }
            }

            // empty autosave temp dir
            std::filesystem::path path_to_rem(mainprogram->project->autosavedir + "temp");
            // (the temp dir may not exist: the iterator would throw)
            std::error_code tmpec;
            if (std::filesystem::is_directory(path_to_rem, tmpec)) {
                std::filesystem::directory_iterator end_dir_it, it(path_to_rem, tmpec);
                for (; !tmpec && it != end_dir_it; it.increment(tmpec)) {
                    safe_remove_all(it->path());
                }
            }

            //save midi map
			//save_genmidis(mainprogram->docpath + "midiset.gm");
			//empty temp dir
			for (int j = 0; j < 12; j++) {
				for (int i = 0; i < 12; i++) {
					// cancel hap encoding for all elements
					Boxx* box = binsmain->elemboxes[i * 12 + j];
					box->upvtxtoscr();
					BinElement* binel = binsmain->currbin->elements[i * 12 + j];
					binel->encoding = false; // delete the hap file under construction
				}
			}
			while (mainprogram->encthreads) {}

			// close all webcams
			{
				std::lock_guard<std::recursive_mutex> lk(mainprogram->busylayers_mutex);
				for (Layer *lay : mainprogram->busylayers) {
				    avformat_close_input(&lay->video);
				}
			}

            // clean up alla layers
            // pause first to allow all layers to be added to dellays
#ifdef POSIX
            sleep(0.1f);
#endif
#ifdef WINDOWS
            Sleep(100);
#endif
            dellayslock.lock();
            for (Layer* lay : mainprogram->dellays) {
                delete lay;
            }
            mainprogram->dellays.clear();
            dellayslock.unlock();

            for (auto lay : mainmix->masklayersclose) {
                lay->close();
            }

			// close socket communication
			// if server ask other socket to become server else signal all other sockets that we're quitting
            std::vector<SOCKET> connsocketsCopy;
            {
                std::lock_guard<std::mutex> lock(mainprogram->clientmutex);
                connsocketsCopy = mainprogram->connsockets;
            }
            if (!connsocketsCopy.empty()) {
                if (mainprogram->server) {
                    std::string quitframe = Program::net_frame("SERVER_QUITS", "");
                    for (auto sock : connsocketsCopy) {
                        mainprogram->bl_send(sock, quitframe.data(), quitframe.size(), 0);
                    }
                }
            }
            if (mainprogram->sock != (SOCKET)-1) mainprogram->net_close_socket(mainprogram->sock);
            if (mainprogram->clientsock != (SOCKET)-1 && mainprogram->clientsock != mainprogram->sock) {
                mainprogram->net_close_socket(mainprogram->clientsock);
            }

			mainprogram->prefs->save();

			// Close memory-mapped propagation files before deleting temp dir
            if (mainsegmentationroom && mainsegmentationroom->samBackend)
                mainsegmentationroom->samBackend->cleanupSam3Outputs();

            std::filesystem::path path_to_remove(mainprogram->temppath);
			for (std::filesystem::directory_iterator end_dir_it, it(path_to_remove); it != end_dir_it; ++it) {
				std::string name = basename(it->path().string());
				if (name != "EWOCvj2.log" && name != "comfyui_output.log") {
                    safe_remove_all(it->path());
                }
			}

			printf("stopped\n");
            fflush(stdout);

            stopComfyUIServer();

            osc_stop(); mainprogram->stop_audio_thread();
            SDL_Quit();
			exit(0);
		}
		if (ret == 3) {
			mainprogram->quitting = "";
			SDL_HideWindow(mainprogram->requesterwindow);
			SDL_RaiseWindow(mainprogram->mainwindow);
		}
		if (ret == 0) {
			SDL_GL_SwapWindow(mainprogram->requesterwindow);
		}
		SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        mainprogram->directmode = false;
	}



    mainprogram->preferences();

	mainprogram->config_midipresets_init();


    if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
        // leftmouse click outside clip queue cancels clip queue visualisation and deselects multiple selected layers
        bool found = false;
        bool found2 = false;
        for (int i = 0; i < 2; i++) {
            std::vector<Layer*> &lvecpre = mainmix->editedmask[!mainprogram->prevmodus][i] ? mainmix->editedmask[!mainprogram->prevmodus][i]->masks : choose_layers(i);
            std::vector<Layer*> &lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][i] ? mainmix->editedmaskeff[!mainprogram->prevmodus][i]->masks : lvecpre;
            for (int j = 0; j < lvec.size(); j++) {
                if (lvec[j]->clipscritching == 4) {
                    lvec[j]->clipscritching = 0;
                    found2 = true;
                    break;
                }
                if (lvec[j]->queueing) {
                    found = true;
                    break;
                }
            }
        }
        if (!found2 && (!found || (mainprogram->leftmouse && !mainprogram->menuondisplay && !mainprogram->modusbut->box->in()))) {
            set_queueing(false);
        }
    }



    // render code

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();


    if (mainprogram->fullscreen == -1 && !mainmix->retargeting) {
        {
            // draw and handle wormgates (not the ones to the room that is on the other display: see handle_wormgate())
            if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                mainprogram->handle_wormgate(0);
            }
            if (mainprogram->binsroom) {
                mainprogram->handle_wormgate(1);
            }
            if (mainprogram->styleroom) {
                mainprogram->handle_wormgate(2);
            }
            if (mainprogram->genroom) {
                mainprogram->handle_wormgate(3);
            }
            if (mainprogram->segmentationroom) {
                mainprogram->handle_wormgate(4);
            }
            if (mainprogram->dragbinel) {
                if (!mainprogram->wormgate1->box->in() && !mainprogram->wormgate2->box->in() && !mainprogram->wormgate3->box->in() && !mainprogram->wormgate4->box->in() && !mainprogram->wormgate5->box->in()) {
                    mainprogram->inwormgate = false;
                }
            }
        }

        // display the deck monitors and output monitors on the bottom of the screen
        if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) display_mix();
    }

    mainprogram->directmode = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();
    glViewport(0, 0, glob->w, glob->h);

    glEnable(GL_DEPTH_TEST);
    glClearDepth(1.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDepthFunc(GL_LESS);

    static int bs[2048];
    static bool bs_initialized = false;
    if (!bs_initialized) {
        std::iota(bs, bs + mainprogram->maxboxtexes, 0);
        bs_initialized = true;
    }
#ifdef USE_GLES
    glUseProgram(mainprogram->boxShaderProgram);
#else
    mainprogram->uniformCache->setSamplerArray("boxSampler", bs, mainprogram->maxboxtexes);
#endif
#ifdef USE_GLES
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bdcoltex);
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bdtextex);
#else
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
    glBindTexture(GL_TEXTURE_BUFFER, mainprogram->bdcoltex);
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
    glBindTexture(GL_TEXTURE_BUFFER, mainprogram->bdtextex);
#endif
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mainprogram->bdibo);
    glBindVertexArray(mainprogram->bdvao);
    glDisable(GL_BLEND);

#ifndef USE_GLES
    mainprogram->uniformCache->setBool("glbox", true);
#endif
    mainprogram->renderer->render();
    glClear(GL_DEPTH_BUFFER_BIT);
    mainprogram->renderer->text_render();
#ifndef USE_GLES
    mainprogram->uniformCache->setBool("glbox", false);
#endif
#ifdef USE_GLES
    glUseProgram(mainprogram->ShaderProgram);
#endif
    glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    if (mainprogram->dragbinel && mainprogram->mouse_focus() != binsmain->win && mainprogram->layerdragmenu->state != 2) {
        // draw texture of element being dragged
        float boxwidth = 0.3f;
        float nmx = mainprogram->xscrtovtx(mainprogram->mx) + boxwidth / 2.0f;
        float nmy = 2.0 - mainprogram->yscrtovtx(mainprogram->my) - boxwidth / 2.0f;
        mainprogram->frontbatch = true;
        Boxx box;
        box.vtxcoords->x1 = -1.0f - 0.5 * boxwidth + nmx;
        box.vtxcoords->y1 = -1.0f - 0.5 * boxwidth + nmy;
        box.vtxcoords->w = boxwidth;
        box.vtxcoords->h = boxwidth;
        int sw, sh;
        gl_get_tex_size(mainprogram->dragbinel->tex, &sw, &sh);
        draw_box_letterbox_seg(&box, mainprogram->dragbinel->tex, sw, sh);
        mainprogram->frontbatch = false;
    }

    // draw frontbatch: lines, triangles, menus, drag tex - queued earlier
    // this frame (via mainprogram->frontbatch or a circle box) so they draw
    // after, on top of, everything drawn so far, in queue order.
    //
    // Non-circle boxes are the bulk of this queue (a single open menu is
    // dozens of boxes) and used to be drawn one draw_box() call at a time
    // via directmode=true, i.e. through draw_direct() - a synchronous,
    // unbatched GL draw per box. On macOS, where this app's GL sits on top
    // of a Metal translation layer, that means a real Metal command-buffer
    // submit-and-wait per box, every frame. Instead, feed runs of consecutive
    // boxes into the same up-to-16-texture batch arrays the main scene uses
    // just above (already idle - fully flushed) and draw each run together
    // in one pass. Circles can't be represented in that quad format, and
    // lines/triangles are a different primitive family entirely, so all
    // three still draw immediately as encountered - but that means a pending
    // box run has to be flushed *before* one of them draws, or it would
    // wrongly land on screen after (on top of) elements queued behind it.
    // Lines/triangles no longer alloc/free a GPU buffer+VAO per call (see
    // draw_line/draw_triangle) but are otherwise still one draw call each.
    // Snapshot-and-clear rather than iterating mainprogram->guielems in
    // place: this app can re-enter the_loop() (the native-menu-tracking
    // pump, and apparently some file-dialog paths too) while an outer call
    // is still mid-frame. If that happens while this loop is running, the
    // top-of-frame reset in the inner call clears guielems and deletes
    // every GUI_Element it points to - out from under the pointers this
    // loop is still holding, corrupting elem on the next iteration (seen:
    // valid-looking type, garbage line/triangle/box pointers - a textbook
    // use-after-free). Swapping the vector out first means the inner call
    // sees (and repopulates/consumes) an empty guielems of its own, and
    // this loop's copy - and the objects it owns - are never touched by it.
    std::vector<GUI_Element*> frontElems;
    frontElems.swap(mainprogram->guielems);
    draw_queued_elements(frontElems, mainprogram->bdvao);

    Layer *lay = mainmix->currlay[!mainprogram->prevmodus];

    if (lay && !mainprogram->selectingparcol) {
        // Handle colorbox
        // the key colour lives in the blendnode (it is what gets saved, loaded and copied); lay->rgb is only the
        // working value of a running colour pick
        bool picking = lay->cwon;
        if (!picking) {
            lay->rgb[0] = lay->blendnode->chred;
            lay->rgb[1] = lay->blendnode->chgreen;
            lay->rgb[2] = lay->blendnode->chblue;
        }
        std::vector<float> colvec = {lay->rgb[0], lay->rgb[1], lay->rgb[2], lay->rgb[3]};
        mainprogram->pick_color(lay, lay->colorbox, colvec);
        lay->rgb[0] = colvec[0];
        lay->rgb[1] = colvec[1];
        lay->rgb[2] = colvec[2];
        lay->rgb[3] = colvec[3];
        Boxx* box = lay->colorbox;
        if (lay->blendnode->blendtype == CHROMAKEY) {
            rgb c1;
            c1.r = lay->rgb[0];
            c1.g = lay->rgb[1];
            c1.b = lay->rgb[2];
            hsv c2 = rgb2hsv(c1);
            c2.s = 1.0f;
            c2.v = 1.0f;
            c1 = hsv2rgb(c2);
            lay->rgb[0] = c1.r;
            lay->rgb[1] = c1.g;
            lay->rgb[2] = c1.b;
        }
        else if (lay->blendnode->blendtype == LUMAKEY) {
            rgb c1;
            c1.r = lay->rgb[0];
            c1.g = lay->rgb[1];
            c1.b = lay->rgb[2];
            hsv c2 = rgb2hsv(c1);
            c2.s = 0.0f;
            c2.h = 0.0f;
            c1 = hsv2rgb(c2);
            lay->rgb[0] = c1.r;
            lay->rgb[1] = c1.g;
            lay->rgb[2] = c1.b;
        }
        box->acolor[0] = lay->rgb[0];
        box->acolor[1] = lay->rgb[1];
        box->acolor[2] = lay->rgb[2];
        box->acolor[3] = 1.0f;
        // (also on the frame the pick ends: a cancel puts the old colour back)
        if (picking || lay->cwon) {
            lay->blendnode->chred = lay->rgb[0];
            lay->blendnode->chgreen = lay->rgb[1];
            lay->blendnode->chblue = lay->rgb[2];
        }
    }

    // Handle ISF color parameter color picking (same rendering context as colorbox)
    if (mainmix->adaptparam && mainmix->adaptparam->type == ISFLoader::PARAM_COLOR)
    {
        if (mainprogram->selectingparcol)
        {
            Param *par = mainmix->adaptparam;
            std::vector<float> colvec = {mainmix->adaptparam->colvalue[0], mainmix->adaptparam->colvalue[1], mainmix->adaptparam->colvalue[2], 1.0f};
            mainprogram->pick_color(mainmix->adaptparam->layer, nullptr, colvec);
            par->colvalue[0] = colvec[0];
            par->colvalue[1] = colvec[1];
            par->colvalue[2] = colvec[2];
            if (colvec[0] > 0.0f)
            {
                bool dummy= false;
            }
        }
    }

    if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom && mainprogram->fullscreen == -1) {
        // background texture overlay fakes transparency
        if (mainprogram->logotext && !mainmix->retargeting && !((mainprogram->layerwarp || mainprogram->projmap || mainprogram->mapview) && mainprogram->mixroom))
        {
            draw_direct(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 0.2f, 0, mainprogram->bgtex,
                        glob->w, glob->h, false, false);
        }
    	// draw blue drop rectangles over monitors
    	if (mainmix->dropdeckblue == 1) {
    		mainmix->dropdeckblue = 0;
    		draw_direct(nullptr, lightblue, -1.0f + mainprogram->numw, 1.0f - mainprogram->layh,
					 mainprogram->layw * 3, mainprogram->layh, 0.0f, 0.0f, 1.0f, 0.2f, 0, -1, glob->w, glob->h, false, false);
    	}
    	if (mainmix->dropdeckblue == 2) {
    		mainmix->dropdeckblue = 0;
    		draw_direct(nullptr, lightblue, mainprogram->numw, 1.0f - mainprogram->layh, mainprogram->layw * 3,
					 mainprogram->layh, 0.0f, 0.0f, 1.0f, 0.2f, 0, -1, glob->w, glob->h, false, false);
    	}
    	if (mainmix->dropmixblue == 1) {
    		mainmix->dropmixblue = 0;
    		draw_direct(nullptr, lightblue, -1.0f + mainprogram->numw, 1.0f - mainprogram->layh,
					 mainprogram->layw * 6 + mainprogram->numw, mainprogram->layh, 0.0f, 0.0f, 1.0f, 0.2f, 0, -1, glob->w, glob->h, false, false);
    	}
    }

    if (mainprogram->fullscreen > -1) {
        // part of the mix is showed fullscreen, so no bins or mix specifics self-understandingly
        mainprogram->handle_fullscreen();
    }


    if (mainprogram->displayplugins && aiInstallScreen) {
        if (aiblock) {
            mainprogram->mx = aimx;
            mainprogram->my = aimy;
            mainprogram->leftmouse = aileftmouse;
            mainprogram->leftmousedown = aileftmousedown;
            mainprogram->mousewheel = aimousewheel;
            mainprogram->menuondisplay = false;
        }
        // drawn like before the main loop started: everything goes straight to the screen
        const bool startloop = mainprogram->startloop;
        mainprogram->startloop = false;
        aiInstallInProgram = true;
        glClearColor(0.2f, 0.2f, 0.2f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        aiInstallScreen();
        aiInstallInProgram = false;
        mainprogram->startloop = startloop;
        // an unusable existing ComfyUI is reported in the info dialog
        if (mainprogram->infostr == "") {
            std::string comfyRejection = ComfyUILocation::takeRejection();
            if (!comfyRejection.empty()) mainprogram->infostr = comfyRejection;
        }
    }

    //glFinish();
#ifdef LINUX
    // On Linux, SDL_GL_SwapWindow doesn't block waiting for GPU work to complete
    // (unlike Windows/macOS). This causes the CPU to race ahead of the GPU,
    // especially during startup when loading media from disk. Use a fence to
    // pace the frame submission and prevent choppy playback.
    static GLsync frameFence = nullptr;
    if (frameFence) {
        // Wait for previous frame's GPU work to complete (16.67ms timeout = ~60fps)
        GLenum result = glClientWaitSync(frameFence, GL_SYNC_FLUSH_COMMANDS_BIT, 16666667);
        if (result == GL_TIMEOUT_EXPIRED) {
            // GPU is taking longer than one frame - expected during heavy startup loading
            glClientWaitSync(frameFence, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
        }
        glDeleteSync(frameFence);
        frameFence = nullptr;
    }
    // Insert fence to mark completion point of this frame's GPU commands
    frameFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#endif
    mainprogram->swap_main_window();

    // Process queued effect deletions (from OOM errors)
    for (auto& pair : mainprogram->effectsToDelete) {
        Layer* lay = pair.first;
        int pos = pair.second;
        if (lay && pos >= 0 && pos < (int)lay->effects[mainprogram->effcat[lay->deck]->value].size()) {
            lay->delete_effect(pos);
        }
    }
    mainprogram->effectsToDelete.clear();

    // Replace NDI layers whose source quit with fresh empty layers
    for (Layer* lay : mainprogram->ndiDisconnectedLayers) {
        if (lay->ndisource != nullptr) {
            lay->ndisource->releaseReference();
            lay->ndisource = nullptr;
        }
        mainmix->delete_ndi_layer(lay);
    }
    mainprogram->ndiDisconnectedLayers.clear();

    // nothing under the mouse any more (the hovered controls were scrolled away, say, without the mouse moving):
    // the tooltip of what was there must go
    if (!mainprogram->boxhit && mainprogram->tooltipbox) {
        delete mainprogram->tooltipbox;
        mainprogram->tooltipbox = nullptr;
        mainprogram->tooltipmilli = 0.0f;
    }
    mainprogram->ttreserved = false;
    mainprogram->boxhit = false;
    mainprogram->leftmouse = 0;
    mainprogram->binlmover = 0;
	mainprogram->orderleftmouse = 0;
	mainprogram->doubleleftmouse = 0;
    mainprogram->middlemouse = 0;
    mainprogram->middlemousedown = false;
	mainprogram->rightmouse = 0;
	mainprogram->openerr = false;
    mainprogram->menuactivation = false;

    mainmix->csnrmap.clear();

    for (int i = 0; i < 4; i++) {
        for (Layer *lay : mainmix->layers[i]) {
            if (lay->blendnode) {
                lay->blendnode->wipex->layer = lay;
                lay->blendnode->wipey->layer = lay;
            }
            if (lay->opened) {
                lay->endopenvar.notify_all();
            }
        }
    }

    std::unordered_map<int, std::unordered_set<Layer*>*> css = mainmix->clonesets;
    for (auto &it : css) {
        if (it.second->size() == 1) {
            mainmix->cloneset_destroy(it.first);
        }
    }
    mainmix->csnrmap.clear();

    bool found = false;
    for (Layer* lay : mainmix->loadinglays) {
        if (lay->vidopen) {
            found = true;
            break;
        }
    }
    if (!found) {
        mainmix->loadinglays.clear();
    }

    for (int c = 0; c < 2; c++)
    {
        for (int d = 0; d < 2; d++)
        {
            if (mainmix->emptylayer[c][d]->node->out.size())
            {
                mainmix->emptylayer[c][d]->node->out[0]->in = nullptr;
            }
            mainmix->emptylayer[c][d]->node->out.clear();
        }
    }
    mainmix->reconnect_all(mainmix->layers[0]);
    mainmix->reconnect_all(mainmix->layers[1]);
    mainmix->reconnect_all(mainmix->layers[2]);
    mainmix->reconnect_all(mainmix->layers[3]);
    std::function<void(Effect*)> reconnect_effmasks_recursive;
    std::function<void(Layer*)> reconnect_masks_recursive = [&](Layer *masklay) {
        mainmix->reconnect_all(masklay->masks);
        for (auto submasklay : masklay->masks) {
            reconnect_masks_recursive(submasklay);
        }
        for (int n = 0; n < 2; n++) {
            for (auto eff : masklay->effects[n]) {
                reconnect_effmasks_recursive(eff);
            }
        }
    };
    reconnect_effmasks_recursive = [&](Effect *maskeff) {
        mainmix->reconnect_all(maskeff->masks);
        for (auto submasklay : maskeff->masks) {
            reconnect_masks_recursive(submasklay);
        }
    };
    for (int m = 0; m < 4; m++) {
        for (auto lay : mainmix->layers[m]) {
            reconnect_masks_recursive(lay);
        }
    }
    if (mainprogram->uiinput)
    {
        make_layboxes();
    }

    dellayslock.lock();
    for (Layer* lay : mainprogram->dellays) {
        if (lay == mainmix->mouselayer && (*lay->layers).size()) {
            if (lay->pos >= (*lay->layers).size())
            {
                mainmix->mouselayer = (*lay->layers)[(*lay->layers).size() - 1];
            }
            else
            {
                mainmix->mouselayer = (*lay->layers)[lay->pos];
            }
        }
        delete lay;
    }
    mainprogram->dellays.clear();
    dellayslock.unlock();

    for (Effect* eff : mainprogram->deleffects) {
        mainprogram->nodesmain->currpage->delete_node(eff->node);
        delete eff;
    }
    mainprogram->deleffects.clear();

    if (mainprogram->dropfiles.size()) {
        for (char *df : mainprogram->dropfiles) {
            SDL_free(df);
        }
        mainprogram->dropfiles.clear();
    }

    if (!mainprogram->inbox && !mainprogram->undowaiting && mainprogram->recundo) {
        mainprogram->recundo = false;
    }
    mainprogram->inbox = false;

    //UNDO
    if ((mainprogram->recundo || mainprogram->undowaiting) && !mainmix->retargeting && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
        mainprogram->undo_redo_save();
    }

    // Adaptive fps cap: adjust extra sleep based on last 25 fps readings.
    // Any fps below target → cut delay (drive frames faster).
    // All fps above target+2% → grow delay (creep back toward target).
    float target = mainprogram->project->targetframerate;
    if (mainmix->fps[24] != 0 && !g_suppressFrameDelay) {
        bool anyBelow = false;
        bool allAbove = true;
        for (int i = 0; i < 25; i++) {
            if ((float)mainmix->fps[i] < target)
            {
                anyBelow = true;
            }
            if ((float)mainmix->fps[i] < target * 1.03f)
            {
                allAbove = false;
            }
        }
        if (anyBelow) {
            mainmix->fpsDelayMs = std::max(0.0f, mainmix->fpsDelayMs - 2.0f);
        } else if (allAbove) {
            mainmix->fpsDelayMs += 0.5f;
        }
    }

    auto frameEnd = std::chrono::high_resolution_clock::now();
    float frameDurationMs = std::chrono::duration<float, std::milli>(frameEnd - frameStart).count();
    int delayMs = (int)(930.0f / target + mainmix->fpsDelayMs - frameDurationMs) - mainmix->sleepDebt;

    // Resume ComfyUI before sleeping so it can use our idle GPU time.
    // If fps was healthy this frame and we never suspended, this is a no-op.
    throttleComfyUIProcess(false);

    if (delayMs > 0 && !g_suppressFrameDelay) {
        auto sleepStart = std::chrono::high_resolution_clock::now();
        SDL_Delay(delayMs);
        auto sleepEnd = std::chrono::high_resolution_clock::now();
        int actualSleep = (int)std::chrono::duration_cast<std::chrono::milliseconds>(sleepEnd - sleepStart).count();
        mainmix->sleepDebt = actualSleep - delayMs;  // positive = overslept, borrow from next frame
    } else {
        mainmix->sleepDebt = 0;
    }
}

#ifdef MACOS
namespace EWOCMenuActions {
// Driven by an NSTimer scheduled on NSEventTrackingRunLoopMode while a
// native menu is open (see MacMenuBar.mm) — replicates the per-frame timing
// update main()'s while(!quit) loop does just before calling the_loop(),
// using the SAME g_mainLoopBeginTime epoch, so iGlobalTime keeps advancing
// smoothly across the menu-open window instead of freezing or jumping.
// Real SDL event polling is deliberately skipped: the native menu owns
// keyboard/mouse focus while tracking, so there's no app input to process.
void pumpFrameDuringMenuTracking() {
    if (!mainprogram || !mainmix || !mainprogram->startloop) return;

    // This timer fires at a fixed 60Hz regardless of how heavy the_loop()
    // actually is. Calling it on every tick unconditionally means a light
    // workload gets driven at up to twice the project's own target
    // framerate for no benefit. Gate the call on the same target-framerate
    // period the normal loop paces itself to - a frame that's genuinely
    // heavier than that period will already have exceeded it by the next
    // tick anyway (ticks are serial on this run loop, never overlapping),
    // so a slow workload still runs the loop back-to-back; this only skips
    // extra calls when the workload is light enough not to need them.
    static std::chrono::high_resolution_clock::time_point lastLoopCall{};
    std::chrono::high_resolution_clock::time_point now = std::chrono::high_resolution_clock::now();
    float target = mainprogram->project->targetframerate;
    if (target <= 0.0f) target = 30.0f;
    double targetPeriodSec = 930.0 / target / 1000.0;
    if (std::chrono::duration<double>(now - lastLoopCall).count() < targetPeriodSec) {
        return;
    }
    lastLoopCall = now;

    std::chrono::duration<double> elapsed = std::chrono::duration_cast<std::chrono::duration<double>>(now - g_mainLoopBeginTime);
    long long microcount = std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
    mainmix->oldtime = mainmix->time;
    mainmix->time = microcount / 1000000.0f;
    mainprogram->uniformCache->setFloat("iGlobalTime", mainmix->time);

    // Matches the grey backdrop clear the outer while(!quit) loop does just
    // before calling the_loop() every real frame - without it, the_loop()'s
    // own internal clear (black) is all that's left showing, which is why
    // the window looked like it went from grey to black while a menu was open.
    glClearColor(0.2f, 0.2f, 0.2f, 0.2f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    g_suppressFrameDelay = true;
    the_loop();
    rec_frames();
    g_suppressFrameDelay = false;
}
} // namespace EWOCMenuActions
#endif



void blacken(GLuint tex) {
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glDrawBuffer_FBO();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();
    glDeleteFramebuffers(1, &fbo);
}


void write_genmidi(ostream& wfile, LayMidi *lm) {
    wfile << "CROSSFADE\n";
    wfile << std::to_string(lm->crossfade->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->crossfade->midi1);
    wfile << "\n";
    wfile << lm->crossfade->midiport;
    wfile << "\n";

    wfile << "BEATTHRES\n";
    wfile << std::to_string(lm->beatthres->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->beatthres->midi1);
    wfile << "\n";
    wfile << lm->beatthres->midiport;
    wfile << "\n";

    wfile << "PLAY\n";
    wfile << std::to_string(lm->play->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->play->midi1);
    wfile << "\n";
    wfile << lm->play->midiport;
    wfile << "\n";

    wfile << "BACKW\n";
	wfile << std::to_string(lm->backw->midi0);
	wfile << "\n";
	wfile << std::to_string(lm->backw->midi1);
	wfile << "\n";
	wfile << lm->backw->midiport;
	wfile << "\n";

    wfile << "GENPLAY\n";
    wfile << std::to_string(lm->genplay->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->genplay->midi1);
    wfile << "\n";
    wfile << lm->genplay->midiport;
    wfile << "\n";

    wfile << "GENBACKW\n";
    wfile << std::to_string(lm->genbackw->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->genbackw->midi1);
    wfile << "\n";
    wfile << lm->genbackw->midiport;
    wfile << "\n";

	wfile << "BOUNCE\n";
	wfile << std::to_string(lm->bounce->midi0);
	wfile << "\n";
	wfile << std::to_string(lm->bounce->midi1);
	wfile << "\n";
	wfile << lm->bounce->midiport;
	wfile << "\n";

	wfile << "FRFORW\n";
	wfile << std::to_string(lm->frforw->midi0);
	wfile << "\n";
	wfile << std::to_string(lm->frforw->midi1);
	wfile << "\n";
	wfile << lm->frforw->midiport;
	wfile << "\n";

    wfile << "FRBACKW\n";
    wfile << std::to_string(lm->frbackw->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->frbackw->midi1);
    wfile << "\n";
    wfile << lm->frbackw->midiport;
    wfile << "\n";

    wfile << "STOP\n";
    wfile << std::to_string(lm->stop->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->stop->midi1);
    wfile << "\n";
    wfile << lm->stop->midiport;
    wfile << "\n";

    wfile << "LOOP\n";
    wfile << std::to_string(lm->loop->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->loop->midi1);
    wfile << "\n";
    wfile << lm->loop->midiport;
    wfile << "\n";

    wfile << "SPEED\n";
	wfile << std::to_string(lm->speed->midi0);
	wfile << "\n";
	wfile << std::to_string(lm->speed->midi1);
	wfile << "\n";
	wfile << lm->speed->midiport;
	wfile << "\n";

	wfile << "SPEEDZERO\n";
	wfile << std::to_string(lm->speedzero->midi0);
	wfile << "\n";
	wfile << std::to_string(lm->speedzero->midi1);
	wfile << "\n";
	wfile << lm->speedzero->midiport;
	wfile << "\n";

	wfile << "OPACITY\n";
	wfile << std::to_string(lm->opacity->midi0);
	wfile << "\n";
	wfile << std::to_string(lm->opacity->midi1);
	wfile << "\n";
	wfile << lm->opacity->midiport;
	wfile << "\n";

    wfile << "FREEZE\n";
    wfile << std::to_string(lm->scratchtouch->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->scratchtouch->midi1);
    wfile << "\n";
    wfile << lm->scratchtouch->midiport;
    wfile << "\n";

    wfile << "SCRINVERT\n";
    wfile << std::to_string(lm->scrinvert);
    wfile << "\n";

    wfile << "SCRATCH1\n";
    wfile << std::to_string(lm->scratch1->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->scratch1->midi1);
    wfile << "\n";
    wfile << lm->scratch1->midiport;
    wfile << "\n";

    wfile << "SCRATCH2\n";
    wfile << std::to_string(lm->scratch2->midi0);
    wfile << "\n";
    wfile << std::to_string(lm->scratch2->midi1);
    wfile << "\n";
    wfile << lm->scratch2->midiport;
    wfile << "\n";
}



void save_genmidis(std::string path) {
	ofstream wfile;
	wfile.open(path);
	wfile << "EWOCvj GENMIDIS V0.1\n";
	
	wfile << "LAYMIDIA\n";
	write_genmidi(wfile, laymidiA);	

	wfile << "LAYMIDIB\n";
	write_genmidi(wfile, laymidiB);	

	wfile << "LAYMIDIC\n";
	write_genmidi(wfile, laymidiC);	

	wfile << "LAYMIDID\n";
	write_genmidi(wfile, laymidiD);

    wfile << "WORMGATEMIDI0\n";
	wfile << std::to_string(mainprogram->wormgate1->midi[0]);
	wfile << "\n";
	wfile << "WORMGATEMIDI1\n";
	wfile << std::to_string(mainprogram->wormgate1->midi[1]);
	wfile << "\n";
	wfile << "WORMGATEMIDIPORT\n";
	wfile << mainprogram->wormgate1->midiport;
	wfile << "\n";
	
	wfile << "EFFCAT0MIDI0\n";
	wfile << std::to_string(mainprogram->effcat[0]->midi[0]);
	wfile << "\n";
	wfile << "EFFCAT0MIDI1\n";
	wfile << std::to_string(mainprogram->effcat[0]->midi[1]);
	wfile << "\n";
	wfile << "EFFCAT0MIDIPORT\n";
	wfile << mainprogram->effcat[0]->midiport;
	wfile << "\n";
	wfile << "EFFCAT1MIDI0\n";
	wfile << std::to_string(mainprogram->effcat[1]->midi[0]);
	wfile << "\n";
	wfile << "EFFCAT1MIDI1\n";
	wfile << std::to_string(mainprogram->effcat[1]->midi[1]);
	wfile << "\n";
	wfile << "EFFCAT1MIDIPORT\n";
	wfile << mainprogram->effcat[1]->midiport;
	wfile << "\n";

    wfile << "RECORDQMIDI0\n";
    wfile << std::to_string(mainmix->recbutQ->midi[0]);
    wfile << "\n";
    wfile << "RECORDQMIDI1\n";
    wfile << std::to_string(mainmix->recbutQ->midi[1]);
    wfile << "\n";
    wfile << "RECORDQMIDIPORT\n";
    wfile << mainmix->recbutQ->midiport;
    wfile << "\n";

    wfile << "LOOPSTATIONMIDI\n";
    LoopStation *ls;
    for (int i = 0; i < 2; i++) {
        if (i == 0) ls = lp;
        else ls = lpc;
        for (int j = 0; j < ls->numelems; j++) {
            wfile << "LOOPSTATIONMIDI0:" + std::to_string(i) + ":" + std::to_string(j) + "\n";
            wfile << std::to_string(ls->elements[j]->recbut->midi[0]) + "\n";
            wfile << std::to_string(ls->elements[j]->loopbut->midi[0]) + "\n";
            wfile << std::to_string(ls->elements[j]->playbut->midi[0]) + "\n";
            wfile << std::to_string(ls->elements[j]->speed->midi[0]) + "\n";
            wfile << "LOOPSTATIONMIDI1:" + std::to_string(i) + ":" + std::to_string(j) + "\n";
            wfile << std::to_string(ls->elements[j]->recbut->midi[1]) + "\n";
            wfile << std::to_string(ls->elements[j]->loopbut->midi[1]) + "\n";
            wfile << std::to_string(ls->elements[j]->playbut->midi[1]) + "\n";
            wfile << std::to_string(ls->elements[j]->speed->midi[1]) + "\n";
            wfile << "LOOPSTATIONMIDIPORT:" + std::to_string(i) + ":" + std::to_string(j) + "\n";
            wfile << ls->elements[j]->recbut->midiport + "\n";
            wfile << ls->elements[j]->loopbut->midiport + "\n";
            wfile << ls->elements[j]->playbut->midiport + "\n";
            wfile << ls->elements[j]->speed->midiport + "\n";
        }
    }
    wfile << "LOOPSTATIONMIDIEND\n";

    wfile << "SHELFMIDI\n";
    for (int m = 0; m < 2; m++) {
        for (int j = 0; j < 16; j++) {
            ShelfElement *elem = mainprogram->shelves[m][0]->elements[j];
            wfile << std::to_string(elem->button->midi[0]) + "\n";
            wfile << std::to_string(elem->button->midi[1]) + "\n";
            wfile << elem->button->midiport + "\n";
        }
    }
    wfile << "SHELFMIDIEND\n";

    wfile << "SCENEMIDI\n";
    for (int m = 0; m < 2; m++) {
        for (int j = 0; j < 4; j++) {
            Scene *scene = mainmix->scenes[m][j];
            wfile << std::to_string(scene->button->midi[0]) + "\n";
            wfile << std::to_string(scene->button->midi[1]) + "\n";
            wfile << scene->button->midiport + "\n";
        }
    }
    wfile << "SCENEMIDIEND\n";



    wfile << "ENDOFFILE\n";
	wfile.close();
}

void open_genmidis(std::string path) {
	std::fstream rfile;
	rfile.open(path);
	std::string istring;

	LayMidi *lm = nullptr;
	while (safegetline(rfile, istring)) {
		if (istring == "ENDOFFILE") break;
	
		if (istring == "LAYMIDIA") lm = laymidiA;
		if (istring == "LAYMIDIB") lm = laymidiB;
		if (istring == "LAYMIDIC") lm = laymidiC;
		if (istring == "LAYMIDID") lm = laymidiD;

	    if (istring == "CROSSFADE") {
	        safegetline(rfile, istring);
	        lm->crossfade->midi0 = std::stoi(istring);
	        safegetline(rfile, istring);
	        lm->crossfade->midi1 = std::stoi(istring);
	        safegetline(rfile, istring);
	        lm->crossfade->midiport= istring;
	        lm->crossfade->register_midi();
	    }
	    if (istring == "BEATTHRES") {
	        safegetline(rfile, istring);
	        lm->beatthres->midi0 = std::stoi(istring);
	        safegetline(rfile, istring);
	        lm->beatthres->midi1 = std::stoi(istring);
	        safegetline(rfile, istring);
	        lm->beatthres->midiport= istring;
	        lm->beatthres->register_midi();
	    }
	    if (istring == "PLAY") {
            safegetline(rfile, istring);
            lm->play->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->play->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->play->midiport= istring;
            lm->play->register_midi();
        }
		if (istring == "BACKW") {
			safegetline(rfile, istring);
			lm->backw->midi0 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->backw->midi1 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->backw->midiport= istring;
            lm->backw->register_midi();
		}
	    if (istring == "GENPLAY") {
            safegetline(rfile, istring);
            lm->genplay->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->genplay->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->genplay->midiport= istring;
            lm->genplay->register_midi();
        }
	    if (istring == "GENBACKW") {
            safegetline(rfile, istring);
            lm->genbackw->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->genbackw->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->genbackw->midiport= istring;
            lm->genbackw->register_midi();
        }
		if (istring == "BOUNCE") {
			safegetline(rfile, istring);
			lm->bounce->midi0 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->bounce->midi1 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->bounce->midiport= istring;
            lm->bounce->register_midi();
		}
		if (istring == "FRFORW") {
			safegetline(rfile, istring);
			lm->frforw->midi0 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->frforw->midi1 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->frforw->midiport= istring;
            lm->frforw->register_midi();
		}
        if (istring == "FRBACKW") {
            safegetline(rfile, istring);
            lm->frbackw->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->frbackw->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->frbackw->midiport= istring;
            lm->frbackw->register_midi();
        }
        if (istring == "STOP") {
            safegetline(rfile, istring);
            lm->stop->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->stop->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->stop->midiport = istring;
            lm->stop->register_midi();
        }
        if (istring == "LOOP") {
            safegetline(rfile, istring);
            lm->loop->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->loop->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->loop->midiport = istring;
            lm->loop->register_midi();
        }
		if (istring == "SPEED") {
			safegetline(rfile, istring);
			lm->speed->midi0 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->speed->midi1 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->speed->midiport = istring;
            lm->speed->register_midi();
		}
		if (istring == "SPEEDZERO") {
			safegetline(rfile, istring);
			lm->speedzero->midi0 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->speedzero->midi1 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->speedzero->midiport = istring;
            lm->speedzero->register_midi();
		}
		if (istring == "OPACITY") {
			safegetline(rfile, istring);
			lm->opacity->midi0 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->opacity->midi1 = std::stoi(istring);
			safegetline(rfile, istring);
			lm->opacity->midiport = istring;
            lm->opacity->register_midi();
		}
        if (istring == "FREEZE") {
            safegetline(rfile, istring);
            lm->scratchtouch->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->scratchtouch->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->scratchtouch->midiport = istring;
            lm->scratchtouch->register_midi();
        }
        if (istring == "SCRINVERT") {
            safegetline(rfile, istring);
            lm->scrinvert = std::stoi(istring);
        }
        if (istring == "SCRATCH1") {
            safegetline(rfile, istring);
            lm->scratch1->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->scratch1->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->scratch1->midiport = istring;
            lm->scratch1->register_midi();
        }
        if (istring == "SCRATCH2") {
            safegetline(rfile, istring);
            lm->scratch2->midi0 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->scratch2->midi1 = std::stoi(istring);
            safegetline(rfile, istring);
            lm->scratch2->midiport = istring;
            lm->scratch2->register_midi();
        }

		if (istring == "WORMGATE0MIDI0") {
			safegetline(rfile, istring);
			mainprogram->wormgate1->midi[0] = std::stoi(istring);
		}
		if (istring == "WORMGATEMIDI1") {
			safegetline(rfile, istring);
			mainprogram->wormgate1->midi[1] = std::stoi(istring);
		}
		if (istring == "WORMGATEMIDIPORT") {
			safegetline(rfile, istring);
			mainprogram->wormgate1->midiport = istring;
            mainprogram->wormgate1->register_midi();
		}
		
		if (istring == "EFFCAT0MIDI0") {
			safegetline(rfile, istring);
			mainprogram->effcat[0]->midi[0] = std::stoi(istring);
		}
		if (istring == "EFFCAT0MIDI1") {
			safegetline(rfile, istring);
			mainprogram->effcat[0]->midi[1] = std::stoi(istring);
		}
		if (istring == "EFFCAT0MIDIPORT") {
			safegetline(rfile, istring);
			mainprogram->effcat[0]->midiport = istring;
            mainprogram->effcat[0]->register_midi();
		}
		if (istring == "EFFCAT1MIDI0") {
			safegetline(rfile, istring);
			mainprogram->effcat[1]->midi[0] = std::stoi(istring);
		}
		if (istring == "EFFCAT1MIDI1") {
			safegetline(rfile, istring);
			mainprogram->effcat[1]->midi[1] = std::stoi(istring);
		}
		if (istring == "EFFCAT1MIDIPORT") {
			safegetline(rfile, istring);
			mainprogram->effcat[1]->midiport = istring;
            mainprogram->effcat[1]->register_midi();
		}

        /*if (istring == "RECORDSMIDI0") {
            safegetline(rfile, istring);
            mainmix->recbutS->midi[0] = std::stoi(istring);
        }
        if (istring == "RECORDSMIDI1") {
            safegetline(rfile, istring);
            mainmix->recbutS->midi[1] = std::stoi(istring);
        }
        if (istring == "RECORDSMIDIPORT") {
            safegetline(rfile, istring);
            mainmix->recbutS->midiport = istring;
            mainmix->recbutS->register_midi();
        }*/
        if (istring == "RECORDQMIDI0") {
            safegetline(rfile, istring);
            mainmix->recbutQ->midi[0] = std::stoi(istring);
        }
        if (istring == "RECORDQMIDI1") {
            safegetline(rfile, istring);
            mainmix->recbutQ->midi[1] = std::stoi(istring);
        }
        if (istring == "RECORDQMIDIPORT") {
            safegetline(rfile, istring);
            mainmix->recbutQ->midiport = istring;
            mainmix->recbutQ->register_midi();
        }

		if (istring == "LOOPSTATIONMIDI") {
			LoopStation *ls;
			for (int i = 0; i < 2; i++) {
				if (i == 0) ls = lp;
				else ls = lpc;
				for (int j = 0; j < ls->numelems; j++) {
					safegetline(rfile, istring);
					if (istring == "LOOPSTATIONMIDI0:" + std::to_string(i) + ":" + std::to_string(j)) {
						safegetline(rfile, istring);
						ls->elements[j]->recbut->midi[0] = std::stoi(istring);
						safegetline(rfile, istring);
						ls->elements[j]->loopbut->midi[0] = std::stoi(istring);
						safegetline(rfile, istring);
						ls->elements[j]->playbut->midi[0] = std::stoi(istring);
						safegetline(rfile, istring);
						ls->elements[j]->speed->midi[0] = std::stoi(istring);
					}
					if (istring == "LOOPSTATIONMIDI1:" + std::to_string(i) + ":" + std::to_string(j)) {
						safegetline(rfile, istring);
						ls->elements[j]->recbut->midi[1] = std::stoi(istring);
						safegetline(rfile, istring);
						ls->elements[j]->loopbut->midi[1] = std::stoi(istring);
						safegetline(rfile, istring);
						ls->elements[j]->playbut->midi[1] = std::stoi(istring);
						safegetline(rfile, istring);
						ls->elements[j]->speed->midi[1] = std::stoi(istring);
					}
					if (istring == "LOOPSTATIONMIDIPORT:" + std::to_string(i) + ":" + std::to_string(j)) {
						safegetline(rfile, istring);
						ls->elements[j]->recbut->midiport = istring;
                        ls->elements[j]->recbut->register_midi();
						safegetline(rfile, istring);
						ls->elements[j]->loopbut->midiport = istring;
                        ls->elements[j]->loopbut->register_midi();
						safegetline(rfile, istring);
						ls->elements[j]->playbut->midiport = istring;
                        ls->elements[j]->playbut->register_midi();
						safegetline(rfile, istring);
						ls->elements[j]->speed->midiport = istring;
                        ls->elements[j]->speed->register_midi();
					}
				}
			}
		}

        if (istring == "SHELFMIDI") {
            for (int m = 0; m < 2; m++) {
                for (int j = 0; j < 16; j++) {
                    ShelfElement *elem = mainprogram->shelves[m][0]->elements[j];
                    safegetline(rfile, istring);
                    elem->button->midi[0] = std::stoi(istring);
                    safegetline(rfile, istring);
                    elem->button->midi[1] = std::stoi(istring);
                    safegetline(rfile, istring);
                    elem->button->midiport = istring;
                    elem->button->register_midi();
                }
            }
            safegetline(rfile, istring);
        }

        if (istring == "SCENEMIDI") {
            for (int m = 0; m < 2; m++) {
                for (int j = 0; j < 4; j++) {
                    Scene *scene = mainmix->scenes[m][j];
                    safegetline(rfile, istring);
                    scene->button->midi[0] = std::stoi(istring);
                    safegetline(rfile, istring);
                    scene->button->midi[1] = std::stoi(istring);
                    safegetline(rfile, istring);
                    scene->button->midiport = istring;
                    scene->button->register_midi();
                }
            }
            safegetline(rfile, istring);
        }
	}
	rfile.close();
}







#ifdef WINDOWS
// Crash logging for machines without a debugger: on a crash or an uncaught C++ exception, write
// the exception, the faulting address and the call stack as module+offset lines to
// %LOCALAPPDATA%/EWOCvj2/crash.log. Resolve EWOCvj2.exe lines with the matching (unstripped) build:
//   addr2line -f -C -i -e EWOCvj2.exe 0x<0x140000000 + offset>
// Only uses kernel32/ntdll calls and writes straight to the file, so it works with a broken heap/CRT.
static char g_crashlogpath[MAX_PATH] = "";

static void crashlog_write(const char *s) {
    if (!g_crashlogpath[0]) return;
    HANDLE h = CreateFileA(g_crashlogpath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written;
    WriteFile(h, s, (DWORD)strlen(s), &written, nullptr);
    CloseHandle(h);
}

static void crashlog_frame(int nr, DWORD64 addr) {
    char buf[MAX_PATH + 96];
    char modpath[MAX_PATH] = "?";
    HMODULE mod = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)addr, &mod)) {
        GetModuleFileNameA(mod, modpath, MAX_PATH);
    }
    const char *modname = strrchr(modpath, '\\');
    modname = modname ? modname + 1 : modpath;
    snprintf(buf, sizeof(buf), "  #%02d  %s+0x%llx\n", nr, modname, (unsigned long long)(addr - (DWORD64)mod));
    crashlog_write(buf);
}

static void crashlog_stack(CONTEXT ctx) {
    // walk the stack with the x64 unwind tables (.pdata), present in MinGW and system modules
    for (int i = 0; i < 64 && ctx.Rip && ctx.Rsp; i++) {
        crashlog_frame(i, ctx.Rip);
        DWORD64 imagebase = 0;
        PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(ctx.Rip, &imagebase, nullptr);
        if (fe) {
            PVOID handlerdata;
            DWORD64 establisher;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imagebase, ctx.Rip, fe, &ctx, &handlerdata, &establisher, nullptr);
        }
        else {
            // leaf function without unwind info: return address sits on top of the stack
            ctx.Rip = *(DWORD64*)ctx.Rsp;
            ctx.Rsp += 8;
        }
    }
}

static LONG WINAPI crash_filter(EXCEPTION_POINTERS *ep) {
    logtee_flush(200, false);  // get the last output lines into EWOCvj2.log first
    char buf[256];
    EXCEPTION_RECORD *er = ep->ExceptionRecord;
    snprintf(buf, sizeof(buf), "\n=== CRASH: exception 0x%08lx ===\n", (unsigned long)er->ExceptionCode);
    crashlog_write(buf);
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2) {
        const char *op = er->ExceptionInformation[0] == 0 ? "reading" : (er->ExceptionInformation[0] == 1 ? "writing" : "executing");
        snprintf(buf, sizeof(buf), "access violation %s address 0x%llx\n", op,
                 (unsigned long long)er->ExceptionInformation[1]);
        crashlog_write(buf);
    }
    crashlog_stack(*ep->ContextRecord);
    CrashReporter::launch();
    return EXCEPTION_CONTINUE_SEARCH;
}

// abort() (failed assert, a library giving up) ends the program without an exception for crash_filter
static void crash_abort(int) {
    logtee_flush(200, false);
    crashlog_write("\n=== CRASH: abort() ===\n");
    CONTEXT ctx;
    RtlCaptureContext(&ctx);
    crashlog_stack(ctx);
    CrashReporter::launch();
}

static void crash_terminate() {
    logtee_flush(200, false);
    crashlog_write("\n=== CRASH: std::terminate (uncaught C++ exception) ===\n");
    if (std::exception_ptr eptr = std::current_exception()) {
        try {
            std::rethrow_exception(eptr);
        }
        catch (const std::exception &e) {
            crashlog_write("what(): ");
            crashlog_write(e.what());
            crashlog_write("\n");
        }
        catch (...) {
            crashlog_write("exception is not a std::exception\n");
        }
    }
    // still on the throwing thread's stack: this shows where it was thrown from
    CONTEXT ctx;
    RtlCaptureContext(&ctx);
    crashlog_stack(ctx);
    CrashReporter::launch();
    signal(SIGABRT, SIG_DFL);   // already logged
    abort();
}

// ProcessImageLoadPolicy flags of this process (bit 2 = PreferSystem32Images), 0 if unavailable
static DWORD get_image_load_policy() {
    typedef BOOL (WINAPI *GetMitigationFn)(HANDLE, int, PVOID, SIZE_T);
    auto getmitigation = (GetMitigationFn)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                         "GetProcessMitigationPolicy");
    DWORD flags = 0;
    if (!getmitigation || !getmitigation(GetCurrentProcess(), 10 /*ProcessImageLoadPolicy*/, &flags, sizeof(flags))) {
        return 0;
    }
    return flags;
}

static void install_crash_handlers() {
    char localappdata[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localappdata))) {
        std::string dir = std::string(localappdata) + "\\EWOCvj2";
        CreateDirectoryA(dir.c_str(), nullptr);
        snprintf(g_crashlogpath, sizeof(g_crashlogpath), "%s\\crash.log", dir.c_str());
        char exepath[MAX_PATH];
        GetModuleFileNameA(nullptr, exepath, MAX_PATH);
        char buf[MAX_PATH + 64];
        snprintf(buf, sizeof(buf), "\n--- start %s, EWOCvj2.exe base 0x%llx ---\n", exepath,
                 (unsigned long long)(DWORD64)GetModuleHandleA(nullptr));
        crashlog_write(buf);
        // image load mitigation inherited from the launching process: Inno Setup's post-install launch
        // passes PreferSystem32Images (also on to our child processes), which makes the loader take
        // same-named DLLs from System32 - e.g. Windows' own older onnxruntime.dll instead of ours.
        // The installer therefore launches us via explorer.exe.
        DWORD imageloadflags = get_image_load_policy();
        snprintf(buf, sizeof(buf), "image load policy: NoRemoteImages=%lu NoLowLabelImages=%lu PreferSystem32Images=%lu\n",
                 imageloadflags & 1, (imageloadflags >> 1) & 1, (imageloadflags >> 2) & 1);
        crashlog_write(buf);
        HMODULE ortmod = GetModuleHandleA("onnxruntime.dll");
        char ortpath[MAX_PATH] = "(not loaded)";
        if (ortmod) GetModuleFileNameA(ortmod, ortpath, MAX_PATH);
        snprintf(buf, sizeof(buf), "onnxruntime.dll loaded from: %s\n", ortpath);
        crashlog_write(buf);
    }
    CrashReporter::install();
    SetUnhandledExceptionFilter(crash_filter);
    std::set_terminate(crash_terminate);
    signal(SIGABRT, crash_abort);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR pCmdLine, int nCmdShow) {
    // started by a crashed instance to report it? (before anything that writes to the log files)
    if (CrashReporter::runIfRequested(pCmdLine ? pCmdLine : "")) return 0;
    install_crash_handlers();
    char exePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    std::string direc = dirname(exePath);  // Removes the filename from the path
    std::filesystem::current_path(direc);
#endif
#ifdef POSIX
int main(int argc, char* argv[]) {
    // started by a crashed instance to report it? (before anything that writes to the log files)
    if (CrashReporter::runIfRequested(argc > 2 ? std::string(argv[1]) + " " + argv[2] : std::string())) return 0;
    CrashReporter::install();
#endif
    // all program output to console + log file (EWOCvj2.log)
    logtee_start();
    av_log_set_callback(ewoc_av_log_callback);   // (FFmpeg's log, without the dropped frame warnings of the webcams)

    // A system with many Python installs often has variables that make every Python started from here (the AI module
    // installers, ComfyUI, the helper scripts) load another version's standard library or packages ("Fatal Python
    // error: init_fs_encoding", "No module named encodings", pip installing into the wrong place).  They are
    // removed from this process only, so the Pythons we start behave the same everywhere.
    for (const char* pyvar : {"PYTHONHOME", "PYTHONPATH", "PYTHONSTARTUP", "PYTHONEXECUTABLE",
                              "PIP_TARGET", "PIP_PREFIX", "PIP_USER", "PIP_REQUIRE_HASHES", "PIP_CONSTRAINT"}) {
        if (getenv(pyvar)) {
            std::cout << "Ignoring the environment variable " << pyvar << " for the Python helpers" << std::endl;
#ifdef WINDOWS
            _putenv_s(pyvar, "");
#else
            unsetenv(pyvar);
#endif
        }
    }

    bool quit = false;

#ifdef WINDOWS
    HRESULT hr = SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);
    if (FAILED(hr)) {
        _com_error err(hr);
        fwprintf(stdout, L"SetProcessDpiAwareness: %s\n", err.ErrorMessage());
    }
    timeBeginPeriod(1);  // raise Windows timer resolution to 1ms for precise SDL_Delay
#endif

    // OPENAL
    const char *defaultDeviceName = alcGetString(nullptr, ALC_DEFAULT_DEVICE_SPECIFIER);
    ALCdevice *device = alcOpenDevice(defaultDeviceName);
    ALCcontext *context = alcCreateContext(device, nullptr);
    bool succes = alcMakeContextCurrent(context);

    // ALSA
    //snd_seq_t *seq_handle;
    //if (snd_seq_open(&seq_handle, "hw", SND_SEQ_OPEN_INPUT, 0) < 0) {
    //    fprintf(stdout, "Error opening ALSA sequencer.\n");
    //   exit(0);
    //}


#if defined(LINUX) && !defined(MACOS)
    int linuxProbedUsableW = 0, linuxProbedUsableH = 0;
    // SDL3's native Wayland backend doesn't return a panel-excluded size
    // under GNOME (SDL_GetDisplayUsableBounds()/a maximized probe window
    // both came back as the full display size, ~1199 of 1200 logical px -
    // a known class of SDL3 Wayland sizing bug, not a compositor issue:
    // mutter's own maximize logic does correctly exclude the top bar).
    // XWayland clients don't have this problem: they're managed via the
    // traditional X11 window-manager protocol, where mutter maintains
    // correct _NET_WORKAREA hints (the same mechanism that already worked
    // fine under XFCE/X11).
    //
    // But running the app's actual windows under X11/XWayland instead of
    // native Wayland caused a *different* regression: mainwindow rendering
    // mostly black behind an overlapping small window (prefwindow etc.) -
    // likely an XWayland/GLX multi-window compositing quirk. So instead of
    // forcing the driver permanently, briefly spin up a throwaway video
    // subsystem under forced X11 just to ask the display for its real
    // usable bounds, tear it back down, then let the real video subsystem
    // (and every real window) initialize under whatever SDL would have
    // picked normally (native Wayland here) - only the one measurement
    // borrows X11, nothing user-visible ever runs under it.
    if (!SDL_getenv("SDL_VIDEODRIVER")) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
        if (SDL_Init(SDL_INIT_VIDEO)) {
            SDL_Rect probeRc;
            SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &probeRc);
            linuxProbedUsableW = probeRc.w;
            linuxProbedUsableH = probeRc.h;
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    }
#endif
    if (SDL_Init(SDL_INIT_VIDEO) < 0) /* Initialize SDL's Video subsystem */
        mainprogram->quitting = "Unable to initialize SDL"; /* Or die on error */
#if defined(LINUX) && !defined(MACOS)
    // The X11 probe's rc.w/rc.h are physical-pixel-equivalent (X11/XWayland
    // has no logical/physical split - confirmed: they matched the real
    // physical usable area directly, no scaling needed, same as it always
    // worked under XFCE/X11). But SDL_CreateWindow() below runs under this
    // (real, native Wayland) video subsystem, where window sizes are always
    // in logical points, not physical pixels - passing the physical-pixel
    // probe values straight through made every window (and everything drawn
    // relative to its size) come out ~2x too big.
    //
    // Convert using the real content scale - but SDL_GetDisplayContentScale()
    // isn't reliable called this early (still came back as 1.0/a no-op,
    // presumably because Wayland's output-scale info arrives via async
    // compositor events SDL hasn't processed yet right after SDL_Init, the
    // same class of timing issue SDL_SyncWindow worked around for maximize
    // above). Measure a small real window's logical-vs-pixel ratio instead -
    // the same technique already used successfully for mainwindow's own
    // dpiscale further down, just against a disposable stand-in since
    // mainwindow doesn't have its final size yet at this point.
    if (linuxProbedUsableW > 0 && linuxProbedUsableH > 0) {
        SDL_Window *scaleProbe = SDL_CreateWindow("", 100, 100, SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (scaleProbe) {
            int probeLogicalW = 0, probeLogicalH = 0, probePixelW = 0, probePixelH = 0;
            SDL_GetWindowSize(scaleProbe, &probeLogicalW, &probeLogicalH);
            SDL_GetWindowSizeInPixels(scaleProbe, &probePixelW, &probePixelH);
            SDL_DestroyWindow(scaleProbe);
            if (probeLogicalW > 0) {
                float contentScale = (float) probePixelW / (float) probeLogicalW;
                linuxProbedUsableW = (int) ((float) linuxProbedUsableW / contentScale);
                linuxProbedUsableH = (int) ((float) linuxProbedUsableH / contentScale);
            }
        }
    }
#endif
    //atexit(SDL_Quit);
    if (SDL_Init(SDL_INIT_AUDIO) < 0) {
        std::cerr << "SDL could not initialize! SDL_Error: " << SDL_GetError() << std::endl;
    }

    // newer version on the website? asked here, before any of our windows is in the way of the requester
    if (Updater::checkAtStartup()) {
        SDL_Quit();   // the update waits for us to be gone
        return 0;
    }
#ifdef USE_GLES
    /* Request OpenGL ES 3.1 context via ANGLE.
     * On Windows: SDL uses EGL backed by ANGLE (D3D11).
     * On macOS:   SDL uses EGL backed by ANGLE (Metal).
     * SDL_HINT_OPENGL_ES_DRIVER=1 tells SDL to use the system EGL (libEGL.dll from ANGLE)
     * rather than the built-in WGL path. */
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    // ANGLE's Metal backend has incomplete ES 3.1 support — eglCreateContext
    // fails with EGL_BAD_MATCH requesting minor version 1 here (no matching
    // EGLConfig). Nothing in the actual build needs 3.1.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    /* Request OpenGL 4.6 core context. */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    //SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
#endif

    /* Turn on double buffering */
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetSwapInterval(0); //vsync off

    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
#ifdef MACOS
    // This is the actual, documented fix for the original ask: SDL3's
    // default ("auto") hides the menu bar specifically when fullscreen was
    // entered programmatically via SDL_SetWindowFullscreen()/the FULLSCREEN
    // creation flag (exactly what mainwindow does below) rather than via the
    // title bar's green button - explaining every menu/Dock-access failure
    // from this whole investigation, across both SDL2 and the initial SDL3
    // build. Force it accessible regardless of how fullscreen was entered.
    SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY, "1");
#endif

    // This video subsystem is the real one (native Wayland on a GNOME/Wayland
    // session - see the throwaway X11 probe above), so SDL_GetDisplayUsableBounds()
    // here would give the same unreduced-for-the-panel size that motivated
    // the probe in the first place. Use what it measured instead, when it
    // succeeded; only fall back to a live (mac, or probe-failed) query.
    SDL_Rect rc;
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &rc);
#if defined(LINUX) && !defined(MACOS)
    if (linuxProbedUsableW > 0 && linuxProbedUsableH > 0) {
        rc.w = linuxProbedUsableW;
        rc.h = linuxProbedUsableH;
    }
#endif
    auto sw = rc.w;
    auto sh = rc.h - 1;

    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
#ifdef MACOS
    // A borderless window manually sized to the screen ("fake fullscreen")
    // is handled inconsistently by macOS's window server compared to the
    // real fullscreen API — observed: a title bar appears despite
    // SDL_WINDOW_BORDERLESS, and the drawable size comes back wrong.
    // SDL_WINDOW_FULLSCREEN_DESKTOP is Cocoa's native, HiDPI-aware path and
    // is inherently borderless, so BORDERLESS is neither needed nor
    // combined with it. w/h are ignored by SDL for this mode (the window
    // takes the display's actual size) but harmless to still pass.
    //
    // Two other approaches were tried and rejected for mainwindow: (1)
    // genuine native fullscreen (SDL_WINDOW_FULLSCREEN, a real Space, same
    // mechanism as clicking a window's green button) — swallowed Cmd+Tab,
    // Mission Control, and the Dock's hover-reveal system-wide while
    // active, and neither releasing SDL's input grab nor overriding
    // NSApplicationPresentationOptions fixed it; (2) a plain borderless
    // window at normal window level sized to cover the screen — the Dock
    // never auto-hid at all (that behavior appears tied specifically to
    // owning a genuine fullscreen Space), and it didn't fully suppress a
    // title bar-like decoration either. FULLSCREEN_DESKTOP keeps Cmd+Tab
    // and Mission Control working (confirmed: that HUD renders above
    // literally everything regardless of window level, unlike Dock/menu
    // popups), so it's kept — but SDL puts it at CGShieldingWindowLevel()
    // (the lock-screen shield level, deliberately above absolutely
    // everything), which was confirmed to also block the *menu bar's own
    // dropdown windows* from rendering above mainwindow, not just the Dock.
    // Explicitly drop it to NSNormalWindowLevel right after creation — well
    // below both the Dock's resting level (~20) and the menu bar's own
    // level (24) — so both can render on top when invoked.
    // SDL3 merged FULLSCREEN/FULLSCREEN_DESKTOP into one SDL_WINDOW_FULLSCREEN
    // flag; whether it's exclusive-mode or desktop/borderless fullscreen is
    // controlled by SDL_SetWindowFullscreenMode() (NULL = desktop mode, the
    // SDL2 FULLSCREEN_DESKTOP equivalent) - which defaults to NULL/desktop
    // when never called, so the flag alone reproduces the old behavior.
    // Unlike SDL2's FULLSCREEN_DESKTOP, SDL3's merged SDL_WINDOW_FULLSCREEN
    // flag doesn't automatically imply borderless styling - left a stray
    // native title bar visible below the menu bar without this.
    SDL_Window *win = SDL_CreateWindow(PROGRAM_NAME, sw, sh,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN |
                                       SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    MacWindowUtils::setWindowLevelNormal(win);
    MacWindowUtils::setPermissiveFullscreenPresentation();
    MacWindowUtils::clearFullScreenPrimaryBehavior(win);
    MacWindowUtils::activateAndMakeKey(win);
#else
    // sw/sh are the real panel-excluded usable size on Linux (measured via a
    // throwaway X11-backed probe above, since this window itself is created
    // under SDL's normal backend choice - native Wayland here - to avoid a
    // black-rendering regression that came from running the real windows
    // under X11/XWayland instead).
    // Created hidden: otherwise it sits as a fullscreen black window behind the splash screen for the whole
    // startup.  It is shown (SDL_ShowWindow) right before the splash window is destroyed.
    SDL_Window *win = SDL_CreateWindow(PROGRAM_NAME, sw, sh,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIDDEN |
                                       SDL_WINDOW_HIGH_PIXEL_DENSITY);
#endif

    glob = new Globals;
    int wi, he;
#ifdef MACOS
    // SDL_GL_GetDrawableSize() isn't reliable with ANGLE's Metal-backed EGL
    // surface (see MacWindowUtils.h) — it was reporting the logical window
    // size instead of the true Retina backing size. Query the NSWindow's
    // backingScaleFactor directly and derive the physical size from it.
    int logicalW = 0, logicalH = 0;
    SDL_GetWindowSize(win, &logicalW, &logicalH);
    glob->dpiscale = MacWindowUtils::getBackingScaleFactor(win);
    glob->w = (float) logicalW * glob->dpiscale;
    glob->trueH = (float) logicalH * glob->dpiscale;
    glob->h = glob->trueH - MARGIN_TOP_WEBCAM_POINTS * glob->dpiscale;
    glob->logicalW = (float) logicalW;
    glob->logicalH = (float) logicalH;
    wi = (int) glob->w;
    he = (int) glob->h;
    {
        int drawW = 0, drawH = 0;
        SDL_GetWindowSizeInPixels(win, &drawW, &drawH);
        printf("[glob-size] logicalW=%d logicalH=%d dpiscale=%.3f glob->w=%.1f glob->h=%.1f (old SDL_GetWindowSizeInPixels=%dx%d) rc.w=%d rc.h=%d\n",
                logicalW, logicalH, glob->dpiscale, glob->w, glob->h, drawW, drawH, sw, sh);
        fflush(stdout);
    }
#else
    // SDL reports mouse motion events in the window's LOGICAL coordinate
    // space (SDL_GetWindowSize), not the physical drawable pixel space
    // (SDL_GetWindowSizeInPixels) that glob->w/h and all the hit-test/render
    // math below use. On X11 (e.g. XFCE) those have always coincided here -
    // this app never opted into a real per-monitor scale there, so logical
    // == physical 1:1. GNOME's Wayland session applies a genuine compositor
    // scale factor (e.g. 2x on a HiDPI panel) that actually splits the two,
    // which silently broke every box hit-test (mouse coords ended up half
    // of what the glob->w/h-based scrcoords expected) without dpiscale here
    // to correct for it - only macOS queried a real scale factor above.
    int logicalW = 0, logicalH = 0;
    SDL_GetWindowSize(win, &logicalW, &logicalH);
    SDL_GetWindowSizeInPixels(win, &wi, &he);
    glob->dpiscale = (logicalW > 0) ? ((float) wi / (float) logicalW) : 1.0f;
    glob->w = (float) wi;
    glob->h = (float) he;
    glob->trueH = glob->h;
    glob->logicalW = (float) logicalW;
    glob->logicalH = (float) logicalH;
#endif
    mainprogram = new Program;
#ifdef WINDOWS
    mainprogram->exedir = direc;
#endif
    mainprogram->read_processing_prefs();   // before any texture is made
    mainprogram->mainwindow = win;
#ifdef MACOS
    // Native File/Configure/Rooms/Help menu bar mirroring the app's own
    // custom-drawn top-bar menus. Action callbacks only fire on later user
    // interaction (by which point mainmix/mainstyleroom/etc. all exist), so
    // it's safe to install this now alongside mainwindow's other one-time
    // macOS setup.
    MacMenuBar::install();
#endif
    // Create and make current the main GL context before constructing
    // Mixer/Layer below — Layer::Layer() makes GL calls
    // (glGenTextures/glGenFramebuffers/glCheckFramebufferStatus/...) in its
    // constructor. Without a current context those silently no-op, leaving
    // fbo/fbotex stuck at their -1 sentinel forever, so the completeness
    // retry loop spins infinitely waiting for a framebuffer that can never
    // be created. This used to be created later (right before the dummy
    // window setup below), too late for Mixer's construction here.
    // SDL_GL_SHARE_WITH_CURRENT_CONTEXT was set to 1 earlier (before the
    // window even existed), asking this — the very first context — to
    // share with "the current context", of which there is none yet. ANGLE's
    // EGL backend rejects that combination with EGL_BAD_MATCH (desktop GL
    // drivers are more lenient about it, which is likely why this never
    // surfaced on Windows/Linux). There's nothing to share with yet, so
    // turn sharing off for this first context; it gets explicitly
    // re-enabled below before orderglc is created from it.
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    glc = SDL_GL_CreateContext(mainprogram->mainwindow);
    {
        int mcResult = SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
        // The earlier SDL_GL_SetSwapInterval(0) call (before window/context
        // creation, up near the GL attribute setup) requires a current
        // context to have any effect and silently did nothing - this is the
        // first point one actually exists, so assert it here for real.
        SDL_GL_SetSwapInterval(0);
        char diagMsg[512];
        snprintf(diagMsg, sizeof(diagMsg),
                "[start] early glc=%p MakeCurrent=%d SDL_GetError=%s\n",
                (void*)glc, mcResult, SDL_GetError());
        fputs(diagMsg, stderr);
        fflush(stderr);
        FILE* tty = fopen("/dev/tty", "w");
        if (tty) { fputs(diagMsg, tty); fflush(tty); fclose(tty); }
    }
    lp = new LoopStation;
    lpc = new LoopStation;
    loopstation = lp;
    mainmix = new Mixer;
    binsmain = new BinsMain;
    LoopStation::start_prebuilding();   // stock of ready-made LoopStations for new Layers (see LoopStation::acquire)
    retarget = new Retarget;
    mainvideogenroom = new VideoGenRoom;
    mainsegmentationroom = new SegmentationRoom;

#ifdef WINDOWS
    // programData is the PER-USER data root (%LOCALAPPDATA%): ComfyUI, models, scripts, datasets, preferences...
    // Only the effect folders (ISF/FFGL/Compute Shaders) stay in the machine-wide %ProgramData% (systemData).
    char localAppData[MAX_PATH];
    SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localAppData);
    mainprogram->programData = localAppData;
    mainprogram->programData = pathtoposix(mainprogram->programData);
    char commonAppData[MAX_PATH];
    SHGetFolderPathA(NULL, CSIDL_COMMON_APPDATA, NULL, 0, commonAppData);
    mainprogram->systemData = commonAppData;
    mainprogram->systemData = pathtoposix(mainprogram->systemData);

    // Older versions kept all of this in %ProgramData%/EWOCvj2: move it (with a progress window) before anything
    // looks at the new location. ComfyUI models go to the shared ComfyUI models folder.
    DataMigration::runIfNeeded(mainprogram->systemData + "/EWOCvj2", mainprogram->programData + "/EWOCvj2",
                               ComfyUILocation::sharedModelsDir());
    // the installer puts the bundled scripts / workflows / style models / custom nodes next to the exe
    DataMigration::deployBundledData(mainprogram->programData + "/EWOCvj2");

    std::filesystem::path p5{mainprogram->docpath + "projects"};
    mainprogram->currprojdir = p5.generic_string();
    if (!exists(mainprogram->docpath + "projects")) std::filesystem::create_directory(p5);
    std::filesystem::path p6{mainprogram->docpath + "generations"};
    mainprogram->currgendir = p6.generic_string();
    if (!exists(mainprogram->docpath + "generations")) std::filesystem::create_directory(p6);
#else
    #ifdef POSIX
    std::string homedir(getenv("HOME"));
    mainprogram->homedir = homedir;

#ifdef MACOS
    // macOS: use ~/Library/Application Support for programData
    mainprogram->programData = homedir + "/Library/Application Support";
    mainprogram->systemData = mainprogram->programData;
    // models earlier versions downloaded into our ComfyUI move to the shared ComfyUI models folder
    DataMigration::migrateModelsToShared(mainprogram->programData + "/EWOCvj2", ComfyUILocation::sharedModelsDir());
    std::filesystem::create_directories(homedir + "/Library/Application Support/EWOCvj2");
    std::filesystem::create_directories(homedir + "/Library/Caches/EWOCvj2/temp");
    // docpath (~/Documents/EWOCvj2/) itself is never created elsewhere on
    // macOS (unlike Windows, which creates it right after setting it in
    // Program::Program()) — create_directory() below is non-recursive, so
    // it needs the parent to already exist.
    std::filesystem::create_directories(mainprogram->docpath);
    std::filesystem::path p6{mainprogram->docpath + "projects"};
    mainprogram->currprojdir = p6.generic_string();
    if (!exists(mainprogram->docpath + "projects")) std::filesystem::create_directory(p6);
    std::filesystem::path p7{mainprogram->docpath + "generations"};
    mainprogram->currgendir = p7.generic_string();
    if (!exists(mainprogram->docpath + "generations")) std::filesystem::create_directory(p7);
#else
    // Linux: use ~/.local/share for programData
    mainprogram->programData = homedir + "/.local/share";
    mainprogram->systemData = mainprogram->programData;
    // models earlier versions downloaded into our ComfyUI move to the shared ComfyUI models folder
    DataMigration::migrateModelsToShared(mainprogram->programData + "/EWOCvj2", ComfyUILocation::sharedModelsDir());
    std::filesystem::create_directories(homedir + "/.local/share/EWOCvj2");
    std::string xdg_docs = getdocumentspath();
    std::filesystem::path p1{xdg_docs + "/EWOCvj2"};
    std::string docdir = p1.generic_string();
    if (!exists(xdg_docs + "/EWOCvj2")) std::filesystem::create_directory(p1);
    std::filesystem::path e{homedir + "/.ewocvj2"};
    if (!exists(homedir + "/.ewocvj2")) std::filesystem::create_directory(e);
    std::filesystem::path p4{homedir + "/.ewocvj2/temp"};
    if (!exists(homedir + "/.ewocvj2/temp")) std::filesystem::create_directory(p4);
    std::filesystem::path p6{docdir + "/projects"};
    mainprogram->currprojdir = p6.generic_string();
    if (!exists(docdir + "/projects")) std::filesystem::create_directory(p6);
    std::filesystem::path p7{docdir + "/generations"};
    mainprogram->currgendir = p7.generic_string();
    if (!exists(docdir + "/generatiions")) std::filesystem::create_directory(p7);
#endif
#endif
#endif

    // .../models/styles/setup holds saved style-preparation (.style) files
    // (see styleroom.cpp) but is never created anywhere — StyleRoom::updatelists()
    // iterates it unconditionally with recursive_directory_iterator, which
    // throws (uncaught, crashing the app) if the directory doesn't exist yet.
    std::filesystem::create_directories(mainprogram->programData + "/EWOCvj2/models/styles/setup");

    mainstyleroom = new StyleRoom;

    std::filesystem::path p8{mainprogram->docpath + "bins"};
    mainprogram->currbinsdir = p8.generic_string();
    if (!exists(mainprogram->docpath + "bins")) std::filesystem::create_directory(p8);

    //empty temp dir if program crashed last time
    std::filesystem::path path_to_remove(mainprogram->temppath);
    for (std::filesystem::directory_iterator end_dir_it, it(path_to_remove); it != end_dir_it; ++it) {
        safe_remove_all(it->path());
    }

    // glc was already created/made current earlier, before Mixer construction.
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    mainprogram->dummywindow = SDL_CreateWindow("Dummy", glob->logicalW / 2,
                                               glob->logicalH / 2, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                                       SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_SetWindowPosition(mainprogram->dummywindow, glob->logicalW / 4, glob->logicalH / 4);
    orderglc = SDL_GL_CreateContext(mainprogram->dummywindow);
    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);


    //glewExperimental = GL_TRUE;
#ifndef USE_GLES
    glewInit();
#else
    // On GLES (ANGLE/Metal), verify DXT/S3TC texture compression is available.
    // HAP video GPU decompression requires DXT1/DXT5 compressed texture support.
    // macOS ANGLE/Metal exposes GL_EXT_texture_compression_s3tc.
    // Windows ANGLE/D3D11 exposes GL_ANGLE_texture_compression_dxt5 instead.
    // glGetString(GL_EXTENSIONS) returns NULL in ES 3.x; must use glGetStringi.
    {
        GLint numExts = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &numExts);
        bool hasS3TC = false;
        bool hasDXT5 = false;
        for (GLint i = 0; i < numExts; i++) {
            const char* ext = (const char*)glGetStringi(GL_EXTENSIONS, i);
            if (ext) {
                if (strcmp(ext, "GL_EXT_texture_compression_s3tc") == 0) hasS3TC = true;
                if (strcmp(ext, "GL_ANGLE_texture_compression_dxt5") == 0) hasDXT5 = true;
                if (strcmp(ext, "GL_EXT_texture_compression_dxt1") == 0) hasDXT5 = true;
            }
        }
        if (!hasS3TC && !hasDXT5) {
            mainprogram->quitting = "DXT texture compression not available. "
                                    "HAP video GPU decompression requires GL_EXT_texture_compression_s3tc "
                                    "(macOS/Metal) or GL_ANGLE_texture_compression_dxt5 (Windows/D3D11).";
        } else if (!hasS3TC) {
            printf("HAP: using ANGLE DXT extensions (no GL_EXT_texture_compression_s3tc)\n");
        }
    }
#endif

    mainprogram->splashwindow = SDL_CreateWindow("", glob->logicalH / 2, glob->logicalH / 2,
                                                 SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS |
                                                 SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_SetWindowPosition(mainprogram->splashwindow, (glob->logicalW - (glob->logicalH / 2)) / 2, glob->logicalH / 4);

    // draw the splash graphic as early as possible: right after the splash window exists, before the other windows,
    // fonts, directories and shaders are set up
    SDL_GL_MakeCurrent(mainprogram->splashwindow, glc);
    SDL_RaiseWindow(mainprogram->splashwindow);
#ifdef LINUX
    std::string splashappdir = std::getenv("APPDIR") ? std::getenv("APPDIR") : "";
    std::string splashPath = splashappdir + "/usr/share/ewocvj2/splash.jpeg";
#elif defined(MACOS)
    std::string splashPath = mainprogram->resourcedir + "/splash.jpeg";
#else
    std::string splashPath = "./splash.jpeg";
#endif
    int w, h;
    auto splashPixels = ImageLoader::loadImageRGBA(splashPath, &w, &h);
    if (splashPixels.empty()) {
        printf("can't load splash image\n");
        fflush(stdout);
    }
    glGenTextures(1, &mainprogram->splashtex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->splashtex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, splashPixels.data());
    glGenFramebuffers(1, &mainprogram->splashfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mainprogram->splashfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainprogram->splashtex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Front();
    glViewport(0, 0, glob->h / 2.0f, glob->h / 2.0f);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, mainprogram->splashfbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0); // Default framebuffer
    int size = glob->h / 2.0f;
    glBlitFramebuffer(
            0, 0, 1024, 1024,
            0, 0, size, size,
            GL_COLOR_BUFFER_BIT,
            GL_LINEAR
    );
    glFlush();
#ifdef USE_GLES
    SDL_GL_SwapWindow(mainprogram->splashwindow);
    // Unlike a real front-buffer write (the non-ES glDrawBuffer_Front() path
    // above this #ifdef, a no-op under GLES - see program.h), this swap only
    // hands a drawable to the compositor; it isn't actually on screen until
    // the window server picks it up, which needs the run loop serviced at
    // least once. Everything from here to the splash's destruction further
    // down is synchronous blocking init (font/shader/codec setup) that never
    // touches the event loop, so without this the splash could be presented
    // and then immediately buried under that work, never actually painting.
    SDL_PumpEvents();
#endif
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Front();

    mainprogram->requesterwindow = SDL_CreateWindow("EWOCvj2", glob->logicalW / 2,
                                               glob->logicalH / 2, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                                                          SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_SetWindowPosition(mainprogram->requesterwindow, glob->logicalW / 4, glob->logicalH / 4);
    mainprogram->config_midipresetswindow = SDL_CreateWindow("Tune MIDI", glob->logicalW / 2,
                                                             glob->logicalH / 2, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                                                          SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_SetWindowPosition(mainprogram->config_midipresetswindow, glob->logicalW / 4, glob->logicalH / 4);
    mainprogram->prefwindow = SDL_CreateWindow("Preferences", glob->logicalW / 2, glob->logicalH / 2,
                                               SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_SetWindowPosition(mainprogram->prefwindow, glob->logicalW / 4, glob->logicalH / 4);

    SDL_GetWindowSizeInPixels(mainprogram->prefwindow, &wi, &he);
    smw = (float) wi;
    smh = (float) he;

    if (FT_Init_FreeType(&ft)) {
        fprintf(stdout, "Could not init freetype library\n");
        return 1;
    }
    FT_UInt interpreter_version = 40;
    FT_Property_Set(ft, "truetype", "interpreter-version", &interpreter_version);

#ifdef WINDOWS
    // Primary font: Noto Sans (broad Latin/Cyrillic/Greek coverage)
    std::string fstr = "./NotoSans-Regular.ttf";
    if (!exists(fstr)) {
        fstr = mainprogram->fontpath + "/NotoSans-Regular.ttf";
    }
    if (!exists(fstr)) {
        // Fall back to expressway if Noto Sans not found
        fstr = mainprogram->fontpath + "/expressway.ttf";
        if (!exists(fstr)) {
            fstr = "./expressway.ttf";
            if (!exists(fstr)) {
                mainprogram->quitting = "Can't find font file (NotoSans-Regular.ttf or expressway.ttf)";
            }
        }
    }
    // Fallback font: Noto Sans CJK SC (Chinese/Japanese/Korean)
    std::string fstr_fallback = "./NotoSansCJKsc-Regular.otf";
    if (!exists(fstr_fallback)) {
        fstr_fallback = mainprogram->fontpath + "/NotoSansCJKsc-Regular.otf";
    }
    std::filesystem::path full_path(std::filesystem::current_path());
    printf("PATH %s", full_path.string().c_str());
    printf("\n");
    // Paired with isfdir below under %ProgramData% rather than Documents - no
    // single documented cross-app FFGL convention exists on Windows (unlike
    // ISF's own %ProgramData%/ISF, which is the real ecosystem standard), so
    // there's nothing external to defer to; matching ISF's own location here
    // is just internal consistency between EWOCvj2's two effect types.
    mainprogram->ffgldir = mainprogram->systemData + "/FFGL";
    if (!exists(mainprogram->ffgldir)) {
        std::filesystem::create_directories(mainprogram->ffgldir);
    }
    mainprogram->isfdir = mainprogram->systemData + "/ISF";
    if (!exists(mainprogram->isfdir)) {
        std::filesystem::create_directories(mainprogram->isfdir);
    }
    mainprogram->compdir = mainprogram->systemData + "/Compute Shaders";
    if (!exists(mainprogram->compdir)) {
        std::filesystem::create_directories(mainprogram->compdir);
    }
#endif

#ifdef LINUX
    mainprogram->appimagedir = "";
    if (std::getenv("APPDIR")) {
        mainprogram->appimagedir = std::getenv("APPDIR");
    }
    mainprogram->ffgldir = mainprogram->appimagedir + "/usr/share/FFGL";
    mainprogram->isfdir = mainprogram->appimagedir + "/usr/share/ISF";
    if (!std::filesystem::exists(mainprogram->isfdir) || !std::filesystem::is_directory(mainprogram->isfdir)) {
        // not fatal: the native and FFGL effects still work
        std::string isfmsg = "Can't find the ISF shader folder \"" + mainprogram->isfdir +
                             "\".  The ISF effects and sources will not be available.";
        printf("%s\n", isfmsg.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "EWOCvj2", isfmsg.c_str(), nullptr);
    }
    mainprogram->compdir = mainprogram->appimagedir + "/usr/share/Compute Shaders";
    // User-writable effects dirs, searched alongside the bundled ones above (see
    // the loading loop further down) - the AppImage's own /usr/share is a
    // read-only, ephemeral mount, so it's the only way for a user to add their
    // own ISF/FFGL effects without rebuilding the AppImage.
    if (std::getenv("HOME")) {
        std::string home = std::getenv("HOME");
        mainprogram->userffgldir = home + "/.ewocvj2/FFGL";
        mainprogram->userisfdir = home + "/.ewocvj2/ISF";
        mainprogram->usercompdir = home + "/.ewocvj2/Compute Shaders";
        std::error_code userDirEc;
        std::filesystem::create_directories(mainprogram->userffgldir, userDirEc);
        std::filesystem::create_directories(mainprogram->userisfdir, userDirEc);
        std::filesystem::create_directories(mainprogram->usercompdir, userDirEc);
    }
    // Set resourcedir for Linux (used for bundled scripts, workflows, styles)
    mainprogram->resourcedir = mainprogram->appimagedir + "/usr/share/ewocvj2";
    std::string fdir(mainprogram->appimagedir + mainprogram->fontdir);
    std::string fstr;
    std::string fstr_fallback;
    if (mainprogram->appimagedir == "") {
        fstr = fdir + "/NotoSans-Regular.ttf";
        if (!exists(fstr)) fstr = fdir + "/expressway.ttf";
        fstr_fallback = fdir + "/NotoSansCJKsc-Regular.otf";
    }
    else {
        fstr = fdir + "/truetype/NotoSans-Regular.ttf";
        if (!exists(fstr)) fstr = fdir + "/truetype/expressway.ttf";
        fstr_fallback = fdir + "/truetype/NotoSansCJKsc-Regular.otf";
    }
    printf("%s /n", fstr.c_str());
    fflush(stdout);
    if (!exists(fstr))
        mainprogram->quitting = "Can't find font file (NotoSans-Regular.ttf or expressway.ttf)";
#endif
#ifdef MACOS
    mainprogram->appimagedir = "";
    // "./ISF" is CWD-relative and unreliable for a bundle launched from
    // Finder/Dock (unlike resourcedir, resolved from the executable's own
    // path — see Program::Program()). The ISF shaders are copied into
    // Contents/Resources/ISF at build time (see CMakeLists.txt).
    mainprogram->isfdir = mainprogram->resourcedir + "/ISF";
    if (!std::filesystem::exists(mainprogram->isfdir) || !std::filesystem::is_directory(mainprogram->isfdir)) {
        // not fatal: the native effects still work
        std::string isfmsg = "Can't find the ISF shader folder \"" + mainprogram->isfdir +
                             "\" in the app bundle.  The ISF effects and sources will not be available.  "
                             "Please reinstall EWOCvj2.";
        printf("%s\n", isfmsg.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "EWOCvj2", isfmsg.c_str(), nullptr);
    }
    mainprogram->compdir = mainprogram->resourcedir + "/Compute Shaders";   // unused until the macOS port gets compute (GLES 3.0)
    // Contents/Resources is inside the (typically code-signed) app bundle, so
    // it's not somewhere a user can drop their own shaders in. Rather than
    // inventing an EWOCvj2-private folder (ffgldir is left unset on macOS -
    // there's no bundled FFGL content to search either), use the actual
    // cross-app ISF/FFGL ecosystem conventions (documented at docs.isf.video
    // and used by VDMX/Modul8/etc.) so shaders/plugins shared with those hosts
    // just work here too: ~/Library/Graphics/ISF and .../FreeFrame Plug-Ins
    // are the per-user variants (the system-wide /Library/Graphics/... ones
    // need admin rights, so deliberately not used here).
    if (std::getenv("HOME")) {
        std::string home = std::getenv("HOME");
        mainprogram->userisfdir = home + "/Library/Graphics/ISF";
        mainprogram->userffgldir = home + "/Library/Graphics/FreeFrame Plug-Ins";
        std::error_code userDirEc;
        std::filesystem::create_directories(mainprogram->userisfdir, userDirEc);
        std::filesystem::create_directories(mainprogram->userffgldir, userDirEc);
    }
    // ReCoNet/VideoUpscaling Python scripts (train_reconet.py,
    // download_content.py, etc.) are bundled into Contents/Resources/scripts
    // at build time (see CMakeLists.txt), but ReCoNetInstaller/ReCoNetTrainer/
    // VideoUpscaler all expect them at programData + "/EWOCvj2/scripts" —
    // copy them there so they're actually present, refreshing on every
    // launch so app updates aren't stuck with stale scripts.
    {
        std::string bundledScriptsDir = mainprogram->resourcedir + "/scripts";
        std::string targetScriptsDir = mainprogram->programData + "/EWOCvj2/scripts";
        std::error_code scriptsEc;
        if (std::filesystem::exists(bundledScriptsDir)) {
            std::filesystem::create_directories(targetScriptsDir, scriptsEc);
            std::filesystem::copy(bundledScriptsDir, targetScriptsDir,
                std::filesystem::copy_options::overwrite_existing |
                std::filesystem::copy_options::recursive, scriptsEc);
        }
    }
    // ComfyUI workflow JSON files (hunyuan/, flux2klein/, sam/) are bundled
    // into Contents/Resources/workflows (macOS) or /usr/share/ewocvj2/comfyui/workflows (Linux AppImage),
    // but ComfyUIManager/SAMSegmentation expect them at programData +
    // "/EWOCvj2/ComfyUI/workflows" (see videogenroom.cpp, SAMSegmentation.cpp)
    // — copy them there so they're actually present, refreshing on every
    // launch so app updates aren't stuck with stale workflows.
    {
        // Try ComfyUI-specific subdirectory first (Linux AppImage), then fall back to direct path (macOS)
        std::string bundledWorkflowsDir = mainprogram->resourcedir + "/comfyui/workflows";
        if (!std::filesystem::exists(bundledWorkflowsDir)) {
            bundledWorkflowsDir = mainprogram->resourcedir + "/workflows";
        }
        std::string targetWorkflowsDir = mainprogram->programData + "/EWOCvj2/ComfyUI/workflows";
        std::error_code workflowsEc;
        if (std::filesystem::exists(bundledWorkflowsDir)) {
            std::filesystem::create_directories(targetWorkflowsDir, workflowsEc);
            std::filesystem::copy(bundledWorkflowsDir, targetWorkflowsDir,
                std::filesystem::copy_options::overwrite_existing |
                std::filesystem::copy_options::recursive, workflowsEc);
        }
    }
    // Default AI style models (candy/mosaic/pointilism/rain-princess/udnie,
    // fast-neural-style ONNX checkpoints) are bundled into Contents/Resources/
    // models/styles at build time (see CMakeLists.txt), but AIStyleEffect
    // expects them at programData + "/EWOCvj2/models/styles" (see
    // AIStyleEffect.cpp) — copy them there, refreshing on every launch like
    // the other bundled asset dirs above. Only filenames present in the
    // bundle are overwritten, so user-trained ReCoNet styles living in the
    // same folder (e.g. Style_1.onnx) are left untouched.
    {
        std::string bundledStylesDir = mainprogram->resourcedir + "/models/styles";
        std::string targetStylesDir = mainprogram->programData + "/EWOCvj2/models/styles";
        std::error_code stylesEc;
        if (std::filesystem::exists(bundledStylesDir)) {
            std::filesystem::create_directories(targetStylesDir, stylesEc);
            std::filesystem::copy(bundledStylesDir, targetStylesDir,
                std::filesystem::copy_options::overwrite_existing |
                std::filesystem::copy_options::recursive, stylesEc);
        }
    }
    // Custom ComfyUI nodes (e.g. ComfyUI-SAM3) are bundled into
    // Contents/Resources/custom_nodes (macOS) or /usr/share/ewocvj2/comfyui/custom_nodes (Linux AppImage)
    // and normally deployed right after ComfyUI's own clone step (see ComfyUIInstaller.cpp — cloning into a
    // non-empty directory fails, so that copy can't happen before ComfyUI
    // exists). This covers the case where ComfyUI/ComfyUI/main.py was
    // already installed before this deployment step existed, or the custom
    // node was otherwise removed — only runs when main.py is already
    // there, so it can never race with or interfere with a future clone.
    {
        // The user's own ComfyUI (if they have one and it is new enough) is used instead of ours -
        // adopt it first so the nodes below land in the ComfyUI that is actually run
        std::string comfyInstallDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
        ComfyUILocation::adoptExistingQuietly(comfyInstallDir);
        std::string comfyMainPy = ComfyUILocation::root(comfyInstallDir) + "/main.py";
        // Try ComfyUI-specific subdirectory first (Linux AppImage), then fall back to direct path (macOS)
        std::string bundledCustomNodesDir = mainprogram->resourcedir + "/comfyui/custom_nodes";
        if (!std::filesystem::exists(bundledCustomNodesDir)) {
            bundledCustomNodesDir = mainprogram->resourcedir + "/custom_nodes";
        }
        std::string targetCustomNodesDir = ComfyUILocation::customNodesDir(comfyInstallDir);
        std::error_code nodesEc;
        if (std::filesystem::exists(comfyMainPy) && std::filesystem::exists(bundledCustomNodesDir)) {
            if (ComfyUILocation::isExternal(comfyInstallDir)) {
                // user's own ComfyUI: our SAM3 goes in as ComfyUI-SAM3_enhanced, theirs stays untouched
                ComfyUILocation::deployBundledCustomNodes(comfyInstallDir, bundledCustomNodesDir);
            } else {
                std::filesystem::create_directories(targetCustomNodesDir, nodesEc);
                std::filesystem::copy(bundledCustomNodesDir, targetCustomNodesDir,
                    std::filesystem::copy_options::overwrite_existing |
                    std::filesystem::copy_options::recursive, nodesEc);
            }
        }
    }
    std::string fdir(mainprogram->fontdir);
    std::string fstr;
    std::string fstr_fallback;
    fstr = fdir + "/NotoSans-Regular.ttf";
    if (!exists(fstr)) fstr = "./NotoSans-Regular.ttf";
    if (!exists(fstr)) fstr = fdir + "/expressway.ttf";
    fstr_fallback = fdir + "/NotoSansCJKsc-Regular.otf";
    if (!exists(fstr_fallback)) fstr_fallback = "./NotoSansCJKsc-Regular.otf";
    printf("%s /n", fstr.c_str());
    fflush(stdout);
    if (!exists(fstr))
        mainprogram->quitting = "Can't find font file (NotoSans-Regular.ttf or expressway.ttf)";
#endif
    if (FT_New_Face(ft, fstr.c_str(), 0, &face)) {
        fprintf(stdout, "Could not open font %s\n", fstr.c_str());
        return 1;
    }
    FT_Set_Pixel_Sizes(face, 0, 48);

    // Load CJK fallback font (non-fatal if missing)
    fallback_face = nullptr;
    if (exists(fstr_fallback)) {
        if (FT_New_Face(ft, fstr_fallback.c_str(), 0, &fallback_face)) {
            fprintf(stdout, "Could not open fallback font %s (CJK support disabled)\n", fstr_fallback.c_str());
            fallback_face = nullptr;
        } else {
            FT_Set_Pixel_Sizes(fallback_face, 0, 48);
            printf("Loaded CJK fallback font: %s\n", fstr_fallback.c_str());
        }
    } else {
        printf("CJK fallback font not found: %s (CJK support disabled)\n", fstr_fallback.c_str());
    }

    // (the splash graphic is drawn right after the splash window is created, see above)

    // ===== ENABLE ARB PARALLEL SHADER COMPILE =====
    if (isGLExtSupported("GL_ARB_parallel_shader_compile")) {
        // Use one thread per CPU core (best practice per ARB spec)
        int numThreads = std::thread::hardware_concurrency();
        glMaxShaderCompilerThreadsARB(numThreads);
        std::cout << "ARB_parallel_shader_compile enabled with " << numThreads << " threads (CPU cores)" << std::endl;
    } else {
        std::cout << "ARB_parallel_shader_compile not supported" << std::endl;
    }

    // Compile the monolithic shader (faster than splitting into 43 effect shaders)
    mainprogram->ShaderProgram = mainprogram->set_shader();

    mainprogram->uniformCache = new UniformCache(mainprogram->ShaderProgram);
    glUseProgram(mainprogram->ShaderProgram);
    mainprogram->set_shader_defaults();

    // A copy of it for the thread of the floating window: sharing one program's uniform values between the main window's
    // and that thread made the main window flash.  (Made here, while the shader files are found: set_shader() looks
    // for them in the current directory.)
    {
        const GLuint mainprog = mainprogram->ShaderProgram;
        UniformCache *maincache = mainprogram->uniformCache;
        mainprogram->floatprogram = mainprogram->set_shader();
        mainprogram->ShaderProgram = mainprogram->floatprogram;
        mainprogram->uniformCache = new UniformCache(mainprogram->floatprogram);
        mainprogram->set_shader_defaults();
        mainprogram->floatcache = mainprogram->uniformCache;
        mainprogram->ShaderProgram = mainprog;
        mainprogram->uniformCache = maincache;
        glUseProgram(mainprog);
    }

#ifdef USE_GLES
    mainprogram->boxShaderProgram = mainprogram->set_box_shader();
    mainprogram->boxUniformCache = new UniformCache(mainprogram->boxShaderProgram);
    glUseProgram(mainprogram->boxShaderProgram);
    {
        int bsinit[14];
        std::iota(bsinit, bsinit + mainprogram->maxtexes - 2, 0);
        mainprogram->boxUniformCache->setSamplerArray("boxSampler", bsinit, mainprogram->maxtexes - 2);
    }
    mainprogram->boxUniformCache->setSampler("boxcolSampler", mainprogram->maxtexes - 2);
    mainprogram->boxUniformCache->setSampler("boxtexSampler", mainprogram->maxtexes - 1);
    mainprogram->boxUniformCache->setInt("orquad", 0);
    mainprogram->boxUniformCache->setInt("textmode", 0);
    mainprogram->boxUniformCache->setInt("baseQuad", 0);
    glUseProgram(mainprogram->ShaderProgram);
#endif

    for (int m = 0; m < 2; m++)
    {
        for (int b = 0; b < 4; b++)
        {
            mainprogram->shelves[m][b] = new Shelf(m);
            mainprogram->shelves[m][b]->erase();
        }
    }
    mainprogram->cwbox->vtxcoords->w = glob->w / 5.0f;
    mainprogram->cwbox->vtxcoords->h = glob->h / 5.0f;
    mainprogram->cwbox->upvtxtoscr();


    mainprogram->nodesmain = new NodesMain;
    mainprogram->nodesmain->add_nodepages(1);
    mainprogram->nodesmain->currpage = mainprogram->nodesmain->pages[0];
    mainprogram->toscreenA->box->upvtxtoscr();
    mainprogram->toscreenB->box->upvtxtoscr();
    mainprogram->toscreenM->box->upvtxtoscr();
    mainprogram->backtopreA->box->upvtxtoscr();
    mainprogram->backtopreB->box->upvtxtoscr();
    mainprogram->backtopreM->box->upvtxtoscr();
    mainprogram->modusbut->box->upvtxtoscr();
    mainprogram->layerwarpbut->box->upvtxtoscr();
    mainprogram->projmapbut->box->upvtxtoscr();


    mainprogram->prefs = new Preferences;
    mainprogram->prefs->load();
    mainprogram->oldow = mainprogram->ow[1];
    mainprogram->oldoh = mainprogram->oh[1];
    mainprogram->set_ow3oh3();

    mainprogram->uniformCache->setSampler("Sampler0", 0);

    //temporary
    mainprogram->nodesmain->linked = true;

    MixNode *mixnodeA = mainprogram->nodesmain->currpage->add_mixnode(0, false);
    MixNode *mixnodeB = mainprogram->nodesmain->currpage->add_mixnode(0, false);
    MixNode *mixnodeAB = mainprogram->nodesmain->currpage->add_mixnode(0, false);
    mainprogram->bnodeend[0] = mainprogram->nodesmain->currpage->add_blendnode(CROSSFADING, false);
    mainprogram->nodesmain->currpage->connect_nodes(mixnodeA, mixnodeB, mainprogram->bnodeend[0]);
    mainprogram->nodesmain->currpage->connect_nodes(mainprogram->bnodeend[0], mixnodeAB);
    mainmix->emptylayer[0][0] = new Layer(0);
    mainmix->emptylayer[0][0]->node = mainprogram->nodesmain->currpage->add_videonode(0);
    mainmix->emptylayer[0][0]->node->layer = mainmix->emptylayer[0][0];
    mainmix->emptylayer[0][1] = new Layer(0);
    mainmix->emptylayer[0][1]->node = mainprogram->nodesmain->currpage->add_videonode(0);
    mainmix->emptylayer[0][1]->node->layer = mainmix->emptylayer[0][1];

    MixNode *mixnodeAcomp = mainprogram->nodesmain->currpage->add_mixnode(0, true);
    MixNode *mixnodeBcomp = mainprogram->nodesmain->currpage->add_mixnode(0, true);
    MixNode *mixnodeABcomp = mainprogram->nodesmain->currpage->add_mixnode(0, true);
    mainprogram->bnodeend[1] = mainprogram->nodesmain->currpage->add_blendnode(CROSSFADING, true);
    mainprogram->nodesmain->currpage->connect_nodes(mixnodeAcomp, mixnodeBcomp, mainprogram->bnodeend[1]);
    mainprogram->nodesmain->currpage->connect_nodes(mainprogram->bnodeend[1], mixnodeABcomp);
    mainmix->emptylayer[1][0] = new Layer(0);
    mainmix->emptylayer[1][0]->node = mainprogram->nodesmain->currpage->add_videonode(0);
    mainmix->emptylayer[1][0]->node->layer = mainmix->emptylayer[0][0];
    mainmix->emptylayer[1][1] = new Layer(0);
    mainmix->emptylayer[1][1]->node = mainprogram->nodesmain->currpage->add_videonode(0);
    mainmix->emptylayer[1][1]->node->layer = mainmix->emptylayer[0][1];

    mainprogram->uniformCache->setSampler("endSampler0", 1);
    mainprogram->uniformCache->setSampler("endSampler1", 2);

    laymidiA = new LayMidi;
    laymidiB = new LayMidi;
    laymidiC = new LayMidi;
    laymidiD = new LayMidi;
    if (exists(mainprogram->docpath + "/midiset.gm")) open_genmidis(mainprogram->docpath + "midiset.gm");

    // make init layer stacks
    for (int n = 0; n < 2; n++) {
        for (int m = 0; m < 2; m++) {
            std::vector<Layer *> &lvec = mainmix->layers[n * 2 + m];
            Layer *lay = mainmix->add_layer(lvec, 0);
            lay->filename = "";
        }
    }
    mainmix->currlay[0] = mainmix->layers[0][0];
    mainmix->currlay[1] = mainmix->layers[2][0];
    mainmix->currlays[0] = {mainmix->currlay[0]};
    mainmix->currlays[1] = {mainmix->currlay[1]};
    // make init scene layers stacks
    for (int n = 1; n < 4; n++) {
        for (int m = 0; m < 2; m++) {
            std::vector<Layer *> &lvec = mainmix->scenes[m][n]->scnblayers;
            Layer *lay = mainmix->add_layer(lvec, 0);
            lay->filename = "";
            // (add_layer can't recognise a scene stack: every layer of a scene would end up on deck B)
            lay->deck = m;
        }
    }

    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);


    // load background graphic
#ifdef LINUX
    std::string bgPath = mainprogram->appimagedir + "/usr/share/ewocvj2/background.png";
#elif defined(MACOS)
    std::string bgPath = mainprogram->resourcedir + "/background.png";
#else
    std::string bgPath = "./background.png";
#endif
    auto bgPixels = ImageLoader::loadImageRGBA(bgPath, &w, &h);
    if (bgPixels.empty()) {
        printf("can't load background image\n");
    }
    glGenTextures(1, &mainprogram->bgtex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bgtex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bgPixels.data());

    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);

    set_glstructures();

    // load lock icon
#ifdef LINUX
    std::string lockPath = mainprogram->appimagedir + "/usr/share/ewocvj2/lock.png";
#elif defined(MACOS)
    std::string lockPath = mainprogram->resourcedir + "/lock.png";
#else
    std::string lockPath = "./lock.png";
#endif
    int w2, h2;
    auto lockPixels = ImageLoader::loadImageRGBA(lockPath, &w2, &h2);
    if (lockPixels.empty()) {
        printf("can't load lock image\n");
    }
    glGenTextures(1, &mainprogram->loktex);
    glBindTexture(GL_TEXTURE_2D, mainprogram->loktex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w2, h2, 0, GL_RGBA, GL_UNSIGNED_BYTE, lockPixels.data());

    // get number of cores
#ifdef WINDOWS
    typedef BOOL (WINAPI *LPFN_GLPI)(
            PSYSTEM_LOGICAL_PROCESSOR_INFORMATION,
            PDWORD);

    LPFN_GLPI glpi;
    BOOL done = FALSE;
    PSYSTEM_LOGICAL_PROCESSOR_INFORMATION buffer = nullptr;
    PSYSTEM_LOGICAL_PROCESSOR_INFORMATION ptr = nullptr;
    DWORD returnLength = 0;
    DWORD byteOffset = 0;

    glpi = (LPFN_GLPI) GetProcAddress(
            GetModuleHandle(TEXT("kernel32")),
            "GetLogicalProcessorInformation");


    while (!done) {
        DWORD rc2 = glpi(buffer, &returnLength);

        if (FALSE == rc2) {
            if (GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
                if (buffer)
                    free(buffer);

                buffer = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION) malloc(
                        returnLength);

                if (nullptr == buffer) {
                    printf(TEXT("\nError: Allocation failure\n"));
                    return (2);
                }
            } else {
                printf(TEXT("\nError %d\n"), GetLastError());
                return (3);
            }
        } else {
            done = TRUE;
        }
    }
    ptr = buffer;

    while (byteOffset + sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) <= returnLength) {
        if (ptr->Relationship == RelationProcessorCore) mainprogram->numcores++;
        byteOffset += sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION);
        ptr++;
    }
    free(buffer);
#endif

#ifdef POSIX
    mainprogram->numcores = sysconf(_SC_NPROCESSORS_ONLN);
#endif



    // Multi-user code using sockets
    if (1) {
        // Get local IP from network interfaces
#ifdef POSIX
        struct ifaddrs *ifaddrs_ptr;
        if (getifaddrs(&ifaddrs_ptr) == 0) {
            for (struct ifaddrs *ifa = ifaddrs_ptr; ifa != NULL; ifa = ifa->ifa_next) {
                if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET && ifa->ifa_netmask && 
                    (ifa->ifa_flags & IFF_UP) && (ifa->ifa_flags & IFF_RUNNING) && !(ifa->ifa_flags & IFF_LOOPBACK)) {
                    struct sockaddr_in* addr_in = (struct sockaddr_in*)ifa->ifa_addr;
                    char* ip_str = inet_ntoa(addr_in->sin_addr);
                    // Skip loopback and look for local network addresses
                    if (strncmp(ip_str, "127.", 4) != 0 && strncmp(ip_str, "169.254.", 8) != 0) {
                        mainprogram->localip = ip_str;
                        // Use global broadcast instead of subnet detection
                        mainprogram->broadcastip = "255.255.255.255";
                        std::cout << "DEBUG: Interface " << ifa->ifa_name << " - IP: " << ip_str << ", Using global broadcast: " << mainprogram->broadcastip << std::endl;
                        break;
                    }
                }
            }
            freeifaddrs(ifaddrs_ptr);
        }
#endif
#ifdef WINDOWS
        // Get local IP info on Windows
        ULONG bufferSize = sizeof(IP_ADAPTER_INFO);
        PIP_ADAPTER_INFO adapterInfo = (IP_ADAPTER_INFO*)malloc(bufferSize);
        if (GetAdaptersInfo(adapterInfo, &bufferSize) == ERROR_BUFFER_OVERFLOW) {
            free(adapterInfo);
            adapterInfo = (IP_ADAPTER_INFO*)malloc(bufferSize);
        }
        
        if (GetAdaptersInfo(adapterInfo, &bufferSize) == NO_ERROR) {
            PIP_ADAPTER_INFO adapter = adapterInfo;
            while (adapter) {
                if (adapter->Type == MIB_IF_TYPE_ETHERNET || adapter->Type == IF_TYPE_IEEE80211) {
                    std::string ip_str = adapter->IpAddressList.IpAddress.String;
                    
                    if (ip_str != "0.0.0.0" && ip_str.substr(0, 4) != "127." && ip_str.substr(0, 8) != "169.254.") {
                        mainprogram->localip = ip_str;
                        // Use global broadcast instead of subnet detection
                        mainprogram->broadcastip = "255.255.255.255";
                        std::cout << "DEBUG: Windows adapter - IP: " << ip_str << ", Using global broadcast: " << mainprogram->broadcastip << std::endl;
                        break;
                    }
                }
                adapter = adapter->Next;
            }
        }
        free(adapterInfo);
#endif
        if (mainprogram->localip.empty()) {
            mainprogram->localip = "127.0.0.1"; // fallback
        }
        // Always use global broadcast
        mainprogram->broadcastip = "255.255.255.255";
        std::cout << "Local IP address is: " << mainprogram->localip << std::endl;

        // Initialize socket address structures (actual sockets created by server/client threads)
        mainprogram->serv_addr_server.sin_family = AF_INET;
        mainprogram->serv_addr_server.sin_addr.s_addr = INADDR_ANY;
        mainprogram->serv_addr_server.sin_port = htons(8000);
        mainprogram->serv_addr_client.sin_family = AF_INET;
        mainprogram->serv_addr_client.sin_addr.s_addr = INADDR_ANY;
        mainprogram->serv_addr_client.sin_port = htons(8000);

        // Initialize UPnP port mapper (will be used by server thread if needed)
        std::cout << "=== Initializing UPnP Port Mapper ===" << std::endl;
        mainprogram->upnpMapper = new UPnPPortMapper();
        std::cout << "UPnP Port Mapper initialized (discovery will happen when server starts)" << std::endl;
    }



    // OSC
    osc_apply_prefs();		// starts OSC if the preferences say so
    link_apply_prefs();		// starts Ableton Link if the preferences say so
    midiclock_apply_prefs();	// starts MIDI clock in/out if the preferences say so
    timecode_apply_prefs();	// makes the timecode manager and sets its source


    mainprogram->ffglhost = new FFGLHost("EWOCvj2", "0.9");;

    // load installed ffgl plugins (skipped in GLES/ANGLE builds: plugins use desktop OpenGL)
#ifndef USE_GLES
    // Same loading logic run once per directory, so the Linux-only user dir
    // (~/.ewocvj2/FFGL, alongside the bundled AppImage one) merges in below
    // without duplicating the plugin-classification logic.
    auto loadFfglDir = [&](const std::string& dir) {
        if (dir.empty() || !std::filesystem::exists(dir)) return;
        for (std::filesystem::directory_iterator iter(dir), end; iter != end; ++iter) {
            if (!mainprogram->ffglhost->loadPlugin(iter->path().string())) {
                std::cerr << "Failed to load plugin: " << iter->path().string() << std::endl;
                std::cout << "Make sure you have a valid FFGL plugin in the plugins directory." << std::endl;
                continue;
            }

            auto plugin = mainprogram->ffglhost->getPlugin(iter->path().string());

            std::string name = plugin->getDisplayName();
            name.erase(std::find(name.begin(), name.end(), '\0'), name.end());
            std::transform(name.begin(), name.end(), name.begin(), ::toupper);
            mainprogram->ffglplugins.push_back(plugin);
            if (plugin->pluginInfo.PluginType == FF_EFFECT) {
                mainprogram->ffgleffectplugins.push_back(plugin);
                mainprogram->ffgleffectnames.push_back(name);
            }
            else if (plugin->pluginInfo.PluginType == FF_SOURCE) {
                mainprogram->ffglsourceplugins.push_back(plugin);
                mainprogram->ffglsourcenames.push_back(name);
            }
            else if (plugin->pluginInfo.PluginType == FF_MIXER) {
                mainprogram->ffglmixerplugins.push_back(plugin);
                mainprogram->ffglmixernames.push_back(name);
            }
        }
    };
    loadFfglDir(mainprogram->ffgldir);
#if defined(LINUX) || defined(MACOS)
    // Linux: ~/.ewocvj2/FFGL (no real cross-app standard exists there).
    // macOS: ~/Library/Graphics/FreeFrame Plug-Ins, the actual ecosystem
    // convention (Modul8/VDMX), searched in addition to ffgldir above.
    loadFfglDir(mainprogram->userffgldir);
#endif
#endif

    // Load installed ISF plugins (with ARB parallel compile already enabled)
    SDL_GL_MakeCurrent(mainprogram->splashwindow, glc);
    mainprogram->isfloader.loadISFDirectory(mainprogram->isfdir);
#if defined(LINUX) || defined(MACOS)
    // User-added ISF shaders (~/.ewocvj2/ISF on Linux, ~/Documents/EWOCvj2/ISF
    // on macOS), alongside the bundled/in-bundle ones above - loadISFDirectory()
    // accumulates into the same shader list rather than replacing it (only
    // ISFLoader::clear() resets that), and already no-ops safely if the
    // directory doesn't exist.
    mainprogram->isfloader.loadISFDirectory(mainprogram->userisfdir);
#endif
    // 3D LUTs for the LUT effect: scan the bundled folder and the user folder (see LUT.h), before any effect is made
    lut::scan();
#ifndef USE_GLES
    // Compute-shader generators (desktop GL 4.3+): bundled folder first, then the user folder on Linux.
    if (ComputeGenLoader::supported()) {
        mainprogram->compgenloader.loadDirectory(mainprogram->compdir);
        if (!mainprogram->usercompdir.empty()) {
            mainprogram->compgenloader.loadDirectory(mainprogram->usercompdir);
        }
        for (int i = 0; i < mainprogram->compgenloader.getShaderCount(); i++) {
            std::string cname = mainprogram->compgenloader.getShader(i)->name();
            std::transform(cname.begin(), cname.end(), cname.begin(), ::toupper);
            mainprogram->compsourcenames.push_back(cname);   // index = loader index = Layer::compsourcenr
        }
    }
#endif
    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    std::vector<std::string> myShaderNames;
    mainprogram->isfloader.getShaderNames(myShaderNames);
    for (auto &name : myShaderNames) {
        std::transform(name.begin(), name.end(), name.begin(), ::toupper);
    }
    std::sort(myShaderNames.begin(), myShaderNames.end());
    for (auto name : myShaderNames) {
        auto shader = mainprogram->isfloader.findShader(name);
        if (shader->getType() == ISFLoader::EFFECT) {
            if (shader->getInputCount() == 1) {
                mainprogram->isfeffectnames.push_back(name);
            }
            else if (shader->getInputCount() == 2) {
                // mixmode rule: exactly two IMAGE inputs (no external-image or audio input among them)
                if (shader->isMixer()) {
                    mainprogram->isfmixernames.push_back(name);
                    // mixers with a first parameter named PROGRESS can also be used as main mix wipes
                    auto &mixparams = shader->getParameterInfo();
                    bool iswipe = false;
                    if (!mixparams.empty()) {
                        std::string firstname = mixparams[0].name;
                        std::transform(firstname.begin(), firstname.end(), firstname.begin(), ::toupper);
                        iswipe = (firstname == "PROGRESS");
                    }
                    if (iswipe) {
                        mainprogram->isfwipemixernrs.push_back((int) mainprogram->isfmixernames.size() - 1);
                    } else {
                        mainprogram->isfmixmodemixernrs.push_back((int) mainprogram->isfmixernames.size() - 1);
                    }
                }
                else {
                    mainprogram->isfeffectnames.push_back(name);
                }
            }
        }
        else if (shader->getType() == ISFLoader::GENERATOR) {
            mainprogram->isfsourcenames.push_back(name);
        }
        mainprogram->isfinstances.push_back({});
    }

    // Load AI style transfer models
    mainstyleroom->updatelists();

    // define all menus
    mainprogram->define_menus();

    // start audio input processing in separate thread
    if (mainprogram->audevice != "") {
        mainprogram->init_audio(mainprogram->audevice.c_str());
    }
    std::thread auin(&Program::process_audio, mainprogram);
    auin.detach();

    // beat sync thread for Ableton Link (idles while Link is off)
    std::thread linkthread(&Program::process_link, mainprogram);
    linkthread.detach();


    g_mainLoopBeginTime = std::chrono::high_resolution_clock::now();
    std::chrono::high_resolution_clock::time_point &begintime = g_mainLoopBeginTime;
    std::chrono::duration<double> elapsed;

#ifdef WINDOWS
    std::string dir = mainprogram->docpath;
#elif defined(MACOS)
    // Must match where Program::write_recentprojectlist() and the
    // project-save "remember recent project files" code actually write
    // this file (~/Library/Application Support/EWOCvj2/), not docpath
    // (~/Documents/EWOCvj2/) — using docpath here meant this list could
    // never actually be found at startup.
    std::string dir = mainprogram->programData + "/EWOCvj2/";
#elif defined(POSIX)
    std::string dir = homedir + "/.ewocvj2/";
#endif
    if (exists(dir + "recentprojectslist")) {
        std::ifstream rfile;
        rfile.open(dir + "recentprojectslist");
        std::string istring;
        safegetline(rfile, istring);
        while (safegetline(rfile, istring)) {
            if (istring == "ENDOFFILE") break;
            mainprogram->recentprojectpaths.push_back(istring);
        }
        rfile.close();
    }

    if (mainstyleroom->prepbin->elements.empty()) {
        // initialize ai style preparation file bin
        for (int i = 0; i < 16; i++) {
            StylePreparationElement* elem = new StylePreparationElement;
            elem->pos = i;
            mainstyleroom->prepbin->elements.push_back(elem);
        }
    }
    mainstyleroom->elemmenuoptions.clear();
    std::vector<std::string> snlm;
    snlm.push_back("Save project");
    mainstyleroom->elemmenuoptions.push_back(SET_SAVPROJ);
    snlm.push_back("Quit");
    mainstyleroom->elemmenuoptions.push_back(SET_QUIT);
    mainprogram->make_menu("styleroommenu", mainstyleroom->styleroommenu, snlm);

    glViewport(0, 0, glob->w, glob->h);
    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();


    std::filesystem::current_path(pathtoplatform(mainprogram->docpath));

    SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
    SDL_SetEventEnabled(SDL_EVENT_DROP_BEGIN, true);


    std::string path = mainprogram->programData + "/EWOCvj2/init_marker.txt";
    if (exists(path)) {
        mainprogram->displayplugins = 0;
    }
    else {
        std::ofstream marker(path);
        if (marker.is_open()) {
            marker << "EWOCvj2 first run done\n";
        }
        marker.close();
    }

    // If the user had Flux 1 Schnell installed but not Flux 2 Klein, show the install screen
    // so they can upgrade (even on non-first-run where displayplugins would be 0)
    {
        std::string comfyDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
        std::string schnellModel = ComfyUILocation::modelsDir(comfyDir) + "/unet/flux1-schnell-Q4_K_S.gguf";
        bool schnellPresent = exists(pathtoplatform(schnellModel));
        bool kleinInstalled = ComfyUIInstaller::isFluxKleinInstalled(comfyDir);
        if (schnellPresent && !kleinInstalled) {
            mainprogram->displayplugins = 3;
        }
    }

    ReCoNetInstaller* RNinstaller = nullptr;
    ReCoNetInstallConfig RNconfig;
    RealESRGANInstaller* REinstaller = nullptr;
    RealESRGANInstallConfig REconfig;
    VideoUpscalingInstaller* EDVRinstaller = nullptr;
    VideoUpscalingInstallConfig EDVRconfig;
    VideoUpscalingInstaller* FVSRinstaller = nullptr;
    VideoUpscalingInstallConfig FVSRconfig;
    ComfyUIInstaller* FSinstaller = nullptr;
    ComfyUIInstaller* LTXBF16installer = nullptr;
    ComfyUIInstaller* LTXNVFP4installer = nullptr;
    ComfyUIInstaller* LTXGGUFinstaller = nullptr;
    SAMInstaller* SAMinstaller = nullptr;
    InstallConfig CUconfig;
    SAMInstallConfig SAMconfig;
    bool RNinstalling = false;
    bool REinstalling = false;
    bool EDVRinstalling = false;
    bool FVSRinstalling = false;
    bool FSinstalling = false;
    bool SAMinstalling = false;
    bool LTXBF16installing = false;
    bool LTXNVFP4installing = false;
    bool LTXGGUFinstalling = false;

    std::string installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    // If the user already has a ComfyUI of their own (new enough, with a usable python environment),
    // use it from here on: the checks below then look for our models/nodes inside it. A too-old one
    // is only reported when an AI module install is actually started.
    ComfyUILocation::adoptExistingQuietly(installDir);
    bool isfluxinstalled = ComfyUIInstaller::isFluxKleinInstalled(installDir);
    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    bool isltxbf16installed = ComfyUIInstaller::isLtxBF16Installed(installDir);
    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    bool isltxnvfp4installed = ComfyUIInstaller::isLtxNVFP4Installed(installDir);
    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    bool isltxgguf_installed = ComfyUIInstaller::isLtxGGUFInstalled(installDir);
    installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
    bool isflashvsrinstalled = VideoUpscalingInstaller::isFlashVSRInstalled(installDir);
    installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
    bool isedvrinstalled = VideoUpscalingInstaller::isEDVRInstalled(installDir);
    installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
    bool isrealesrganinstalled = RealESRGANInstaller::isAllModelsInstalled(installDir);
    installDir = ReCoNetInstaller::getDefaultPythonDir();
    bool isreconetinstalled = ReCoNetInstaller::isFullyInstalled();
    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    bool issaminstalled = SAMInstaller::isSAMInstalled(installDir);

    // LTX variants that were fully installed before the Licon MSR content (LoRA + node pack) was
    // added to the installers now read as NOT installed - flag them so the install screen can mark
    // them "Update: new content - install now.", and show that screen at startup (like the Flux 1
    // Schnell -> Klein upgrade above, but after these flags exist).
    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    bool isltxbf16update = !isltxbf16installed && ComfyUIInstaller::isLtxBF16UpdateAvailable(installDir);
    bool isltxnvfp4update = !isltxnvfp4installed && ComfyUIInstaller::isLtxNVFP4UpdateAvailable(installDir);
    bool isltxgguf_update = !isltxgguf_installed && ComfyUIInstaller::isLtxGGUFUpdateAvailable(installDir);
    if (isltxbf16update || isltxnvfp4update || isltxgguf_update) {
        mainprogram->displayplugins = 2;
    }
    // The Licon MSR node pack and LoRA are shared by all three LTX variants, so finishing any one
    // install can complete the update for the others too - re-check all three together.
    auto refreshLtxInstallState = [&]() {
        std::string ltxDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
        isltxbf16installed = ComfyUIInstaller::isLtxBF16Installed(ltxDir);
        isltxnvfp4installed = ComfyUIInstaller::isLtxNVFP4Installed(ltxDir);
        isltxgguf_installed = ComfyUIInstaller::isLtxGGUFInstalled(ltxDir);
        isltxbf16update = !isltxbf16installed && ComfyUIInstaller::isLtxBF16UpdateAvailable(ltxDir);
        isltxnvfp4update = !isltxnvfp4installed && ComfyUIInstaller::isLtxNVFP4UpdateAvailable(ltxDir);
        isltxgguf_update = !isltxgguf_installed && ComfyUIInstaller::isLtxGGUFUpdateAvailable(ltxDir);
    };

    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    mainstyleroom->reconetInstalled = isreconetinstalled;
    mainvideogenroom->fluxinstalled = isfluxinstalled;
    mainvideogenroom->ltxBF16Installed = isltxbf16installed;
    mainvideogenroom->ltxNVFP4Installed = isltxnvfp4installed;
    mainvideogenroom->ltxGGUFInstalled = isltxgguf_installed;
    mainsegmentationroom->samInstalled = issaminstalled;
    mainvideogenroom->rebuildBackendOptions();

#ifdef RECONET_TRAINING_ENABLED
    // Initialize ReCoNet trainer (needs the scripts deployed above and programData set). Only when ReCoNet
    // is installed: without its Python/PyTorch this can only fail. A first-time ReCoNet install does this
    // init as its own last step (see the optional AI modules screen).
    if (mainstyleroom->reconetTrainer && isreconetinstalled) {
        if (!mainstyleroom->reconetTrainer->initialize()) {
            std::cerr << "[ERROR] Failed to initialize ReCoNet trainer: "
                      << mainstyleroom->reconetTrainer->getLastError() << std::endl;
        }
    }
#endif

#ifndef MACOS
    // mainwindow was created hidden (see its SDL_CreateWindow); show it first, so it covers the splash without a gap
    SDL_ShowWindow(mainprogram->mainwindow);
#endif
    SDL_DestroyWindow(mainprogram->splashwindow);
    // splashwindow was explicitly raised/focused above; destroying it
    // doesn't reliably hand key-window/input-focus status to mainwindow
    // (especially on macOS/Cocoa, unlike X11/Windows in many cases) —
    // without this, mainwindow can end up visible but never receiving
    // mouse/keyboard events.
    SDL_RaiseWindow(mainprogram->mainwindow);
    SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    mainprogram->attach_main_hdr();
#ifdef MACOS
    // Re-apply now that mainwindow, not splashwindow, is genuinely the
    // active/key window. The Dock showing as permanently visible at startup
    // (only starting to auto-hide after specific external app-launch events)
    // turned out to be an artifact of launching the raw binary directly
    // (bypassing LaunchServices/proper .app-bundle launch) during testing,
    // not a real bug when launched normally — so no longer forcing a
    // fullscreen drop-out/re-entry here, which caused a visible startup
    // flicker. installActivationSelfHeal() below is kept as cheap, harmless
    // insurance in case anything like it still surfaces in the wild.
    MacWindowUtils::setWindowLevelNormal(mainprogram->mainwindow);
    MacWindowUtils::setPermissiveFullscreenPresentation();
    MacWindowUtils::clearFullScreenPrimaryBehavior(mainprogram->mainwindow);
    // The Dock was still observed to only actually start auto-hiding after
    // specific external activation events (e.g. launching App Store from the
    // Dock, but not switching to an already-running app like Agenda) rather
    // than anything reliably reproducible here at startup — self-heal on
    // every future activation instead of chasing the exact trigger.
    MacWindowUtils::installActivationSelfHeal(mainprogram->mainwindow);
#endif


    while (!quit) {

        // Copy file dialog results with mutex protection
        std::string localPath;
        std::vector<std::string> localPaths;
        std::string localPathto;
        {
            std::lock_guard<std::mutex> lock(mainprogram->pathmutex);
            localPath = pathtoplatform(mainprogram->path);
            localPaths = mainprogram->paths;
            for (int i = 0; i < localPaths.size(); i++) {
                localPaths[i] = pathtoplatform(localPaths[i]);
            }
            localPathto = mainprogram->pathto;
        }

        if (localPath != "" || localPaths.size()) {
            if (localPathto == "ADDSEARCHDIR") {
                if (localPath != "") {
                    mainprogram->prefsearchdirs->push_back(localPath);
                }
                mainprogram->filereqon = false;
            }
            else if (localPathto == "OPENFILESLAYER") {
                if (localPaths.size() > 0) {
                    std::string str(localPaths[0]);
                    mainprogram->currfilesdir = dirname(str);
                    mainprogram->pathscount = 0;
                    mainprogram->fileslay = mainprogram->loadlay;
                    mainprogram->openfileslayers = true;
                }
            } else if (localPathto == "OPENFILESSTACK") {
                if (localPaths.size()) {
                    std::string str(localPaths[0]);
                    mainprogram->currfilesdir = dirname(str);
                    mainprogram->pathscount = 0;
                    mainprogram->openfileslayers = true;
                }
            } else if (localPathto == "OPENFILESQUEUE") {
                if (localPaths.size()) {
                    std::string str(localPaths[0]);
                    mainprogram->currfilesdir = dirname(str);
                    mainprogram->pathscount = 0;
                    mainprogram->fileslay = mainprogram->loadlay;
                    for (Clip *clip: *mainprogram->fileslay->clips) {
                        delete clip;
                    }
                    mainprogram->fileslay->clips->clear();
                    Clip *clip = new Clip;  // empty never-active clip at queue end for adding to queue from the GUI
                    clip->insert(mainprogram->fileslay, mainprogram->fileslay->clips->end());
                    if (mainmix->addlay) {
                        std::vector<Layer*>& lvecpre = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck]->masks : choose_layers(mainmix->mousedeck);
                        std::vector<Layer*>& lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck]->masks : lvecpre;
                        mainprogram->fileslay = mainmix->add_layer(lvec, lvec.size());
                        mainmix->addlay = false;
                    }
                    mainprogram->fileslay->cliploading = true;
                    mainprogram->openfilesqueue = true;
                }
            } else if (localPathto == "OPENFILESCLIP") {
                if (localPaths.size()) {
                    std::string str(localPaths[0]);
                    mainprogram->currfilesdir = dirname(str);
                    mainprogram->clipfilescount = 0;
                    mainprogram->clipfileslay->cliploading = true;
                    mainprogram->openclipfiles = true;
                }
            } else if (localPathto == "OPENSHELF") {
                mainprogram->currshelfdir = dirname(localPath);
                //mainprogram->project->save(mainprogram->project->path);
                mainmix->mouseshelf->open(localPath);
            } else if (localPathto == "SAVESHELF") {
                mainprogram->currshelfdir = dirname(localPath);
                mainmix->mouseshelf->save(mainprogram->currshelfdir + remove_extension(basename(localPath)) + ".shelf");
            } else if (localPathto == "OPENFILESSHELF") {
                if (localPaths.size()) {
                    mainprogram->currfilesdir = dirname(localPaths[0]);
                    mainprogram->openfilesshelf = true;
                    mainprogram->shelffilescount = 0;
                    mainprogram->shelffileselem = mainmix->mouseshelfelem;
                }
            } else if (localPathto == "SAVESTATE") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->save_state(localPath, false);
            } else if (localPathto == "SAVEMIX") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->save_mix(localPath, mainprogram->prevmodus, true);
            } else if (localPathto == "SAVEDECK") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->save_deck(localPath, true, true);
            } else if (localPathto == "OPENDECK") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->open_deck(localPath, 1);
            } else if (localPathto == "SAVELAYFILE") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->save_layerfile(localPath, mainmix->mouselayer, 1, 0);
            }
            else if (localPathto == "OPENSTATE") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->open_state(localPath);
            } else if (localPathto == "OPENMIX") {
                mainprogram->currelemsdir = dirname(localPath);
                mainmix->open_mix(localPath, true);
            } else if (localPathto == "OPENFILESBIN") {
                if (localPaths.size()) {
                    mainprogram->currfilesdir = dirname(localPaths[0]);
                    binsmain->openfilesbin = true;
                }
            } else if (localPathto == "OPENBIN") {
                if (localPaths.size() > 0) {
                    mainprogram->currbinsdir = dirname(localPaths[0]);
                    binsmain->importbins = true;
                    binsmain->binscount = 0;
                }
            } else if (localPathto == "SAVEBIN") {
                mainprogram->currbinsdir = dirname(localPath);
                std::string src = pathtoplatform(mainprogram->project->binsdir + binsmain->currbin->name + "/");
                std::string dest = pathtoplatform(
                        dirname(localPath) + remove_extension(basename(localPath)) + "/");
                if (exists(dest)) {
                    safe_remove(dest + remove_extension(basename(localPath)) + ".bin");
                    safe_remove_all(dest);
                }
                copy_dir(src, dest);
                std::string bupaths[144];
                for (int j = 0; j < 12; j++) {
                    for (int i = 0; i < 12; i++) {
                        BinElement *binel = binsmain->currbin->elements[i * 12 + j];
                        std::string s =
                                dirname(localPath) + remove_extension(basename(localPath)) + "/";
                        bupaths[i * 12 + j] = binel->absjpath;\
                        if (binel->absjpath != "") {
                            binel->absjpath = s + basename(binel->absjpath);
                            binel->jpegpath = binel->absjpath;
                            binel->reljpath = safe_relative(binel->absjpath, s);
                        }
                    }
                }
                binsmain->save_bin(
                        find_unused_filename(remove_extension(basename(localPath)), dirname(localPath),
                                             ".bin"));
                for (int j = 0; j < 12; j++) {
                    for (int i = 0; i < 12; i++) {
                        BinElement *binel = binsmain->currbin->elements[i * 12 + j];
                        bupaths[i * 12 + j] = binel->absjpath;
                        binel->absjpath = bupaths[i * 12 + j];
                        binel->jpegpath = binel->absjpath;
                        binel->reljpath = safe_relative(binel->absjpath,
                                                                    mainprogram->project->binsdir);
                    }
                }
            } else if (localPathto == "CHOOSEDIR") {
                mainprogram->choosedir = localPath + "/";
                //std::string driveletter1 = str.substr(0, 1);
                //std::string onnxpath = std::filesystem::canonical(mainprogram->docpath).generic_string();
                //std::string driveletter2 = onnxpath.substr(0, 1);
                //if (driveletter1 == driveletter2) {
                //	mainprogram->choosedir = std::filesystem::relative(str, mainprogram->docpath).generic_string() + "/";
                //}
                //else {
                //	mainprogram->choosedir = str + "/";
                //}
            } else if (localPathto == "OPENAUTOSAVE") {
                //std::string p = dirname(localPath);
                if (exists(localPath)) {
                    mainprogram->openautosave = true;
                    if (!mainprogram->inautosave) {
                        mainprogram->project->bupp = mainprogram->project->path;
                        mainprogram->project->bupn = mainprogram->project->name;
                        mainprogram->project->bubd = mainprogram->project->binsdir;
                        mainprogram->project->busd = mainprogram->project->shelfdir;
                        mainprogram->project->burd = mainprogram->project->recdir;
                        //mainprogram->project->buad = mainprogram->project->autosavedir;
                        mainprogram->project->bued = mainprogram->project->elementsdir;
                    }
                    std::string ext = localPath.substr(localPath.length() - 7, std::string::npos);

                    mainprogram->project->open(localPath, true);

                    mainprogram->openautosave = false;
                }
            } else if (localPathto == "NEWPROJECT") {
                mainprogram->currprojdir = dirname(localPath);
                mainmix->new_state();
#ifdef POSIX
                mainprogram->project->newp(localPath + "/" + basename(localPath));
#endif
#ifdef WINDOWS
                mainprogram->project->newp(localPath + "\\" + basename(localPath));
#endif
                mainprogram->undo_redo_save();
            } else if (localPathto == "OPENPROJECT") {
                std::string p = dirname(localPath);
                if (exists(localPath)) {
                    mainprogram->project->open(localPath, false);
                    mainprogram->currprojdir = dirname(p.substr(0, p.length() - 1));
                }
            } else if (localPathto == "SAVEPROJECT") {
                mainprogram->project->save_as();
            } else if (localPathto == "FFGLFILE") {
                mainprogram->ffglfiledir = dirname(localPath);
                mainmix->mouseparam->oldvaluestr = mainmix->mouseparam->valuestr;
                mainmix->mouseparam->valuestr = localPath;
                // UNDO registration
                mainprogram->register_undo(mainmix->mouseparam, nullptr);
            } else if (localPathto == "OPENMAPPING") {
                if (localPath != "") maskmap_open_file(localPath);
            } else if (localPathto == "TCIMPORT") {
                if (localPath != "") timecode_import_csv(localPath);
            } else if (localPathto == "TCEXPORT") {
                if (localPath != "") timecode_export_csv(localPath);
            } else if (localPathto == "OPENFILESSTYLE") {
                if (localPaths.size()) {
                    mainprogram->currfilesdir = dirname(localPaths[0]);
                    mainstyleroom->openfilesstyle = true;
                }
            } else if (localPathto == "OPENSTYLE") {
                if (localPaths.size()) {
                    //mainprogram->currfilesdir = dirname(localPaths[0]);
                    bool found = false;
                    for (auto style : mainstyleroom->styles) {
                        if (pathtoplatform(style->onnxpath) == pathtoplatform(localPath)) {
                            mainstyleroom->currstyle = style;
                            found = true;
                            break;
                        }
                    }
                    if (!found) {
                        mainstyleroom->currstyle = new Style;
                    }
                    mainstyleroom->prepbin->open(localPath);
                    if (!found) {
                        mainstyleroom->updatelists();
                        int pos = std::find(mainprogram->aistylenames.begin(), mainprogram->aistylenames.end(), mainstyleroom->currstyle->name) - mainprogram->aistylenames.begin();
                        if (pos > mainstyleroom->stylesscroll + 21) {
                            mainstyleroom->stylesscroll += pos - mainstyleroom->stylesscroll + 21;
                        }
                    }
                }
            } else if (localPathto == "OPENVIDEOGENIMAGE") {
                mainprogram->currfilesdir = dirname(localPath);
                switch (mainvideogenroom->menuboxnr) {
                    case 0:
                        mainvideogenroom->inputImagePath = localPath;
                        mainvideogenroom->loadFirstFramePreview(localPath, mainvideogenroom->inputImageTex);
                        mainvideogenroom->syncEditImageDimensionsFromInput();
                        break;
                    case 1:
                        mainvideogenroom->controlNetImagePath = localPath;
                        if (isimage(localPath)) {
                            Layer *lay = new Layer(true);
                            get_imagetex(lay, localPath);
                            mainvideogenroom->controlNetImageTex = mainprogram->get_tex(lay);
                        }
                        break;
                    case 2:
                        mainvideogenroom->styleImagePath = localPath;
                        if (isimage(localPath)) {
                            Layer *lay = new Layer(true);
                            get_imagetex(lay, localPath);
                            mainvideogenroom->styleImageTex = mainprogram->get_tex(lay);
                        }
                        break;
                    case 10:
                    case 11:
                    case 12:
                    case 13:
                    case 30:
                    case 31:
                    case 32:
                    case 33:
                    case 34:
                    case 35: {
                        if (isimage(localPath) || isvideo(localPath)) {
                            GLuint* texPtr = nullptr;
                            std::string* pathPtr = nullptr;
                            switch (mainvideogenroom->menuboxnr) {
                                case 10: texPtr = &mainvideogenroom->style1ImageTex;  pathPtr = &mainvideogenroom->style1ImagePath;  break;
                                case 11: texPtr = &mainvideogenroom->style2ImageTex;  pathPtr = &mainvideogenroom->style2ImagePath;  break;
                                case 12: texPtr = &mainvideogenroom->style3ImageTex;  pathPtr = &mainvideogenroom->style3ImagePath;  break;
                                case 13: texPtr = &mainvideogenroom->style4ImageTex;  pathPtr = &mainvideogenroom->style4ImagePath;  break;
                                case 30: texPtr = &mainvideogenroom->style5ImageTex;  pathPtr = &mainvideogenroom->style5ImagePath;  break;
                                case 31: texPtr = &mainvideogenroom->style6ImageTex;  pathPtr = &mainvideogenroom->style6ImagePath;  break;
                                case 32: texPtr = &mainvideogenroom->style7ImageTex;  pathPtr = &mainvideogenroom->style7ImagePath;  break;
                                case 33: texPtr = &mainvideogenroom->style8ImageTex;  pathPtr = &mainvideogenroom->style8ImagePath;  break;
                                case 34: texPtr = &mainvideogenroom->style9ImageTex;  pathPtr = &mainvideogenroom->style9ImagePath;  break;
                                default: texPtr = &mainvideogenroom->style10ImageTex; pathPtr = &mainvideogenroom->style10ImagePath; break;
                            }
                            *pathPtr = localPath;
                            mainvideogenroom->loadFirstFramePreview(localPath, *texPtr);
                        }
                        break;
                    }
                    case 14:
                        if (isimage(localPath) || isvideo(localPath)) {
                            mainvideogenroom->lastFrameImagePath = localPath;
                            mainvideogenroom->loadFirstFramePreview(localPath, mainvideogenroom->lastFrameImageTex);
                        }
                        break;
                    case 20:
                    case 21:
                    case 22:
                    case 23: {
                        // CONTROL accepts video too (Union Control mode's structural guide signal
                        // is a frame-aligned control video, e.g. a depth-map sequence), previewed
                        // via its first frame like the main input box does.
                        if (isimage(localPath) || isvideo(localPath)) {
                            GLuint* texPtr = nullptr;
                            std::string* pathPtr = nullptr;
                            if (mainvideogenroom->menuboxnr == 20) {
                                texPtr = &mainvideogenroom->loraControl1ImageTex;
                                pathPtr = &mainvideogenroom->loraControl1ImagePath;
                            } else if (mainvideogenroom->menuboxnr == 21) {
                                texPtr = &mainvideogenroom->loraControl2ImageTex;
                                pathPtr = &mainvideogenroom->loraControl2ImagePath;
                            } else if (mainvideogenroom->menuboxnr == 22) {
                                texPtr = &mainvideogenroom->loraControl3ImageTex;
                                pathPtr = &mainvideogenroom->loraControl3ImagePath;
                            } else {
                                texPtr = &mainvideogenroom->loraControl4ImageTex;
                                pathPtr = &mainvideogenroom->loraControl4ImagePath;
                            }
                            *pathPtr = localPath;
                            mainvideogenroom->loadFirstFramePreview(localPath, *texPtr);
                        }
                        break;
                    }
                    case 24:
                    case 25:
                    case 26:
                    case 27: {
                        if (isimage(localPath)) {
                            int w, h;
                            auto imgData = ImageLoader::loadImageRGBA(localPath, &w, &h);
                            if (!imgData.empty()) {
                                GLuint* texPtr = nullptr;
                                std::string* pathPtr = nullptr;
                                if (mainvideogenroom->menuboxnr == 24) {
                                    texPtr = &mainvideogenroom->loraContent1ImageTex;
                                    pathPtr = &mainvideogenroom->loraContent1ImagePath;
                                } else if (mainvideogenroom->menuboxnr == 25) {
                                    texPtr = &mainvideogenroom->loraContent2ImageTex;
                                    pathPtr = &mainvideogenroom->loraContent2ImagePath;
                                } else if (mainvideogenroom->menuboxnr == 26) {
                                    texPtr = &mainvideogenroom->loraContent3ImageTex;
                                    pathPtr = &mainvideogenroom->loraContent3ImagePath;
                                } else {
                                    texPtr = &mainvideogenroom->loraContent4ImageTex;
                                    pathPtr = &mainvideogenroom->loraContent4ImagePath;
                                }
                                *pathPtr = localPath;
                                if (*texPtr == (GLuint)-1) glGenTextures(1, texPtr);
                                glBindTexture(GL_TEXTURE_2D, *texPtr);
                                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, imgData.data());
                                glBindTexture(GL_TEXTURE_2D, 0);
                                mainprogram->texsizemap[*texPtr] = {w, h};
                            }
                        }
                        break;
                    }
                    case 28:
                        if (isimage(localPath) || isvideo(localPath)) {
                            mainvideogenroom->contentImagePath = localPath;
                            mainvideogenroom->loadFirstFramePreview(localPath, mainvideogenroom->contentImageTex);
                        }
                        break;
                }
                mainvideogenroom->menuboxnr = -1;
            } else if (localPathto == "INSTALLVIDEOGENLORA") {
                std::string comfyInstallDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                ComfyUIInstaller loraInstaller;
                if (loraInstaller.installLocalLora(localPath, comfyInstallDir)) {
                    mainvideogenroom->rebuildLoraOptions();
                } else {
                    std::cerr << "[VideoGenRoom] Failed to install LoRA: "
                              << loraInstaller.getLastError() << std::endl;
                }
            } else if (localPathto == "EXPORTITEM") {
                if (isimage(mainvideogenroom->menuitem->path)) {
                    if (localPath.size() < 4 || localPath.substr(localPath.size() - 4, 4) != ".png") {
                        localPath += ".png";
                    }
                } else {
                    if (localPath.size() < 4 || localPath.substr(localPath.size() - 4, 4) != ".mov") {
                        localPath += ".mov";
                    }
                }
                mainprogram->currfilesdir = dirname(localPath);
                std::string sourcePath = mainvideogenroom->menuitem->path;
                if (copy_file(sourcePath, localPath)) {
                    mainvideogenroom->menuitem->path = localPath;
                }
            } else if (localPathto == "SEGMENTATIONINPUT") {
                if (localPath != "") {
                    mainprogram->currfilesdir = dirname(localPath);
                    mainsegmentationroom->inputVideoPath = localPath;
                    mainsegmentationroom->loadFirstFramePreview(localPath, 0);
                }
            } else if (localPathto == "EXPORTSEGMENTATION") {
                if (localPath != "") {
                    mainprogram->currfilesdir = dirname(localPath);
                    mainsegmentationroom->startExport(localPath);
                }
            } else if (localPathto == "EXPORTBINEL") {
                if (localPath != "") {
                    mainprogram->currfilesdir = dirname(localPath);
                    std::string srcExt = std::filesystem::path(binsmain->exportbinelpath).extension().string();
                    std::string dstExt = std::filesystem::path(localPath).extension().string();
                    std::string destPath = localPath;
                    if (dstExt != srcExt) destPath += srcExt;
                    std::filesystem::copy_file(binsmain->exportbinelpath, destPath,
                                               std::filesystem::copy_options::overwrite_existing);
                    if (binsmain->menuactbinel) {
                        binsmain->menuactbinel->path = destPath;
                        binsmain->menuactbinel->name = remove_extension(basename(destPath));
                    }
                }
            }

            {
                std::lock_guard<std::mutex> lock(mainprogram->pathmutex);
                mainprogram->path = "";
                mainprogram->pathto = "";
            }
        }
        // else mainprogram->blocking = false;

        {
            // give back the mouse that was hidden from the program during a loopstation curve drag
            LoopCurveEditor *curveeditor = lpcurveeditor();
            if (curveeditor->hid) {
                mainprogram->mx = curveeditor->rmx;
                mainprogram->my = curveeditor->rmy;
                mainprogram->leftmousedown = curveeditor->rdown;
                curveeditor->hid = false;
            }
        }
        mainprogram->mousewheel = 0;
        mainprogram->uiinput = false;
        {
            // typing in a menu filters its entries (handle_menu): keep the filters of the menus that were displayed
            // in the last frame, forget the others
            mainprogram->menuopen = !mainprogram->menusseen.empty();
            for (auto it = mainprogram->menufilter.begin(); it != mainprogram->menufilter.end();) {
                if (!mainprogram->menusseen.count(it->first)) it = mainprogram->menufilter.erase(it);
                else ++it;
            }
            mainprogram->menusseen.clear();
            mainprogram->menukey = 0;
        }
#ifdef MACOS
        {
            // Text input follows the edit state and the keyboard focus, whatever started or stopped it.  On the Mac SDL has
            // one text field for all windows: a stop on one window takes it away from the others, and a window that is still
            // flagged as taking text then gets no key presses at all (not even shortcuts).  So: off on every window that
            // shouldn't have it, and (again) on the focused one while editing, if the field isn't there.
            SDL_Window *focus = SDL_GetKeyboardFocus();
            {
                // (in the log: a run that ignores the keyboard shows here who had it)
                static std::string lastkeyboard;
                const std::string keyboard = MacWindowUtils::keyboardState() + (focus ? ", SDL focus yes" : ", SDL focus NONE");
                if (keyboard != lastkeyboard) {
                    lastkeyboard = keyboard;
                    printf("[keyboard] %s\n", keyboard.c_str());
                    fflush(stdout);
                }
            }
            const bool wanttext = mainprogram->renaming != EDIT_NONE;
            SDL_Window *wins[] = {mainprogram->mainwindow, mainprogram->prefwindow, mainprogram->config_midipresetswindow,
                                  mainprogram->requesterwindow, binsmain->win};
            for (SDL_Window *win : wins) {
                if (win && (!wanttext || win != focus) && SDL_TextInputActive(win)) SDL_StopTextInput(win);
            }
            if (wanttext && focus && (!SDL_TextInputActive(focus) || !MacWindowUtils::hasTextEditor(focus))) {
                SDL_StopTextInput(focus);
                SDL_StartTextInput(focus);
            }
        }
#else
        if (binsmain->floating && binsmain->floatset && binsmain->win) {
            // text edits are started on the main window, but a click in the floating window gives that one the keyboard
            // focus, and SDL only sends text input to a focused window that has it on: follow the edit state
            const bool wanttext = mainprogram->renaming != EDIT_NONE;
            if (wanttext != SDL_TextInputActive(binsmain->win)) {
                if (wanttext) SDL_StartTextInput(binsmain->win);
                else SDL_StopTextInput(binsmain->win);
            }
        }
#endif
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            //SDL_PumpEvents();
            if (e.type != SDL_EVENT_MOUSE_MOTION || e.motion.state != 0) {
                mainprogram->uiinput = true;
            }
            if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                if (!mainprogram->prefon && !mainprogram->midipresets) {
                    // activate focus on window when its entered (for dragndrop between windows)
                    if (e.window.windowID == SDL_GetWindowID(mainprogram->mainwindow)) {
                        if (mainprogram->mouse_exited_mainwindow_top()) {
                            // for when a linux grahical environment has a top bar
                            // resolved in the top menu code, after the enter event of the window
                            // the mouse went into (if it's one of ours) has been processed too
                            mainprogram->pendingexittop = true;
                        }
                        // (not when it is on another display: it overlaps nothing there, and raising it takes the focus from
                        // this window, which a click in it gives anyway)
                        if (binsmain->floating) SDL_RaiseWindow(binsmain->win);
                    }
                    if (binsmain->floating) {
                        if (e.window.windowID == SDL_GetWindowID(binsmain->win)) {
                            if (mainprogram->mouse_exited_mainwindow_top(true)) mainprogram->floatpendingexittop = true;
                            SDL_RaiseWindow(mainprogram->mainwindow);
                            binsmain->inbinwin = false;
                        }
                    }
                }
            } else if (e.type == SDL_EVENT_WINDOW_MOUSE_ENTER) {
                if (e.window.windowID == SDL_GetWindowID(mainprogram->mainwindow)) {
                    mainprogram->exitedtop = false;
                    mainprogram->pendingexittop = false;
                    mainprogram->floatexitedtop = false;
                    mainprogram->floatpendingexittop = false;
                }
                if (binsmain->floating) {
                    if (e.window.windowID == SDL_GetWindowID(binsmain->win)) {
                        mainprogram->floatexitedtop = false;
                        mainprogram->floatpendingexittop = false;
                        binsmain->inbinwin = true;
                    }
                }
            }

                if (mainprogram->renaming == EDIT_TCCELL && timecode_field_edit_event(e)) continue;

                if (mainprogram->renaming != EDIT_NONE) {
                    std::string old = mainprogram->inputtext;
                    clamp_text_cursor();
                    const int oldcursor = mainprogram->cursorpos0;
                    // (a text that isn't the one we followed: another edit has started)
                    if (old != textUndoLast) text_undo_reset();
                    if (oldcursor != textUndoLastCursor) textUndoLastKind = 0;
                    int c1 = mainprogram->cursorpos1;
                    int c2 = mainprogram->cursorpos2;
                    if (c2 < c1) {
                    std::swap(c1, c2);
                }
                const bool hadselection = (c1 != -1);
                bool textundone = false;
                int changekind = 0;
                const bool undomod = (SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD) != 0;
                if (e.type == SDL_EVENT_TEXT_INPUT) {
                    // (ctrl/cmd + z or y is no text)
                    if (undomod && (e.text.text[0] == 'z' || e.text.text[0] == 'Z' || e.text.text[0] == 'y' || e.text.text[0] == 'Y')) {
                        textundone = true;
                    }
                    else if (!hadselection && strlen(e.text.text) == 1 && e.text.text[0] != ' ') changekind = 1;
                }
                if (e.type == SDL_EVENT_KEY_DOWN && undomod && (e.key.key == SDLK_Z || e.key.key == SDLK_Y)) {
                    const bool redo = (e.key.key == SDLK_Y) || (SDL_GetModState() & SDL_KMOD_SHIFT);
                    std::vector<TextUndoStep>& from = redo ? textRedoStack : textUndoStack;
                    std::vector<TextUndoStep>& to = redo ? textUndoStack : textRedoStack;
                    if (!from.empty()) {
                        to.push_back({old, oldcursor});
                        mainprogram->inputtext = from.back().text;
                        mainprogram->cursorpos0 = from.back().cursor;
                        from.pop_back();
                        mainprogram->cursorpos1 = -1;
                        mainprogram->cursorpos2 = -1;
                        clamp_text_cursor();
                    }
                    textundone = true;
                    // the display follows the text that came back
                    mainprogram->cursorpixels = -1;
                }
                if (textundone) {
                    textUndoLast = mainprogram->inputtext;
                    textUndoLastCursor = mainprogram->cursorpos0;
                    textUndoLastKind = 0;
                }
                else if (e.type == SDL_EVENT_KEY_DOWN && !hadselection &&
                         (e.key.key == SDLK_BACKSPACE || e.key.key == SDLK_DELETE)) {
                    changekind = 2;
                }
                if (e.type == SDL_EVENT_TEXT_INPUT && !textundone) {
                    /* Add new text onto the end of our text */
                    if (!((e.text.text[0] == 'c' || e.text.text[0] == 'C') &&
                          (e.text.text[0] == 'v' || e.text.text[0] == 'V') && SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD)) {
                        if (c1 != -1) {
                            mainprogram->cursorpos0 = c1;
                        } else {
                            c1 = mainprogram->cursorpos0;
                            c2 = mainprogram->cursorpos0;
                        }
                        std::string part = mainprogram->inputtext.substr(c2, mainprogram->inputtext.length() - c2);
                        mainprogram->inputtext = mainprogram->inputtext.substr(0, c1) + e.text.text + part;
                        mainprogram->cursorpos0++;
                        mainprogram->cursorpos1 = -1;
                        mainprogram->cursorpos2 = -1;
                    }
                }
                if (e.type == SDL_EVENT_KEY_DOWN) {
                    //Handle select all
                    if (e.key.key == SDLK_A && SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD &&
                        !mainprogram->inputtext.empty()) {
                        mainprogram->cursorpos1 = 0;
                        mainprogram->cursorpos2 = mainprogram->inputtext.length();
                        mainprogram->cursorpos0 = mainprogram->inputtext.length();
                        // the next click drops the selection (instead of extending it)
                        mainprogram->cursorreset = true;
                        mainprogram->cursortemp1 = -1;
                        mainprogram->cursortemp2 = -1;
                    }
                    //Handle cursor left/right
                    if (e.key.key == SDLK_LEFT && mainprogram->cursorpos0 > 0) {
                        mainprogram->cursorpos0--;
                    }
                    if (e.key.key == SDLK_RIGHT && mainprogram->cursorpos0 < mainprogram->inputtext.length()) {
                        mainprogram->cursorpos0++;
                    }
                    //Handle cursor up/down (for multi-line input)
                    if (e.key.key == SDLK_UP) {
                        mainprogram->arrowup = true;
                    }
                    if (e.key.key == SDLK_DOWN) {
                        mainprogram->arrowdown = true;
                    }
                    //Handle backspace
                    if (e.key.key == SDLK_BACKSPACE && mainprogram->inputtext.length() > 0) {
                        if (c1 != -1) {
                            mainprogram->cursorpos0 = c1;
                        } else if (mainprogram->cursorpos0 != 0) {
                            mainprogram->cursorpos0--;
                            c1 = mainprogram->cursorpos0;
                            c2 = mainprogram->cursorpos0 + 1;
                        }
                        if (!((c1 == -1) && mainprogram->cursorpos0 == 0)) {
                            mainprogram->inputtext = mainprogram->inputtext.substr(0, c1) +
                                                     mainprogram->inputtext.substr(c2, mainprogram->inputtext.length() -
                                                                                       c2);
                        }
                        mainprogram->cursorpos1 = -1;
                        mainprogram->cursorpos2 = -1;
                    }
                    //Handle delete
                    if (e.key.key == SDLK_DELETE && mainprogram->inputtext.length() > 0) {
                        if (c1 != -1) {
                            mainprogram->cursorpos0 = c1;
                        } else if (mainprogram->cursorpos0 != mainprogram->inputtext.length()) {
                            c1 = mainprogram->cursorpos0;
                            c2 = mainprogram->cursorpos0 + 1;
                        }
                        if (!((c1 == -1) && mainprogram->cursorpos0 == mainprogram->inputtext.length())) {
                            mainprogram->inputtext = mainprogram->inputtext.substr(0, c1) +
                                                     mainprogram->inputtext.substr(c2, mainprogram->inputtext.length() -
                                                                                       c2);
                        }
                        mainprogram->cursorpos1 = -1;
                        mainprogram->cursorpos2 = -1;
                    }
                        //Handle cut
                    else if (e.key.key == SDLK_X && SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD) {
                        if (mainprogram->cursorpos1 != -1) {
                            SDL_SetClipboardText(mainprogram->inputtext.substr(c1, c2 - c1).c_str());
                            if (c1 != -1) {
                                mainprogram->cursorpos0 = c1;
                            } else if (mainprogram->cursorpos0 != 0) {
                                mainprogram->cursorpos0--;
                                c1 = mainprogram->cursorpos0;
                                c2 = mainprogram->cursorpos0 + 1;
                            }
                            mainprogram->inputtext = mainprogram->inputtext.substr(0, c1) +
                                                     mainprogram->inputtext.substr(c2, mainprogram->inputtext.length() -
                                                                                       c2);
                            mainprogram->cursorpos1 = -1;
                            mainprogram->cursorpos2 = -1;
                        }
                    }
                        //Handle copy
                    else if (e.key.key == SDLK_C && SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD) {
                        if (c1 != -1) {
                            SDL_SetClipboardText(mainprogram->inputtext.substr(c1, c2 - c1).c_str());
                        }
                    }
                        //Handle paste
                    else if (e.key.key == SDLK_V && SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD) {
                        if (c1 == -1) {
                            c1 = mainprogram->cursorpos0;
                            c2 = mainprogram->cursorpos0;
                        }
                        std::string clip = SDL_GetClipboardText();
                        mainprogram->inputtext = mainprogram->inputtext.substr(0, c1) + clip +
                                                 mainprogram->inputtext.substr(c2,
                                                                               mainprogram->inputtext.length() - c2);

                        mainprogram->cursorpos0 = c1 + clip.length();
                        mainprogram->cursorpos1 = -1;
                        mainprogram->cursorpos2 = -1;
                    }
                        //Handle return
                    else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) {
                        if (mainprogram->renaming == EDIT_FLOATPARAM) {
                            try {
                                mainmix->adaptnumparam->value = std::stof(mainprogram->inputtext);
                                if (mainmix->adaptnumparam->powertwo)
                                    mainmix->adaptnumparam->value = sqrt(mainmix->adaptnumparam->value);
                                if (mainmix->adaptnumparam->value < mainmix->adaptnumparam->range[0]) {
                                    mainmix->adaptnumparam->value = mainmix->adaptnumparam->range[0];
                                }
                                if (mainmix->adaptnumparam->value > mainmix->adaptnumparam->range[1]) {
                                    mainmix->adaptnumparam->value = mainmix->adaptnumparam->range[1];
                                }
                            }
                            catch (...) {
                                bool dummy = false;
                            }
                            mainmix->adaptnumparam = nullptr;
                        }
                        else if (mainprogram->renaming == EDIT_BINNAME) {
                            for (BinElement *elem: binsmain->currbin->elements) {
                                if (elem->path != "") {
                                    elem->autosavejpegsaved = false;
                                }
                            }
                        }
                        mainmix->adapttextparam = nullptr;
                        mainprogram->renaming = EDIT_NONE;
                        // UNDO registration
                        mainprogram->register_undo(mainmix->adapttextparam, nullptr);
                        mainprogram->recundo = true;
                        end_input();
                        continue;
                    }
                    if (mainprogram->inputtext != old) {
                        if (mainprogram->prefon) {
                            GUIString *gs = mainprogram->prguitextmap[mainprogram->inputtext];
                            if (gs) {
                                for (int i = 0; i < gs->texturevec.size(); i++) {
                                    glDeleteTextures(1, &gs->texturevec[i]);
                                }
                                delete gs;
                                mainprogram->prguitextmap.erase(mainprogram->inputtext);
                            }
                        } else if (!mainprogram->midipresets) {
                            GUIString *gs = mainprogram->tmguitextmap[mainprogram->inputtext];
                            if (gs) {
                                for (int i = 0; i < gs->texturevec.size(); i++) {
                                    glDeleteTextures(1, &gs->texturevec[i]);
                                }
                            }
                            delete gs;
                            mainprogram->tmguitextmap.erase(mainprogram->inputtext);
                        }
                    }
                }
                if (!textundone) {
                    // remember what this change replaced (a run of typed characters, or of deletions, is one step)
                    if (mainprogram->inputtext != old) {
                        if (!(changekind != 0 && changekind == textUndoLastKind && !textUndoStack.empty())) {
                            textUndoStack.push_back({old, oldcursor});
                            if (textUndoStack.size() > 300) textUndoStack.erase(textUndoStack.begin());
                        }
                        textRedoStack.clear();
                        textUndoLastKind = changekind;
                    }
                    else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_TEXT_INPUT) {
                        // (a key that changed nothing, an arrow key say, ends a run)
                        textUndoLastKind = 0;
                    }
                    textUndoLast = mainprogram->inputtext;
                    textUndoLastCursor = mainprogram->cursorpos0;
                }
                if (mainprogram->renaming == EDIT_PROMPT) {
                    mainvideogenroom->promptstr = mainprogram->inputtext;
                }
                if (mainprogram->renaming == EDIT_NEGPROMPT) {
                    mainvideogenroom->negpromptstr = mainprogram->inputtext;
                }
                if (mainprogram->renaming == EDIT_MSRDESC && mainvideogenroom->msrEditIdx >= 0 &&
                    mainvideogenroom->msrEditIdx < 5) {
                    mainvideogenroom->msrDescStr[mainvideogenroom->msrEditIdx] = mainprogram->inputtext;
                }
                if (mainprogram->renaming == EDIT_BINNAME) {
                    binsmain->binrenamemap.erase(binsmain->currbin->name);
                    binsmain->currbin->name = mainprogram->inputtext;
                    binsmain->binrenamemap[binsmain->currbin->name] = binsmain->backupname;
                } else if (mainprogram->renaming == EDIT_BINELEMNAME) {
                    binsmain->renamingelem->name = mainprogram->inputtext;
                } else if (mainprogram->renaming == EDIT_SHELFELEMNAME) {
                    mainprogram->renamingshelfelem->name = mainprogram->inputtext;
                } else if (mainprogram->renaming == EDIT_TEXTPARAM) {
                    mainmix->adapttextparam->valuestr = mainprogram->inputtext;
                } else if (mainprogram->renaming == EDIT_FLOATPARAM) {
                    // No length/precision cap while typing - was truncating
                    // to inputtext.find(".") + 5 characters, but find(".")
                    // returns npos (SIZE_MAX) until a decimal point has been
                    // typed, so that computation wrapped around (unsigned
                    // arithmetic) to effectively "keep only the first 4
                    // characters" for any value typed without a dot yet.
                } else if (mainprogram->renaming == EDIT_STYLENAME) {
                    mainstyleroom->stylename = mainprogram->inputtext;
                }
            }

            //If user closes the window
            if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                if (e.window.windowID == SDL_GetWindowID(mainprogram->mainwindow)) {
                    quit = true;
                }
                if (mainprogram->config_midipresetswindow) {
                    if (e.window.windowID == SDL_GetWindowID(mainprogram->config_midipresetswindow)) {
                        mainprogram->midipresets = false;
                        mainprogram->tmlearn = TM_NONE;
                        mainprogram->drawnonce = false;
                        SDL_HideWindow(mainprogram->config_midipresetswindow);
                    }
                }
                if (mainprogram->prefwindow) {
                    if (e.window.windowID == SDL_GetWindowID(mainprogram->prefwindow)) {
                        mainprogram->prefon = false;
                        mainprogram->drawnonce = false;
                        SDL_HideWindow(mainprogram->prefwindow);
                    }
                }
                for (int i = 0; i < mainprogram->mixwindows.size(); i++) {
                    if (e.window.windowID == SDL_GetWindowID(mainprogram->mixwindows[i]->win)) {
                        SDL_DestroyWindow(mainprogram->mixwindows[i]->win);
                        mainprogram->mixwindows[i]->closethread = true;
                        while (mainprogram->mixwindows[i]->closethread) {
                            mainprogram->mixwindows[i]->syncnow = true;
                            mainprogram->mixwindows[i]->sync.notify_all();
                        }
                        delete mainprogram->mixwindows[i]->hdr;
                        mainprogram->mixwindows[i]->hdr = nullptr;
                        mainprogram->mixwindows.erase(mainprogram->mixwindows.begin() + i);
                    }
                }
            }

            // While a menu is displayed, character keys (and backspace) are for the menu: they filter its entries
            // and don't trigger anything else (modifier keys and ctrl/cmd combinations are left alone).
            if (mainprogram->renaming == EDIT_NONE && mainprogram->menuopen &&
                (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) &&
                !(SDL_GetModState() & EWOC_KMOD_CTRL_OR_CMD)) {
                const SDL_Keycode menukc = e.key.key;
                const bool menuchar = (menukc > 32 && menukc < 127);
                if (menuchar || menukc == SDLK_BACKSPACE || menukc == SDLK_DELETE || menukc == SDLK_SPACE) {
                    if (e.type == SDL_EVENT_KEY_DOWN) {
                        if (menuchar) mainprogram->menukey = std::tolower((int) menukc);
                        else if (menukc == SDLK_BACKSPACE) mainprogram->menukey = -1;
                    }
                    continue;
                }
            }

            //If user presses any key
            mainprogram->del = 0;
            if (mainprogram->renaming == EDIT_NONE) {
                if (e.type == SDL_EVENT_KEY_DOWN) {
                    // SDL doesn't translate Ctrl to Command on macOS (they're
                    // distinct SDL_KMOD_CTRL/SDL_KMOD_GUI flags) — on macOS Cmd is
                    // Ctrl program-wide (mainprogram->ctrl-gated shortcuts, save,
                    // selecting, etc.); the real Ctrl key is only used for opening
                    // menus (ctrl+click = right click) and doesn't set it.
#ifdef MACOS
                    if (e.key.key == SDLK_LGUI || e.key.key == SDLK_RGUI) {
#else
                    if (e.key.key == SDLK_LCTRL || e.key.key == SDLK_RCTRL) {
#endif
                        mainprogram->ctrl = true;
                    }
                    if (e.key.key == SDLK_LSHIFT || e.key.key == SDLK_RSHIFT) {
                        mainprogram->shift = true;
                    }
                    if (e.key.key == SDLK_LALT || e.key.key == SDLK_RALT) {
                        mainprogram->alt = true;
                    }
                    if (mainprogram->ctrl) {
                        if (e.key.key == SDLK_S && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                            mainprogram->pathto = "SAVEPROJECT";
                            std::thread filereq(&Program::get_outname, mainprogram, "Save project",
                                                "application/ewocvj2-project", std::filesystem::canonical(
                                            mainprogram->currprojdir).generic_string());
                            filereq.detach();
                        }
                        if (e.key.key == SDLK_O && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                            mainprogram->pathto = "OPENPROJECT";
                            std::thread filereq(&Program::get_inname, mainprogram, "Open project",
                                                "application/ewocvj2-project", std::filesystem::canonical(
                                            mainprogram->currprojdir).generic_string());
                            filereq.detach();
                        }
                        if (e.key.key == SDLK_N && !mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                            mainmix->new_file(2, 1, true);
                        }
                        // (layer warp mode has its own undo/redo)
                        if ((e.key.key == SDLK_Z || e.key.key == SDLK_Y) && mainprogram->layerwarp && mainprogram->mixroom) {
                            if (e.key.key == SDLK_Z) layerwarp_undo();
                            else layerwarp_redo();
                        }
                        // (the Mapping view has its own undo/redo of outline edits)
                        else if ((e.key.key == SDLK_Z || e.key.key == SDLK_Y) && mainprogram->mapview && mainprogram->mixroom) {
                            if (e.key.key == SDLK_Z) maskmap_undo();
                            else maskmap_redo();
                        }
                        // (undoing back to the step that opened the curve editor cancels the edit)
                        else if (e.key.key == SDLK_Z && lpcurveeditor()->active && mainprogram->curve_open_next()) {
                            lpcurveeditor()->cancel();
                        }
                        else if (e.key.key == SDLK_Z && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {  // UNDO
                            if (mainprogram->undoon && !loopstation->foundrec) {
                                if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                                    mainprogram->undoskipped = true;
                                    mainprogram->waitfortempmap = true;
                                    if (mainprogram->undomapvec[mainprogram->undopos - 1].size() &&
                                            mainprogram->undopbpos > 1)
                                    {
                                        int count = mainprogram->undopbpos;
                                        while (mainprogram->undomapvec[mainprogram->undopos - 1].size() &&
                                                mainprogram->undopbpos > 1)
                                        {
                                            mainprogram->undo_redo_parbut(-2);
                                            mainprogram->undopbpos--;
                                            if (--count == 1)
                                            {
                                                break;
                                            }
                                            if (!mainprogram->undoskipped || mainprogram->undopbpos == 1)
                                            {
                                                break;
                                            }
                                        }
                                    }
                                    if (mainprogram->undoskipped && mainprogram->undopaths.size() && mainprogram->undopos > 1) {
                                        mainprogram->project->bupp = mainprogram->project->path;
                                        mainprogram->project->bupn = mainprogram->project->name;
                                        mainprogram->project->bubd = mainprogram->project->binsdir;
                                        mainprogram->project->busd = mainprogram->project->shelfdir;
                                        mainprogram->project->burd = mainprogram->project->recdir;
                                        mainprogram->project->buad = mainprogram->project->autosavedir;
                                        mainprogram->project->bued = mainprogram->project->elementsdir;

                                        mainprogram->project->open(mainprogram->undopaths[mainprogram->undopos - 2],
                                                                   false,
                                                                   false, true);
                                        mainprogram->project->binsdir = mainprogram->project->bubd;
                                        mainprogram->project->shelfdir = mainprogram->project->busd;
                                        mainprogram->project->recdir = mainprogram->project->burd;
                                        mainprogram->project->autosavedir = mainprogram->project->buad;
                                        mainprogram->project->elementsdir = mainprogram->project->bued;
                                        mainprogram->project->path = mainprogram->project->bupp;
                                        mainprogram->project->name = mainprogram->project->bupn;

                                        mainprogram->undopos--;
                                        if (mainprogram->undopos > 0) {
                                            mainprogram->undopbpos =
                                                    mainprogram->undomapvec[mainprogram->undopos - 1].size();
                                        }
                                    }
                                } else if (!mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                                    if (binsmain->undobins.size() && binsmain->undopos > 1) {
                                        binsmain->undo_redo(-2);
                                        binsmain->undopos--;
                                    }
                                }
                            }
                        }
                        if (e.key.key == SDLK_Y && !((mainprogram->layerwarp || mainprogram->projmap || mainprogram->mapview) && mainprogram->mixroom) && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {  // UNDO
                            if (mainprogram->undoon && !loopstation->foundrec) {
                                if (!mainprogram->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                                    mainprogram->undoskipped = true;
                                    if (mainprogram->undomapvec[mainprogram->undopos - 1].size() >
                                           mainprogram->undopbpos)
                                    {
                                        int count = mainprogram->undopbpos;
                                        while (mainprogram->undomapvec[mainprogram->undopos - 1].size() >
                                                mainprogram->undopbpos)
                                        {
                                            mainprogram->undo_redo_parbut(0);
                                            mainprogram->undopbpos++;
                                            if (++count == mainprogram->undomapvec[mainprogram->undopos - 1].size())
                                            {
                                                break;
                                            }
                                            if (!mainprogram->undoskipped || mainprogram->undomapvec[mainprogram->undopos - 1].size() == mainprogram->undopbpos)
                                            {
                                                break;
                                            }
                                        }
                                    }
                                    if (mainprogram->undoskipped && mainprogram->undopaths.size() > mainprogram->undopos) {
                                        mainprogram->project->bupp = mainprogram->project->path;
                                        mainprogram->project->bupn = mainprogram->project->name;
                                        mainprogram->project->bubd = mainprogram->project->binsdir;
                                        mainprogram->project->busd = mainprogram->project->shelfdir;
                                        mainprogram->project->burd = mainprogram->project->recdir;
                                        mainprogram->project->buad = mainprogram->project->autosavedir;
                                        mainprogram->project->bued = mainprogram->project->elementsdir;

                                        mainprogram->project->open(mainprogram->undopaths[mainprogram->undopos], false,
                                                                   false, true);
                                        mainprogram->project->binsdir = mainprogram->project->bubd;
                                        mainprogram->project->shelfdir = mainprogram->project->busd;
                                        mainprogram->project->recdir = mainprogram->project->burd;
                                        mainprogram->project->autosavedir = mainprogram->project->buad;
                                        mainprogram->project->elementsdir = mainprogram->project->bued;
                                        mainprogram->project->path = mainprogram->project->bupp;
                                        mainprogram->project->name = mainprogram->project->bupn;

                                        mainprogram->undopos++;
                                        mainprogram->undopbpos = 0;
                                    }
                                } else if (!mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
                                    if (binsmain->undobins.size() > binsmain->undopos) {
                                        binsmain->undo_redo(0);
                                        binsmain->undopos++;
                                    }
                                }
                            }
                        }
                    } else {
                        // loopstation keyboard shortcuts
                        // (not while a loopstation curve is being edited)
                        bool lpstkeys = !lpcurveeditor()->active;
                        if (lpstkeys && e.key.key == SDLK_R) {
                            // toggle record button for current loopstation element
                            loopstation->currelem->recbut->value = !loopstation->currelem->recbut->value;
                            //loopstation->currelem->recbut->oldvalue = !loopstation->currelem->recbut->value;
                        } else if (lpstkeys && e.key.key == SDLK_T) {
                            // toggle loop button for current loopstation element
                            loopstation->currelem->loopbut->value = !loopstation->currelem->loopbut->value;
                            //loopstation->currelem->loopbut->oldvalue = !loopstation->currelem->loopbut->value;
                        }
                        if (lpstkeys && e.key.key == SDLK_Y) {
                            // toggle "one shot play" button for current loopstation element
                            loopstation->currelem->playbut->value = !loopstation->currelem->playbut->value;
                            //loopstation->currelem->playbut->oldvalue = !loopstation->currelem->playbut->value;
                        }
                        if (e.key.key == SDLK_DOWN) {
                            int rowpos = loopstation->currelem->pos;
                            rowpos++;
                            if (rowpos > 7) {
                                rowpos = 0;
                            }
                            loopstation->currelem = loopstation->elements[rowpos];
                        }
                        if (e.key.key == SDLK_UP) {
                            int rowpos = loopstation->currelem->pos;
                            rowpos--;
                            if (rowpos < 0) {
                                rowpos = 7;
                            }
                            loopstation->currelem = loopstation->elements[rowpos];
                        }

                        // video loop keyboard shortcuts
                        if (e.key.key == SDLK_L) {
                            // set video loop start frame
                            Layer *lay;
                            if (mainprogram->segmentationroom)
                            {
                                lay = mainsegmentationroom->prelay;
                            }
                            else
                            {
                                lay = mainmix->currlay[!mainprogram->prevmodus];
                            }
                            lay->startframe->value = lay->frame;
                            if (lay->startframe->value > lay->endframe->value) lay->startframe->value = lay->endframe->value;
                        }
                        if (e.key.key == SDLK_P) {
                            // set video loop start frame
                            Layer *lay;
                            if (mainprogram->segmentationroom)
                            {
                                lay = mainsegmentationroom->prelay;
                            }
                            else
                            {
                                lay = mainmix->currlay[!mainprogram->prevmodus];
                            }
                            lay->endframe->value = lay->frame;
                            if (lay->startframe->value > lay->endframe->value) lay->endframe->value = lay->startframe->value;
                        }
                    }
                }
                if (e.type == SDL_EVENT_KEY_UP) {
#ifdef MACOS
                    if (e.key.key == SDLK_LGUI || e.key.key == SDLK_RGUI) {
#else
                    if (e.key.key == SDLK_LCTRL || e.key.key == SDLK_RCTRL) {
#endif
                        mainprogram->ctrl = false;
                    }
                    if (e.key.key == SDLK_LSHIFT || e.key.key == SDLK_RSHIFT) {
                        mainprogram->shift = false;
                    }
                    if (e.key.key == SDLK_LALT || e.key.key == SDLK_RALT) {
                        mainprogram->alt = false;
                    }
                    if (e.key.key == SDLK_DELETE || e.key.key == SDLK_BACKSPACE) {
                        mainprogram->del = 1;
                        if (mainmix->learn) {
                            // unregister first: removes the registrations in both comp modes
                            if (mainmix->learnparam) {
                                mainmix->learnparam->unregister_midi();
                                mainmix->learnparam->midi[0] = -1;
                                mainmix->learnparam->midi[1] = -1;
                                mainmix->learnparam->midiport = "";
                            } else if (mainmix->learnbutton) {
                                mainmix->learnbutton->unregister_midi();
                                mainmix->learnbutton->midi[0] = -1;
                                mainmix->learnbutton->midi[1] = -1;
                                mainmix->learnbutton->midiport = "";
                            }
                            mainmix->learn = false;
                        } else mainprogram->del = 1;
                    }
                    if (e.key.key == SDLK_ESCAPE) {
                        mainprogram->fullscreen = -1;
                        mainprogram->genpreviewfloat = false;
		                mainprogram->fullscreenlay = nullptr;
                        mainprogram->directmode = false;
                    } else if (e.key.key == SDLK_SPACE) {
                        if (mainmix->currlay[!mainprogram->prevmodus]) {
                            for (int i = 0; i < mainmix->currlays[!mainprogram->prevmodus].size(); i++) {
                                if (mainmix->currlays[!mainprogram->prevmodus][i]->playbut->value) {
                                    mainmix->currlays[!mainprogram->prevmodus][i]->playkind = 0;
                                    mainmix->currlays[!mainprogram->prevmodus][i]->playbut->value = false;
                                } else if (mainmix->currlays[!mainprogram->prevmodus][i]->revbut->value) {
                                    mainmix->currlays[!mainprogram->prevmodus][i]->playkind = 1;
                                    mainmix->currlays[!mainprogram->prevmodus][i]->revbut->value = false;
                                } else if (mainmix->currlays[!mainprogram->prevmodus][i]->bouncebut->value == 1) {
                                    mainmix->currlays[!mainprogram->prevmodus][i]->playkind = 2;
                                    mainmix->currlays[!mainprogram->prevmodus][i]->bouncebut->value = false;
                                } else if (mainmix->currlays[!mainprogram->prevmodus][i]->bouncebut->value == 2) {
                                    mainmix->currlays[!mainprogram->prevmodus][i]->playkind = 3;
                                    mainmix->currlays[!mainprogram->prevmodus][i]->bouncebut->value = false;
                                } else {
                                    if (mainmix->currlays[!mainprogram->prevmodus][i]->playkind == 0) {
                                        mainmix->currlays[!mainprogram->prevmodus][i]->playbut->value = true;
                                    } else if (mainmix->currlays[!mainprogram->prevmodus][i]->playkind == 1) {
                                        mainmix->currlays[!mainprogram->prevmodus][i]->revbut->value = true;
                                    } else if (mainmix->currlays[!mainprogram->prevmodus][i]->playkind == 2) {
                                        mainmix->currlays[!mainprogram->prevmodus][i]->bouncebut->value = 1;
                                    } else if (mainmix->currlays[!mainprogram->prevmodus][i]->playkind == 3) {
                                        mainmix->currlays[!mainprogram->prevmodus][i]->bouncebut->value = 2;
                                    }
                                }
                            }
                        }
                    } else if (e.key.key == SDLK_RIGHT) {
                          if (mainmix->currlay[!mainprogram->prevmodus]) {
                            for (int i = 0; i < mainmix->currlays[!mainprogram->prevmodus].size(); i++) {
                                mainmix->currlays[!mainprogram->prevmodus][i]->frame += 1;
                                if (mainmix->currlays[!mainprogram->prevmodus][i]->frame >= mainmix->currlays[!mainprogram->prevmodus][i]->numf) mainmix->currlays[!mainprogram->prevmodus][i]->frame = 0;
                            }
                        }
                    } else if (e.key.key == SDLK_LEFT) {
                        if (mainmix->currlay[!mainprogram->prevmodus]) {
                            for (int i = 0; i < mainmix->currlays[!mainprogram->prevmodus].size(); i++) {
                                mainmix->currlays[!mainprogram->prevmodus][i]->frame -= 1;
                                if (mainmix->currlays[!mainprogram->prevmodus][i]->frame < 0) mainmix->currlays[!mainprogram->prevmodus][i]->frame = mainmix->currlays[!mainprogram->prevmodus][i]->numf - 1;
                            }
                        }
                    }
                }
            }

            if (SDL_GetMouseFocus() != mainprogram->prefwindow &&
                SDL_GetMouseFocus() != mainprogram->config_midipresetswindow) {
                //SDL_GetMouseState(&mainprogram->mx, &mainprogram->my);
            } else {
                //mainprogram->mx = -1;
                //mainprogram->my = -1;
            }

            // SDL3 removed the high-level gesture API entirely (SDL_MULTIGESTURE
            // and SDL_Event.mgesture no longer exist, with no replacement) -
            // trackpad pinch-to-zoom on layer masks would need reimplementing
            // on top of raw SDL_EVENT_FINGER_DOWN/MOTION/UP events (tracking
            // two simultaneous finger IDs and their distance across frames).
            // Left disabled rather than guessed at blind, since pinch gestures
            // can't be exercised/verified without a physical trackpad.
            //If user moves the mouse
            if (e.type == SDL_EVENT_MOUSE_MOTION) {
                // SDL mouse events report position in logical window points;
                // rendering/hit-testing use physical drawable pixels
                // (glob->w/h). These match 1:1 except on HiDPI/Retina
                // displays, where dpiscale is ~2.0 and mouse position would
                // otherwise read as roughly half of where the cursor is.
                // mainwindow is a genuine fullscreen window and glob->w/h
                // are now derived from the full display bounds every frame
                // (matching what the window actually covers) rather than the
                // menu-bar/Dock-excluding usable bounds - no separate offset
                // needed here anymore; that was compensating for the glob->h
                // mismatch itself, not a real gap in SDL's own coordinates.
                //
                // MARGIN_TOP_WEBCAM_POINTS reintroduces a deliberate glob->h vs.
                // window-height mismatch (reserving a grey strip under the
                // webcam housing), so mouse Y needs the matching offset back:
                // e.motion.y is still in full-window coordinates (y=0 at the
                // physical top edge), but content now starts
                // MARGIN_TOP_WEBCAM_POINTS*dpiscale lower, so subtract it to
                // keep clicks aligned with what's actually drawn under the cursor.
                // Only mainwindow's canvas is shrunk this way - prefwindow,
                // requesterwindow, config_midipresetswindow etc. are separate,
                // full-size SDL windows, so the offset must not apply to
                // motion events targeting them.
                // (the floating window can be on a display with another scale than the main window: its events are
                // in its own points, and its boxes are made for its own pixels)
                float motionscale = glob->dpiscale;
                if (binsmain->win && e.motion.windowID == SDL_GetWindowID(binsmain->win)) {
                    int lw = 0, lh = 0, pw = 0, ph = 0;
                    SDL_GetWindowSize(binsmain->win, &lw, &lh);
                    SDL_GetWindowSizeInPixels(binsmain->win, &pw, &ph);
                    if (lw > 0 && pw > 0) motionscale = (float) pw / (float) lw;
                }
                mainprogram->mx = (int)(e.motion.x * motionscale);
#ifdef MACOS
                if (e.motion.windowID == SDL_GetWindowID(mainprogram->mainwindow)) {
                    mainprogram->my = (int)(e.motion.y * glob->dpiscale) - (int)(MARGIN_TOP_WEBCAM_POINTS * glob->dpiscale);
                } else {
                    mainprogram->my = (int)(e.motion.y * motionscale);
                }
#else
                mainprogram->my = (int)(e.motion.y * motionscale);
#endif
                if (e.motion.windowID == SDL_GetWindowID(mainprogram->mainwindow)) {
                    // position and smoothed direction for mouse_exited_mainwindow_top()
                    mainprogram->mainwinmx = e.motion.x;
                    mainprogram->mainwinmy = e.motion.y;
                    mainprogram->mainwindx = mainprogram->mainwindx * 0.5f + e.motion.xrel * 0.5f;
                    mainprogram->mainwindy = mainprogram->mainwindy * 0.5f + e.motion.yrel * 0.5f;
                }
                if (binsmain->win && e.motion.windowID == SDL_GetWindowID(binsmain->win)) {
                    mainprogram->floatwinmx = e.motion.x;
                    mainprogram->floatwinmy = e.motion.y;
                    mainprogram->floatwindx = mainprogram->floatwindx * 0.5f + e.motion.xrel * 0.5f;
                    mainprogram->floatwindy = mainprogram->floatwindy * 0.5f + e.motion.yrel * 0.5f;
                }
                mainprogram->oldmx = mainprogram->mx;
                mainprogram->oldmy = mainprogram->my;
                mainprogram->binmx = mainprogram->mx;
                mainprogram->binmy = mainprogram->my;
                if (mainprogram->tooltipbox) {
                    mainprogram->tooltipmilli = 0.0f;
                    delete mainprogram->tooltipbox;
                    mainprogram->tooltipbox = nullptr;
                }
                if (mainmix->prepadaptparam && !mainprogram->wiping) {
                    mainmix->adaptparam = mainmix->prepadaptparam;
                    mainmix->prepadaptparam = nullptr;
                }
            }
                //If user clicks the mouse
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
#ifdef MACOS
                if (SDL_Window *clicked = SDL_GetWindowFromID(e.button.windowID)) MacWindowUtils::claimKeyboard(clicked);
#endif
                if (e.button.button == SDL_BUTTON_LEFT) {
#ifdef MACOS
                    // Classic single-button-mouse Mac convention: Ctrl+Click
                    // acts as a right-click. SDL reports this as a plain
                    // left button down either way, so we substitute it
                    // ourselves and remember the substitution for the
                    // matching button-up (the user may release Ctrl before
                    // releasing the mouse button).
                    if (SDL_GetModState() & SDL_KMOD_CTRL) {
                        mainprogram->ctrlClickAsRightClick = true;
                        mainprogram->rightmousedown = true;
                    } else {
                        mainprogram->leftmousedown = true;
                    }
#else
                    mainprogram->leftmousedown = true;
#endif
                }
                if (e.button.button == SDL_BUTTON_MIDDLE) {
                    if (e.button.clicks == 2) mainprogram->doublemiddlemouse = true;
                    mainprogram->middlemousedown = true;
                }
                if (e.button.button == SDL_BUTTON_RIGHT) {
                    mainprogram->rightmousedown = true;
                }
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
#ifdef MACOS
                bool isRightClickUp = (e.button.button == SDL_BUTTON_RIGHT) ||
                                      (e.button.button == SDL_BUTTON_LEFT && mainprogram->ctrlClickAsRightClick);
                bool isLeftClickUp = (e.button.button == SDL_BUTTON_LEFT && !mainprogram->ctrlClickAsRightClick);
#else
                bool isRightClickUp = (e.button.button == SDL_BUTTON_RIGHT);
                bool isLeftClickUp = (e.button.button == SDL_BUTTON_LEFT);
#endif
                if (isRightClickUp && !mainmix->learn)
                {
                    for (int i = 0; i < mainprogram->menulist.size(); i++) {
                        mainprogram->menulist[i]->state = 0;
                        mainprogram->menulist[i]->currsub = -1;  // Reset all submenu states
                        mainprogram->menulist[i]->splitColumnsOnLeft = -1;  // Reset split positioning
                        mainprogram->menulist[i]->splitScrollOffset = 0;  // Reset scroll
                        mainprogram->menulist[i]->splitNeedsScrolling = false;  // Reset scrolling flag
                        mainprogram->menulist[i]->menux = mainprogram->mx;
                        mainprogram->menulist[i]->menuy = mainprogram->my;
                    }
                    mainprogram->prevmenuchoices.clear();  // Clear submenu tracking
                    if (!mainprogram->cwon) {
                        mainprogram->menuactivation = true;
                    }
                    mainprogram->menuondisplay = false;
                    if (mainprogram->layerdragshelfelem) {
                        mainprogram->add_to_texpool(mainprogram->layerdragshelfelem->tex);
                        mainprogram->layerdragshelfelem->tex = mainprogram->layerdragshelfelem->oldtex;
                        mainprogram->layerdragshelfelem->oldtex = (GLuint)-1;
                        if (mainprogram->layerdragshelf) {
                            mainprogram->layerdragshelf->prevnum = -1;
                            mainprogram->layerdragshelf = nullptr;
                        }
                        mainprogram->layerdragshelfelem = nullptr;
                    }
                    enddrag();
                }
                if (isLeftClickUp) {
                    mainprogram->leftupevent = true;
                    mainprogram->leftupx = mainprogram->mx;
                    mainprogram->leftupy = mainprogram->my;
                    if (mainprogram->textdragging) {
                        // end of a text selection drag: not a click for anything else
                        mainprogram->textdragrelease = true;
                    }
                    else if (e.button.clicks == 2 && !mainprogram->nodouble) {
                        mainprogram->doubleleftmouse = true;
                        mainprogram->recundo = false;
                    }
                    else {
                        mainprogram->leftmouse = true;
                        mainprogram->nodouble = false;
                    }
                    mainprogram->leftmousedown = false;
                    if (mainmix->prepadaptparam) {
                        // released before a single motion event promoted this to a real
                        // adaptparam drag (handle_adaptparam() never ran to undo the relative
                        // mode it would otherwise have turned off itself) - restore the cursor here
                        SDL_SetWindowRelativeMouseMode(mainprogram->mainwindow, false);
                    }
                    mainmix->prepadaptparam = nullptr;
                }
                if (e.button.button == SDL_BUTTON_MIDDLE) {
                    mainprogram->middlemouse = true;
                }
                if (isRightClickUp) {
                    mainprogram->rightmouse = true;
                    mainprogram->rightmousedown = false;
                }
#ifdef MACOS
                if (e.button.button == SDL_BUTTON_LEFT) {
                    mainprogram->ctrlClickAsRightClick = false;
                }
#endif
            } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                mainprogram->mousewheel = e.wheel.y;
                // no tooltip popup while (or right after) scrolling with the mousewheel
                mainprogram->tooltipmilli = 0.0f;
            }

            if (e.type == SDL_EVENT_DROP_FILE) {
                // SDL3's e.drop.data is a transient const pointer (unlike
                // SDL2's e.drop.file, which was an owned, SDL_free()-able
                // heap string) - dropfiles stores char* the app frees later
                // (see SDL_free(df) call sites), so make our own owned copy.
                mainprogram->dropfiles.push_back(SDL_strdup(e.drop.data));
            }
        }


        float deepred[4] = {1.0, 0.0, 0.0, 1.0};
        float lightblue[] = {0.5f, 0.5f, 1.0f, 1.0f};
        glClearColor(0.2f, 0.2f, 0.2f, 0.2f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        mainprogram->currprojdir = mainprogram->projdir;

        // AI module installs run on their own threads, whether or not the install screen is shown: finish them off here
        {
            bool done = false;
            auto finished = [&done](bool &installing, auto *installer) {
                if (!installing || !installer || installer->isInstalling()) return false;
                installing = false;
                done = true;
                return true;
            };
            auto failed = [](const std::string &status) {
                std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                return (bool)caseInsensitiveSubstringSearch(status, "failed");
            };
            finished(RNinstalling, RNinstaller);
            finished(FSinstalling, FSinstaller);
            finished(SAMinstalling, SAMinstaller);
            finished(LTXBF16installing, LTXBF16installer);
            finished(LTXNVFP4installing, LTXNVFP4installer);
            finished(LTXGGUFinstalling, LTXGGUFinstaller);
            // (a failed installer is kept: the screen shows its status)
            if (finished(REinstalling, REinstaller) && !failed(mainprogram->REinstallstatus)) {
                delete REinstaller;
                REinstaller = nullptr;
            }
            if (finished(EDVRinstalling, EDVRinstaller) && !failed(mainprogram->EDVRinstallstatus)) {
                delete EDVRinstaller;
                EDVRinstaller = nullptr;
            }
            if (finished(FVSRinstalling, FVSRinstaller) && !failed(mainprogram->FVSRinstallstatus)) {
                delete FVSRinstaller;
                FVSRinstaller = nullptr;
            }
            mainprogram->aiinstalling = RNinstalling || REinstalling || EDVRinstalling || FVSRinstalling || FSinstalling ||
                    SAMinstalling || LTXBF16installing || LTXNVFP4installing || LTXGGUFinstalling;
            if (done) {
                // (modules that are still downloading keep reading as not installed)
                const std::string upscaleDir = mainprogram->programData + "/EWOCvj2/models/upscale";
                const std::string comfyDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                isreconetinstalled = !RNinstalling && ReCoNetInstaller::isFullyInstalled();
                isrealesrganinstalled = !REinstalling && RealESRGANInstaller::isAllModelsInstalled(upscaleDir);
                isedvrinstalled = !EDVRinstalling && VideoUpscalingInstaller::isEDVRInstalled(upscaleDir);
                isflashvsrinstalled = !FVSRinstalling && VideoUpscalingInstaller::isFlashVSRInstalled(upscaleDir);
                isfluxinstalled = !FSinstalling && ComfyUIInstaller::isFluxKleinInstalled(comfyDir);
                issaminstalled = !SAMinstalling && SAMInstaller::isSAMInstalled(comfyDir);
                refreshLtxInstallState();
                if (LTXBF16installing) isltxbf16installed = false;
                if (LTXNVFP4installing) isltxnvfp4installed = false;
                if (LTXGGUFinstalling) isltxgguf_installed = false;

                mainstyleroom->reconetInstalled = isreconetinstalled;
                mainvideogenroom->fluxinstalled = isfluxinstalled;
                mainvideogenroom->ltxBF16Installed = isltxbf16installed;
                mainvideogenroom->ltxNVFP4Installed = isltxnvfp4installed;
                mainvideogenroom->ltxGGUFInstalled = isltxgguf_installed;
                mainsegmentationroom->samInstalled = issaminstalled;
                mainvideogenroom->rebuildBackendOptions();
                mainprogram->define_menus();
            }
        }

        // the optional AI install screen: shown at startup, and by the_loop() when opened from the edit menu
        aiInstallScreen = [&]() {
                // while the info dialog is up, clicks belong to it, not to the install boxes
                if (mainprogram->infostr != "") {
                    mainprogram->orderleftmouse = mainprogram->leftmouse;
                    mainprogram->leftmouse = false;
                }
                {
                    BoxRoundness round(mainprogram->paramroundness * 2.0f);
                    float plugx = -0.8f;
                    float plugy = 0.8f;
                    float dist1 = 0.1f;

                    int count = 0;
                    // AI install list scrolling: shift everything below the header up
                    // by the current scroll amount (so scrolling down brings later
                    // entries into view); scrollbase is used below (after the last
                    // entry) to work out how many lines the list holds.
                    int scrollbase = count;
                    count -= mainprogram->aiinstallscroll;

                    render_text("Install optional AI features", white, plugx, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 3;
                    render_text("(Single click on box starts install)", white, plugx, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;

                    Boxx box;
                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.vtxcoords->w = 0.06f;
                    box.vtxcoords->h = 0.04f;
                    box.upvtxtoscr();
                    render_text("RECONET  (~200Mb download) / minimum VRAM: 5Gb", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("Fast real-time neural style transfer training.", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;

                    installDir = ReCoNetInstaller::getDefaultPythonDir();
                    // ReCoNet, EDVR, FlashVSR and everything running in ComfyUI (Flux, LTX, SAM 3) use the CUDA
                    // build of PyTorch (MPS on macOS): without an NVIDIA GPU their installs download gigabytes and
                    // then fail, or the module can't run. Those entries are refused up front instead.
                    bool nvidiaOk = true;
#ifndef MACOS
                    if (!mainprogram->nvidiaChecked) {
                        mainprogram->nvidiaDetected = ComfyUIInstaller::detectNvidiaGPU(mainprogram->nvidiaGPUName);
                        mainprogram->nvidiaChecked = true;
                    }
                    nvidiaOk = mainprogram->nvidiaDetected;
#endif
                    // greyed-out box + reason for an entry that needs NVIDIA on a machine without one
                    auto drawNoNvidia = [&](Boxx &b) {
                        draw_box(white, grey, &b, -1);
                        render_text("No NVIDIA GPU detected - this module requires one",
                                    white, plugx + dist1, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        count += 1;
                    };
                    if (isreconetinstalled) {
                        draw_box(white, green, &box, -1);
                    }
                    else if (!nvidiaOk && !RNinstalling) {
                        drawNoNvidia(box);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !RNinstalling) {
                                RNinstalling = true;
                                RNinstaller = new ReCoNetInstaller;
                                RNconfig.pythonInstallDir = installDir;

                                RNinstaller->setProgressCallback([](const ReCoNetInstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->RNinstallstatus = p.status + " " + (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });

#ifdef RECONET_TRAINING_ENABLED
                                // last step of the install: initialize the trainer, so ReCoNet works right away
                                // (startup skips this init while ReCoNet isn't installed)
                                RNinstaller->setPostInstallStep([]() -> std::string {
                                    if (!mainstyleroom->reconetTrainer) return "";
                                    if (mainstyleroom->reconetTrainer->initialize()) return "";
                                    return mainstyleroom->reconetTrainer->getLastError();
                                });
#endif
                                // Installs: ReCoNet Python environment + models
                                if (!RNinstaller->installAll(RNconfig)) {
                                    printf("[ReCoNetInstall] installAll failed: %s\n",
                                           mainprogram->RNinstallstatus.c_str());
                                }
                            }
                        }
                    }
                    if (RNinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->RNinstallstatus;
                        }
                        if (RNinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                        else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                    }

                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("REALESRGAN  (~90Mb download) / negligable VRAM use", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("AI image upscaling.", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;
                    installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
                    if (isrealesrganinstalled) {
                        draw_box(white, green, &box, -1);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !REinstalling) {
                                REinstalling = true;
                                REinstaller = new RealESRGANInstaller;
                                REconfig.modelsDir = installDir;

                                REinstaller->setProgressCallback([](const RealESRGANInstallProgress& p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->REinstallstatus = p.status + " " + (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });
                                // Install all RealESRGAN models
                                if (!REinstaller->installAllModels(REconfig)) {
                                    printf("[RealESRGANInstall] installAllModels failed: %s\n",
                                           mainprogram->REinstallstatus.c_str());
                                }
                            }
                        }
                    }
                    if (REinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->REinstallstatus;
                        }
                        if (REinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                        else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                    }

                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("EDVR  (~120Mb download) / minimum VRAM: 4Gb", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("Standard AI video upscaling.", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;

                    installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
                    if (isedvrinstalled) {
                        draw_box(white, green, &box, -1);
                    }
                    else if (!nvidiaOk && !EDVRinstalling) {
                        drawNoNvidia(box);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !EDVRinstalling) {
                                EDVRinstalling = true;
                                EDVRinstaller = new VideoUpscalingInstaller;
                                EDVRconfig.modelsDir = installDir;
                                EDVRconfig.installEDVR = true;
                                EDVRconfig.installFlashVSR = false;

                                EDVRinstaller->setProgressCallback([](const VideoUpscalingInstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->EDVRinstallstatus = p.status + " " + (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                    std::cout << p.status;
                                });

                                // Installs: EDVR upscaling model
                                if (!EDVRinstaller->installAll(EDVRconfig)) {
                                    printf("[EDVRInstall] installAll failed: %s\n",
                                           mainprogram->EDVRinstallstatus.c_str());
                                }
                            }
                        }
                    }
                    if (EDVRinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->EDVRinstallstatus;
                        }
                        if (EDVRinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                        else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                    }


                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("FLASHVSR  (~6.0Gb download) / minimum VRAM: 12Gb", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("High-quality AI video upscaling.", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;

                    installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
                    if (isflashvsrinstalled) {
                        draw_box(white, green, &box, -1);
                    }
                    else if (!nvidiaOk && !FVSRinstalling) {
                        drawNoNvidia(box);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !FVSRinstalling) {
                                FVSRinstalling = true;
                                FVSRinstaller = new VideoUpscalingInstaller;
                                FVSRconfig.modelsDir = installDir;
                                FVSRconfig.installEDVR = false;
                                FVSRconfig.installFlashVSR = true;

                                FVSRinstaller->setProgressCallback([](const VideoUpscalingInstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->FVSRinstallstatus = p.status + " " + (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });

                                // Installs: FlashVSR upscaling model
                                if (!FVSRinstaller->installAll(FVSRconfig)) {
                                    printf("[FlashVSRInstall] installAll failed: %s\n",
                                           mainprogram->FVSRinstallstatus.c_str());
                                }
                            }
                        }
                    }
                    if (FVSRinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->FVSRinstallstatus;
                        }
                        if (FVSRinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                        else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                    }


                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("FLUX.2 KLEIN  (~13.3Gb download / minimum VRAM: 12Gb)", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    if (mainprogram->displayplugins == 3)
                    {
                        render_text("(NEW VERSION - YOU NEED TO UPDATE)", red, plugx + dist1 + 0.2f, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    }
                    count++;
                    render_text("High-quality AI image generation.", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;

                    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                    if (isfluxinstalled) {
                        draw_box(white, green, &box, -1);
                    }
                    else if (!nvidiaOk && !FSinstalling) {
                        drawNoNvidia(box);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !FSinstalling) {
                                FSinstalling = true;
                                FSinstaller = new ComfyUIInstaller;
                                CUconfig.installDir = installDir;
                                CUconfig.installFluxKlein = true;

                                FSinstaller->setProgressCallback([](const InstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->FSinstallstatus = p.status + " " + (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });

                                // Installs: ComfyUI Base → Flux Klein (in sequence)
                                if (!FSinstaller->installAll(CUconfig)) {
                                    printf("[FluxInstall] installAll failed: %s\n",
                                           mainprogram->FSinstallstatus.c_str());
                                }
                            }
                        }
                    }
                    if (FSinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->FSinstallstatus;
                        }
                        if (FSinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                        else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                    }

                    // LTX-2.5 shared HuggingFace token - High Quality needs its own gated bf16 text
                    // encoder, Fast Blackwell/Consumer share a separate gated int8-convrot one
                    // (kept smaller than bf16 so those two VRAM-conscious tiers still fit on a
                    // 24GB card), but the token itself is the same HF account access grant either
                    // way, so it's entered once here and reused for whichever file is still needed.
                    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                    bool ltxBF16ClipPresent = std::filesystem::exists(pathtoplatform(
                            ComfyUILocation::modelsDir(installDir) + "/clip/gemma4-12b-with-proj-ltx-2.5-bf16.safetensors"));
                    bool ltxQuantClipPresent = std::filesystem::exists(pathtoplatform(
                            ComfyUILocation::modelsDir(installDir) + "/clip/gemma4-12b-with-proj-ltx-2.5-comfy-int8-convrot.safetensors"));

                    render_text("LTX-2.5 (all three variants below share one HuggingFace token)", white,
                                plugx, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;

                    if (!ltxBF16ClipPresent || !ltxQuantClipPresent) {
                        Boxx hfTokenBox;
                        hfTokenBox.vtxcoords->x1 = plugx;
                        hfTokenBox.vtxcoords->y1 = plugy - (0.05f * count) - 0.04f;
                        hfTokenBox.vtxcoords->w = 1.0f;
                        hfTokenBox.vtxcoords->h = 0.06f;
                        hfTokenBox.upvtxtoscr();
                        draw_box(white, darkgrey, &hfTokenBox, -1);
                        render_text("HF Token:", white, plugx + 0.015f, plugy - (0.05f * count) - 0.03f, 0.00065f, 0.0011f);
                        if (!mainprogram->enteringLtxHFToken) {
                            if (mainprogram->renaming != EDIT_STRING)
                            {
                                std::string tokenDisplay = mainprogram->ltxHFToken.empty() ?
                                    "(click to paste your huggingface.co token - needs LTX-2.5 access)" :
                                    std::string(mainprogram->ltxHFToken.size(), '*');
                                render_text(tokenDisplay, white, plugx + 0.11f, plugy - (0.05f * count) - 0.03f, 0.00065f, 0.0011f);
                            }
                            else
                            {
                                std::string tokenDisplay = mainprogram->inputtext.empty() ?
                                    "(click to paste your huggingface.co token - needs LTX-2.5 access)" :
                                    std::string(mainprogram->inputtext.size(), '*');
                                render_text(tokenDisplay, white, plugx + 0.11f, plugy - (0.05f * count) - 0.03f, 0.00065f, 0.0011f);
                            }
                            if (hfTokenBox.in()) {
                                if (mainprogram->leftmouse) {
                                    mainprogram->leftmouse = false;
                                    mainprogram->enteringLtxHFToken = true;
                                    mainprogram->renaming = EDIT_STRING;
                                    mainprogram->inputtext = mainprogram->ltxHFToken;
                                    mainprogram->cursorpos0 = mainprogram->inputtext.length();
                                    SDL_StartTextInput(mainprogram->mainwindow);
                                }
                            }
                        } else {
                            if (mainprogram->renaming == EDIT_NONE) {
                                mainprogram->enteringLtxHFToken = false;
                                mainprogram->ltxHFToken = mainprogram->inputtext;
                            } else if (mainprogram->renaming == EDIT_CANCEL) {
                                mainprogram->enteringLtxHFToken = false;
                            } else {
                                do_text_input(plugx + 0.11f, plugy - (0.05f * count) - 0.03f, 0.00065f, 0.0011f,
                                              mainprogram->mx, mainprogram->my, mainprogram->xvtxtoscr(0.8f), 0, nullptr, true);
                            }
                        }
                        count += 2;

                        // Clickable links to the two HuggingFace pages the user needs -
                        // SDL_OpenURL is used since it's already cross-platform (Windows/Linux/macOS)
                        // rather than replicating the ShellExecute/xdg-open/open per-OS split used
                        // elsewhere in this codebase for opening a browser.
                        Boxx accessLinkBox;
                        accessLinkBox.vtxcoords->x1 = plugx;
                        accessLinkBox.vtxcoords->y1 = plugy - (0.05f * count) - 0.01f;
                        accessLinkBox.vtxcoords->w = 0.55f;
                        accessLinkBox.vtxcoords->h = 0.035f;
                        accessLinkBox.upvtxtoscr();
                        render_text("Need access? Click here: huggingface.co/Lightricks/LTX-2.5  (You need to have/make a Huggingface account and click \"Agree and Access\" on this page when logged in.)",
                                    accessLinkBox.in() ? lightblue : white, plugx, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        if (accessLinkBox.in() && mainprogram->leftmouse) {
                            mainprogram->leftmouse = false;
                            SDL_OpenURL("https://huggingface.co/Lightricks/LTX-2.5");
                        }
                        count++;

                        Boxx tokenLinkBox;
                        tokenLinkBox.vtxcoords->x1 = plugx;
                        tokenLinkBox.vtxcoords->y1 = plugy - (0.05f * count) - 0.01f;
                        tokenLinkBox.vtxcoords->w = 0.55f;
                        tokenLinkBox.vtxcoords->h = 0.035f;
                        tokenLinkBox.upvtxtoscr();
                        render_text("Need a token? Click here: huggingface.co/settings/tokens  (Then make a token here and enter it in the box above.)",
                                    tokenLinkBox.in() ? lightblue : white, plugx, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        if (tokenLinkBox.in() && mainprogram->leftmouse) {
                            mainprogram->leftmouse = false;
                            SDL_OpenURL("https://huggingface.co/settings/tokens");
                        }
                        count++;
                    }
                    count++;

                    bool ltxTokenReadyBF16 = ltxBF16ClipPresent || !mainprogram->ltxHFToken.empty();
                    bool ltxTokenReadyQuant = ltxQuantClipPresent || !mainprogram->ltxHFToken.empty();

                    // LTX 2 High Quality (LTX-2.5 dev transformer, BF16)
                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("LTX 2 HIGH QUALITY  (~70Gb download / minimum VRAM: 32Gb)", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("Best-quality AI video generation (LTX-2.5, full precision, not distilled).", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;

                    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                    if (isltxbf16update && !isltxbf16installed) {
                        render_text("Update: new content - install now.", red, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                        count++;
                    }
                    if (isltxbf16installed) {
                        draw_box(white, green, &box, -1);
                    } else if (!nvidiaOk && !LTXBF16installing) {
                        drawNoNvidia(box);
                    } else if (!ltxTokenReadyBF16) {
                        draw_box(white, grey, &box, -1);
                        render_text("(enter a HuggingFace token above to enable this download)", white,
                                    plugx + dist1, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        count += 1;
                    } else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !LTXBF16installing) {
                                LTXBF16installing = true;
                                LTXBF16installer = new ComfyUIInstaller;
                                CUconfig.installDir = installDir;
                                CUconfig.installFluxKlein = false;
                                CUconfig.hfToken = mainprogram->ltxHFToken;

                                LTXBF16installer->setProgressCallback([](const InstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->LTXBF16installstatus = p.status + " " +
                                            (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });

                                if (!LTXBF16installer->installLtxBF16(CUconfig)) {
                                    printf("[LtxBF16Install] installLtxBF16 failed: %s\n",
                                           mainprogram->LTXBF16installstatus.c_str());
                                }
                            }
                        }
                    }
                    count++;
                    if (LTXBF16installer) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->LTXBF16installstatus;
                        }
                        if (LTXBF16installer->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                            count += 2;
                        } else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                            count += 2;
                        }
                    }

                    // LTX 2 Fast Blackwell (LTX-2.5 distilled transformer, NVFP4) - needs an
                    // RTX 50xx / B100 / B200 GPU (SM >= 10.0); detected once and cached.
                    if (!mainprogram->ltxBlackwellChecked) {
                        mainprogram->ltxBlackwellDetected = ComfyUIInstaller::detectBlackwellGPU(mainprogram->ltxBlackwellGPUName);
                        mainprogram->ltxBlackwellChecked = true;
                    }

                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("LTX 2 FAST BLACKWELL  (~36Gb download / minimum VRAM: 22Gb, Blackwell GPU required)", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("Fastest AI video generation (LTX-2.5 distilled, NVFP4 tensor cores).", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count ++;

                    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                    if (isltxnvfp4update && !isltxnvfp4installed) {
                        render_text("Update: new content - install now.", red, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                        count++;
                    }
                    if (isltxnvfp4installed) {
                        draw_box(white, green, &box, -1);
                    } else if (!ltxTokenReadyQuant) {
                        draw_box(white, grey, &box, -1);
                        render_text("(enter a HuggingFace token above to enable this download)", white,
                                    plugx + dist1, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        count += 1;
                    } else if (!mainprogram->ltxBlackwellDetected) {
                        draw_box(white, grey, &box, -1);
                        render_text("Blackwell GPU (RTX 50xx / B100 / B200) not detected - this backend requires SM >= 10.0",
                                    white, plugx + dist1, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        count += 1;
                    } else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !LTXNVFP4installing) {
                                LTXNVFP4installing = true;
                                LTXNVFP4installer = new ComfyUIInstaller;
                                CUconfig.installDir = installDir;
                                CUconfig.installFluxKlein = false;
                                CUconfig.hfToken = mainprogram->ltxHFToken;

                                LTXNVFP4installer->setProgressCallback([](const InstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->LTXNVFP4installstatus = p.status + " " +
                                            (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });

                                if (!LTXNVFP4installer->installLtxNVFP4(CUconfig)) {
                                    printf("[LtxNVFP4Install] installLtxNVFP4 failed: %s\n",
                                           mainprogram->LTXNVFP4installstatus.c_str());
                                }
                            }
                        }
                    }
                    count++;
                    if (LTXNVFP4installer) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->LTXNVFP4installstatus;
                        }
                        if (LTXNVFP4installer->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                            count += 2;
                        } else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                            count += 2;
                        }
                    }

                    // LTX 2 Consumer (LTX-2.5 distilled transformer, GGUF Q4_K_M)
                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("LTX 2 CONSUMER  (~28Gb download / minimum VRAM: 16Gb)", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("AI video generation for consumer GPUs (LTX-2.5 distilled, GGUF).", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;

                    installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                    if (isltxgguf_update && !isltxgguf_installed) {
                        render_text("Update: new content - install now.", red, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                        count++;
                    }
                    if (isltxgguf_installed) {
                        draw_box(white, green, &box, -1);
                    } else if (!nvidiaOk && !LTXGGUFinstalling) {
                        drawNoNvidia(box);
                    } else if (!ltxTokenReadyQuant) {
                        draw_box(white, grey, &box, -1);
                        render_text("(enter a HuggingFace token above to enable this download)", white,
                                    plugx + dist1, plugy - (0.05f * count), 0.00065f, 0.0011f);
                        count += 1;
                    } else {
                        draw_box(white, black, &box, -1);
                        if (box.in()) {
                            if (mainprogram->leftmouse && !LTXGGUFinstalling) {
                                LTXGGUFinstalling = true;
                                LTXGGUFinstaller = new ComfyUIInstaller;
                                CUconfig.installDir = installDir;
                                CUconfig.installFluxKlein = false;
                                CUconfig.hfToken = mainprogram->ltxHFToken;

                                LTXGGUFinstaller->setProgressCallback([](const InstallProgress &p) {
                                    std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                    mainprogram->LTXGGUFinstallstatus = p.status + " " +
                                            (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                });

                                if (!LTXGGUFinstaller->installLtxGGUF(CUconfig)) {
                                    printf("[LtxGGUFInstall] installLtxGGUF failed: %s\n",
                                           mainprogram->LTXGGUFinstallstatus.c_str());
                                }
                            }
                        }
                    }
                    count++;
                    if (LTXGGUFinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->LTXGGUFinstallstatus;
                        }
                        if (LTXGGUFinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                            count += 2;
                        } else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                            count += 2;
                        }
                    }

                    // SAM 3 Segmentation
                    box.vtxcoords->x1 = plugx;
                    box.vtxcoords->y1 = plugy - (0.05f * count);
                    box.upvtxtoscr();
                    render_text("SAM 3 SEGMENTATION / AI ASSISTED PROJECTION MAPPING  (~3.5Gb download / minimum VRAM: 8Gb)", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count++;
                    render_text("Text-prompted video segmentation and masking.  Also used for automated projection mapping outline creation.", white, plugx + dist1, plugy - (0.05f * count), 0.00072f, 0.00120f);
                    count += 2;

                    if (issaminstalled) {
                        draw_box(white, green, &box, -1);
                    }
                    else if (!nvidiaOk && !SAMinstalling) {
                        drawNoNvidia(box);
                    }
                    else {
                        draw_box(white, black, &box, -1);
                        if (!SAMinstalling) {
                            if (box.in()) {
                                if (mainprogram->leftmouse && !SAMinstalling) {
                                    SAMinstalling = true;
                                    SAMinstaller = new SAMInstaller;
                                    SAMconfig.installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                                    SAMinstaller->setProgressCallback([](const SAMInstallProgress& p) {
                                        std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                                        mainprogram->SAMinstallstatus =
                                                p.status + " " + (p.percentComplete < 0 ? std::string("...") : std::to_string((int)p.percentComplete) + "%");
                                    });
                                    if (!SAMinstaller->installAll(SAMconfig)) {
                                        printf("[SAMInstall] installAll failed: %s\n",
                                               mainprogram->SAMinstallstatus.c_str());
                                    }
                                }
                            }
                        }
                    }
                    if (SAMinstaller) {
                        std::string statusCopy;
                        {
                            std::lock_guard<std::mutex> lock(mainprogram->installstatusMutex);
                            statusCopy = mainprogram->SAMinstallstatus;
                        }
                        if (SAMinstaller->isInstalling()) {
                            render_text(statusCopy, green, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                        else if (caseInsensitiveSubstringSearch(statusCopy, "failed")) {
                            render_text(statusCopy, red, plugx + dist1, plugy - (0.05f * count), 0.00072f,
                                        0.00120f);
                            count += 2;
                        }
                    }

                    // Up/down arrows for the AI install list. numlines is the number of
                    // lines the (unscrolled) list actually holds this frame - entries can
                    // grow when a license disclaimer is expanded, so this is only known
                    // once every entry has been laid out.
                    BoxRoundness round2(mainprogram->paramroundness);
                    int numlines = count - scrollbase + mainprogram->aiinstallscroll;
                    mainprogram->aiinstallscroll -= mainprogram->mousewheel;
                    if (mainprogram->aiinstallscroll < 0) mainprogram->aiinstallscroll = 0;
                    if (mainprogram->aiinstallscroll > numlines - 34) {
                        mainprogram->aiinstallscroll = numlines - 34;
                    }
                    mainprogram->aiinstallscroll = mainprogram->handle_scrollboxes(
                            *mainprogram->aiinstallscrollup, *mainprogram->aiinstallscrolldown,
                            numlines, mainprogram->aiinstallscroll, 34);

                    // closing the screen leaves running installs running
                    auto closeScreen = [&]() {
                        if (mainprogram->enteringLtxHFToken) {
                            if (mainprogram->renaming == EDIT_STRING) {
                                mainprogram->ltxHFToken = mainprogram->inputtext;
                                end_input();
                            }
                            mainprogram->enteringLtxHFToken = false;
                        }
                        mainprogram->displayplugins = 0;
                    };

                    // allow exiting with x icon during project setup (in the running program: closes this screen)
                    draw_box(nullptr, deepred, 1.0f - 0.05f, 1.0f - 0.075f, 0.05f, 0.075f, -1);
                    render_text("x", white, 0.966f, 1.019f - 0.075f, 0.0012f, 0.002f);
                    if (mainprogram->my <= mainprogram->yvtxtoscr(0.075f) &&
                        mainprogram->mx > glob->w - mainprogram->xvtxtoscr(0.05f)) {
                        if (mainprogram->leftmouse && aiInstallInProgram) {
                            closeScreen();
                        }
                        else if (mainprogram->leftmouse) {
                            printf("stopped\n");

                            // Clean up UPnP port mapping before exit (thread-safe)
                            {
                                std::lock_guard<std::mutex> lock(mainprogram->upnpMutex);
                                if (mainprogram->upnpMapper) {
                                    std::cout << "Removing UPnP port mapping..." << std::endl;
                                    mainprogram->upnpMapper->removePortMapping(8000, "TCP");
                                    delete mainprogram->upnpMapper;
                                    mainprogram->upnpMapper = nullptr;
                                }
                            }

                            if (mainsegmentationroom && mainsegmentationroom->samBackend)
                                mainsegmentationroom->samBackend->cleanupSam3Outputs();
                            stopComfyUIServer();
                            osc_stop(); mainprogram->stop_audio_thread();
                            SDL_Quit();
                            exit(0);
                        }
                        }

                    box.vtxcoords->x1 = 0.8f;
                    box.vtxcoords->y1 = -1.0f;
                    box.vtxcoords->w = 0.2f;
                    box.vtxcoords->h = 0.1f;
                    box.upvtxtoscr();
                    draw_box(white, black, &box, -1);
                    if (box.in()) {
                        draw_box(white, lightblue, &box, -1);
                        if (mainprogram->leftmouse) {
                            closeScreen();
                        }
                    }
                    render_text("CONTINUE", white, 0.85f, -0.97f, 0.00072f, 0.00120f);

                    mainprogram->leftmouse = false;
                }
        };

        if (!mainprogram->startloop) {

            if (mainprogram->displayplugins)
            {
                    aiInstallScreen();
                {
                    mainprogram->swap_main_window();

                    // An existing ComfyUI was found but can't be used (too old, or no python
                    // environment): tell the user in the info dialog. The installer already stopped.
                    if (mainprogram->infostr == "") {
                        std::string comfyRejection = ComfyUILocation::takeRejection();
                        if (!comfyRejection.empty()) mainprogram->infostr = comfyRejection;
                    }
                    if (mainprogram->infostr != "") {
                        mainprogram->directmode = true;
                        SDL_ShowWindow(mainprogram->requesterwindow);
                        SDL_RaiseWindow(mainprogram->requesterwindow);
                        SDL_GL_MakeCurrent(mainprogram->requesterwindow, glc);
                        glBindFramebuffer(GL_FRAMEBUFFER, 0);
                        glDrawBuffer_Back();
                        mainprogram->set_dialog_viewport(mainprogram->requesterwindow);
                        glEnable(GL_BLEND);
                        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

                        mainprogram->show_info();

                        SDL_GL_SwapWindow(mainprogram->requesterwindow);
                        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
                        glBindFramebuffer(GL_FRAMEBUFFER, 0);
                        glDrawBuffer_Back();
                        glViewport(0, 0, glob->w, glob->h);
                        mainprogram->directmode = false;
                    }
                }
            }


            else {
                if (mainprogram->firsttime) {
                    mainprogram->firsttime = false;
                    mainprogram->leftmouse = false;
                    mainprogram->rightmouse = false;
                }
                //initial switch to live mode
                mainprogram->prevmodus = false;

                // prepare gathering of box data
                mainprogram->bdvptr[0] = mainprogram->bdcoords[0];
                mainprogram->bdtcptr[0] = mainprogram->bdtexcoords[0];
                mainprogram->bdcptr[0] = mainprogram->bdcolors[0];
                mainprogram->bdtptr[0] = mainprogram->bdtexes[0];
                mainprogram->bdrptr[0] = mainprogram->bdround[0];
                mainprogram->bdtnptr[0] = mainprogram->boxtexes[0];
                mainprogram->countingtexes[0] = 0;
                mainprogram->boxoffset[0] = 0;
                mainprogram->currbatch = 0;
                mainprogram->textbdvptr[0] = mainprogram->textbdcoords[0];
                mainprogram->textbdtcptr[0] = mainprogram->textbdtexcoords[0];
                mainprogram->textbdcptr[0] = mainprogram->textbdcolors[0];
                mainprogram->textbdtptr[0] = mainprogram->textbdtexes[0];
                mainprogram->textbdtnptr[0] = mainprogram->textboxtexes[0];
                mainprogram->textcountingtexes[0] = 0;
                mainprogram->textcurrbatch = 0;

                Boxx box;

#ifdef WINDOWS
                // user opened a .ewocvj file in Explorer
                int w_argc = 0;
                LPWSTR w_argv = CommandLineToArgvW(GetCommandLineW(), &w_argc)[1];
                if (w_argv) {
                    std::wstring ws = std::wstring(w_argv);
                    std::string path = std::string(ws.begin(), ws.end());
                    if (path != "") {
                        mainprogram->project->open(path, false, true);
                        mainprogram->undowaiting = 2;
                        mainprogram->binsroom = true;
                        mainprogram->undo_redo_save();
                        mainprogram->binsroom = false;
                        mainprogram->undo_redo_save();
                        std::string p = dirname(mainprogram->path);
                        mainprogram->currprojdir = dirname(p.substr(0, p.length() - 1));
                        mainprogram->path = "";
                        mainprogram->startloop = true;
                    }
                }
#endif

                // switch to optional ai features install screen
                box.acolor[3] = 1.0f;
                box.vtxcoords->x1 = -0.75f;
                box.vtxcoords->y1 = -0.6f;
                box.vtxcoords->w = 0.5f;
                box.vtxcoords->h = 0.25f;
                box.upvtxtoscr();
                {
                    BoxRoundness round(mainprogram->paramroundness);
                    draw_box(box.lcolor, box.acolor, &box, -1);
                    if (box.in()) {
                        draw_box(white, lightblue, &box, -1);
                        if (mainprogram->leftmouse) {
                            mainprogram->displayplugins = 1;
                        }
                    }
                }
                render_text("Optional AI install", white, box.vtxcoords->x1 + 0.05f, box.vtxcoords->y1 + 0.15f, 0.001f,
                            0.0016f);


                // handle starting with a new project on the drive
                box.acolor[3] = 1.0f;
                box.vtxcoords->x1 = -0.75f;
                box.vtxcoords->y1 = 0.0f;
                box.vtxcoords->w = 0.5f;
                box.vtxcoords->h = 0.25f;
                box.upvtxtoscr();
                {
                    BoxRoundness round(mainprogram->paramroundness, true, false, true, false);
                    draw_box(box.lcolor, box.acolor, &box, -1);
                    if (box.in()) {
                        draw_box(white, lightblue, &box, -1);
                        if (mainprogram->leftmouse) {
                            //start new project
                            std::string name = "Untitled_0";
                            std::string path;
                            int count = 0;
                            while (1) {
                                path = mainprogram->currprojdir + "/" + name;
                                if (!exists(path)) {
                                    break;
                                }
                                count++;
                                name = remove_version(name) + "_" + std::to_string(count);
                            }
                            std::string filepath =
                                    std::filesystem::canonical(mainprogram->currprojdir).generic_string() + "/" + name;
                            mainprogram->get_outname("Type name of new project (directory)", "", filepath);
                            if (mainprogram->path != "") {
                                SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
#ifdef WINDOWS
                                mainprogram->project->newp(mainprogram->path + "\\" + basename(mainprogram->path));
#endif
#ifdef POSIX
                                mainprogram->project->newp(mainprogram->path + "/" + basename(mainprogram->path));
#endif
                                mainprogram->currprojdir = dirname(mainprogram->path);
                                mainprogram->path = "";
                                mainprogram->startloop = true;
                                mainprogram->newproject = true;
                            }
                        }
                    }
                }
                if (!mainprogram->startloop) {
                    render_text("New project", white, box.vtxcoords->x1 + 0.05f, box.vtxcoords->y1 + 0.15f, 0.001f,
                                0.0016f);
                    //glBindFramebuffer(GL_FRAMEBUFFER, 0);
                    //glDrawBuffer_Back();
                }

                // handle opening an existing project on the drive
                box.vtxcoords->y1 = -0.25f;
                box.upvtxtoscr();
                {
                    BoxRoundness round(mainprogram->paramroundness, false, true, false, true);
                    draw_box(box.lcolor, box.acolor, &box, -1);
                    if (box.in()) {
                        draw_box(white, lightblue, &box, -1);
                        if (mainprogram->leftmouse) {
                            mainprogram->get_inname("Open project", "application/ewocvj2-project",
                                                    std::filesystem::canonical(mainprogram->currprojdir).generic_string());
                            if (mainprogram->path != "") {
                                SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
                                mainprogram->project->open(mainprogram->path, false, true);
                                std::string p = dirname(mainprogram->path);
                                mainprogram->currprojdir = dirname(p.substr(0, p.length() - 1));
                                mainprogram->path = "";
                                mainprogram->startloop = true;
                            }
                        }
                    }
                }
                if (!mainprogram->startloop) {
                    render_text("Open project", white, box.vtxcoords->x1 + 0.05f, box.vtxcoords->y1 + 0.15f, 0.001f,
                                0.0016f);
                    //glBindFramebuffer(GL_FRAMEBUFFER, 0);
                    //glDrawBuffer_Back();
                }

                box.vtxcoords->x1 = 0.0f;
                box.vtxcoords->y1 = 0.5f;
                box.vtxcoords->w = 0.95f;
                box.vtxcoords->h = 0.125f;
                box.upvtxtoscr();

                bool brk = false;
                // handle choosing recently used projects
                render_text("Recent project files:", white, box.vtxcoords->x1 + 0.015f,
                            box.vtxcoords->y1 + box.vtxcoords->h * 2.0f - 0.05f, 0.001f, 0.0016f);
                for (int i = 0; i < mainprogram->recentprojectpaths.size(); i++) {
                    if (i == 0)
                    {
                        BoxRoundness round(mainprogram->paramroundness, true, false, true, false);
                        draw_box(box.lcolor, box.acolor, &box, -1);
                    }
                    else if (i == mainprogram->recentprojectpaths.size() - 1)
                    {
                        BoxRoundness round(mainprogram->paramroundness, false, true, false, true);
                        draw_box(box.lcolor, box.acolor, &box, -1);
                    }
                    else
                    {
                        draw_box(box.lcolor, box.acolor, &box, -1);
                    }
                    if (box.in()) {
                        if (i == 0)
                        {
                            BoxRoundness round(mainprogram->paramroundness, true, false, true, false);
                            draw_box(white, lightblue, &box, -1);
                        }
                        else if (i == mainprogram->recentprojectpaths.size() - 1)
                        {
                            BoxRoundness round(mainprogram->paramroundness, false, true, false, true);
                            draw_box(white, lightblue, &box, -1);
                        }
                        else
                        {
                            draw_box(white, lightblue, &box, -1);
                        }
                        if (mainprogram->leftmouse) {
                            //SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
                            bool ret = mainprogram->project->open(mainprogram->recentprojectpaths[i], false, true);
                            if (ret) {
                                std::string p = dirname(mainprogram->recentprojectpaths[i]);
                                mainprogram->currprojdir = dirname(p.substr(0, p.length() - 1));
                                mainprogram->startloop = true;
                                brk = true;
                                mainprogram->leftmouse = false;
                                break;
                            }
                        }
                    }
                    render_text(remove_extension(basename(mainprogram->recentprojectpaths[i])), white,
                                box.vtxcoords->x1 + 0.015f, box.vtxcoords->y1 + 0.03f, 0.001f, 0.0016f);
                    box.vtxcoords->y1 -= 0.125f;
                    box.upvtxtoscr();
                }

                if (!brk) {
                    // allow exiting with x icon during project setup
                    draw_box(nullptr, deepred, 1.0f - 0.05f, 1.0f - 0.075f, 0.05f, 0.075f, -1);
                    render_text("x", white, 0.966f, 1.019f - 0.075f, 0.0012f, 0.002f);
                    if (mainprogram->my <= mainprogram->yvtxtoscr(0.075f) &&
                        mainprogram->mx > glob->w - mainprogram->xvtxtoscr(0.05f)) {
                        if (mainprogram->leftmouse) {
                            printf("stopped\n");

                            // Clean up UPnP port mapping before exit (thread-safe)
                            {
                                std::lock_guard<std::mutex> lock(mainprogram->upnpMutex);
                                if (mainprogram->upnpMapper) {
                                    std::cout << "Removing UPnP port mapping..." << std::endl;
                                    mainprogram->upnpMapper->removePortMapping(8000, "TCP");
                                    delete mainprogram->upnpMapper;
                                    mainprogram->upnpMapper = nullptr;
                                }
                            }

                            if (mainsegmentationroom && mainsegmentationroom->samBackend)
                                mainsegmentationroom->samBackend->cleanupSam3Outputs();
                            stopComfyUIServer();
                            osc_stop(); mainprogram->stop_audio_thread();
                            SDL_Quit();
                            exit(0);
                        }
                    }

                    mainprogram->leftmouse = false;

                    mainprogram->swap_main_window();
                    // This pre-startloop screen isn't paced by the_loop()'s
                    // fps limiter (only runs once startloop is true) and
                    // vsync is off, so without a cap it spins as fast as
                    // possible — starving SDL_PollEvent of scheduling time
                    // and making mouse input register only sporadically.
                    // Cap at ~30fps.
                    SDL_Delay(33);
                }
            }
        }

        if (mainprogram->startloop) {

            // update global timer iGlobalTime, used by some effects shaders
            std::chrono::high_resolution_clock::time_point now = std::chrono::high_resolution_clock::now();
            elapsed = std::chrono::duration_cast<std::chrono::duration<double>>(now - begintime);
            long long microcount = std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
            mainmix->oldtime = mainmix->time;
            mainmix->time = microcount / 1000000.0f;
            mainprogram->uniformCache->setFloat("iGlobalTime", mainmix->time);



            // Start network discovery for local seats (only once)
            if (!mainprogram->discoveryInitialized) {
                mainprogram->start_discovery();
                mainprogram->discoveryInitialized = true;
            }




            the_loop();  // main loop
            rec_frames();




        }
    }

    mainprogram->quitting = "stop";

#ifdef WINDOWS
    timeEndPeriod(1);
#endif
}
