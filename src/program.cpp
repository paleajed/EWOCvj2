#if defined(WIN32) && !defined(__linux__)
#define WINDOWS
#elif defined(__linux__) && !defined(WIN32)
#define POSIX
#define LINUX
#elif defined(__APPLE__)
#define POSIX
#define MACOS
#endif

//#include <boost/algorithm/string.hpp>

#include <cstdio>
#include <ostream>
#include <istream>
#include <iostream>

#include <fstream>

#include <ios>
#include <string>
#include <codecvt>
#include <algorithm>
#include <filesystem>
#include <cerrno>
#include <cmath>
#include <unordered_set>
#include <deque>
#include <sstream>
#include <thread>
#include <chrono>

#ifdef MACOS
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <climits>
#include <dispatch/dispatch.h>
#include "MacFileDialogs.h"
#include "MacWindowUtils.h"
#include "MacMenuActions.h"
#endif

#ifndef USE_GLES
#include "GL/glew.h"
#include "GL/gl.h"
#endif
#include <BeatDetektor.h>
#include <sndfile.h>
#include <fftw3.h>

#ifndef USE_GLES
#define FREEGLUT_STATIC
#define _LIB
#define FREEGLUT_LIB_PRAGMAS 0
#include "GL/freeglut.h"
#endif
#ifdef LINUX
#include <X11/Xlib.h>
#ifdef index
#undef index
#endif
#ifdef rindex
#undef rindex
#endif
#include <linux/videodev2.h>
#include <alsa/asoundlib.h>
#include <sys/ioctl.h>
#endif
#ifdef POSIX
#include <rtmidi/RtMidi.h>
#include "tinyfiledialogs.h"
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdlib>

// tinyfiledialogs shells out to system binaries (zenity/kdialog/...) via
// popen()/system(). When running from an AppImage, LD_LIBRARY_PATH points
// at the bundled libs so those system binaries get forced to link against
// mismatched (bundled) glib/gtk instead of their own, and fail to launch
// with no visible error. Clear it for the duration of the dialog call so
// spawned helpers resolve their libraries normally, then restore it.
namespace {
struct ScopedClearLdLibraryPath {
    bool had;
    std::string old;
    ScopedClearLdLibraryPath() {
        const char* v = getenv("LD_LIBRARY_PATH");
        had = v != nullptr;
        if (had) old = v;
        unsetenv("LD_LIBRARY_PATH");
    }
    ~ScopedClearLdLibraryPath() {
        if (had) setenv("LD_LIBRARY_PATH", old.c_str(), 1);
    }
};
}
#endif

#ifdef WINDOWS
#include <tchar.h>
#include "direnthwin/dirent.h"
#include <intrin.h>
#include <shobjidl.h>
#include <winsock2.h>
#include <Vfw.h>
#include <winsock2.h>
#define STRSAFE_NO_DEPRECATE
#include <initguid.h>
#include <dshow.h>
#pragma comment (lib, "strmiids.lib")
#pragma comment (lib, "Quartz.lib")
#pragma comment (lib, "ole32.lib")
#include <windows.h>
#include <tlhelp32.h>
#include <shellscalingapi.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include <comdef.h>
#endif

#ifdef WINDOWS
#include <Commdlg.h>
#include <initguid.h>
#include <KnownFolders.h>
#include <ShlObj.h>
#endif

#include <tuple>
#include <SDL3/SDL.h>
#include <turbojpeg.h>
#include <libavutil/channel_layout.h>

#include "AIStyleTransfer.h"

// my own header
#include "program.h"
#include "HdrPresent.h"
#include "UPnPPortMapper.h"
#include "VideoUpscalingInstaller.h"

#include <tinyfiledialogs.h>
extern "C" {
#include <libavdevice/avdevice.h>      // For device handling (e.g., avdevice_list_devices)
#include <libavformat/avformat.h>      // For format handling and AVFormatContext
#include <libavcodec/avcodec.h>        // For codec functions (if decoding is needed)
#include <libavutil/avutil.h>          // For utilities and general definitions
#include <libavutil/samplefmt.h>       // For sample formats, if working with audio
#include <libavutil/opt.h>             // For setting options on AVCodecContext, AVFormatContext, etc.
#include <libavutil/dict.h>            // For AVDictionary (avformat_open_input options)
#include <libavutil/log.h>             // For av_log_set_callback (avfoundation device enumeration)
#include <libavutil/pixdesc.h>         // For AVPixFmtDescriptor (GPU colour conversion)
}
#define PROGRAM_NAME "EWOCvj"



LayMidi::LayMidi() {
    // set up a LayMidi structure: it holds settings for MIDI controlling the generic layer controls
    this->play = new MidiElement;
    this->genplay = new MidiElement;
    this->backw = new MidiElement;
    this->genbackw = new MidiElement;
    this->pausestop = new MidiElement;
    this->bounce = new MidiElement;
    this->frforw = new MidiElement;
    this->frbackw = new MidiElement;
    this->stop = new MidiElement;
    this->loop = new MidiElement;
    this->scratch1 = new MidiElement;
    this->scratch2 = new MidiElement;
    this->scratchtouch = new MidiElement;
    this->speed = new MidiElement;
    this->speedzero = new MidiElement;
    this->opacity = new MidiElement;
    this->setcue = new MidiElement;
    this->tocue = new MidiElement;
    this->crossfade = new MidiElement;
    this->beatthres = new MidiElement;
}

LayMidi::~LayMidi() {
    // kill a LayMidi structure: it held settings for MIDI controlling the generic layer controls
    delete(this->play);
    delete(this->genplay);
    delete(this->backw);
    delete(this->genbackw);
    delete(this->pausestop);
    delete(this->bounce);
    delete(this->frforw);
    delete(this->frbackw);
    delete(this->stop);
    delete(this->loop);
    delete(this->scratch1);
    delete(this->scratch2);
    delete(this->scratchtouch);
    delete(this->speed);
    delete(this->speedzero);
    delete(this->opacity);
    delete(this->setcue);
    delete(this->tocue);
    delete(this->crossfade);
    delete(this->beatthres);
}

void MidiElement::register_midi() {
    // register a MIDIlearn setup to belong to a button or a parameter
    this->midiport = canonical_midiport(this->midiport);  // device names saved by older versions
    if (this->midiport == "") return;
    mainmix->unlink_midi_target(!mainprogram->prevmodus, this);
    registered_midi &rm = mainmix->midi_registrations[!mainprogram->prevmodus][this->midi0][this->midi1][this->midiport];
    // a control has only one general MIDI function (params and buttons assigned to it stay)
    if (rm.midielem) {
        rm.midielem->midi0 = -1;
        rm.midielem->midi1= -1;
        rm.midielem->midiport = "";
        rm.midielem = nullptr;
    }

    // put the registration structure in a list per comp mode
    // so we can get at the right button or parameter belonging to a certain MIDI control
    rm.midielem = this;
}

void MidiElement::unregister_midi() {
    // unregister a MIDI control: remove all registrations of this element (both comp modes),
    // independent of its current midi fields
    if (mainmix) mainmix->forget_midi_target(this);
}

// OpenGL extension constants for GPU memory info
#ifndef GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX
#define GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049
#endif
#ifndef GL_TEXTURE_FREE_MEMORY_ATI
#define GL_TEXTURE_FREE_MEMORY_ATI 0x87FC
#endif

int Program::getFreeVRAM() {
    GLint freeMemKB = 0;

    // Try NVIDIA extension first (GL_NVX_gpu_memory_info)
    glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &freeMemKB);
    if (glGetError() == GL_NO_ERROR && freeMemKB > 0) {
        return freeMemKB / 1024;  // Convert KB to MB
    }

    // Try AMD extension (GL_ATI_meminfo)
    GLint memInfo[4] = {0};
    glGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, memInfo);
    if (glGetError() == GL_NO_ERROR && memInfo[0] > 0) {
        return memInfo[0] / 1024;  // Convert KB to MB
    }

    return -1;  // Not available
}


unsigned int EWOC_DisplayIndexToID(int index) {
    int numd = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&numd);
    SDL_DisplayID result = 0;
    if (ids && index >= 0 && index < numd) result = ids[index];
    if (ids) SDL_free(ids);
    return (unsigned int)result;
}

int EWOC_DisplayIDToIndex(unsigned int id) {
    int numd = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&numd);
    int result = -1;
    if (ids) {
        for (int i = 0; i < numd; i++) {
            if (ids[i] == (SDL_DisplayID)id) { result = i; break; }
        }
        SDL_free(ids);
    }
    return result;
}


Program::Program() : ndimanager(NDIManager::getInstance()), upnpMapper(nullptr) {
    ndimanager.initialize();

    // setup the main pervasive mainprogram structure
    // it holds all pervasive lements that don't directly belong to the mix (mainmix) or the bins screen (binsmain)
	this->project = new Project;

    // get the standard docpath (the EWOCvj2 directory inside the OS's Documents
    // folder - looked up via SHGetKnownFolderPath on Windows, the XDG user-dirs
    // config on Linux since that folder's real name is locale-dependent there,
    // or the always-English "Documents" on macOS)
    // get the fontpath from the respective OS
    // set the contentpath to the Videos directory of the respective OS
    // get the OS temp path and create an EWOCvj2 folder in it
#ifdef WINDOWS
    wchar_t *wcharPath1 = 0;
	HRESULT hr = SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &wcharPath1);
    std::filesystem::path p1(wcharPath1);
    this->docpath = p1.generic_string() + "/EWOCvj2/";
    CoTaskMemFree(wcharPath1);
    if (!exists(this->docpath)) std::filesystem::create_directory(this->docpath);
    wchar_t *wcharPath2 = 0;
    HRESULT hr2 = SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &wcharPath2);
    std::filesystem::path p2(wcharPath2);
    this->fontpath = p2.generic_string();
    CoTaskMemFree(wcharPath2);
    wchar_t *wcharPath3 = 0;
    HRESULT hr3 = SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &wcharPath3);
    std::filesystem::path p3(wcharPath3);
    this->contentpath = p3.generic_string() + "/";
    CoTaskMemFree(wcharPath3);
	wchar_t *wcharPath4 = 0;
	SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &wcharPath4);
    std::filesystem::path p4(wcharPath4);
    CoTaskMemFree(wcharPath4);
	this->temppath = p4.generic_string() + "/EWOCvj2/temp/";
    std::filesystem::create_directories(std::filesystem::path(this->temppath));
    // program output goes to console + log file, see logtee_start() in main/WinMain
#endif
#ifdef POSIX
	std::string homedir(getenv("HOME"));
#ifdef MACOS
	this->temppath = homedir + "/Library/Caches/EWOCvj2/temp/";
#else
	this->temppath = homedir + "/.ewocvj2/temp/";
#endif
#ifdef MACOS
    // macOS localizes the *display* name of ~/Documents via Finder's
    // .localized mechanism, but the real on-disk directory name is always
    // the English "Documents" regardless of system language, so hardcoding
    // it here is correct and matches Apple's own guidance.
    this->docpath = homedir + "/Documents/EWOCvj2/";
#else
    // Linux has no such guarantee: the real on-disk directory name follows
    // XDG user-dirs and is genuinely translated (e.g. "Documenten" on a
    // Dutch locale), so it must be looked up via getdocumentspath() rather
    // than assumed to be "Documents".
    this->docpath = getdocumentspath() + "/EWOCvj2/";
#endif
#ifdef MACOS
    this->contentpath = homedir + "/Movies/";
    {
        // fontdir defaults to the Linux-only "/usr/share/fonts" (see
        // program.h) and is otherwise never set on macOS. Resolve the
        // .app bundle's Contents/Resources directory (fonts are copied
        // there at build time, see CMakeLists.txt) from the running
        // executable's own path, which works regardless of how/where the
        // app was launched from (unlike a CWD-relative path).
        char exePath[PATH_MAX];
        uint32_t exePathSize = sizeof(exePath);
        if (_NSGetExecutablePath(exePath, &exePathSize) == 0) {
            std::error_code ec;
            std::filesystem::path resolvedExe = std::filesystem::canonical(exePath, ec);
            if (!ec) {
                // resolvedExe is .../EWOCvj2.app/Contents/MacOS/EWOCvj2
                this->fontdir = resolvedExe.parent_path().parent_path().generic_string() + "/Resources";
                this->resourcedir = this->fontdir;
            }
        }

        // Point the Vulkan loader at our own bundled MoltenVK ICD (see
        // CMakeLists.txt) instead of relying on the end user having
        // MacPorts/Homebrew's Vulkan stack installed — RealESRGAN's ncnn
        // backend needs a working ICD to use the GPU at all. Must happen
        // before any Vulkan instance is created (ncnn's GPU init is lazy,
        // triggered on first use, so this constructor is early enough) and
        // is a no-op (falls through to the loader's normal system search)
        // if the bundled manifest is somehow missing rather than one
        // possible cause of Vulkan being unavailable.
        if (!this->resourcedir.empty()) {
            std::string moltenVkIcd = this->resourcedir + "/vulkan/MoltenVK_icd.json";
            if (std::filesystem::exists(moltenVkIcd)) {
                setenv("VK_ICD_FILENAMES", moltenVkIcd.c_str(), 1);
                setenv("VK_DRIVER_FILES", moltenVkIcd.c_str(), 1);  // newer loader's non-deprecated alias
            }
        }
    }
#else
    // Linux XDG user-dirs genuinely translates this folder's on-disk name
    // (e.g. "Video's" on a Dutch locale) - see getdocumentspath() above.
    this->contentpath = getvideospath() + "/";
#endif
#endif
    this->currshelfdir = this->docpath + "shelves/";
    this->currfilesdir = this->contentpath;

    // height of the small boxes top left and next to center holding, among other things, the scene letters
	this->numh = this->numh * glob->w / glob->h;
    // layer monitor height
	this->layh = this->layh * (glob->w / glob->h) / (1920.0f /  1080.0f);
	// height of the video output monitors
    this->monh = this->monh * (glob->w / glob->h) / (1920.0f /  1080.0f);

	this->mainbox = new Boxx;
	this->mainbox->vtxcoords->x1 = -1.1f;
	this->mainbox->vtxcoords->y1 = -1.1f;
	this->mainbox->vtxcoords->w = 2.2f;
	this->mainbox->vtxcoords->h = 2.2f;
	this->mainbox->upvtxtoscr();
	this->mainbox->tooltiptitle = "Activate main menu ";
	this->mainbox->tooltip = "Rightclick in any empty area to trigger the main options menu. ";
	this->scrollboxes[0] = new Boxx;
	this->scrollboxes[0]->vtxcoords->x1 = -1.0f + this->numw;
	this->scrollboxes[0]->vtxcoords->y1 = 1.0f - this->layh - 0.05f;
	this->scrollboxes[0]->vtxcoords->w = this->layw * 3.0f;
	this->scrollboxes[0]->vtxcoords->h = 0.05f;
	this->scrollboxes[0]->upvtxtoscr();
	this->scrollboxes[0]->tooltiptitle = "Deck A Layer stack scroll bar ";
	this->scrollboxes[0]->tooltip = "Scroll bar for layer stack.  Divided in total number of layer parts for deck A. Lightgrey part is the visible layer monitors part.  Leftdragging the lightgrey part allows scrolling.  So does leftclicking the black parts or using the mousewheel. ";
	this->scrollboxes[1] = new Boxx;
	this->scrollboxes[1]->vtxcoords->x1 = this->numw;
	this->scrollboxes[1]->vtxcoords->y1 = 1.0f - this->layh - 0.05f;
	this->scrollboxes[1]->vtxcoords->w = this->layw * 3.0f;
	this->scrollboxes[1]->vtxcoords->h = 0.05f;
	this->scrollboxes[1]->upvtxtoscr();
	this->scrollboxes[1]->tooltiptitle = "Deck B Layer stack scroll bar ";
	this->scrollboxes[1]->tooltip = "Scroll bar for layer stack.  Divided in total number of layer parts for deck B. Lightgrey part is the visible layer monitors part.  Leftdragging the lightgrey part allows scrolling.  So does leftclicking the black parts or using the mousewheel. ";

    // generic rebnaming box
    this->renamingbox = new Boxx;
    this->renamingbox->vtxcoords->x1 = -0.5f;
    this->renamingbox->vtxcoords->y1 = -0.2f;
    this->renamingbox->vtxcoords->w = 1.0f;
    this->renamingbox->vtxcoords->h = 0.2f;
    this->renamingbox->upvtxtoscr();
    this->renamingbox->tooltiptitle = "Rename bin element ";
    this->renamingbox->tooltip = "Use keyboard to edit media element display name. ";

    // color wheel box
	this->cwbox = new Boxx;

	this->swapdeckbox = new Boxx;
	this->swapdeckbox->vtxcoords->x1 = 0.0f;
	this->swapdeckbox->vtxcoords->y1 = 1 - (1 + 2) * this->numh;
	this->swapdeckbox->vtxcoords->w = this->numw;
	this->swapdeckbox->vtxcoords->h = this->numh;
	this->swapdeckbox->upvtxtoscr();
	this->swapdeckbox->tooltiptitle = "Swap decks ";
	this->swapdeckbox->tooltip = "Leftclick sswaps A and B decks ";

    // several copy_to_comp SEND boxes: they copy between preview and performance streams
    // first: copying to output streams
    // per deck
    this->toscreenA = new Button(false);
    this->toscreenA->toggle = 0;
    this->toscreenA->name[0] = "SEND";
    this->toscreenA->name[1] = "SEND";
    this->toscreenA->box->vtxcoords->x1 = -0.3;
    this->toscreenA->box->vtxcoords->y1 = -1.0f + this->monh / 2.0f;
    this->toscreenA->box->vtxcoords->w = 0.3 / 2.0;
    this->toscreenA->box->vtxcoords->h = 0.3 / 3.0;
    this->toscreenA->box->upvtxtoscr();
    this->toscreenA->box->tooltiptitle = "Send preview deck A stream to output ";
    this->toscreenA->box->tooltip = "Leftclick sends/copies the deck A stream being previewed to the output streams ";

    this->toscreenB = new Button(false);
    this->toscreenB->toggle = 0;
    this->toscreenB->name[0] = "SEND";
    this->toscreenB->name[1] = "SEND";
    this->toscreenB->box->vtxcoords->x1 = 0.15;
    this->toscreenB->box->vtxcoords->y1 = -1.0f + this->monh / 2.0f;
    this->toscreenB->box->vtxcoords->w = 0.3 / 2.0;
    this->toscreenB->box->vtxcoords->h = 0.3 / 3.0;
    this->toscreenB->box->upvtxtoscr();
    this->toscreenB->box->tooltiptitle = "Send preview deck B stream to output ";
    this->toscreenB->box->tooltip = "Leftclick sends/copies the deck B stream being previewed to the output streams ";

    // the mix
    this->toscreenM = new Button(false);
    this->toscreenM->toggle = 0;
    this->toscreenM->name[0] = "SEND";
    this->toscreenM->name[1] = "SEND";
    this->toscreenM->box->vtxcoords->x1 = 0.15;
    this->toscreenM->box->vtxcoords->y1 = -1.0f + this->monh * 2.0f - 0.1f;
    this->toscreenM->box->vtxcoords->w = 0.3 / 2.0;
    this->toscreenM->box->vtxcoords->h = 0.3 / 3.0;
    this->toscreenM->box->upvtxtoscr();
    this->toscreenM->box->tooltiptitle = "Send entire preview stream to output ";
    this->toscreenM->box->tooltip = "Leftclick sends/copies the entire stream being previewed to the output streams ";


    for (int m = 0; m < 2; m++) {
        std::string ab = "A";
        if (m == 1) ab = "B";
        for (int i = 0; i < 3; i++) {
            // for copying to/from scenes
            this->toscene[m][0][i] = new Button(false);
            this->toscene[m][0][i]->toggle = 0;
            this->toscene[m][0][i]->name[0] = "";
            this->toscene[m][0][i]->name[1] = "";
            this->toscene[m][0][i]->box->vtxcoords->x1 = -0.225f + m * (0.3f + 0.075f);
            this->toscene[m][0][i]->box->vtxcoords->h = (((-1.0f + this->monh * 2.0f - 0.1f) - (-1.0f + this->monh / 2.0f) - 0.1f) / 3.0f);
            this->toscene[m][0][i]->box->vtxcoords->y1 = (-1.0f + this->monh / 2.0f) + (2 - i) * this->toscene[m][0][i]->box->vtxcoords->h + 0.1f;
            this->toscene[m][0][i]->box->vtxcoords->w = 0.3f / 4.0f;
            this->toscene[m][0][i]->box->upvtxtoscr();
            this->toscene[m][0][i]->box->tooltiptitle = "Send deck" + ab + " preview stream to scene. ";
            this->toscene[m][0][i]->box->tooltip = "Leftclick sends/copies the deck" + ab + " stream being previewed to the scene number " + std::to_string(i) + ". ";
            this->toscene[m][1][i] = new Button(false);
            this->toscene[m][1][i]->toggle = 0;
            this->toscene[m][1][i]->name[0] = "";
            this->toscene[m][1][i]->name[1] = "";
            this->toscene[m][1][i]->box->vtxcoords->x1 = -0.3f + m * (0.3f + 0.225f);
            this->toscene[m][1][i]->box->vtxcoords->h = (((-1.0f + this->monh * 2.0f - 0.1f) - (-1.0f + this->monh / 2.0f) - 0.1f) / 3.0f);
            this->toscene[m][1][i]->box->vtxcoords->y1 = (-1.0f + this->monh / 2.0f) + (2 - i) * this->toscene[m][1][i]->box->vtxcoords->h + 0.1f;
            this->toscene[m][1][i]->box->vtxcoords->w = 0.3f / 4.0f;
            this->toscene[m][1][i]->box->upvtxtoscr();
            this->toscene[m][1][i]->box->tooltiptitle = "Send scene" + std::to_string(i) + " of output stream to deck " + ab + " of preview stream. ";
            this->toscene[m][1][i]->box->tooltip = "Leftclick sends/copies scene" + std::to_string(i) + " of ouput stream  to deck " + ab + " of the preview stream. ";
        }
    }

    // copying back to preview stream
    // per deck
    this->backtopreA = new Button(false);
    this->backtopreA->toggle = 0;
    this->backtopreA->name[0] = "SEND";
    this->backtopreA->name[1] = "SEND";
    this->backtopreA->box->vtxcoords->x1 = -0.3;
    this->backtopreA->box->vtxcoords->y1 = -1.0f + this->monh / 2.0f - 0.1f;
    this->backtopreA->box->vtxcoords->w = 0.15f;
    this->backtopreA->box->vtxcoords->h = 0.1f;
    this->backtopreA->box->upvtxtoscr();
    this->backtopreA->box->tooltiptitle = "Send output streams to preview ";
    this->backtopreA->box->tooltip = "Leftclick sends/copies the streams being output into the preview streams ";

    this->backtopreB = new Button(false);
    this->backtopreB->toggle = 0;
    this->backtopreB->name[0] = "SEND";
    this->backtopreB->name[1] = "SEND";
    this->backtopreB->box->vtxcoords->x1 = 0.15;
    this->backtopreB->box->vtxcoords->y1 = -1.0f + this->monh / 2.0f - 0.1f;
    this->backtopreB->box->vtxcoords->w = 0.15f;
    this->backtopreB->box->vtxcoords->h = 0.1f;
    this->backtopreB->box->upvtxtoscr();
    this->backtopreB->box->tooltiptitle = "Send output streams to preview ";
    this->backtopreB->box->tooltip = "Leftclick sends/copies the streams being output into the preview streams ";

    // the mix
    this->backtopreM = new Button(false);
    this->backtopreM->toggle = 0;
    this->backtopreM->name[0] = "SEND";
    this->backtopreM->name[1] = "SEND";
    this->backtopreM->box->vtxcoords->x1 = -0.3;
    this->backtopreM->box->vtxcoords->y1 = -1.0f + this->monh * 2.0f - 0.1f;
    this->backtopreM->box->vtxcoords->w = 0.15f;
    this->backtopreM->box->vtxcoords->h = 0.1f;
    this->backtopreM->box->upvtxtoscr();
    this->backtopreM->box->tooltiptitle = "Send entire output stream to preview ";
    this->backtopreM->box->tooltip = "Leftclick sends/copies the entire stream being output into the preview streams ";

    // switching between preview and preformance streams
    this->modusbut = new Button(false);
	this->modusbut->toggle = 1;
	this->modusbut->name[0] = "LIVE MODUS";
	this->modusbut->name[1] = "PREVIEW MODUS";
    this->modusbut->box->lcolor[0] = 0.7f;
    this->modusbut->box->lcolor[1] = 0.7f;
    this->modusbut->box->lcolor[2] = 0.7f;
    this->modusbut->box->lcolor[3] = 1.0f;
	this->modusbut->box->vtxcoords->x1 = -0.3f - (0.3f / 2.0f);
	this->modusbut->box->vtxcoords->y1 = -1.0f + this->monh;
	this->modusbut->box->vtxcoords->w = 0.3f / 2.0f;
	this->modusbut->box->vtxcoords->h = 0.3f / 3.0f;
	this->modusbut->box->upvtxtoscr();
	this->modusbut->box->tooltiptitle = "LIVE/PREVIEW modus switch ";
	this->modusbut->box->tooltip = "Leftclicking toggles between preview modus (changes are previewed, then sent to/from output) and live modus (changes appear in output immediately) ";
	this->modusbut->tcol[0] = 0.0f;
	this->modusbut->tcol[1] = 0.0f;
	this->modusbut->tcol[2] = 0.0f;
	this->modusbut->tcol[3] = 1.0f;

	// TIMECODE: right above the modus button, same size; opens the timecode table (live modus only)
	this->timecodebut = new Button(false);
	this->timecodebut->toggle = 1;
	this->timecodebut->name[0] = "TIMECODE";
	this->timecodebut->name[1] = "TIMECODE";
	this->timecodebut->box->lcolor[0] = 0.7f;
	this->timecodebut->box->lcolor[1] = 0.7f;
	this->timecodebut->box->lcolor[2] = 0.7f;
	this->timecodebut->box->lcolor[3] = 1.0f;
	this->timecodebut->box->vtxcoords->x1 = this->modusbut->box->vtxcoords->x1;
	this->timecodebut->box->vtxcoords->y1 = -1.0f + this->monh + 0.3f / 3.0f + 0.005f;
	this->timecodebut->box->vtxcoords->w = 0.3f / 2.0f;
	this->timecodebut->box->vtxcoords->h = 0.3f / 3.0f;
	this->timecodebut->box->upvtxtoscr();
	this->timecodebut->box->tooltiptitle = "Timecode table ";
	this->timecodebut->box->tooltip = "Leftclicking opens the timecode table (live modus only): choose the timecode source (MIDI timecode, Art-Net, LTC audio or an internal clock) and make a list of cues that each run an action when the timecode passes them. ";
	this->timecodebut->tcol[0] = 0.0f;
	this->timecodebut->tcol[1] = 0.7f;
	this->timecodebut->tcol[2] = 0.0f;
	this->timecodebut->tcol[3] = 1.0f;

	this->layerwarpbut = new Button(false);
	this->layerwarpbut->toggle = 1;
	this->layerwarpbut->name[0] = "LAYER WARP";
	this->layerwarpbut->name[1] = "LAYER WARP";
	this->layerwarpbut->box->lcolor[0] = 0.7f;
	this->layerwarpbut->box->lcolor[1] = 0.7f;
	this->layerwarpbut->box->lcolor[2] = 0.7f;
	this->layerwarpbut->box->lcolor[3] = 1.0f;
	this->layerwarpbut->box->vtxcoords->x1 = 0.3f;
	this->layerwarpbut->box->vtxcoords->y1 = -1.0f + this->monh;
	this->layerwarpbut->box->vtxcoords->w = 0.3f / 2.0f;
	this->layerwarpbut->box->vtxcoords->h = 0.3f / 3.0f;
	this->layerwarpbut->box->upvtxtoscr();
	this->layerwarpbut->box->tooltiptitle = "Layer warp ";
	this->layerwarpbut->box->tooltip = "Leftclicking toggles layer warp mode: the selected layers are shown in a big canvas where the current layer can be warped by a free-form network of knots. All changes are applied directly. ";
	this->layerwarpbut->tcol[0] = 0.0f;
	this->layerwarpbut->tcol[1] = 0.7f;
	this->layerwarpbut->tcol[2] = 0.0f;
	this->layerwarpbut->tcol[3] = 1.0f;

	// MAPPING: above the LAYER WARP button, same size
	this->projmapbut = new Button(false);
	this->projmapbut->toggle = 1;
	this->projmapbut->name[0] = "MAPPING";
	this->projmapbut->name[1] = "MAPPING";
	this->projmapbut->box->lcolor[0] = 0.7f;
	this->projmapbut->box->lcolor[1] = 0.7f;
	this->projmapbut->box->lcolor[2] = 0.7f;
	this->projmapbut->box->lcolor[3] = 1.0f;
	this->projmapbut->box->vtxcoords->x1 = 0.3f;
	this->projmapbut->box->vtxcoords->y1 = -1.0f + this->monh + 0.3f / 3.0f + 0.005f;
	this->projmapbut->box->vtxcoords->w = 0.3f / 2.0f;
	this->projmapbut->box->vtxcoords->h = 0.3f / 3.0f;
	this->projmapbut->box->upvtxtoscr();
	this->projmapbut->box->tooltiptitle = "Projection mapping ";
	this->projmapbut->box->tooltip = "Leftclicking toggles projection mapping mode: a webcam watches the surfaces a beamer (external display) projects on, SAM3 segments them, and the current layer is projected on the segments you select. ";
	this->projmapbut->tcol[0] = 0.0f;
	this->projmapbut->tcol[1] = 0.7f;
	this->projmapbut->tcol[2] = 0.0f;
	this->projmapbut->tcol[3] = 1.0f;

    // output monitors: see tooltiptitle for explanation
	this->outputmonitor = new Boxx;
	this->outputmonitor->vtxcoords->x1 = -0.15f;
	this->outputmonitor->vtxcoords->y1 = -1.0f + this->monh;
	this->outputmonitor->vtxcoords->w = 0.3f;
	this->outputmonitor->vtxcoords->h = this->monh;
	this->outputmonitor->upvtxtoscr();
	this->outputmonitor->tooltiptitle = "Output monitor ";
	this->outputmonitor->tooltip = "Shows mix of output stream when in preview modus.  Rightclick menu allows sending monitor image fullscreen to another display device. ";

	this->mainmonitor = new Boxx;
	this->mainmonitor->vtxcoords->x1 = -0.3f;
	this->mainmonitor->vtxcoords->y1 = -1.0f;
	this->mainmonitor->vtxcoords->w = 0.6f;
	this->mainmonitor->vtxcoords->h = this->monh * 2.0f;
	this->mainmonitor->upvtxtoscr();
	this->mainmonitor->tooltiptitle = "A+B monitor ";
	this->mainmonitor->tooltip = "Shows crossfaded or wiped A+B mix of preview stream (preview modus) or output stream (live modus).  Rightclick menu allows setting wipes and sending monitor image fullscreen to another display device. Leftclick/drag on image affects some wipe modes. ";

	this->deckmonitor[0] = new Boxx;
	this->deckmonitor[0]->vtxcoords->x1 = -0.6f;
	this->deckmonitor[0]->vtxcoords->y1 = -1.0f;
	this->deckmonitor[0]->vtxcoords->w = 0.3f;
	this->deckmonitor[0]->vtxcoords->h = this->monh;
	this->deckmonitor[0]->upvtxtoscr();
	this->deckmonitor[0]->tooltiptitle = "Deck A monitor ";
	this->deckmonitor[0]->tooltip = "Shows deck A stream.  Rightclick menu allows sending monitor image fullscreen to another display device. Leftclick/drag on image affects some local layer wipe modes. ";

	this->deckmonitor[1] = new Boxx;
	this->deckmonitor[1]->vtxcoords->x1 = 0.3f;
	this->deckmonitor[1]->vtxcoords->y1 = -1.0f;
	this->deckmonitor[1]->vtxcoords->w = 0.3f;
	this->deckmonitor[1]->vtxcoords->h = this->monh;
	this->deckmonitor[1]->upvtxtoscr();
	this->deckmonitor[1]->tooltiptitle = "Deck B monitor ";
	this->deckmonitor[1]->tooltip = "Shows deck B stream.  Rightclick menu allows sending monitor image fullscreen to another display device. Leftclick/drag on image affects some local layer wipe modes. ";

    // buttons for switching between layer effects and stream effects
    // layer effects: affect one layer
    // stream effects: affect all layers up to this one

    // A deck
	this->effcat[0] = new Button(false);
    this->effcat[0]->name[0] = "effcat";
	this->effcat[0]->toggle = 1;
	this->effcat[0]->name[0] = "Layer mode";
	this->effcat[0]->name[1] = "Stream mode";
    this->effcat[0]->box->lcolor[0] = 0.7;
    this->effcat[0]->box->lcolor[1] = 0.7;
    this->effcat[0]->box->lcolor[2] = 0.7;
    this->effcat[0]->box->lcolor[3] = 1.0;
	this->effcat[0]->box->vtxcoords->x1 = -1.0f;
	this->effcat[0]->box->vtxcoords->y1 = 1.0f - this->layh * 1.5f - 0.285f;
	this->effcat[0]->box->vtxcoords->w = 0.0375f;
	this->effcat[0]->box->vtxcoords->h = 0.22f;
	this->effcat[0]->box->upvtxtoscr();
	this->effcat[0]->box->tooltiptitle = "Layer/stream effects toggle ";
	this->effcat[0]->box->tooltip = "Leftclick toggles between layer effects queue (these effects only affect the current layer) and stream effects queue (effects affect mix of all layers upto and including the current one). If set to Layer effects, a red box background notifies the user that there are stream effects enabled on this layer. ";

    //B deck
	this->effcat[1] = new Button(false);
    this->effcat[1]->name[0] = "effcat";
	this->effcat[1]->toggle = 1;
	this->effcat[1]->name[0] = "Layer mode";
	this->effcat[1]->name[1] = "Stream mode";
	float xoffset = 1.0f + this->layw - 0.019f;
    this->effcat[1]->box->lcolor[0] = 0.7;
    this->effcat[1]->box->lcolor[1] = 0.7;
    this->effcat[1]->box->lcolor[2] = 0.7;
    this->effcat[1]->box->lcolor[3] = 1.0;
	this->effcat[1]->box->vtxcoords->x1 = -1.0f + this->numw - 0.0375f + xoffset;
	this->effcat[1]->box->vtxcoords->y1 = 1.0f - this->layh * 1.5f - 0.285f;
	this->effcat[1]->box->vtxcoords->w = 0.0375f;
	this->effcat[1]->box->vtxcoords->h = 0.22f;
	this->effcat[1]->box->upvtxtoscr();
	this->effcat[1]->box->tooltiptitle = "Layer/stream effects toggle ";
	this->effcat[1]->box->tooltip = "Leftclick toggles between layer effects queue (these effects only affect the current layer) and stream effects queue (effects affect mix of all layers upto and including the current one). If set to Layer effects, a red box background notifies the user that there are stream effects enabled on this layer. ";

    // scroll boxes for effects list
    // deck A up
	this->effscrollupA = new Boxx;
	this->effscrollupA->vtxcoords->x1 = -1.0;
	this->effscrollupA->vtxcoords->y1 = 1.0 - this->layh * 1.5f - 0.05f;
	this->effscrollupA->vtxcoords->w = 0.0375f;
	this->effscrollupA->vtxcoords->h = 0.075f;
	this->effscrollupA->upvtxtoscr();
	this->effscrollupA->tooltiptitle = "Scroll effects queue up ";
	this->effscrollupA->tooltip = "Leftclicking scrolls the effect queue up ";

    // deck B up
	this->effscrollupB = new Boxx;
	this->effscrollupB->vtxcoords->x1 = 1.0 - 0.075f;
	this->effscrollupB->vtxcoords->y1 = 1.0 - this->layh * 1.5f - 0.05f;
	this->effscrollupB->vtxcoords->w = 0.0375f;
	this->effscrollupB->vtxcoords->h = 0.075f;
	this->effscrollupB->upvtxtoscr();
	this->effscrollupB->tooltiptitle = "Scroll effects queue up ";
	this->effscrollupB->tooltip = "Leftclicking scrolls the effect queue up ";

    // deck A down
	this->effscrolldownA = new Boxx;
	this->effscrolldownA->vtxcoords->x1 = -1.0;
	this->effscrolldownA->vtxcoords->y1 = 1.0 - this->layh * 1.5f - 0.375f;
	this->effscrolldownA->vtxcoords->w = 0.0375f;
	this->effscrolldownA->vtxcoords->h = 0.075f;
	this->effscrolldownA->upvtxtoscr();
	this->effscrolldownA->tooltiptitle = "Scroll effects queue down ";
	this->effscrolldownA->tooltip = "Leftclicking scrolls the effect queue down ";

    //deck B down
	this->effscrolldownB = new Boxx;
	this->effscrolldownB->vtxcoords->x1 = 1.0 - 0.075f;
	this->effscrolldownB->vtxcoords->y1 = 1.0 - this->layh * 1.5f - 0.375f;
	this->effscrolldownB->vtxcoords->w = 0.0375f;
	this->effscrolldownB->vtxcoords->h = 0.075f;
	this->effscrolldownB->upvtxtoscr();
	this->effscrolldownB->tooltiptitle = "Scroll effects queue down ";
	this->effscrolldownB->tooltip = "Leftclicking scrolls the effect queue down ";

    // scrolling entries in the list that allows reordering files to be loaded before loading
    this->orderscrollup = new Boxx;
    this->orderscrollup->vtxcoords->x1 = -0.45f;
    this->orderscrollup->vtxcoords->y1 = 0.8f;
    this->orderscrollup->vtxcoords->w = 0.05f;
    this->orderscrollup->vtxcoords->h = 0.1f;
    this->orderscrollup->upvtxtoscr();
    this->orderscrollup->tooltiptitle = "Scroll orderlist up ";
    this->orderscrollup->tooltip = "Leftclicking scrolls the orderlist up ";

    this->orderscrolldown = new Boxx;
    this->orderscrolldown->vtxcoords->x1 = -0.45f;
    this->orderscrolldown->vtxcoords->y1 = 0.7f;
    this->orderscrolldown->vtxcoords->w = 0.05f;
    this->orderscrolldown->vtxcoords->h = 0.1f;
    this->orderscrolldown->upvtxtoscr();
    this->orderscrolldown->tooltiptitle = "Scroll orderlist down ";
    this->orderscrolldown->tooltip = "Leftclicking scrolls the orderlist down ";

    // scroll the global searchlist in the preferences
    this->defaultsearchscrollup = new Boxx;
    this->defaultsearchscrollup->vtxcoords->x1 = -0.6f;
    this->defaultsearchscrollup->vtxcoords->y1 = -0.6f;
    this->defaultsearchscrollup->vtxcoords->w = 0.1f;
    this->defaultsearchscrollup->vtxcoords->h = 0.2f;
    this->defaultsearchscrollup->upvtxtoscr();
    this->defaultsearchscrollup->tooltiptitle = "Scroll list up ";
    this->defaultsearchscrollup->tooltip = "Leftclicking scrolls list up ";

    this->defaultsearchscrolldown = new Boxx;
    this->defaultsearchscrolldown->vtxcoords->x1 = -0.6f;
    this->defaultsearchscrolldown->vtxcoords->y1 = -0.8f;
    this->defaultsearchscrolldown->vtxcoords->w = 0.1f;
    this->defaultsearchscrolldown->vtxcoords->h = 0.2f;
    this->defaultsearchscrolldown->upvtxtoscr();
    this->defaultsearchscrolldown->tooltiptitle = "Scroll list down ";
    this->defaultsearchscrolldown->tooltip = "Leftclicking scrolls list down ";

    // scroll the search location list when retargeting files
    // retargeting is a system that allows retargeting files of a project that is being loaded that can't be found to another location
    this->searchscrollup = new Boxx;
    this->searchscrollup->vtxcoords->x1 = -0.45f;
    this->searchscrollup->vtxcoords->y1 = -0.2f;
    this->searchscrollup->vtxcoords->w = 0.05f;
    this->searchscrollup->vtxcoords->h = 0.1f;
    this->searchscrollup->upvtxtoscr();
    this->searchscrollup->tooltiptitle = "Scroll searchlist up ";
    this->searchscrollup->tooltip = "Leftclicking scrolls the searchlist up ";

    this->searchscrolldown = new Boxx;
    this->searchscrolldown->vtxcoords->x1 = -0.45f;
    this->searchscrolldown->vtxcoords->y1 = -0.3f;
    this->searchscrolldown->vtxcoords->w = 0.05f;
    this->searchscrolldown->vtxcoords->h = 0.1f;
    this->searchscrolldown->upvtxtoscr();
    this->searchscrolldown->tooltiptitle = "Scroll searchlist down ";
    this->searchscrolldown->tooltip = "Leftclicking scrolls the searchlist down ";

    // scroll the optional AI install list (too many entries to fit on one screen)
    this->aiinstallscrollup = new Boxx;
    this->aiinstallscrollup->vtxcoords->x1 = -0.95f;
    this->aiinstallscrollup->vtxcoords->y1 = 0.85f;
    this->aiinstallscrollup->vtxcoords->w = 0.05f;
    this->aiinstallscrollup->vtxcoords->h = 0.08f;
    this->aiinstallscrollup->upvtxtoscr();
    this->aiinstallscrollup->tooltiptitle = "Scroll AI install list up ";
    this->aiinstallscrollup->tooltip = "Leftclicking scrolls the AI install list up ";

    this->aiinstallscrolldown = new Boxx;
    this->aiinstallscrolldown->vtxcoords->x1 = -0.95f;
    this->aiinstallscrolldown->vtxcoords->y1 = -0.85f;
    this->aiinstallscrolldown->vtxcoords->w = 0.05f;
    this->aiinstallscrolldown->vtxcoords->h = 0.08f;
    this->aiinstallscrolldown->upvtxtoscr();
    this->aiinstallscrolldown->tooltiptitle = "Scroll AI install list down ";
    this->aiinstallscrolldown->tooltip = "Leftclicking scrolls the AI install list down ";

    // box at end of effects list: allows adding effects
    this->addeffectbox = new Boxx;
    this->addeffectbox->vtxcoords->w = this->layw * 1.5f;
    this->addeffectbox->vtxcoords->h = 0.057f;
    this->addeffectbox->tooltiptitle = "Add effect ";
    this->addeffectbox->tooltip = "Add effect or AI style to end of layer effect queue ";

    // box that pops up between effects entries of effects list: allows inserting effects
	this->inserteffectbox = new Boxx;
	this->inserteffectbox->vtxcoords->w = 0.24f;
	this->inserteffectbox->vtxcoords->h = 0.057f;
	this->inserteffectbox->tooltiptitle = "Add effect ";
	this->inserteffectbox->tooltip = "Add effect or AI style to end of layer effect queue ";

    // the category of MIDI config that is being set: see tooltiptitles
    this->tmcat[0] = new Boxx;
    this->tmcat[0]->smflag = 2;
    this->tmcat[0]->vtxcoords->x1 = -0.3f;
    this->tmcat[0]->vtxcoords->y1 = 0.92f;
    this->tmcat[0]->vtxcoords->w = 0.5f;
    this->tmcat[0]->vtxcoords->h = 0.08f;
    this->tmcat[0]->tooltiptitle = "Edit general MIDI layer controls ";
    this->tmcat[0]->tooltip = "Leftclick to toggle the settings window to the general MIDI layer controls settings. ";
    this->tmcat[1] = new Boxx;
    this->tmcat[1]->smflag = 2;
    this->tmcat[1]->vtxcoords->x1 = -0.3f;
    this->tmcat[1]->vtxcoords->y1 = 0.84f;
    this->tmcat[1]->vtxcoords->w = 0.5f;
    this->tmcat[1]->vtxcoords->h = 0.08f;
    this->tmcat[1]->tooltiptitle = "Edit shelf buttons MIDI ";
    this->tmcat[1]->tooltip = "Leftclick to toggle the settings window to the shelf buttons MIDI settings. ";
    this->tmcat[2] = new Boxx;
    this->tmcat[2]->smflag = 2;
    this->tmcat[2]->vtxcoords->x1 = -0.3f;
    this->tmcat[2]->vtxcoords->y1 = 0.76f;
    this->tmcat[2]->vtxcoords->w = 0.5f;
    this->tmcat[2]->vtxcoords->h = 0.08f;
    this->tmcat[2]->tooltiptitle = "Edit loopstation buttons MIDI";
    this->tmcat[2]->tooltip = "Leftclick to toggle the settings window to the loopstation buttons MIDI settings. ";
    this->tmcat[3] = new Boxx;
    this->tmcat[3]->smflag = 2;
    this->tmcat[3]->vtxcoords->x1 = -0.3f;
    this->tmcat[3]->vtxcoords->y1 = 0.68f;
    this->tmcat[3]->vtxcoords->w = 0.5f;
    this->tmcat[3]->vtxcoords->h = 0.08f;
    this->tmcat[3]->tooltiptitle = "Edit scene buttons MIDI";
    this->tmcat[3]->tooltip = "Leftclick to toggle the settings window to the scene buttons MIDI settings. ";
    // allows switching between the four possible sets of controls (A, B, C, D)
    // for general MIDI layer controls
    this->tmset[0] = new Boxx;
    this->tmset[0]->smflag = 2;
    this->tmset[0]->vtxcoords->x1 = 0.2f;
    this->tmset[0]->vtxcoords->y1 = 0.94f;
    this->tmset[0]->vtxcoords->w = 0.1f;
    this->tmset[0]->vtxcoords->h = 0.06f;
    this->tmset[0]->tooltiptitle = "Switch to set A ";
    this->tmset[0]->tooltip = "Leftclick to toggle the MIDI set that is being configured to set A. ";
    this->tmset[1] = new Boxx;
    this->tmset[1]->smflag = 2;
    this->tmset[1]->vtxcoords->x1 = 0.2f;
    this->tmset[1]->vtxcoords->y1 = 0.88f;
    this->tmset[1]->vtxcoords->w = 0.1f;
    this->tmset[1]->vtxcoords->h = 0.06f;
    this->tmset[1]->tooltiptitle = "Switch to set B ";
    this->tmset[1]->tooltip = "Leftclick to toggle the MIDI set that is being configured to set B. ";
    this->tmset[2] = new Boxx;
    this->tmset[2]->smflag = 2;
    this->tmset[2]->vtxcoords->x1 = 0.2f;
    this->tmset[2]->vtxcoords->y1 = 0.82f;
    this->tmset[2]->vtxcoords->w = 0.1f;
    this->tmset[2]->vtxcoords->h = 0.06f;
    this->tmset[2]->tooltiptitle = "Switch to set C ";
    this->tmset[2]->tooltip = "Leftclick to toggle the MIDI set that is being configured to set C. ";
    this->tmset[3] = new Boxx;
    this->tmset[3]->smflag = 2;
    this->tmset[3]->vtxcoords->x1 = 0.2f;
    this->tmset[3]->vtxcoords->y1 = 0.76f;
    this->tmset[3]->vtxcoords->w = 0.1f;
    this->tmset[3]->vtxcoords->h = 0.06f;
    this->tmset[3]->tooltiptitle = "Switch to set D ";
    this->tmset[3]->tooltip = "Leftclick to toggle the MIDI set that is being configured to set D. ";
	// boxes in general MIDI layer controls screen that allow setting specific controls
    this->tmplay = new Boxx;
    this->tmplay->smflag = 2;
	this->tmplay->vtxcoords->x1 = -0.15f;
	this->tmplay->vtxcoords->y1 = -0.9f;
	this->tmplay->vtxcoords->w = 0.15f;
	this->tmplay->vtxcoords->h = 0.26f;
	this->tmplay->tooltiptitle = "Set MIDI for play button ";
	this->tmplay->tooltip = "Leftclick to start waiting for a MIDI command that will trigger normal video play for this preset. ";
	this->tmbackw = new Boxx;
    this->tmbackw->smflag = 2;
	this->tmbackw->vtxcoords->x1 = -0.3f;
	this->tmbackw->vtxcoords->y1 = -0.9f;
	this->tmbackw->vtxcoords->w = 0.15f;
	this->tmbackw->vtxcoords->h = 0.26f;
	this->tmbackw->tooltiptitle = "Set MIDI for reverse play button ";
	this->tmbackw->tooltip = "Leftclick to start waiting for a MIDI command that will trigger reverse video play for this preset. ";
	this->tmfrforw = new Boxx;
    this->tmfrforw->smflag = 2;
	this->tmfrforw->vtxcoords->x1 = 0.0f;
	this->tmfrforw->vtxcoords->y1 = -0.9f;
	this->tmfrforw->vtxcoords->w = 0.15;
	this->tmfrforw->vtxcoords->h = 0.26f;
	this->tmfrforw->tooltiptitle = "Set MIDI for frame forward button ";
	this->tmfrforw->tooltip = "Leftclick to start waiting for a MIDI command that will trigger frame forward for this preset. ";
    this->tmfrbackw = new Boxx;
    this->tmfrbackw->smflag = 2;
    this->tmfrbackw->vtxcoords->x1 = -0.45f;
    this->tmfrbackw->vtxcoords->y1 = -0.9f;
    this->tmfrbackw->vtxcoords->w = 0.15;
    this->tmfrbackw->vtxcoords->h = 0.26f;
    this->tmfrbackw->tooltiptitle = "Set MIDI for frame backward button ";
    this->tmfrbackw->tooltip = "Leftclick to start waiting for a MIDI command that will trigger frame backward for this preset. ";
    this->tmstop = new Boxx;
    this->tmstop->smflag = 2;
    this->tmstop->vtxcoords->x1 = 0.15f;
    this->tmstop->vtxcoords->y1 = -0.9f;
    this->tmstop->vtxcoords->w = 0.15;
    this->tmstop->vtxcoords->h = 0.26f;
    this->tmstop->tooltiptitle = "Set MIDI for stop play button ";
    this->tmstop->tooltip = "Leftclick to start waiting for a MIDI command that will trigger play stop for this preset. ";
    this->tmloop = new Boxx;
    this->tmloop->smflag = 2;
    this->tmloop->vtxcoords->x1 = 0.3f;
    this->tmloop->vtxcoords->y1 = -0.9f;
    this->tmloop->vtxcoords->w = 0.15;
    this->tmloop->vtxcoords->h = 0.26f;
    this->tmloop->tooltiptitle = "Set MIDI for loop play toggle button ";
    this->tmloop->tooltip = "Leftclick to start waiting for a MIDI command that will trigger loop play toggle for this preset. ";
	this->tmspeed = new Boxx;
    this->tmspeed->smflag = 2;
	this->tmspeed->vtxcoords->x1 = -0.8f;
	this->tmspeed->vtxcoords->y1 = -0.5f;
	this->tmspeed->vtxcoords->w = 0.2f;
	this->tmspeed->vtxcoords->h = 1.0f;
	this->tmspeed->tooltiptitle = "Set MIDI for setting video play speed ";
	this->tmspeed->tooltip = "Leftclick to start waiting for a MIDI command that will set the play speed factor for this preset. ";
	this->tmspeedzero = new Boxx;
    this->tmspeedzero->smflag = 2;
	this->tmspeedzero->vtxcoords->x1 = -0.775f;
	this->tmspeedzero->vtxcoords->y1 = -0.1f;
	this->tmspeedzero->vtxcoords->w = 0.15f;
	this->tmspeedzero->vtxcoords->h = 0.2f;
	this->tmspeedzero->tooltiptitle = "Set MIDI for setting video play speed to one";
	this->tmspeedzero->tooltip = "Leftclick to start waiting for a MIDI command that will set the play speed factor back to one for this preset. ";
    this->tmopacity = new Boxx;
    this->tmopacity->smflag = 2;
    this->tmopacity->vtxcoords->x1 = 0.6f;
    this->tmopacity->vtxcoords->y1 = -0.5f;
    this->tmopacity->vtxcoords->w = 0.2f;
    this->tmopacity->vtxcoords->h = 1.0f;
    this->tmopacity->tooltiptitle = "Set MIDI for setting video opacity ";
    this->tmopacity->tooltip = "Leftclick to start waiting for a MIDI command that will set the opacity for this preset. ";
	this->tmcross = new Boxx;
	this->tmcross->smflag = 2;
	this->tmcross->vtxcoords->x1 = -0.25f;
	this->tmcross->vtxcoords->y1 = -0.5f;
	this->tmcross->vtxcoords->w = 0.5f;
	this->tmcross->vtxcoords->h = 0.15f;
	this->tmcross->tooltiptitle = "Set MIDI for crossfade ";
	this->tmcross->tooltip = "Leftclick to start waiting for a MIDI command that will set the crossfader.  This setting is the same for each set. ";
	this->tmbeatthres = new Boxx;
	this->tmbeatthres->smflag = 2;
	this->tmbeatthres->vtxcoords->x1 = -0.25f;
	this->tmbeatthres->vtxcoords->y1 = -0.65f;
	this->tmbeatthres->vtxcoords->w = 0.5f;
	this->tmbeatthres->vtxcoords->h = 0.15f;
	this->tmbeatthres->tooltiptitle = "Set MIDI for beat detection threshold ";
	this->tmbeatthres->tooltip = "Leftclick to start waiting for a MIDI command that will set the beat detection threshold.  This setting is the same for each set. ";
	this->tmfreeze = new Boxx;
    this->tmfreeze->smflag = 2;
    this->tmfreeze->vtxcoords->x1 = -0.1f;
    this->tmfreeze->vtxcoords->y1 = 0.1f;
    this->tmfreeze->vtxcoords->w = 0.2f;
    this->tmfreeze->vtxcoords->h = 0.2f;
    this->tmfreeze->tooltiptitle = "Set MIDI for scratch wheel freeze ";
    this->tmfreeze->tooltip = "Leftclick to start waiting for a MIDI command that will trigger scratch wheel freeze for this preset. ";
    this->tmscrinvert = new Boxx;
    this->tmscrinvert->smflag = 2;
    this->tmscrinvert->vtxcoords->x1 = 0.3f;
    this->tmscrinvert->vtxcoords->y1 = -0.05f;
    this->tmscrinvert->vtxcoords->w = 0.05f;
    this->tmscrinvert->vtxcoords->h = 0.08f;
    this->tmscrinvert->tooltiptitle = "Toggle inversion of scratch wheel direction ";
    this->tmscrinvert->tooltip = "Leftclick to toggle inversion of scratch wheel direction for this preset. ";
    this->tmscratch1 = new Boxx;
    this->tmscratch1->smflag = 2;
    this->tmscratch1->vtxcoords->x1 = -1.0f;
    this->tmscratch1->vtxcoords->y1 = -2.0f;
    this->tmscratch1->vtxcoords->w = 2.0f;
    this->tmscratch1->vtxcoords->h = 1.0f;
    this->tmscratch1->tooltiptitle = "Set MIDI for scratch wheel when scratchwheel is not touched";
    this->tmscratch1->tooltip = "Leftclick to start waiting for a MIDI command that will trigger scratching for this preset. ";
    this->tmscratch2 = new Boxx;
    this->tmscratch2->smflag = 2;
    this->tmscratch2->vtxcoords->x1 = -1.0f;
    this->tmscratch2->vtxcoords->y1 = -1.0f;
    this->tmscratch2->vtxcoords->w = 2.0f;
    this->tmscratch2->vtxcoords->h = 1.0f;
    this->tmscratch2->tooltiptitle = "Set MIDI for scratch wheel when scratchwheel is touched";
    this->tmscratch2->tooltip = "Leftclick to start waiting for a MIDI command that will trigger scratching for this preset. ";

    // wormgates allow switching between different rooms
    // you can also drag content through them by dragging up to the screen edge
	this->wormgate1 = new Button(false);
	this->wormgate1->toggle = 1;
	this->wormgate1->box->vtxcoords->x1 = -1.0f;
	this->wormgate1->box->vtxcoords->y1 = -0.51f;
	this->wormgate1->box->vtxcoords->w = 0.0375f;
	this->wormgate1->box->vtxcoords->h = 0.5f;
	this->wormgate1->box->upvtxtoscr();
    this->wormgate1->box->tooltiptitle = "Screen switching wormgate ";
    this->wormgate1->box->tooltip = "Connects between rooms.  Leftclick to switch room.  Drag content inside this box up to the very edge of the screen to travel to the other room. ";
    this->wormgate2 = new Button(false);
    this->wormgate2->toggle = 1;
    this->wormgate2->box->vtxcoords->x1 = 1.0f - 0.0375f;
    this->wormgate2->box->vtxcoords->y1 = -0.58f;
    this->wormgate2->box->vtxcoords->w = 0.0375f;
    this->wormgate2->box->vtxcoords->h = 0.5f;
    this->wormgate2->box->upvtxtoscr();
    this->wormgate2->box->tooltiptitle = "Screen switching wormgate ";
    this->wormgate2->box->tooltip = "Connects between rooms.  Leftclick to switch room.  Drag content inside this box up to the very edge of the screen to travel to the other room. ";
    this->wormgate3 = new Button(false);
    this->wormgate3->toggle = 1;
    this->wormgate3->box->vtxcoords->x1 = 1.0f - 0.0375f;
    this->wormgate3->box->vtxcoords->y1 = -0.33f;
    this->wormgate3->box->vtxcoords->w = 0.0375f;
    this->wormgate3->box->vtxcoords->h = 0.28f;
    this->wormgate3->box->upvtxtoscr();
    this->wormgate3->box->tooltiptitle = "Screen switching wormgate ";
    this->wormgate3->box->tooltip = "Connects between rooms.  Leftclick to switch room.  Drag content inside this box up to the very edge of the screen to travel to the other room. ";
    this->wormgate4 = new Button(false);
    this->wormgate4->toggle = 1;
    this->wormgate4->box->vtxcoords->x1 = 1.0f - 0.0375f;
    this->wormgate4->box->vtxcoords->y1 = -0.66f;
    this->wormgate4->box->vtxcoords->w = 0.0375f;
    this->wormgate4->box->vtxcoords->h = 0.28f;
    this->wormgate4->box->upvtxtoscr();
    this->wormgate4->box->tooltiptitle = "Screen switching wormgate ";
    this->wormgate4->box->tooltip = "Connects between rooms.  Leftclick to switch room.  Drag content inside this box up to the very edge of the screen to travel to the other room. ";
    this->wormgate5 = new Button(false);
    this->wormgate5->toggle = 1;
    this->wormgate5->box->vtxcoords->x1 = 1.0f - 0.0375f;
    this->wormgate5->box->vtxcoords->y1 = -1.0f;
    this->wormgate5->box->vtxcoords->w = 0.0375f;
    this->wormgate5->box->vtxcoords->h = 0.28f;
    this->wormgate5->box->upvtxtoscr();
    this->wormgate5->box->tooltiptitle = "Screen switching wormgate ";
    this->wormgate5->box->tooltip = "Connects between rooms.  Leftclick to switch room.  Drag content inside this box up to the very edge of the screen to travel to the other room. ";

    // volume treshold for beat detection to kick in
    this->beatthres = new Param;
    this->beatthres->name = "Beat threshold";
    this->beatthres->value = 0.0f;
    this->beatthres->deflt = 0.0f;
    this->beatthres->range[0] = 0.0f;
    this->beatthres->range[1] = 1.0f;
    this->beatthres->sliding = true;
    this->beatthres->box->lcolor[0] = 0.4f;
    this->beatthres->box->lcolor[1] = 0.4f;
    this->beatthres->box->lcolor[2] = 0.4f;
    this->beatthres->box->lcolor[3] = 1.0f;
    this->beatthres->box->vtxcoords->y1 = 0.4f + 0.075f;
    this->beatthres->box->vtxcoords->w = 0.3f;
    this->beatthres->box->vtxcoords->h = 0.075f;
    this->beatthres->box->upvtxtoscr();
    this->beatthres->box->tooltiptitle = "Loopstation beat detection threshold ";
    this->beatthres->box->tooltip = "Sets sound level (maximum peak) needed to trigger beat detection. ";

    // latency compensation of the Ableton Link beat, shown next to the Link status box that takes the place of the
    // beat threshold slider while Link is on
    this->linklatency = new Param;
    this->linklatency->name = "Latency";
    this->linklatency->value = 0.0f;
    this->linklatency->deflt = 0.0f;
    this->linklatency->range[0] = -250.0f;
    this->linklatency->range[1] = 250.0f;
    this->linklatency->sliding = true;
    this->linklatency->box->lcolor[0] = 0.4f;
    this->linklatency->box->lcolor[1] = 0.4f;
    this->linklatency->box->lcolor[2] = 0.4f;
    this->linklatency->box->lcolor[3] = 1.0f;
    this->linklatency->box->vtxcoords->y1 = 0.4f + 0.075f;
    this->linklatency->box->vtxcoords->w = 0.12f;
    this->linklatency->box->vtxcoords->h = 0.075f;
    this->linklatency->box->upvtxtoscr();
    this->linklatency->box->tooltiptitle = "Link latency (ms) ";
    this->linklatency->box->tooltip = "Shifts the Ableton Link beat in time (milliseconds) to compensate for the delay between this program and what you see/hear on the output. Positive values make the beat come earlier. Leftdrag sets value. Doubleclick allows numeric entry. ";

	this->masksback[0] = new Boxx;
	this->masksback[0]->vtxcoords->x1 = -1.0f;
	this->masksback[0]->vtxcoords->y1 = 1.0f - 2.0f * this->numh;
	this->masksback[0]->vtxcoords->w = this->numw;
	this->masksback[0]->vtxcoords->h = this->numh;
	this->masksback[0]->upvtxtoscr();
	this->masksback[0]->tooltiptitle = "Return from masks edit view ";
	this->masksback[0]->tooltip = "Leftclick to go up one level from the current masks edit view. ";
	this->masksback[1] = new Boxx;
	this->masksback[1]->vtxcoords->x1 = 0.0f;
	this->masksback[1]->vtxcoords->y1 = 1.0f - 2.0f * this->numh;
	this->masksback[1]->vtxcoords->w = this->numw;
	this->masksback[1]->vtxcoords->h = this->numh;
	this->masksback[1]->upvtxtoscr();
	this->masksback[1]->tooltiptitle = "Return from masks edit view ";
	this->masksback[1]->tooltip = "Leftclick to go up one level from the current masks edit view. ";
	
	// layer stack scrollbar
    this->boxshown = new Boxx;
    this->boxbefore = new Boxx;
    this->boxafter = new Boxx;
    this->boxlayer = new Boxx;

    int pos = MAX_BATCH_QUADS * 6 - 1;
    for (int j = 0; j < MAX_BATCH_QUADS * 4; j += 4) {
        this->indices[pos--] = j;
        this->indices[pos--] = j + 1;
        this->indices[pos--] = j + 2;
        this->indices[pos--] = j + 2;
        this->indices[pos--] = j + 1;
        this->indices[pos--] = j + 3;
    }
    renderer = new OptimizedRenderer(MAX_BATCH_QUADS, BATCH_COUNT);
}

void Program::make_menu(std::string name, Menu *&menu, std::vector<std::string> &entries) {
    // create a menu structure from a string vector of menu entries
    bool found = false;
	for (int i = 0; i < mainprogram->menulist.size(); i++) {
		if (mainprogram->menulist[i]->name == name) {
			found = true;
			break;
		}
	}
	if (!found) {
        // if first time to create the menu: reserve a new Menu structure and name the menu
		menu = new Menu;
		mainprogram->menulist.push_back(menu);
		menu->name = name;
	}
    else if (menu) {
        delete menu->box;
    }
	menu->entries = entries;
	Boxx *box = new Boxx;
	menu->box = box;
	menu->box->scrcoords->x1 = 0;
	menu->box->scrcoords->y1 = mainprogram->yvtxtoscr(0.075f);
	menu->box->scrcoords->w = mainprogram->xvtxtoscr(0.234f);
	menu->box->scrcoords->h = mainprogram->yvtxtoscr(0.075f);
	menu->box->upscrtovtx();
}

#ifdef POSIX
const char* Program::mime_to_tinyfds(std::string filters) {
    // get file type extension for tinyfiledialogs from mime type: Linux
	if (filters == "") return "";
	if (filters == "application/ewocvj2-layer") return "*.layer";
	if (filters == "application/ewocvj2-deck") return "*.deck";
	if (filters == "application/ewocvj2-mix") return "*.mix";
	if (filters == "application/ewocvj2-state") return "*.state";
	if (filters == "application/ewocvj2-project") return "*.ewocvj";
	if (filters == "application/ewocvj2-shelf") return "*.shelf";
	if (filters == "application/ewocvj2-bin") return "*.bin";
	if (filters == "application/ewocvj2-style") return "*.style";
	return "";
}
#endif

#ifdef WINDOWS
LPCSTR Program::mime_to_wildcard(std::string filters) {
    // get file type wildcard from mime type: Windows
	if (filters == "") return "";
	if (filters == "application/ewocvj2-layer") return "EWOCvj2 layer file (.layer)\0*.layer\0";
	if (filters == "application/ewocvj2-deck") return "EWOCvj2 deck file (.deck)\0*.deck\0";
	if (filters == "application/ewocvj2-mix") return "EWOCvj2 mix file (.mix)\0*.mix\0";
	if (filters == "application/ewocvj2-state") return "EWOCvj2 state file (.state)\0*.state\0";
	if (filters == "application/ewocvj2-project") return "EWOCvj2 project file (.ewocvj)\0*.ewocvj\0";
	if (filters == "application/ewocvj2-shelf") return "EWOCvj2 shelf file (.shelf)\0*.shelf\0";
    if (filters == "application/ewocvj2-bin") return "EWOCvj2 bin file (.bin)\0*.bin\0";
    if (filters == "application/ewocvj2-style") return "EWOCvj2 style file (.style)\0*.style\0";
	return "";
}

void Program::win_dialog(const char* title, LPCSTR filters, std::string defaultdir, bool open, bool multi) {
	// Windows file dialog implementation using IFileDialog (modern API)
	boost::replace_all(defaultdir, "/", "\\");
	std::filesystem::path p(defaultdir);
	std::string name;
	if (!std::filesystem::is_directory(p)) {
		name = basename(defaultdir);
		defaultdir = defaultdir.substr(0, defaultdir.length() - name.length() - 1);
	}
#ifdef WINDOWS
	mainprogram->blocking = true;

	// Parse the old-style filter string into COMDLG_FILTERSPEC array
	std::vector<std::wstring> filterStrings;
	std::vector<COMDLG_FILTERSPEC> filterSpecs;
	const char* ptr = filters;
	while (*ptr) {
		std::string desc(ptr);
		ptr += desc.length() + 1;
		if (!*ptr) break;
		std::string pattern(ptr);
		ptr += pattern.length() + 1;
		// Convert to wide strings
		std::wstring wdesc(desc.begin(), desc.end());
		std::wstring wpattern(pattern.begin(), pattern.end());
		filterStrings.push_back(wdesc);
		filterStrings.push_back(wpattern);
	}
	for (size_t i = 0; i < filterStrings.size(); i += 2) {
		COMDLG_FILTERSPEC spec;
		spec.pszName = filterStrings[i].c_str();
		spec.pszSpec = filterStrings[i + 1].c_str();
		filterSpecs.push_back(spec);
	}

	// Convert title and defaultdir to wide strings
	std::wstring wtitle(title, title + strlen(title));
	std::wstring wdefaultdir(defaultdir.begin(), defaultdir.end());

	// Create the file dialog
	IFileDialog* pfd = NULL;
	HRESULT hr;
	if (open) {
		hr = CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd));
	} else {
		hr = CoCreateInstance(CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd));
	}

	if (SUCCEEDED(hr)) {
		// Set options
		DWORD dwFlags;
		pfd->GetOptions(&dwFlags);
		if (open && multi) {
			pfd->SetOptions(dwFlags | FOS_ALLOWMULTISELECT);
		}

		// Set title
		pfd->SetTitle(wtitle.c_str());

		// Set file type filters
		if (!filterSpecs.empty()) {
			pfd->SetFileTypes((UINT)filterSpecs.size(), filterSpecs.data());
			pfd->SetFileTypeIndex(1);
		}

		// Set initial directory using SetFolder (forces the directory)
		IShellItem* psiFolder = NULL;
		hr = SHCreateItemFromParsingName(wdefaultdir.c_str(), NULL, IID_PPV_ARGS(&psiFolder));
		if (SUCCEEDED(hr)) {
			pfd->SetFolder(psiFolder);
			psiFolder->Release();
		}

		// Set default filename if extracted from path
		if (!name.empty()) {
			std::wstring wname(name.begin(), name.end());
			pfd->SetFileName(wname.c_str());
		}

		// Show the dialog
		hr = pfd->Show(NULL);

		if (SUCCEEDED(hr)) {
			if (open && multi) {
				// Multi-select: get results from IFileOpenDialog
				IFileOpenDialog* pfod = NULL;
				hr = pfd->QueryInterface(IID_PPV_ARGS(&pfod));
				if (SUCCEEDED(hr)) {
					IShellItemArray* psia = NULL;
					hr = pfod->GetResults(&psia);
					if (SUCCEEDED(hr)) {
						DWORD count = 0;
						psia->GetCount(&count);
						for (DWORD i = 0; i < count; i++) {
							IShellItem* psi = NULL;
							hr = psia->GetItemAt(i, &psi);
							if (SUCCEEDED(hr)) {
								PWSTR pszPath = NULL;
								hr = psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath);
								if (SUCCEEDED(hr)) {
									std::wstring wpath(pszPath);
									std::string spath(wpath.begin(), wpath.end());
									this->paths.push_back(spath);
									CoTaskMemFree(pszPath);
								}
								psi->Release();
							}
						}
						psia->Release();
					}
					pfod->Release();
				}
			} else {
				// Single file
				IShellItem* psi = NULL;
				hr = pfd->GetResult(&psi);
				if (SUCCEEDED(hr)) {
					PWSTR pszPath = NULL;
					hr = psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath);
					if (SUCCEEDED(hr)) {
						std::wstring wpath(pszPath);
						std::string spath(wpath.begin(), wpath.end());
						this->path = spath;
						CoTaskMemFree(pszPath);
					}
					psi->Release();
				}
			}
		} else {
			binsmain->openfilesbin = false;
		}
		pfd->Release();
	}

	mainprogram->blocking = false;
#endif
}
#endif

void Program::postponed_to_front(std::string title) {
    this->postponed_to_front_win(title, nullptr);
}

void Program::postponed_to_front_win(std::string title, SDL_Window *win) {
    if (win) {
#ifdef MACOS
        // Cocoa/AppKit window calls must happen on the main thread. This
        // function is frequently invoked from a detached std::thread, so
        // hop back to the main queue before touching the NSWindow.
        SDL_Window *mainwin = this->mainwindow;
        dispatch_async(dispatch_get_main_queue(), ^{
            SDL_ShowWindow(win);
            // mainwindow runs SDL_WINDOW_FULLSCREEN_DESKTOP, which Cocoa
            // gives an elevated window level — without this, win gets
            // buried behind mainwindow again right after showing.
            MacWindowUtils::raiseAboveWindow(win, mainwin);
        });
#else
        // Windows normal operation
        SDL_ShowWindow(win);
#endif
    }

#ifdef LINUX
    // trick to get window to front in Linux with a slight delay
    std::string command = "sleep 0.5 && wmctrl -F -a \"" + title + "\" -b add,above &";
    system(command.c_str());
#endif

}

void Program::show_aux_window_to_front(std::string title, SDL_Window *win) {
#ifdef MACOS
    // quit_requester's window (requesterwindow) is shown this same way —
    // a direct, synchronous SDL_ShowWindow/SDL_RaiseWindow on the main
    // thread — and reliably stays above mainwindow. Routing prefwindow /
    // config_midipresetswindow through the background-thread + dispatch
    // path (postponed_to_front_win, originally added for a Linux/Windows
    // quirk) let SDL's own window-level bookkeeping fight our manual
    // NSWindow level change, so the window flashed to front and then got
    // buried behind mainwindow's elevated fullscreen-desktop level again.
    if (win) {
        SDL_ShowWindow(win);
        SDL_RaiseWindow(win);
        MacWindowUtils::raiseAboveWindow(win, this->mainwindow);
    }
#else
    std::thread tofront = std::thread{&Program::postponed_to_front_win, this, title, win};
    tofront.detach();
#endif
}

void Program::get_inname(const char *title, std::string filters, std::string defaultdir) {
    // pop up a requester for selecting an input file
	bool as = mainprogram->autosave;
    this->autosave = false;
	#ifdef WINDOWS
	LPCSTR lpcfilters = this->mime_to_wildcard(filters);
	this->win_dialog(title, lpcfilters, defaultdir, true, false);
    #endif
    #ifdef MACOS
    mainprogram->blocking = true;
    if (!defaultdir.empty() && defaultdir.back() != '/') defaultdir += '/';
    std::string ext = this->mime_to_tinyfds(filters);
    if (ext.rfind("*.", 0) == 0) ext = ext.substr(2);
    std::string result = MacFileDialogs::openFile(title, defaultdir, ext);
    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        if (!result.empty()) this->path = result;
        this->autosave = as;
    }
    mainprogram->blocking = false;
    #elif defined(POSIX)
	char const *p;
    const char* fi[1];
    if (kdialogPresent()) {
        fi[0] = filters.c_str();
    }
    else {
        fi[0] = this->mime_to_tinyfds(filters);
    }
    mainprogram->blocking = true;

    std::string tt(title);
    std::thread tofront = std::thread{&Program::postponed_to_front, this, tt};
    tofront.detach();

    if (!defaultdir.empty() && defaultdir.back() != '/') defaultdir += '/';
    {
        ScopedClearLdLibraryPath _ldguard;
        if (fi[0] == "") {
            p = tinyfd_openFileDialog(title, defaultdir.c_str(), 0, nullptr, nullptr, 0);
        }
        else {
            p = tinyfd_openFileDialog(title, defaultdir.c_str(), 1, fi, "", 0);
        }
    }

    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        if (p) this->path = p;
        this->autosave = as;
    }
    mainprogram->blocking = false;
    #endif
}

void Program::get_outname(const char *title, std::string filters, std::string defaultdir) {
    // pop up a requester for selecting an output file
	bool as = mainprogram->autosave;
    this->autosave = false;

	#ifdef WINDOWS
	LPCSTR lpcfilters = this->mime_to_wildcard(filters);
	this->win_dialog(title, lpcfilters, defaultdir, false, false);
	#endif
    #ifdef MACOS
    mainprogram->blocking = true;
    // defaultdir may be a bare directory (most callers: canonical(currXdir),
    // no trailing slash) or a full path+proposed-filename that doesn't exist
    // yet (New Project / Save Project As, which explicitly pick an unused
    // path). Since canonical() strips trailing slashes, splitting on the
    // final slash unconditionally mistook every bare-directory case for a
    // path+filename, opening one level up with the directory's own name
    // pre-filled as if it were the proposed filename. Whether the path is
    // currently an existing directory disambiguates the two reliably.
    std::filesystem::path defPath(defaultdir);
    std::string ext = this->mime_to_tinyfds(filters); // e.g. "*.layer" or ""
    if (ext.rfind("*.", 0) == 0) ext = ext.substr(2);
    std::string dir, name;
    if (std::filesystem::is_directory(defPath)) {
        dir = defPath.string();
    } else {
        dir = defPath.parent_path().string();
        name = defPath.filename().string();
    }
    // Match get_inname()/get_multinname()'s normalization - both explicitly
    // ensure a trailing slash before handing the directory to MacFileDialogs.
    if (!dir.empty() && dir.back() != '/') dir += '/';
    std::string result = MacFileDialogs::saveFile(title, dir, name, ext);
    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        if (!result.empty()) this->path = result;
        this->autosave = as;
    }
    mainprogram->blocking = false;
    #elif defined(POSIX)
    char const *p;
    const char* fi[1];
    if (kdialogPresent()) {
        fi[0] = filters.c_str();
    }
    else {
        fi[0] = this->mime_to_tinyfds(filters);
    }
    mainprogram->blocking = true;

    std::string tt(title);
    std::thread tofront = std::thread{&Program::postponed_to_front, this, tt};
    tofront.detach();

    if (!defaultdir.empty() && defaultdir.back() != '/') defaultdir += '/';
    {
        ScopedClearLdLibraryPath _ldguard;
        if (fi[0] == "") {
            p = tinyfd_saveFileDialog(title, defaultdir.c_str(), 0, nullptr, nullptr);
        }
        else {
            p = tinyfd_saveFileDialog(title, defaultdir.c_str(), 1, fi, nullptr);
        }
    }

    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        if (p) this->path = p;
        this->autosave = as;
    }
    mainprogram->blocking = false;
    #endif
}

std::string Program::currfilesdir_checked() {
    // start dir for file dialogs: fall back to contentpath if the current files dir disappeared
    if (!exists(this->currfilesdir)) {
        this->currfilesdir = this->contentpath;
    }
    return std::filesystem::canonical(this->currfilesdir).generic_string();
}

void Program::get_multinname(const char* title, std::string filters, std::string defaultdir) {
    // pop up a requester for selecting multiple files
	bool as = this->autosave;
	this->autosave = false;
    if (!defaultdir.empty() && defaultdir.back() != '/') defaultdir += '/';
    mainprogram->blocking = true;

#ifdef MACOS
    std::vector<std::string> selected = MacFileDialogs::openFiles(title, defaultdir);
    mainprogram->blocking = false;
    if (selected.empty()) {
        binsmain->openfilesbin = false;
        return;
    }
    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        for (auto& s : selected) this->paths.push_back(s);
        if (mainprogram->paths.size()) {
            this->path = (char*)"ENTER";
            this->counting = 0;
        }
        this->autosave = as;
    }
#else
    const char *outpaths;
    char const* const dd = defaultdir.c_str();

	#ifdef POSIX
    std::string tt(title);
    std::thread tofront = std::thread{&Program::postponed_to_front, this, tt};
    tofront.detach();
    #endif

    #ifdef POSIX
    {
        ScopedClearLdLibraryPath _ldguard;
        outpaths = tinyfd_openFileDialog(title, dd, 0, nullptr, nullptr, 1);
    }
    #else
    outpaths = tinyfd_openFileDialog(title, dd, 0, nullptr, nullptr, 1);
    #endif
    mainprogram->blocking = false;
    if (outpaths == nullptr) {
        binsmain->openfilesbin = false;
        return;
    }
    std::string opaths(outpaths);
    std::string currstr = "";
    std::string charstr;

    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        for (int i = 0; i < opaths.length(); i++) {
            charstr = opaths[i];
            if (charstr == "|") {
                this->paths.push_back(currstr);
                currstr = "";
                continue;
            }
            currstr += charstr;
            if (i == opaths.length() - 1) this->paths.push_back(currstr);
        }
        if (mainprogram->paths.size()) {
            this->path = (char*)"ENTER";
            this->counting = 0;
        }
        this->autosave = as;
    }
#endif
}

void Program::get_dir(const char* title, std::string defaultdir) {
    // pop up a requester for selecting a directory using OS functionality
	bool as = mainprogram->autosave;
	mainprogram->autosave = false;

#ifdef WINDOWS
	OleInitialize(NULL); 
	TCHAR* szDir = new TCHAR[MAX_PATH];
	BROWSEINFO bInfo;
	ZeroMemory(&bInfo, sizeof(bInfo));
	bInfo.hwndOwner = nullptr;
	bInfo.pidlRoot = nullptr;
	bInfo.pszDisplayName = szDir;
	bInfo.lpszTitle = title;
	bInfo.ulFlags = 0;
	bInfo.lpfn = nullptr;
	bInfo.lParam = 0;
	bInfo.iImage = 0;
	bInfo.ulFlags = BIF_RETURNONLYFSDIRS | BIF_BROWSEINCLUDEFILES;

    mainprogram->blocking = true;
	LPITEMIDLIST lpItem = SHBrowseForFolder(&bInfo);
    mainprogram->blocking = false;
	if (lpItem != NULL)
	{
		SHGetPathFromIDList(lpItem, szDir);
		CoTaskMemFree(lpItem);
	}

    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        this->path = (char*)szDir;
        if (lpItem == NULL)
        {
            this->path = "";
        }
    }
	OleUninitialize();
#endif
#ifdef MACOS
    if (!defaultdir.empty() && defaultdir.back() != '/') defaultdir += '/';
    mainprogram->blocking = true;
    std::string result = MacFileDialogs::chooseFolder(title, defaultdir);
    mainprogram->blocking = false;
    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        if (!result.empty()) this->path = result;
        mainprogram->autosave = as;
    }
#elif defined(POSIX)
    if (!defaultdir.empty() && defaultdir.back() != '/') defaultdir += '/';
    char const* const dd = defaultdir.c_str();
    const char *dir;
    mainprogram->blocking = true;

    std::string tt(title);
    std::thread tofront = std::thread{&Program::postponed_to_front, this, tt};
    tofront.detach();

    {
        ScopedClearLdLibraryPath _ldguard;
        dir = tinyfd_selectFolderDialog(title, dd);
    }
    mainprogram->blocking = false;

    {
        std::lock_guard<std::mutex> lock(this->pathmutex);
        if (dir) this->path = dir;
        mainprogram->autosave = as;
    }
	#endif
}



GUIString::~GUIString() {
    // kill a GUIString with its precomputed texture
    for (GLuint tex : this->texturevec) {
        glDeleteTextures(1, &tex);
    }
}


GLuint Program::get_tex(Layer *lay) {
    // get a texture from decompressed data from an ELEM_FILE or an ELEM_IMAGE
    GLuint ctex;
    int ctex_w = 0, ctex_h = 0;
    if (lay->type == ELEM_IMAGE) {
        // image in layer
        if (lay->loadedImage) {
            int frameIdx = lay->numf / 2;
            int w = lay->loadedImage->getFrameWidth(frameIdx);
            int h = lay->loadedImage->getFrameHeight(frameIdx);

            glBindTexture(GL_TEXTURE_2D, lay->texture);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);

            auto svec = lay->get_inside_offsets(w, h);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE,
                            lay->loadedImage->getFrameData(frameIdx));
            ctex = copy_tex(lay->texture, w, h, false, w * svec[0], h * svec[1]);
            ctex_w = w; ctex_h = h;
        }
    }
    else {
        // Snapshot decresult fields under lock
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

    	glBindTexture(GL_TEXTURE_2D, lay->texture);
        if (yuv_to_texture(lay, lay->texture)) {
            // GPU converted picture (including the Hap variants that need a shader)
        }
        else if (lay->vidformat == AV_CODEC_ID_HAP) {
            // HAP video in layer - texture has immutable storage from initialize(), use SubImage
            if (compression == 187 || compression == 171) {
                glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height,
                                          GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, size, data);
            } else if (compression == 190 || compression == 174) {
                glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height,
                                          GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, size, data);
            }
        } else {
            // CPU video in layer - texture has immutable storage from initialize(), use SubImage
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA,
                            GL_UNSIGNED_BYTE, data);
        }
        auto svec = lay->get_inside_offsets(width, height);
        ctex = copy_tex(lay->texture, width, height, false, width * svec[0], height * svec[1]);
        ctex_w = width; ctex_h = height;
    }

    GLuint tex = copy_tex(ctex, 192, 108);
    mainprogram->texintfmap[ctex] = mainprogram->texformat;     // (copy_tex's format)
    mainprogram->texsizemap[ctex] = std::make_pair(ctex_w, ctex_h);
    mainprogram->add_to_texpool(ctex);

    return tex;
}

bool Program::order_paths(bool dodeckmix) {
    // get thumbnail textures for files to be loaded, then display filenames
    // and textures and allow reordering them before inserting the files
    // the process goes in multiple stages to allow spreading the workload
    if (this->multistage == 0) {
        // initial setup
        this->pathtexes.clear();
        mainprogram->orderondisplay = true;

        while (this->paths.size()) {
            std::string str = this->paths.front();

            if (str != "") {
                // determine file type and set up data fields
                std::string istring = this->get_typestring(str);

                if (isimage(str)) {
                    Layer *lay = new Layer(true);
                    lay->type = ELEM_IMAGE;
                    this->getvideotexlayers.push_back(lay);
                    this->getvideotexpaths.push_back(str);
                } else if (istring.find("EWOCvj LAYERFILE") != std::string::npos) {
                    Layer *lay = new Layer(true);
                    lay->type = ELEM_LAYER;
                    this->getvideotexlayers.push_back(lay);
                    this->getvideotexpaths.push_back(str);
                } else if (istring.find("EWOCvj DECKFILE") != std::string::npos) {
                    Layer *lay = new Layer(true);
                    if (dodeckmix) {
                        lay->type = ELEM_DECK;
                        this->getvideotexlayers.push_back(lay);
                        this->getvideotexpaths.push_back(str);
                    } else {
                    }
                } else if (istring.find("EWOCvj MIXFILE") != std::string::npos) {
                    Layer *lay = new Layer(true);
                    lay->type = ELEM_MIX;
                    if (dodeckmix) {
                        lay->type = ELEM_MIX;
                        this->getvideotexlayers.push_back(lay);
                        this->getvideotexpaths.push_back(str);
                    } else {
                    }
                } else if (str.substr(str.size() - 4, 4) != ".wav") {
                    Layer *lay = new Layer(true);
                    lay->type = ELEM_FILE;
                    this->getvideotexlayers.push_back(lay);
                    this->getvideotexpaths.push_back(str);
                }
            }
            else {
                this->getvideotexlayers.push_back(nullptr);
                this->getvideotexpaths.push_back("");
            }
            this->paths.erase(this->paths.begin());
            return false;
        }
        this->paths = this->getvideotexpaths;
        multistage = 1;
        return false;
    }

    if (this->multistage == 1) {
        for (int i = this->nextat; i < this->getvideotexlayers.size(); i++) {
            // start texture fetch threads
            Layer* lay = this->getvideotexlayers[i];
            std::string str = this->getvideotexpaths[i];
            if (lay) {
                switch (lay->type) {
                    case ELEM_FILE: {
                        std::thread tex0(&get_videotex, lay, str);
                        tex0.detach();
                        break;
                    }
                    case ELEM_IMAGE: {
                        get_imagetex(lay, str);
                        this->nextat = i + 1;
                        return false;
                    }
                    case ELEM_LAYER: {
                        get_layertex(lay, str);
                        break;
                    }
                    case ELEM_DECK: {
                        std::thread tex3(&get_deckmixtex, lay, str);
                        tex3.detach();
                        break;
                    }
                    case ELEM_MIX: {
                        std::thread tex4(&get_deckmixtex, lay, str);
                        tex4.detach();
                        break;
                    }
                }
            }
        }
        this->nextat = 0;
        multistage = 2;
        return false;
    }

    if (this->multistage == 2) {
        // wait for threads to finish and get the textures
        while (this->getvideotexlayers.size()) {
            std::string str = this->getvideotexpaths[0];
            Layer *lay = this->getvideotexlayers[0];

            GLuint tex = -1;

            if (lay) {
                if (std::find(this->errlays.begin(), this->errlays.end(), lay) != this->errlays.end()) {
                    // error opening file
                    this->getvideotexlayers.erase(this->getvideotexlayers.begin());
                    this->getvideotexpaths.erase(
                            std::find(this->getvideotexpaths.begin(), this->getvideotexpaths.end(), str));
                    this->paths.erase(std::find(this->paths.begin(), this->paths.end(), str));
                    return false;
                }
                // wait for all threads to finish, meanwhile return to continue the videostreams
                if (!lay->texprocessed)
                {
                	return false;
                }
                lay->texprocessed = false;

                if (lay->type == ELEM_DECK || lay->type == ELEM_MIX) {
                    glGenTextures(1, &tex);
                    glBindTexture(GL_TEXTURE_2D, tex);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);

                    open_thumb(this->result + "_" + std::to_string(this->resnum - 2) + ".file", tex);
                } else if (lay->type == ELEM_LAYER) {
                    // Snapshot decresult fields under lock
                    for (int k = 0; k < lay->effects[0].size(); k++) {
                        lay->effects[0][k]->node->calc = true;
                        lay->effects[0][k]->node->walked = false;
                    }
                    lay->vidopen = false;
                    mainprogram->directmode = true;
                	step_through_masks(lay, lay->comp);
                    onestepfrom(lay->comp, lay->node, nullptr, -1, -1);
                    mainprogram->directmode = false;
                    if (lay->effects[0].size()) {
                        tex = copy_tex(lay->effects[0][lay->effects[0].size() - 1]->fbotex, 192, 108);
                    } else {
                        tex = copy_tex(lay->fbotex, 192, 108);
                    }
                } else {
					lay->initialize(lay->decresult->width, lay->decresult->height);
                    tex = this->get_tex(lay);
                }

            	if (lay->isfsourcenr == -1 && lay->ffglsourcenr == -1 && lay->compsourcenr == -1)
            	{
            		glBindTexture(GL_TEXTURE_2D, tex);

            		GLuint butex = tex;
            		tex = copy_tex(tex, 192, 108);
            		glDeleteTextures(1, &butex);
            	}
            	else
            	{

            	}
            }
            this->pathtexes.push_back(tex);

            if (lay) {
                render_text(str, white, 2.0f, 2.0f, 0.00045f, 0.00075f); // init text string, to avoid slowdown later
                this->pathtstrs.push_back(str);
                lay->filename = "";   // to avoid adding the lay->texture to the texpool
                lay->close();
            }

            this->getvideotexlayers.erase(this->getvideotexlayers.begin());
            this->getvideotexpaths.erase(std::find(this->getvideotexpaths.begin(), this->getvideotexpaths.end(), str));
            return false;
        }

        mainprogram->getvideotexlayers.clear();
        mainprogram->getvideotexpaths.clear();
        mainprogram->errlays.clear();
        mainprogram->err = false;

        for (int j = 0; j < this->paths.size(); j++) {
            this->pathboxes.push_back(new Boxx);
            this->pathboxes[j]->vtxcoords->x1 = -0.4f;
            this->pathboxes[j]->vtxcoords->y1 = 0.8f - j * 0.1f;
            this->pathboxes[j]->vtxcoords->w = 0.8f;
            this->pathboxes[j]->vtxcoords->h = 0.1f;
            this->pathboxes[j]->upvtxtoscr();
            this->pathboxes[j]->tooltiptitle = "Order files to be opened ";
            this->pathboxes[j]->tooltip = "Leftmouse drag the files in the list to set the order in which they will be loaded.  Use arrows/mousewheel to scroll list when its bigger then the screen.  Click APPLY ORDER to continue. ";
        }
        this->ordertime = 0.0f;

        this->multistage = 3;
    }

    if (this->multistage == 3) {
        // then do interactive ordering
        if (this->paths.size() > 1) {
            bool cont = this->do_order_paths();
            if (!cont) return false;
        }
        this->multistage = 4;
    }
    if (this->multistage == 4) {
        // then cleanup
        for (int j = 0; j < this->pathboxes.size(); j++) {
            delete this->pathboxes[j];
        }
        this->pathboxes.clear();
        for (std::string tstr : this->pathtstrs) {
            this->delete_text(tstr);
        }
        this->pathtstrs.clear();

        this->pathscount = 0;
        this->orderondisplay = false;
        this->multistage = 5;
    }

    return true;
}
	
bool Program::do_order_paths() {
    mainprogram->directmode = false;
    mainprogram->frontbatch = false;
    if (!binsmain->inbin) {
        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
        glViewport(0, 0, glob->w, glob->h);
    }
    else {
        //SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
        glViewport(0, 0, binsmain->globw, binsmain->globh);
    }
	if (this->paths.size() == 1) {
        return true;
    }
	// show interactive list with draggable elements to allow element ordering of mainprogram->paths, result of get_multinname
	int limit = this->paths.size();
	if (limit > 17) limit = 17;

	// mousewheel scroll
    if (this->paths.size() > 18) {
        this->pathscroll -= mainprogram->mousewheel;
        if (this->dragstr != "" && mainmix->time - this->ordertime > 0.1f) {
            // border scroll when dragging
            if (mainprogram->my < yvtxtoscr(0.1f)) {
                this->ordertime = mainmix->time;
                this->pathscroll--;
            }
            if (mainprogram->my > yvtxtoscr(1.9f)) {
                this->ordertime = mainmix->time;
                this->pathscroll++;
            }
        }
        if (this->pathscroll < 0) this->pathscroll = 0;
        if (this->paths.size() - this->pathscroll < 18) this->pathscroll = this->paths.size() - 17;
    }

	mainprogram->frontbatch = true;
	// draw and handle orderlist scrollboxes
	this->pathscroll = mainprogram->handle_scrollboxes(*this->orderscrollup, *this->orderscrolldown, this->paths.size(), this->pathscroll, 17);
	for (int j = this->pathscroll; j < this->pathscroll + limit; j++) {
		this->pathboxes[j]->vtxcoords->y1 = 0.8f - (j - this->pathscroll) * 0.1f;
		this->pathboxes[j]->upvtxtoscr();
	}
	// slot the dragged element would go to (inserted before element slot), -1 when none;
	// under1 returns where the dragged element is drawn
	auto calc_dragslot = [this](int &under1) {
		for (int j = this->pathscroll; j < this->paths.size() + 1; j++) {
			// calculate dragged element temporary position pos when mouse between
			//limits under and upper
			// (scrcoords->y1 is the bottom edge of a box on screen: a box spans y1 - h .. y1)
			// under1: where the dragged element is drawn (straddling the gap above box j)
			// under2 .. upper: mouse range for slot j, from the centre of box j - 1 to the centre of box j
			int under2, upper;
			if (j == this->pathscroll) {
				// mouse above first bin
				under2 = 0;
				under1 = this->pathboxes[this->pathscroll]->scrcoords->y1 - this->pathboxes[this->pathscroll]->scrcoords->h * 0.5f;
			}
			else {
				under1 = this->pathboxes[j - 1]->scrcoords->y1 + this->pathboxes[j - 1]->scrcoords->h * 0.5f;
				under2 = this->pathboxes[j - 1]->scrcoords->y1 - this->pathboxes[j - 1]->scrcoords->h * 0.5f;
			}
			if (j == this->paths.size()) {
				// mouse under last bin
				upper = glob->h;
			}
			else upper = this->pathboxes[j]->scrcoords->y1 - this->pathboxes[j]->scrcoords->h * 0.5f;
			if (mainprogram->my >= under2 && mainprogram->my < upper) {
				return j;
			}
		}
		return -1;
	};
	// the dragged element is drawn over the rows above and below its slot: their texts are left out,
	// since all texts of the batch are drawn after all its boxes and would show through
	int dragslot = -1;
	if (this->dragstr != "") {
		int dummy;
		dragslot = calc_dragslot(dummy);
	}
	bool indragbox = false;
	for (int j = this->pathscroll; j < this->pathscroll + limit; j++) {
		Boxx* box = this->pathboxes[j];
		draw_box(white, black, box, -1);
		draw_box(white, black, 0.3f, box->vtxcoords->y1, 0.1f, 0.1f, this->pathtexes[j]);
        if (dragslot != -1 && (j == dragslot - 1 || j == dragslot)) {
            // covered by the dragged element
        }
        else if (mainprogram->openfilesshelf && j > 15 - mainprogram->shelffileselem) {
            render_text(this->paths[j], grey, -0.4f + 0.015f, box->vtxcoords->y1 + 0.075f - 0.045f, 0.00045f,
                        0.00075f);
        }
        else {
            render_text(this->paths[j], white, -0.4f + 0.015f, box->vtxcoords->y1 + 0.075f - 0.045f, 0.00045f,
                        0.00075f);
        }
        this->pathtstrs.push_back(this->paths[j]);
        // prepare element dragging
		if (box->in()) {
			std::string path = this->paths[j];
			if (this->dragstr == "") {
				if (mainprogram->orderleftmousedown && !this->dragpathsense) {
					this->dragpathsense = true;
					dragbox = box;
					this->dragpathpos = j;
					mainprogram->orderleftmousedown = false;
				}
				if (j == this->dragpathpos) {
					indragbox = true;
				}
			}
		}
	}

	if (!indragbox && this->dragpathsense) {
		this->dragstr = this->paths[this->dragpathpos];
		this->dragpathsense = false;
	}

	// confirm box

    Boxx *applybox = new Boxx;
	applybox->vtxcoords->x1 = this->pathboxes.back()->vtxcoords->x1;
	applybox->vtxcoords->y1 = 0.8f - limit * 0.1f;
	applybox->vtxcoords->w = this->pathboxes.back()->vtxcoords->w;
	applybox->vtxcoords->h = this->pathboxes.back()->vtxcoords->h;
	applybox->upvtxtoscr();
	draw_box(white, black, applybox, -1);
	render_text("APPLY ORDER  (rightmouse cancels)", white, -0.4f + 0.015f, 0.8f - limit * 0.1f + 0.075f - 0.045f, 0.00045f, 0.00075f);
	if (applybox->in() && this->dragstr == "") {
        if (mainprogram->orderleftmouse) {
            this->pathscroll = 0;
            mainprogram->frontbatch = false;
            return true;
        }
	}
    if (mainprogram->orderrightmouse) {
        delete applybox;
        this->pathscroll = 0;
        this->paths.clear();
        mainprogram->frontbatch = false;
        return true;
    }
    delete applybox;

	// do drag
	if (this->dragstr != "") {
		int pos = this->dragpathpos;
		int under1 = 0;
		int slot = calc_dragslot(under1);
		if (slot != -1) {
			draw_box(white, darkgreygreen, this->pathboxes[this->dragpathpos]->vtxcoords->x1, 1.0f - mainprogram->yscrtovtx(under1), this->pathboxes[this->dragpathpos]->vtxcoords->w, this->pathboxes[this->dragpathpos]->vtxcoords->h, -1);
			draw_box(white, darkgreygreen, 0.3f, 1.0f - mainprogram->yscrtovtx(under1), 0.1f, 0.1f, this->pathtexes[this->dragpathpos]);
			render_text(this->dragstr, white, -0.4f + 0.015f, 1.0f - mainprogram->yscrtovtx(under1) + 0.075f - 0.045f, 0.00045f, 0.00075f);
			pos = slot;
		}
		if (mainprogram->orderleftmouse) {
			// do file path drag
			if (this->dragpathpos < pos) {
				std::rotate(this->paths.begin() + this->dragpathpos, this->paths.begin() + this->dragpathpos + 1, this->paths.begin() + pos);
				std::rotate(this->pathboxes.begin() + this->dragpathpos, this->pathboxes.begin() + this->dragpathpos + 1, this->pathboxes.begin() + pos);
				std::rotate(this->pathtexes.begin() + this->dragpathpos, this->pathtexes.begin() + this->dragpathpos + 1, this->pathtexes.begin() + pos);
			}
			else {
				std::rotate(this->paths.begin() + pos, this->paths.begin() + this->dragpathpos, this->paths.begin() + this->dragpathpos + 1);
				std::rotate(this->pathboxes.begin() + pos, this->pathboxes.begin() + this->dragpathpos, this->pathboxes.begin() + this->dragpathpos + 1);
				std::rotate(this->pathtexes.begin() + pos, this->pathtexes.begin() + this->dragpathpos, this->pathtexes.begin() + this->dragpathpos + 1);
			}
			this->dragstr = "";
			mainprogram->orderleftmouse = false;
		}
	}

	mainprogram->frontbatch = false;

	return false;

}


void Program::handle_wormgate(int room) {
    // draw and handle wormgates
    // wormgates allow switching between rooms
    // you can also drag content through them by dragging up to the screen edge
	std::vector<Button*> buttons;
    if (room == 0) {
        buttons.push_back(mainprogram->wormgate1);
        buttons.push_back(mainprogram->wormgate2);
        mainprogram->wormgate2->box->vtxcoords->y1 = -0.51f;
        mainprogram->wormgate2->box->vtxcoords->h = 0.5f;
        mainprogram->wormgate2->box->upvtxtoscr();
    }
    else if (room == 1) {
        buttons.push_back(mainprogram->wormgate2);
        if (mainstyleroom->reconetInstalled) {
            buttons.push_back(mainprogram->wormgate3);
        }
        if (mainvideogenroom->anyBackendInstalled()) {
            buttons.push_back(mainprogram->wormgate4);
        }
        if (mainsegmentationroom->samInstalled) {
            buttons.push_back(mainprogram->wormgate5);
        }
        mainprogram->wormgate2->box->vtxcoords->y1 = -0.0f;
        mainprogram->wormgate2->box->vtxcoords->h = 1.0f;
        mainprogram->wormgate2->box->upvtxtoscr();
    }
	else  {
        buttons.push_back(mainprogram->wormgate2);
        mainprogram->wormgate2->box->vtxcoords->y1 = -1.0f;
        mainprogram->wormgate2->box->vtxcoords->h = 2.0f;
        mainprogram->wormgate2->box->upvtxtoscr();
    }

    // render_text() below used to be wrapped in directmode=true/false pairs,
    // forcing each label through the unbatched draw_direct() path for no
    // reason - text batches fine through the normal path (register_triangle_draw's
    // own directdraw=true keeps the triangles immediate regardless, unaffected
    // by directmode either way).
    Boxx* box = nullptr;
	if (room == 0) {
        box = mainprogram->wormgate1->box;
        register_triangle_draw(lightgrey, lightgrey, -1.0 + box->vtxcoords->w, box->vtxcoords->y1 + 0.15f - 0.13f, 0.15f, 0.3f, LEFT, OPEN, true);
        mainprogram->directmode = true;
		render_text("BINS", lightgrey, -0.9f, -0.37f, 0.0006f, 0.001f);
        mainprogram->directmode = false;
        box = mainprogram->wormgate2->box;
        register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f, box->vtxcoords->y1 + 0.15f - 0.13f, 0.15f, 0.3f, RIGHT, OPEN, true);
        mainprogram->directmode = true;
        render_text("BINS", lightgrey, 0.85f, -0.37f, 0.0006f, 0.001f);
        mainprogram->directmode = false;
	}
	else if (room == 1) {
        box = mainprogram->wormgate2->box;
        register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f, box->vtxcoords->y1 + 0.025f, 0.15f, 0.3f, RIGHT, OPEN, true);
        render_text("MIX", lightgrey, 0.85f, 0.16f, 0.0006f, 0.001f);
        if (mainstyleroom->reconetInstalled) {
            box = mainprogram->wormgate3->box;
            register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f,
                                   box->vtxcoords->y1 + 0.025f, 0.15f, 0.3f, RIGHT, OPEN, true);
            render_text("STYLE", lightgrey, 0.85f, -0.1733f, 0.0006f, 0.001f);
        }
        if (mainvideogenroom->anyBackendInstalled()) {
            box = mainprogram->wormgate4->box;
            register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f,
                                   box->vtxcoords->y1 + 0.025f, 0.15f, 0.3f, RIGHT, OPEN, true);
            render_text("GEN", lightgrey, 0.85f, -0.5066f, 0.0006f, 0.001f);
        }
        if (mainsegmentationroom->samInstalled) {
            box = mainprogram->wormgate5->box;
            register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f,
                                   box->vtxcoords->y1 + 0.025f, 0.15f, 0.3f, RIGHT, OPEN, true);
            render_text("SEGMENT", lightgrey, 0.85f, -0.84f, 0.0006f, 0.001f);
        }
	}
    else if (room == 2) {
        box = mainprogram->wormgate2->box;
        register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f, box->vtxcoords->y1 + 1.0f, 0.15f, 0.3f, RIGHT, OPEN, true);
        render_text("BINS", lightgrey, 0.85f, 0.135f, 0.0006f, 0.001f);
    }
    else if (room == 3) {
        box = mainprogram->wormgate2->box;
        register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f, box->vtxcoords->y1 + 1.0f, 0.15f, 0.3f, RIGHT, OPEN, true);
        render_text("BINS", lightgrey, 0.85f, 0.135, 0.0006f, 0.001f);
    }
    else if (room == 4) {
        box = mainprogram->wormgate2->box;
        register_triangle_draw(lightgrey, lightgrey, 1.0f - box->vtxcoords->w - 0.15f * 0.866f,
                               box->vtxcoords->y1 + 0.025f, 0.15f, 0.3f, RIGHT, OPEN, true);
        render_text("BINS", lightgrey, 0.85f, -0.84f, 0.0006f, 0.001f);
    }

	//draw and handle BINS wormgate
	if (mainprogram->fullscreen == -1) {
        for (int i = 0; i < buttons.size(); i++) {
            Boxx *box = buttons[i]->box;
            if (box->in()) {
                binsmain->selboxing = false;
            	if (box == mainprogram->wormgate1->box)
            	{
            		{
            			BoxRoundness round(mainprogram->paramroundness, false, false, true, true);
            			draw_box(lightgrey, lightblue, box, -1);
            		}
            	}
            	else
            	{
            		{
            			BoxRoundness round(mainprogram->paramroundness, true, true, false, false);
            			draw_box(lightgrey, lightblue, box, -1);
            		}
            	}
            	if (!mainprogram->menuondisplay) {
                    if (mainprogram->leftmouse) {
                        mainprogram->leftmouse = false;
                        mainprogram->binsroom = !mainprogram->binsroom;
                        if (mainprogram->binsroom) {
                            mainprogram->mixroom = false;
                            mainprogram->styleroom = false;
                            mainprogram->genroom = false;
                            mainprogram->segmentationroom = false;
                        }
                        if (room == 1) {
                            if (box == mainprogram->wormgate3->box) {
                                mainprogram->styleroom = true;
                            }
                            else if (box == mainprogram->wormgate4->box) {
                                mainprogram->genroom = true;
                            }
                            else if (box == mainprogram->wormgate5->box) {
                                mainprogram->segmentationroom = true;
                            }
                        }
                        mainprogram->recundo = false;
                        if (mainprogram->binsroom) {
                            for (int i = 0; i < 4; i++) {
                                for (Layer *lay: mainmix->layers[i]) {
                                    if (lay->clips->size() > 1) {
                                        lay->compswitched = true;
                                        GLuint tex = copy_tex(lay->node->vidbox->tex, 192, 108);
                                        save_thumb(lay->currcliptexpath, tex);
                                    }
                                }
                            }
                        }
                    }
                    if (mainprogram->menuactivation) {
                        mainprogram->parammenu1->state = 2;
                        mainmix->learnparam = nullptr;
                        mainmix->learnbutton = buttons[i];
                        mainprogram->menuactivation = false;
                    }
                }
                if (mainprogram->dragbinel) {
                    //dragging something inside wormgate
                    if (!mainprogram->inwormgate && !mainprogram->menuondisplay) {
                        // Edge-of-screen trigger. Was an exact equality check
                        // against glob->w - 1 for the right edge, but mx is
                        // computed as (int)(e.motion.x * dpiscale) - the max
                        // reachable value is (int)((logicalW - 1) * dpiscale),
                        // which is glob->w - dpiscale, not glob->w - 1. On a
                        // Retina display (dpiscale != 1) that never equals
                        // glob->w - 1, so the right-side wormgates could never
                        // trigger. The left edge (mx == 0) happened to be
                        // scale-invariant, which is why only that side worked.
                        bool atRightEdge = mainprogram->mx >= (int)(glob->w - 1);
                        bool atLeftEdge = mainprogram->mx <= 0;
                        bool atEdge = (box != mainprogram->wormgate1->box) ? atRightEdge : atLeftEdge;
                        if (atEdge) {
                            if (!mainprogram->binsroom) {
                                set_queueing(false);
                            }
                            mainprogram->binsroom = !mainprogram->binsroom;
                            if (mainprogram->binsroom) {
                                mainprogram->mixroom = false;
                                mainprogram->styleroom = false;
                                mainprogram->genroom = false;
                                mainprogram->segmentationroom = false;
                            }
                            if (room == 1) {
                                if (box == mainprogram->wormgate3->box) {
                                    mainprogram->styleroom = true;
                                } else if (box == mainprogram->wormgate4->box) {
                                    mainprogram->genroom = true;
                                } else if (box == mainprogram->wormgate5->box) {
                                    mainprogram->segmentationroom = true;
                                }
                            }
                            mainprogram->inwormgate = true;
                            if (mainprogram->binsroom) {
                                for (int i = 0; i < 4; i++) {
                                    for (Layer *lay: mainmix->layers[i]) {
                                        if (lay->clips->size() > 1) {
                                            lay->compswitched = true;
                                            GLuint tex = copy_tex(lay->node->vidbox->tex, 192, 108);
                                            save_thumb(lay->currcliptexpath, tex);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                mainprogram->directmode = true;
            	if (box == mainprogram->wormgate1->box)
            	{
            		{
            			BoxRoundness round(mainprogram->paramroundness, false, false, true, true);
            			draw_box(lightgrey, lightblue, box, -1);
            		}
            	}
            	else
            	{
            		{
            			BoxRoundness round(mainprogram->paramroundness, true, true, false, false);
            			draw_box(lightgrey, lightblue, box, -1);
            		}
            	}
                mainprogram->directmode = false;
            }
            {
                // Chevron-arrow decoration strip filling the wormgate box's
                // height - drawn as one combined GL_TRIANGLES submission
                // (see draw_triangle_row()) instead of one draw call per
                // triangle, which profiling showed as the single largest
                // active-CPU cost in the frame.
                float ystart = box->vtxcoords->y1 + box->vtxcoords->w / 2.0f - 0.015f;
                float yend = box->vtxcoords->y1 + box->vtxcoords->h;
                float ystep = box->vtxcoords->w * 2.0f;
                if (box == mainprogram->wormgate1->box) {
                    draw_triangle_row(white, box->vtxcoords->x1, ystart, yend,
                                       box->vtxcoords->w / 2.0f, box->vtxcoords->w, ystep, LEFT);
                }
                else {
                    draw_triangle_row(white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f, ystart, yend,
                                       box->vtxcoords->w / 2.0f, box->vtxcoords->w, ystep, RIGHT);
                }
            }
        }
 	}
}


void Program::set_ow3oh3() {
    // set ow3 and oh3 mainprogram values: ow3 is always <= 640
    // these smaller width and height values are used for preview modus textures
    // because they are not displayed, preview modus textures can be less highly defined
    // performance and memory gain!
    mainprogram->ow[1] = mainprogram->project->ow[1];
    mainprogram->oh[1] = mainprogram->project->oh[1];

	float wmeas = 640.0f;
	if (mainprogram->ow[1] < wmeas) wmeas = mainprogram->ow[1];
	float hmeas = 640.0f;
	if (mainprogram->oh[1] < hmeas) hmeas = mainprogram->oh[1];
	if (mainprogram->ow[1] > mainprogram->oh[1]) {
		mainprogram->ow[0] = wmeas;
		mainprogram->oh[0] = wmeas * mainprogram->oh[1] / mainprogram->ow[1];
	}
	else {
		mainprogram->oh[0] = hmeas;
		mainprogram->ow[0] = hmeas * mainprogram->ow[1] / mainprogram->oh[1];
	}
}

void Program::handle_changed_owoh() {
    // when the project width or height is changed in the preferences
    // we need to renew some texture definitions
	if (this->ow[1] != this->oldow || this->oh[1] != this->oldoh) {
		for (int i = 0; i < this->nodesmain->pages.size(); i++) {
			for (int j = 0; j < this->nodesmain->pages[i]->nodes.size(); j++) {
				Node* node = this->nodesmain->pages[i]->nodes[j];
				node->renew_texes(this->ow[0], this->oh[0]);
			}
			for (int j = 0; j < this->nodesmain->pages[i]->nodescomp.size(); j++) {
				Node* node = this->nodesmain->pages[i]->nodescomp[j];
				node->renew_texes(this->ow[1], this->oh[1]);
			}
		}
		for (int j = 0; j < this->nodesmain->mixnodes[0].size(); j++) {
			Node* node = this->nodesmain->mixnodes[0][j];
			node->renew_texes(this->ow[0], this->oh[0]);
		}
		for (int j = 0; j < this->nodesmain->mixnodes[1].size(); j++) {
			Node* node = this->nodesmain->mixnodes[1][j];
			node->renew_texes(this->ow[1], this->oh[1]);
		}

		GLuint tex;
		tex = set_texes(this->fbotex[0], this->frbuf[0], this->ow[0], this->oh[0]);
		this->fbotex[0] = tex;
		tex = set_texes(this->fbotex[1], this->frbuf[1], this->ow[0], this->oh[0]);
		this->fbotex[1] = tex;
		tex = set_texes(this->fbotex[2], this->frbuf[2], this->ow[1], this->oh[1]);
		this->fbotex[2] = tex;
		tex = set_texes(this->fbotex[3], this->frbuf[3], this->ow[1], this->oh[1]);
		this->fbotex[3] = tex;

#ifdef LINUX
        for (auto entry : v4l2lbtexmap) {
		    // set v4l2 loopback devices parameters
            int output = open(entry.first.c_str(), O_RDWR);
            if (output < 0) {
                std::cerr << "ERROR: could not open output device!\n" <<
                          strerror(errno);
                break;
            }

            // acquire video format from device
            struct v4l2_format vid_format;
            memset(&vid_format, 0, sizeof(vid_format));
            vid_format.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;

            if (ioctl(output, VIDIOC_G_FMT, &vid_format) < 0) {
                std::cerr << "ERROR: unable to get video format!\n" <<
                          strerror(errno);
                break;
            }

            // configure desired video format on device
            size_t framesize;
            if (mainprogram->prevmodus) {
                framesize = mainprogram->ow[0] * mainprogram->oh[0] * 4;
                vid_format.fmt.pix.width = mainprogram->ow[0];
                vid_format.fmt.pix.height = mainprogram->oh[0];
            }
            else {
                framesize = mainprogram->ow[1] * mainprogram->oh[1] * 4;
                vid_format.fmt.pix.width = mainprogram->ow[1];
                vid_format.fmt.pix.height = mainprogram->oh[1];
            }
            vid_format.fmt.pix.pixelformat = V4L2_PIX_FMT_BGR32;
            vid_format.fmt.pix.sizeimage = framesize;
            vid_format.fmt.pix.field = V4L2_FIELD_NONE;

            if (ioctl(output, VIDIOC_S_FMT, &vid_format) < 0) {
                std::cerr << "ERROR: unable to set video format!\n" <<
                          strerror(errno);
                break;
            }
        }
#endif

		this->oldow = this->ow[1];
		this->oldoh = this->oh[1];
	}
}


void Program::handle_fullscreen()
{
	// fullscreen mode allows inspecting output closeup when there is no video visualisation device
	mainprogram->directmode = true;

	//loopstation->handle();

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glDrawBuffer_Back();

	GLfloat vcoords1[8];
	GLfloat* p = vcoords1;
	*p++ = -1.0f; *p++ = 1.0f;
	*p++ = -1.0f; *p++ = -1.0f;
	*p++ = 1.0f; *p++ = 1.0f;
	*p++ = 1.0f; *p++ = -1.0f;
	GLfloat tcoords[] = { 0.0f, 0.0f,
						0.0f, 1.0f,
						1.0f, 0.0f,
						1.0f, 1.0f };
	GLuint vbuf, tbuf, vao;

	glGenBuffers(1, &vbuf);
	glBindBuffer(GL_ARRAY_BUFFER, vbuf);
	glBufferData(GL_ARRAY_BUFFER, 32, vcoords1, GL_DYNAMIC_DRAW);
	glGenBuffers(1, &tbuf);
	glBindBuffer(GL_ARRAY_BUFFER, tbuf);
	glBufferData(GL_ARRAY_BUFFER, 32, tcoords, GL_DYNAMIC_DRAW);
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	glBindBuffer(GL_ARRAY_BUFFER, vbuf);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
	glBindBuffer(GL_ARRAY_BUFFER, tbuf);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);

	if (this->fullscreen == FULLSCREEN_GENPREVIEW)
	{
		// the generation room's preview, letterboxed on black
		draw_box(black, black, -1.0f, -1.0f, 2.0f, 2.0f, -1);
		auto item = mainvideogenroom->currentPreviewItem;
		if (item && item->tex != (GLuint)-1) {
			float w = 2.0f, h = 2.0f;
			if (item->layer && item->layer->decresult && item->layer->decresult->width > 0 && item->layer->decresult->height > 0) {
				const float screenaspect = (float)glob->w / (float)glob->h;
				const float texaspect = (float)item->layer->decresult->width / (float)item->layer->decresult->height;
				if (texaspect > screenaspect) h = 2.0f * screenaspect / texaspect;
				else w = 2.0f * texaspect / screenaspect;
			}
			draw_box(nullptr, black, -w / 2.0f, -h / 2.0f, w, h, item->tex);
		}
		else {
			this->fullscreen = -1;
		}
	}
	else if (this->fullscreen != 5)
	{
		MixNode* node;
		if (this->prevmodus) {
			if (this->fullscreen == 0) {
				node = (MixNode *) this->nodesmain->mixnodes[0][0];
			}
			else if (this->fullscreen == 1) {
				node = (MixNode *) this->nodesmain->mixnodes[0][1];
			}
			else if (this->fullscreen == 2) {
				node = (MixNode *) this->nodesmain->mixnodes[0][2];
			}
			else if (this->fullscreen == 3) {
				node = (MixNode *) this->nodesmain->mixnodes[1][2];
			}
		}
		else {
			if (this->fullscreen == 0) {
				node = (MixNode *) this->nodesmain->mixnodes[1][0];
			}
			else if (this->fullscreen == 1) {
				node = (MixNode *) this->nodesmain->mixnodes[1][1];
			}
			else if (this->fullscreen == 2) {
				node = (MixNode *) this->nodesmain->mixnodes[1][2];
			}
			else if (this->fullscreen == 3) {
				node = (MixNode *) this->nodesmain->mixnodes[1][2];
			}
		}
		if (mainmix->wipe[this->fullscreen == 3] > -1) {
			if (this->fullscreen == 3) this->uniformCache->setFloat("cf", mainmix->crossfadecomp->value);
			else
				this->uniformCache->setFloat("cf", mainmix->crossfade->value);
			this->uniformCache->setInt("wipe", 1);
			this->uniformCache->setInt("mixmode", 25);
			this->uniformCache->setInt("wkind", mainmix->wipe[this->fullscreen == 3]);
			this->uniformCache->setInt("dir", mainmix->wipedir[this->fullscreen == 3]);
			this->uniformCache->setFloat("xpos", mainmix->wipex[this->fullscreen == 3]->value);
			this->uniformCache->setFloat("ypos", mainmix->wipey[this->fullscreen == 3]->value);
			MixNode* node1 = (MixNode *) mainprogram->nodesmain->mixnodes[this->fullscreen == 3][0];
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, node1->mixtex);
			MixNode* node2 = (MixNode *) mainprogram->nodesmain->mixnodes[this->fullscreen == 3][1];
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, node2->mixtex);
			glActiveTexture(GL_TEXTURE0);
		}
		draw_box(black, black, -1.0f, -1.0f, 2.0f, 2.0f, -1);
		draw_box(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, node->mixtex);
		this->uniformCache->setInt("wipe", 0);
		this->uniformCache->setInt("mixmode", 0);
	}
	else
	{
		draw_box(black, black, -1.0f, -1.0f, 2.0f, 2.0f, -1);
		draw_box(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, mainprogram->fullscreenlay->node->vidbox->tex);
	}

	if (this->doubleleftmouse) {
        this->fullscreen = -1;
		this->fullscreenlay = nullptr;
	}

    glDeleteBuffers(1, &vbuf);
    glDeleteBuffers(1, &tbuf);
    glDeleteVertexArrays(1, &vao);

    mainprogram->directmode = false;
}


float Program::xscrtovtx(float scrcoord) {
    // convert X screen coordinate to X vertex coordinate
    if (binsmain->inbinwin) {
        return (scrcoord * 2.0 / (float)binsmain->globw);
    }
    else {
        return (scrcoord * 2.0 / (float)glob->w);
    }
}

float Program::yscrtovtx(float scrcoord) {
    // convert Y screen coordinate to Y vertex coordinate
    if (binsmain->inbinwin) {
        return (scrcoord * 2.0 / (float)binsmain->globh);
    }
    else {
        return (scrcoord * 2.0 / (float)glob->h);
    }
}

bool Program::mouse_exited_mainwindow_top() {
    // Determines if the mouse left mainwindow through its top edge (into a desktop top bar, eg. Gnome's).
    // Neither Wayland nor XWayland tell a client where the pointer went after leaving its window, so this
    // projects the last known position along the smoothed movement direction and checks which window edge
    // is crossed first.  Works for fast flicks where the last reported position is still far from the top.
    int w, h;
    SDL_GetWindowSize(this->mainwindow, &w, &h);
    float px = this->mainwinmx;
    float py = this->mainwinmy;
    if (py <= 2.0f) {
        // already at (or reported beyond) the top edge
        return true;
    }
    if (py > (float)h / 2.0f) {
        // left from the lower window half: most likely a steep upward move into another window
        return false;
    }
    float dx = this->mainwindx;
    float dy = this->mainwindy;
    if (dy >= 0.0f) {
        // not moving upwards
        return false;
    }
    // steps needed to reach the top edge vs. the side edge the mouse moves towards
    float ttop = py / -dy;
    if (dx > 0.0f) return ttop <= ((float)w - px) / dx;
    if (dx < 0.0f) return ttop <= px / -dx;
    return true;
}

float Program::xvtxtoscr(float vtxcoord) {
    // convert X vertex coordinate to X screen coordinate
    bool inbin = false;
    if (binsmain) {
        if (binsmain->inbinwin) {
            inbin = true;
            return (vtxcoord * (float)binsmain->globw / 2.0);
        }
    }
    if (!inbin) {
        return (vtxcoord * (float)glob->w / 2.0);
    }
}

float Program::yvtxtoscr(float vtxcoord) {
    // convert Y vertex coordinate to Y screen coordinate
    bool inbin = false;
    if (binsmain) {
        if (binsmain->inbinwin) {
            inbin = true;
            return (vtxcoord * (float)binsmain->globh / 2.0);
        }
    }
    if (!inbin) {
        return (vtxcoord * (float)glob->h / 2.0);
    }
    return 0.0f;
}



int Program::handle_scrollboxes(Boxx &upperbox, Boxx &lowerbox, int numlines, int scrollpos, int scrlines) {
    int ret = this->handle_scrollboxes(upperbox, lowerbox, numlines, scrollpos, scrlines, mainprogram->mx,
                                    mainprogram->my);
    return ret;
}

int Program::handle_scrollboxes(Boxx &upperbox, Boxx &lowerbox, int numlines, int scrollpos, int scrlines, int mx, int
my) {
	// general code for scrollbuttons of scrollable lists
	// A click moves one line.  Holding the button down starts scrolling after a short delay and then repeats at a
	// steady rate, like the arrow buttons of a scrollbar elsewhere (delay ~500 ms, then ~20 lines per second)
	static const Boxx *holdbox = nullptr;
	static unsigned long long nextrepeat = 0;
	static bool repeated = false;
	const unsigned long long REPEAT_DELAY = 500;
	const unsigned long long REPEAT_INTERVAL = 50;
	const bool held = mainprogram->leftmousedown || mainprogram->orderleftmousedown;
	const bool pressed = mainprogram->leftmouse || mainprogram->orderleftmouse;
	auto step = [&](const Boxx &box) -> bool {
		bool st = false;
		unsigned long long now = SDL_GetTicks();
		if (held) {
			if (holdbox != &box) {
				holdbox = &box;
				repeated = false;
				nextrepeat = now + REPEAT_DELAY;
			}
			else if (now >= nextrepeat) {
				st = true;
				repeated = true;
				nextrepeat = now + REPEAT_INTERVAL;
			}
		}
		// the click itself (not when the release only ends a hold that has been scrolling)
		if (pressed && !(holdbox == &box && repeated)) st = true;
		return st;
	};
	if (scrollpos > 0) {
		if (upperbox.in(mx, my)) {
			// scroll up
			upperbox.acolor[0] = 0.5f;
			upperbox.acolor[1] = 0.5f;
			upperbox.acolor[2] = 1.0f;
			upperbox.acolor[3] = 1.0f;
			if (step(upperbox)) {
				scrollpos--;
			}
		}
		else {
			upperbox.acolor[0] = 0.0f;
			upperbox.acolor[1] = 0.0f;
			upperbox.acolor[2] = 0.0f;
			upperbox.acolor[3] = 1.0f;
		}
		draw_box(&upperbox, -1);
        if (!mainprogram->insmall) {
        	register_triangle_draw(white, white, upperbox.vtxcoords->x1 + (lowerbox.vtxcoords->w / 0.075f) * 0.0111f, upperbox.vtxcoords->y1 + (lowerbox.vtxcoords->w / 0.075f) * (0.0624f - 0.045f), 0.0165f, 0.0312f, UP, CLOSED);
	        if (!mainprogram->startloop) {
	        	draw_triangle(mainprogram->guielems.back()->triangle);
	        }
        }
        else {
            register_triangle_draw(white, white, upperbox.vtxcoords->x1 + (lowerbox.vtxcoords->w / 0.075f) * 0.0111f, upperbox.vtxcoords->y1 + (lowerbox.vtxcoords->w / 0.075f) * (0.0624f - 0.045f),
            0.033f, 0.0624f, UP, CLOSED, true);
         }
	}
	if (numlines - scrollpos > scrlines) {
        if (lowerbox.in(mx, my)) {
			// scroll down
			lowerbox.acolor[0] = 0.5f;
			lowerbox.acolor[1] = 0.5f;
			lowerbox.acolor[2] = 1.0f;
			lowerbox.acolor[3] = 1.0f;
			if (step(lowerbox)) {
				scrollpos++;
			}
		}
		else {
			lowerbox.acolor[0] = 0.0f;
			lowerbox.acolor[1] = 0.0f;
			lowerbox.acolor[2] = 0.0f;
			lowerbox.acolor[3] = 1.0f;
		}
		draw_box(&lowerbox, -1);
        if (!mainprogram->insmall) {
			register_triangle_draw(white, white, lowerbox.vtxcoords->x1 + (lowerbox.vtxcoords->w / 0.075f) * 0.0111f, lowerbox.vtxcoords->y1 + (lowerbox.vtxcoords->w / 0.075f) * (0.0624f - 0.045f), 0.0165f, 0.0312f, DOWN, CLOSED);
        	if (!mainprogram->startloop) {
        		draw_triangle(mainprogram->guielems.back()->triangle);
        	}
        }
        else {
            register_triangle_draw(white, white, lowerbox.vtxcoords->x1 + (lowerbox.vtxcoords->w / 0.075f) * 0.0111f, lowerbox.vtxcoords->y1 + (lowerbox.vtxcoords->w / 0.075f) * (0.0624f - 0.045f),
         0.033f, 0.0624f, DOWN, CLOSED, true);
        }
	}
	if (numlines > scrlines && scrollpos + scrlines > numlines) scrollpos = numlines - scrlines;
	if (!held) {
		// button released: the hold is over
		holdbox = nullptr;
		repeated = false;
	}
	return scrollpos;
}

void Program::layerstack_scrollbar_handle() {
	//Handle layer scrollbar
    bool inbox = false;
    bool comp = !mainprogram->prevmodus;
	for (int i = 0; i < 2; i++) {
        int *scrollpos = nullptr;
        if (mainmix->editedmaskeff[comp][i]) {
            scrollpos = &mainmix->editedmaskeff[comp][i]->maskscrollpos;
        }
        else if (mainmix->editedmask[comp][i]) {
            scrollpos = &mainmix->editedmask[comp][i]->maskscrollpos;
        }
        else {
            scrollpos = &mainmix->scenes[i][mainmix->currscene[i]]->scrollpos;
        }
        std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][i] ? mainmix->editedmask[comp][i]->masks : choose_layers(i);
        std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][i] ? mainmix->editedmaskeff[comp][i]->masks : lvecpre;
        this->boxlayer->vtxcoords->y1 = 1.0f - mainprogram->layh - 0.045f;
        this->boxlayer->vtxcoords->w = 0.031f;
        this->boxlayer->vtxcoords->h = 0.04f;
        int size = lvec.size() + 1;
        bool emask = (mainmix->editedmask[comp][i] != nullptr);
        if (size < 3 - emask) size = 3 - emask;
        float slidex = 0.0f;
        if (mainmix->scrollon == i + 1) {
            slidex = (mainmix->scrollon != 0) * mainprogram->xscrtovtx(mainprogram->mx - mainmix->scrollmx);
        }
        this->boxshown->vtxcoords->x1 = -1.0f + mainprogram->numw + i +
                             *scrollpos * (mainprogram->layw * 3.0f / size) +
                             slidex;
        if (this->boxshown->vtxcoords->x1 < -1.0f + mainprogram->numw + i) {
            this->boxshown->vtxcoords->x1 = -1.0f + mainprogram->numw + i;
            slidex = 0.0f;
        }
        if (this->boxshown->vtxcoords->x1 >
            -1.0f + mainprogram->numw + i + (lvec.size() - 2) * (mainprogram->layw * 3.0f / size)) {
            this->boxshown->vtxcoords->x1 = -1.0f + mainprogram->numw + i + (lvec.size() - 2 + emask) * (mainprogram->layw * 3.0f / size);
            slidex = 0.0f;
        }
        this->boxshown->vtxcoords->y1 = 1.0f - mainprogram->layh - 0.05f;
        this->boxshown->vtxcoords->w = (3.0f / size) * mainprogram->layw * (3.0f - emask);
        this->boxshown->vtxcoords->h = 0.05f;
        this->boxshown->upvtxtoscr();
        this->boxbefore->vtxcoords->x1 = -1.0f + mainprogram->numw + i;
        this->boxbefore->vtxcoords->y1 = 1.0f - mainprogram->layh - 0.05f;
        this->boxbefore->vtxcoords->w = (3.0f / size) * mainprogram->layw * (*scrollpos);
        this->boxbefore->vtxcoords->h = 0.05f;
        this->boxbefore->upvtxtoscr();
        this->boxafter->vtxcoords->x1 = -1.0f + mainprogram->numw + i + (*scrollpos + 3 - emask) *
                                                                  (mainprogram->layw * 3.0f / size);
        this->boxafter->vtxcoords->y1 = 1.0f - mainprogram->layh - 0.05f;
        this->boxafter->vtxcoords->w = (3.0f / size) * mainprogram->layw * (size - *scrollpos - (3 - emask));
        this->boxafter->vtxcoords->h = 0.05f;
        this->boxafter->upvtxtoscr();
        bool inbox = false;
        if (this->boxshown->in()) {
            inbox = true;
            *scrollpos += mainprogram->mousewheel;
        	if (*scrollpos < 0)
        	{
        		*scrollpos = 0;
        	}
        	if (*scrollpos > lvec.size() - 2 + emask)
        	{
        		*scrollpos = lvec.size() - 2 + emask;
        	}
        	if (mainprogram->leftmousedown && mainmix->scrollon == 0 && !mainprogram->menuondisplay) {
                mainmix->scrollon = i + 1;
                mainmix->scrollmx = mainprogram->mx;
                mainprogram->leftmousedown = false;
            }
        }
        this->boxshown->vtxcoords->w = 3.0f * mainprogram->layw / size;
        if (mainmix->scrollon == i + 1) {
            if (mainprogram->lmover) {
                mainmix->scrollon = 0;
                mainprogram->recundo = false;
            } else {
                if ((mainprogram->mx - mainmix->scrollmx) > mainprogram->xvtxtoscr(this->boxshown->vtxcoords->w)) {
                    if (*scrollpos < size - (3 - emask)) {
                        (*scrollpos)++;
                        mainmix->scrollmx += mainprogram->xvtxtoscr(this->boxshown->vtxcoords->w);
                    }
                } else if ((mainprogram->mx - mainmix->scrollmx) < -mainprogram->xvtxtoscr(this->boxshown->vtxcoords->w)) {
                    if (*scrollpos > 0) {
                        (*scrollpos)--;
                        mainmix->scrollmx -= mainprogram->xvtxtoscr(this->boxshown->vtxcoords->w);
                    }
                }
            }
        }
        const float barx = -1.0f + mainprogram->numw + i;
        const float cellw = this->boxshown->vtxcoords->w;
        // the black divisions stay where they are
        this->boxshown->vtxcoords->x1 = barx;
        for (int j = 0; j < size; j++) {
            draw_box(lightgrey, black, this->boxshown, -1);
            this->boxshown->vtxcoords->x1 += cellw;
        }
        // only the grey part (the visible layers) follows the mouse while dragging
        // (computed here: the drag handling above may just have stepped scrollpos and scrollmx)
        const int shown = 3 - emask;
        float dragx = 0.0f;
        if (mainmix->scrollon == i + 1) dragx = mainprogram->xscrtovtx(mainprogram->mx - mainmix->scrollmx);
        const float maxgreyx = std::max(0, size - shown) * cellw;
        const float greyx = std::max(0.0f, std::min(*scrollpos * cellw + dragx, maxgreyx));
        this->boxshown->vtxcoords->x1 = barx + greyx;
        for (int j = 0; j < shown; j++) {
            if (inbox) draw_box(lightgrey, lightblue, this->boxshown, -1);
            else draw_box(lightgrey, grey, this->boxshown, -1);
            this->boxshown->vtxcoords->x1 += cellw;
        }
        this->boxshown->vtxcoords->x1 = barx;
        for (int j = 0; j < size; j++) {
            //draw scrollbar numbers+loopstation blocks
            // this->boxlayer: small coloured boxes(default grey) signalling there's a loopstation parameter in this layer
            this->boxlayer->vtxcoords->x1 = this->boxshown->vtxcoords->x1 + 0.031f;
            if (j < lvec.size()) {
                const int lpstcsz = lvec[j]->lpstcolors.size();
                int sz = std::min(lpstcsz, 6);
                for(auto col : lvec[j]->lpstcolors) {
                    float ac[4] = {col[0], col[1], col[2], col[3]};
                    draw_box(nullptr, ac, this->boxlayer, -1);
                    if (col.size() > 4 && col[4] > 0.5f) {
                        // the loopstation element lives in a mask somewhere below this layer: closed triangle in the square
                        const float tw = this->boxlayer->vtxcoords->w * 0.45f;
                        const float th = this->boxlayer->vtxcoords->h * 0.5f;
                        register_triangle_draw(black, black,
                                               this->boxlayer->vtxcoords->x1 + (this->boxlayer->vtxcoords->w - tw) / 2.0f,
                                               this->boxlayer->vtxcoords->y1 + (this->boxlayer->vtxcoords->h - th) / 2.0f,
                                               tw, th, UP, CLOSED);
                        if (!mainprogram->startloop) {
                            draw_triangle(mainprogram->guielems.back()->triangle);
                        }
                    }
                    this->boxlayer->vtxcoords->x1 += this->boxlayer->vtxcoords->w;
                }
            }

            render_text(std::to_string(j + 1), white, this->boxshown->vtxcoords->x1 + 0.0078f,
                        this->boxshown->vtxcoords->y1 + 0.0078f, 0.0006, 0.001);
            this->boxshown->vtxcoords->x1 += cellw;
            this->boxshown->upvtxtoscr();
        }
        if (this->boxbefore->in()) {
            //mouse in empty scrollbar part before the lightgrey visible layers part
            *scrollpos += mainprogram->mousewheel;
        	if (*scrollpos < 0)
        	{
        		*scrollpos = 0;
        	}
        	if (*scrollpos > lvec.size() - 2 + emask)
        	{
        		*scrollpos = lvec.size() - 2 + emask;
        	}
        	if (mainprogram->dragbinel) {
                if (mainmix->scrolltime[i] == 0.0f) {
                    mainmix->scrolltime[i] = mainmix->time;
                } else {
                    if (mainmix->time - mainmix->scrolltime[i] > 1.0f) {
                        (*scrollpos)--;
                        mainmix->scrolltime[i] = mainmix->time;
                    }
                }
            }
            if (mainprogram->leftmouse) {
                (*scrollpos)--;
                mainprogram->recundo = false;
                mainprogram->leftmouse = false;
            }
        } else if (this->boxafter->in()) {
            //mouse in empty scrollbar part after the lightgrey visible layers part
            *scrollpos += mainprogram->mousewheel;
        	if (*scrollpos < 0)
        	{
        		*scrollpos = 0;
        	}
        	if (*scrollpos > lvec.size() - 2 + emask)
        	{
        		*scrollpos = lvec.size() - 2 + emask;
        	}
        	if (mainprogram->dragbinel) {
                if (mainmix->scrolltime[i] == 0.0f) {
                    mainmix->scrolltime[i] = mainmix->time;
                } else {
                    if (mainmix->time - mainmix->scrolltime[i] > 1.0f) {
                        (*scrollpos)++;
                        mainmix->scrolltime[i] = mainmix->time;
                    }
                }
            }
            if (mainprogram->leftmouse) {
                (*scrollpos)++;
                mainprogram->recundo = false;
                mainprogram->leftmouse = false;
            }
        }
        else {
            mainmix->scrolltime[i] = 0.0f;
        }
        //trigger scrollbar tooltips
        mainprogram->scrollboxes[i]->in();
    }
}


void Program::show_info() {
    // info dialog
    int mx = -1;
    int my = -1;
    if (SDL_GetMouseFocus() == mainprogram->requesterwindow) {
        float fmx = 0.0f, fmy = 0.0f;
        SDL_GetMouseState(&fmx, &fmy);
        mx = (int)fmx;
        my = (int)fmy;
        mx *= glob->dpiscale;
        my *= glob->dpiscale;
    }

    mainprogram->insmall = true;
    mainprogram->bvao = mainprogram->quboxvao;
    mainprogram->bvbuf = mainprogram->quboxvbuf;
    mainprogram->btbuf = mainprogram->quboxtbuf;
    glClear(GL_COLOR_BUFFER_BIT);

    render_text(mainprogram->infostr, white, -0.5f, 0.2f, 0.0024f, 0.004f, 1, 0);

    std::unique_ptr <Boxx> box = std::make_unique <Boxx> ();
    box->vtxcoords->x1 = 0.75f;
    box->vtxcoords->y1 = -1.0f;
    box->vtxcoords->w = 0.3f;
    box->vtxcoords->h = 0.2f;
    box->upvtxtoscr();
    draw_box(white, black, box, -1);
    if (box->in(mx, my)) {
        draw_box(white, lightblue, box, -1);
        if (mainprogram->orderleftmouse) {
            mainprogram->infostr = "";
            mainprogram->infoanswer = true;
            SDL_HideWindow(mainprogram->requesterwindow);
            SDL_RaiseWindow(mainprogram->mainwindow);
            mainprogram->missingplugs.clear();
            mainprogram->orderleftmouse = false;
        }
    }
    render_text("CONTINUE", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);

    this->bvao = this->boxvao;
    this->bvbuf = this->boxvbuf;
    this->btbuf = this->boxtbuf;
    this->middlemouse = 0;
    this->rightmouse = 0;
    this->menuactivation = false;
    this->mx = -1;
    this->my = -1;

    this->insmall = false;
    mainprogram->recundo = false;
}


int Program::quit_requester() {
    // requester: choose between exiting / saving and exiting/ cancelling exit
	int mx = -1;
	int my = -1;
	if (SDL_GetMouseFocus() == mainprogram->requesterwindow) {
		float fmx = 0.0f, fmy = 0.0f;
		SDL_GetMouseState(&fmx, &fmy);
		mx = (int)fmx;
		my = (int)fmy;
		mx *= glob->dpiscale;
		my *= glob->dpiscale;
	}

	mainprogram->insmall = true;
	mainprogram->bvao = mainprogram->quboxvao;
	mainprogram->bvbuf = mainprogram->quboxvbuf;
	mainprogram->btbuf = mainprogram->quboxtbuf;
	glClear(GL_COLOR_BUFFER_BIT);

	int ret = 0;

	render_text("Are you sure about quitting the program?", white, -0.5f, 0.2f, 0.0024f, 0.004f, 1, 0);
	for (int j = 0; j < 12; j++) {
		for (int i = 0; i < 12; i++) {
			Boxx* box = binsmain->elemboxes[i * 12 + j];
			box->upvtxtoscr();
			BinElement* binel = binsmain->currbin->elements[i * 12 + j];
			if (binel->encoding) {
				render_text("!!! There are still videos being encoded to HAP !!!", red, -0.5f, 0.0f, 0.0024f, 0.004f, 1, 0);
				break;
			}
		}
	}
	if (mainprogram->aiinstalling) {
		render_text("!!! Optional AI modules are still being installed !!!", red, -0.5f, -0.2f, 0.0024f, 0.004f, 1, 0);
	}


    std::unique_ptr <Boxx> box = std::make_unique <Boxx> ();
	box->vtxcoords->x1 = -1.0f;
	box->vtxcoords->y1 = -1.0f;
	box->vtxcoords->w = 0.3f;
	box->vtxcoords->h = 0.2f;
	box->upvtxtoscr();
	{
		BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
		draw_box(white, black, box, -1);
	}
	if (box->in(mx, my)) {
		{
			BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
			draw_box(white, lightblue, box, -1);
		}
		if (mainprogram->leftmouse || mainprogram->orderleftmouse) {
            if (this->project->path.find("autosave") != std::string::npos) {
                this->path = this->project->bupp;
                this->project->save_as();
            }
            else {
                this->project->save(this->project->path);
            }
            while (mainprogram->concatting) {
                Sleep (5);
            }
			ret = 1;
		}
	}
	render_text("SAVE PROJECT", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);

	box->vtxcoords->x1 = 0.45f;
	box->upvtxtoscr();
	{
		BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
		draw_box(white, black, box, -1);
	}
	if (box->in(mx, my)) {
		{
			BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
			draw_box(white, lightblue, box, -1);
		}
		if (mainprogram->leftmouse || mainprogram->orderleftmouse) {
			ret = 2;
		}
	}
	render_text("QUIT", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);

	box->vtxcoords->x1 = 0.75f;
	box->upvtxtoscr();
	draw_box(white, black, box, -1);
	if (box->in(mx, my)) {
		draw_box(white, lightblue, box, -1);
		if (mainprogram->leftmouse || mainprogram->orderleftmouse) {
			ret = 3;
		}
	}
	render_text("CANCEL", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);

	this->bvao = this->boxvao;
	this->bvbuf = this->boxvbuf;
	this->btbuf = this->boxtbuf;
	this->middlemouse = 0;
	this->rightmouse = 0;
	this->menuactivation = false;
	this->mx = -1;
	this->my = -1;

	this->insmall = false;
    mainprogram->recundo = false;

	return ret;
}


std::string Program::beats_label(float beats) {
    // the beatmenu choices: 0.5 beat, 1 beat, half bar (2), bar (4), two bars, four bars
    char buf[32];
    if (beats == 0.5f) return "1/2 beats";
    if (beats == 1.0f) return "1 beat";
    if (beats == 2.0f) return "1/2 bar";
    if (beats == 4.0f) return "1 bar";
    if (beats > 4.0f && std::fmod(beats, 4.0f) == 0.0f) {
        snprintf(buf, sizeof(buf), "%g bars", beats / 4.0f);
    } else {
        snprintf(buf, sizeof(buf), "%g beats", beats);
    }
    return buf;
}

void Program::process_shelf_quantize() {
    // Starts the shelf launches that waited for their beat (see shelf_triggering()).  Called at the same fixed
    // the_loop position as the MIDI/OSC shelf triggers.
    if (this->shelfpending.empty()) return;
    BeatInfo bi = this->get_beat_info();

    auto elem_alive = [this](ShelfElement* e) {
        for (int side = 0; side < 2; side++) {
            for (int bank = 0; bank < 4; bank++) {
                for (ShelfElement* se : this->shelves[side][bank]->elements) {
                    if (se == e) return true;
                }
            }
        }
        return false;
    };
    auto layer_alive = [](Layer* l) {
        for (int i = 0; i < 4; i++) {
            for (Layer* ml : mainmix->layers[i]) if (ml == l) return true;
        }
        for (int c = 0; c < 2; c++) {
            for (int d = 0; d < 2; d++) {
                if (mainmix->editedmask[c][d]) for (Layer* ml : mainmix->editedmask[c][d]->masks) if (ml == l) return true;
                if (mainmix->editedmaskeff[c][d]) for (Layer* ml : mainmix->editedmaskeff[c][d]->masks) if (ml == l) return true;
            }
        }
        return false;
    };

    for (size_t i = 0; i < this->shelfpending.size(); ) {
        PendingShelfLaunch &p = this->shelfpending[i];
        if (bi.valid && bi.beatpos < p.startpos - 0.5) {
            // the beat timeline jumped back (Link): count the interval again
            p.startpos = bi.beatpos;
            p.group = (int)std::floor(bi.beatpos / p.quant);
        }
        bool due = !bi.valid || (int)std::floor(bi.beatpos / p.quant) > p.group;
        if (!due) { i++; continue; }
        // shelf_triggering() does nothing while layers are being swapped: try again next frame
        bool busy = false;
        for (int k = 0; k < 4; ++k) {
            if (mainmix->swap_blocking(k) || !mainmix->swapmaskmap[k].empty() || !mainmix->swapmaskeffmap[k].empty()) busy = true;
        }
        if (busy) { i++; continue; }

        PendingShelfLaunch pl = p;
        this->shelfpending.erase(this->shelfpending.begin() + i);
        if (!elem_alive(pl.elem) || pl.elem->path == "") continue;  // (the element has been emptied meanwhile)
        Layer *lay = (pl.lay && layer_alive(pl.lay)) ? pl.lay : nullptr;
        // the launch of the MIDI/OSC trigger that is waiting to be taken over stays
        ShelfElement *keepmidi = this->midishelfelem;
        this->shelfquantnow = true;
        this->shelf_triggering_chased(pl.elem, pl.deck, lay, pl.chase);
        this->shelfquantnow = false;
        this->midishelfelem = keepmidi;
    }
}

static void chase_collect_layers(std::unordered_set<Layer *> &out) {
    // every layer of the mix, the ones that wait to be swapped in (newlrs, swapmap) included
    for (int i = 0; i < 4; i++) {
        for (Layer *l : mainmix->layers[i]) if (l) out.insert(l);
        for (Layer *l : mainmix->newlrs[i]) if (l) out.insert(l);
        for (const std::vector<Layer *> &lv : mainmix->swapmap[i]) {
            for (Layer *l : lv) if (l) out.insert(l);
        }
    }
}

static void chase_register_layer(Layer *l, double start) {
    // from now on the layer follows the timecode, as long as it plays
    if (l->isclone || l->ismask || l->filename == "" || l->millif <= 0.0) return;
    if (l->type == ELEM_LIVE || l->type == ELEM_NDI || l->type == ELEM_IMAGE) return;
    if (l->startframe->value >= l->endframe->value) return;
    const bool fwdbut = l->playbut->value || l->bouncebut->value == 1;
    const bool revbut = l->revbut->value || l->bouncebut->value == 2;
    if (!fwdbut && !revbut) return;     // (a paused layer stays where it is)
    const bool neg = l->speed->value < 0.0f;
    l->chasedir = (fwdbut != neg) ? 1 : -1;
    l->chasebase = l->frame.load();
    l->chasestart = start;
    l->chasesynced = false;
    l->chasewait = 0;
    l->chased = true;
    // pre-roll: a launch ahead of its cue time waits in the swapmap, decoded, until that time (see the swap loop)
    l->chasehold = start > mainprogram->tcchasesecs + 0.002;
    l->chaseholdcount = 0;
}

void Program::shelf_triggering_chased(ShelfElement* elem, int deck, Layer *layer, double chase) {
    // The layers that a launch makes are the ones that were not there before it.  They follow the timecode from the
    // time of the cue on (CHASE_NOW: from the timecode of this moment), so a launch that has to wait for the swapmaps
    // (layer files, decks and mixes) still lands on the right frame when its layers arrive.
    if (!elem || chase == CHASE_NONE || !this->tcchasevalid) {
        this->shelf_triggering(elem, deck, layer);
        return;
    }
    std::unordered_set<Layer *> before;
    chase_collect_layers(before);
    const double start = chase == CHASE_NOW ? this->tcchasesecs : chase;
    // a pre-rolled deck / mix: its global values (crossfade, speeds, wipes, scroll) wait for the cue time too
    const bool defer = start > this->tcchasesecs + 0.002 && (elem->type == ELEM_DECK || elem->type == ELEM_MIX);
    if (defer) {
        this->deferring = true;
        this->deferredcur.clear();
    }
    this->shelfchasenow = chase;
    this->shelf_triggering(elem, deck, layer);
    this->shelfchasenow = CHASE_NONE;
    if (defer) {
        this->deferring = false;
        if (!this->deferredcur.empty()) {
            this->deferredstates.push_back({start, this->deferredcur, 0});
            this->deferredcur.clear();
        }
    }
    std::unordered_set<Layer *> after;
    chase_collect_layers(after);
    for (Layer *l : after) {
        if (!before.count(l)) {
            chase_register_layer(l, start);
            if (l->chased) {
                l->chasecue = start;
                l->chasem = 0;
                this->chase_catchup_attach(l, start);
            }
        }
    }
}

void Program::chase_catchup_add(int deck, int pos, double cue, double target, const std::vector<double> &nexts) {
    for (ChaseCatchup &c : this->chasecatchups) {
        if (c.deck == deck && c.pos == pos && std::fabs(c.cue - cue) < 1e-6) {
            // (a new locate before the layer was settled: the relaunch brings another layer)
            c.lay = nullptr;
            c.target = target;
            c.nexts = nexts;
            c.tries = 0;
            return;
        }
    }
    if (this->chasecatchups.size() > 32) return;
    ChaseCatchup c;
    c.deck = deck;
    c.pos = pos;
    c.cue = cue;
    c.target = target;
    c.nexts = nexts;
    this->chasecatchups.push_back(c);
}

void Program::chase_catchup_attach(Layer *l, double cue) {
    // a layer that arrives from a SHELF cue for which a locate has left a record: the record takes the layer
    for (ChaseCatchup &c : this->chasecatchups) {
        if (!c.lay && std::fabs(c.cue - cue) < 1e-6 && c.deck == l->deck && c.pos == l->pos) {
            c.lay = l;
            c.tries = 0;
            l->chasecatchwait = true;
            return;
        }
    }
}

bool Program::chase_queue_sim(Layer *lay, double cue, const std::vector<double> &nexts, double target, int &j, double &tn, int &m) {
    if (!lay || !lay->clips || lay->clips->size() <= 1 || lay->isclone) return false;
    // the clip that plays and the queue behind it (the last place of the queue list is the empty slot to add a clip)
    const int T = (int)lay->clips->size();
    const double rate0 = (double)lay->speed->value * lay->speed->value * lay->chasefac * lay->chasefac * 1000.0;
    if (rate0 <= 0.0 || lay->millif <= 0.0) return false;
    // length (s) of the clips as they are now, the playing one first
    std::vector<double> dcur((size_t)T);
    const double fr0 = lay->endframe->value - lay->startframe->value;
    if (fr0 <= 0.0) return false;
    dcur[0] = fr0 / (rate0 / lay->millif);
    for (int e = 1; e < T; e++) {
        Clip *c = (*lay->clips)[e - 1];
        const double ms = c ? clip_frame_ms(c) : 0.0;
        const double fr = c ? (double)(c->endframe->value - c->startframe->value) : 0.0;
        if (ms <= 0.0 || fr <= 0.0) return false;
        dcur[e] = fr / (rate0 / ms);
    }
    // in the order of the cue: the queue is turned by the advances so far
    std::vector<double> d((size_t)T);
    for (int e = 0; e < T; e++) d[(size_t)((lay->chasem % T + e) % T)] = dcur[e];

    // play once: a clip that ends starts the next; loop and bounce: only the CLIP NEXT cues advance
    const bool autoend = !lay->lpbut->value && !lay->bouncebut->value;
    double t = cue;
    int idx = 0, cnt = 0;
    size_t ni = 0;
    while (ni < nexts.size() && nexts[ni] <= cue) ni++;
    for (int guard = 0; guard < 100000; guard++) {
        const double te = autoend ? t + d[(size_t)idx] : 1e300;
        const double tnx = ni < nexts.size() ? nexts[ni] : 1e300;
        const double tev = std::min(te, tnx);
        if (tev >= target) break;
        if (tnx <= te) ni++;
        t = tev;
        idx = (idx + 1) % T;
        cnt++;
    }
    j = idx;
    tn = t;
    m = cnt;
    return true;
}

void Program::process_deferred_state(bool all) {
    // runs the held back deck / mix values when the timecode reaches their cue time (at once on a locate, when the
    // timecode is lost, or after a safety timeout)
    for (size_t i = 0; i < this->deferredstates.size();) {
        DeferredState &d = this->deferredstates[i];
        if (all || !this->tcchasevalid || ++d.frames > 900 || this->tcchasesecs + this->tcframelead >= d.due) {
            std::vector<std::function<void()>> fns = d.fns;
            this->deferredstates.erase(this->deferredstates.begin() + i);
            for (auto &f : fns) f();
        }
        else i++;
    }
}

void Program::chase_clipnext_request(Layer *lay, double start, int skip, int addm) {
    for (const ChaseClipNext &r : this->chaseclipnext) {
        if (r.lay == lay) return;
    }
    if (this->chaseclipnext.size() < 64) this->chaseclipnext.push_back({lay, start, 0, skip, addm});
}

void Program::process_chase_clipnext() {
    if (this->chaseclipnext.empty() && this->chasecatchups.empty()) return;
    // (Layer::clip_display_next() does nothing while layers are being swapped: try again next frame)
    if (this->swappingscene) return;
    for (int k = 0; k < 4; k++) {
        if (mainmix->swap_blocking(k)) return;
    }

    // locate: a layer that has arrived again from its SHELF cue gets its queue brought to the clip of the position
    if (!this->chasecatchups.empty()) {
        std::unordered_set<Layer *> alive;
        chase_collect_layers(alive);
        for (size_t i = 0; i < this->chasecatchups.size();) {
            ChaseCatchup &cc = this->chasecatchups[i];
            if (cc.lay && !alive.count(cc.lay)) { this->chasecatchups.erase(this->chasecatchups.begin() + i); continue; }
            if (++cc.tries > 1800) {        // (the layer never arrived, or never got ready)
                if (cc.lay) cc.lay->chasecatchwait = false;
                this->chasecatchups.erase(this->chasecatchups.begin() + i);
                continue;
            }
            Layer *lay = cc.lay;
            if (!lay || lay->changeinit < 1 || !lay->currclip) { i++; continue; }
            const ChaseCatchup done = cc;
            this->chasecatchups.erase(this->chasecatchups.begin() + i);
            lay->chasecatchwait = false;
            int j = 0, m = 0;
            double tn = 0.0;
            if (lay->clips->size() > 1 && this->chase_queue_sim(lay, done.cue, done.nexts, done.target, j, tn, m) && m > 0) {
                if (j == 0) {
                    // a whole round of the queue later: the first clip again, begun at tn
                    lay->chasestart = tn;
                    lay->chasesynced = false;
                    lay->chasem = m;
                }
                else {
                    ChaseClipNext req{lay, tn, 0, j - 1, m};
                    this->chaseclipnext.insert(this->chaseclipnext.begin(), req);
                }
            }
            break;      // (one per frame)
        }
    }
    if (this->chaseclipnext.empty()) return;

    ChaseClipNext r = this->chaseclipnext.front();
    this->chaseclipnext.erase(this->chaseclipnext.begin());
    std::unordered_set<Layer *> before;
    chase_collect_layers(before);
    Layer *lay = r.lay;
    if (!before.count(lay) || lay->clips->size() <= 1 || lay->isclone) return;     // (gone, or no queue any more)

    bool ok = false;
    const double cue = lay->chasecue;
    const int m0 = lay->chasem;
    // a locate that lands several clips on: the queue (without its empty slot) is turned first, so that one advance
    // makes the right clip current; afterwards the clip that was playing goes back to its place in the cycle
    const int kq = (int)lay->clips->size() - 1;
    const int turn = (r.skip > 0 && kq > 1) ? r.skip % kq : 0;
    if (lay->changeinit >= 1 && lay->currclip) {
        const uint64_t id = lay->currclip->clipId;
        if (turn > 0) std::rotate(lay->clips->begin(), lay->clips->begin() + turn, lay->clips->begin() + kq);
        // a pre-rolled advance (start still ahead): the old clip keeps playing until the new one is revealed
        lay->clip_display_next(0, lay->comp, r.start > this->tcchasesecs + 0.002);
        ok =!lay->currclip || lay->currclip->clipId != id;
        if (ok && r.skip > 0 && kq > 1 && (int)lay->clips->size() == kq + 1) {
            const int j = r.skip + 1;
            std::vector<Clip *> &q = *lay->clips;
            if (kq - j >= 0 && kq - 1 >= 0) {
                Clip *z = q[kq - 1];                    // the clip that was playing
                q.erase(q.begin() + (kq - 1));
                q.insert(q.begin() + (kq - j), z);
            }
        }
        else if (!ok && turn > 0) {
            std::rotate(lay->clips->begin(), lay->clips->begin() + (kq - turn), lay->clips->begin() + kq);     // (undone: it tries again)
        }
    }
    if (ok) {
        lay->chased = false;
        lay->chasecue = cue;
        lay->chasem = m0 + r.addm;
        std::unordered_set<Layer *> after;
        chase_collect_layers(after);
        for (Layer *l : after) {
            if (!before.count(l)) {
                chase_register_layer(l, r.start);
                l->chasecue = cue;
                l->chasem = m0 + r.addm;
            }
        }
        return;
    }
    if (++r.tries < 600) {
        this->chaseclipnext.insert(this->chaseclipnext.begin(), r);
    } else {
        // it can not advance: stop the layer as the STOP button does
        lay->playbut->value = false;
        lay->revbut->value = false;
        lay->bouncebut->value = false;
        lay->onhold = true;
        lay->frame = 0.0f;
        lay->chased = false;
        lay->chaseqwait = false;
    }
}

void Program::shelf_triggering(ShelfElement* elem, int deck, Layer *layer) {
	// do trigger from shelf, set up in callback, executed here at a fixed the_loop position
    if (elem && elem->quantbeats > 0.0f && !this->shelfquantnow) {
        BeatInfo bi = this->get_beat_info();
        if (bi.valid) {
            // quantized launch: it waits for the next multiple of quantbeats beats (process_shelf_quantize()).  A
            // second trigger of the same element before that only updates where it goes.
            PendingShelfLaunch *pp = nullptr;
            for (PendingShelfLaunch &p : this->shelfpending) {
                if (p.elem == elem) pp = &p;
            }
            if (!pp) {
                this->shelfpending.push_back(PendingShelfLaunch());
                pp = &this->shelfpending.back();
                pp->elem = elem;
                pp->quant = elem->quantbeats;
                pp->startpos = bi.beatpos;
                pp->group = (int)std::floor(bi.beatpos / elem->quantbeats);
            }
            pp->deck = deck;
            pp->lay = layer;
            pp->chase = this->shelfchasenow != CHASE_NONE ? CHASE_NOW : CHASE_NONE;     // (it starts at its beat: chased from there)
            this->midishelfelem = nullptr;
            return;
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (mainmix->swap_blocking(i)) return;
        if (!mainmix->swapmaskmap[i].empty() && !mainmix->transition_pending(4 + i)) return;
        if (!mainmix->swapmaskeffmap[i].empty() && !mainmix->transition_pending(8 + i)) return;
    }
    if (elem) {
        std::vector<Layer *> clays;
        if (layer) {
            clays.push_back(layer);
        } else {
            clays = mainmix->currlays[!mainprogram->prevmodus];
        }
        int checkeddeck = 2;
        Layer *laydeck0 = nullptr;
        Layer *laydeck1 = nullptr;
        for (int k = 0; k < clays.size(); k++) {
            Layer *lay = clays[k];
            if (k == clays.size() - 1) {
                mainmix->busyopen = false;
            }
            else {
                mainmix->busyopen = true;
            }
            if (elem->type == ELEM_FILE) {
                auto lvecpre = mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck]->masks : mainmix->layers[!mainprogram->prevmodus * 2 + clays[k]->deck];
                auto lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck]->masks : lvecpre;
            	clays[k] = lvec[clays[k]->pos];
            	Layer *oldlay = clays[k];
            	// (a cloneset that wipes: the clones are reopened too, so each wipes on its own with its own settings)
            	clays[k] = oldlay->open_video(0, elem->path, true, oldlay->keepeffbut->value, oldlay->clonesetnr != -1, oldlay->clonesetnr != -1 && oldlay->transition_wanted());
            	// a layer in a cloneset: the new layer takes its place there (done by transfer()), and when the old one
            	// was a clone it has to become the first layer, the one that decodes, for the clones to follow
            	if (clays[k] != oldlay) clays[k]->become_cloneset_first();
                std::unique_lock<std::mutex> olock(clays[k]->endopenlock);
                clays[k]->endopenvar.wait(olock, [&] { return clays[k]->opened; });
                clays[k]->opened = false;
                olock.unlock();
                // currlay is handled in lay->transfer()
                mainmix->set_frame(elem, clays[k]);
                mainmix->set_prevshelfdragelem_layers(elem, clays[k]);
            } else if (elem->type == ELEM_IMAGE) {
            	auto lvecpre = mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck]->masks : mainmix->layers[!mainprogram->prevmodus * 2 + clays[k]->deck];
            	auto lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck]->masks : lvecpre;
            	clays[k] = lvec[clays[k]->pos];
            	Layer *oldlay = clays[k];
            	clays[k] = oldlay->open_image(elem->path, true, false, oldlay->clonesetnr != -1, oldlay->clonesetnr != -1 && oldlay->transition_wanted());
            	if (clays[k] != oldlay) clays[k]->become_cloneset_first();  // (as for a video)
                // currlay is handled in lay->transfer()
                mainmix->set_frame(elem, clays[k]);
            	mainmix->set_prevshelfdragelem_layers(elem, clays[k]);
           } else if (elem->type == ELEM_LAYER || elem->type == ELEM_NDI || elem->type == ELEM_LIVE) {
                // (NDI and LIVE elements keep their type, but are layer files: they open through the layer file path)
                void* key = ShelfElement::stack_key(!mainprogram->prevmodus, clays[k]->deck);
                //bool done = elem->get_state(key).done;
            	bool done = false;
                if (done) {
                    Layer *lay = mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck]->masks[clays[k]->pos] : mainmix->layers[!mainprogram->prevmodus * 2 + clays[k]->deck][clays[k]->pos];
                    lay = mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck]->masks[clays[k]->pos] : lay;
                    mainmix->set_layer(elem, lay);
                }
                else
                {
                    auto lvecpre = mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmask[!mainprogram->prevmodus][clays[k]->deck]->masks : mainmix->layers[!mainprogram->prevmodus * 2 + clays[k]->deck];
                    auto lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][clays[k]->deck]->masks : lvecpre;
                    clays[k] = lvec[clays[k]->pos];
                    lay = mainmix->open_layerfile(elem->path, clays[k], true, true, true, true);
                    if (lay && clays[k]->clonesetnr != -1) {
                        // the new layer takes the place of the replaced one in its cloneset (and becomes its first
                        // layer, the one the clones show), as transfer() does for a video or an image
                        bool wipes = lay->trans != nullptr;
                        clays[k]->exchange_in_cloneset_by(lay, wipes);   // (a wiping cloneset: the clones are reopened, each wipes on its own)
                        lay->become_cloneset_first();
                        if (wipes && !mainmix->openmap.empty()) {
                            // no clone closed the assembly of the swap: the stack of this layer is swapped on its own
                            mainmix->openmap.clear();
                            mainmix->busyopen = false;
                            mainmix->pend_layerfile(clays[k], lay, !mainprogram->prevmodus * 2 + clays[k]->deck);
                        }
                    }
                    clays[k]->set_inlayer(lay);
                	for (int j = 0; j < lay->clips->size(); j++)
                	{
                		(*lay->clips)[j]->pos = j;
                	}
                	Layer *backlay = nullptr;
                    if (elem->launchtype == 1 && !elem->get_state(key).clayers.empty()) {
                        for (auto testlay : elem->get_state(key).clayers) {
                            if (testlay->layerId == elem->get_state(key).layIds[0]) {
                                backlay = testlay;
                            }
                        }
                    } else if (elem->launchtype == 2 && !elem->get_state(key).nblayers.empty()) {
                        for (auto testlay : elem->get_state(key).nblayers) {
                            if (testlay->layerId == elem->get_state(key).layIds[0]) {
                                backlay = testlay;
                            }
                        }
                    }
                    if (elem->launchtype != 0 && backlay) {
                        lay->frame = backlay->frame.load();
                        lay->playbut->value = backlay->playbut->value;
                        lay->revbut->value = backlay->revbut->value;
                        lay->bouncebut->value = backlay->bouncebut->value;
                        lay->clips->clear();
                        for (int j = 0; j < backlay->clips->size(); j++) {
                            lay->clips->push_back((*(backlay->clips))[j]->copy());
                        }
                        if (backlay->filename != lay->filename && backlay->filename != "" && lay->filename != "")
                        {
                        	if (backlay->type == ELEM_IMAGE || backlay->type == ELEM_FILE || backlay->type == ELEM_LAYER) {
                        		int currl1 = (std::find(mainmix->currlays[!mainprogram->prevmodus].begin(),
														mainmix->currlays[!mainprogram->prevmodus].end(), lay) -
											  mainmix->currlays[!mainprogram->prevmodus].begin());
                        		if (currl1 == mainmix->currlays[!mainprogram->prevmodus].size()) currl1 = -1;
                        		bool currl2 = (lay == mainmix->currlay[!mainprogram->prevmodus]);
                        		Layer *newlay = nullptr;
                        		for (auto clip : *lay->clips)
                        		{
                        			if (clip->pos == backlay->currclip->pos)
                        			{
                        				newlay = mainmix->open_layerfile(clip->path, lay, true, false);
                        			}
                        		}
                        		if (currl1 != -1) mainmix->currlays[!mainprogram->prevmodus][currl1] = newlay;
                        		if (currl2) mainmix->currlay[!mainprogram->prevmodus] = newlay;

                        		lay = newlay;
                                if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck])
                                {
                                    newlay->layers = lay->layers;
                                }
                        		else
                        		{
                        			mainmix->swapmap[!mainprogram->prevmodus * 2 + mainmix->mousedeck][lay->pos][1] = newlay;
                        		}
                        		newlay->pos = lay->pos;
                        		newlay->ismask = lay->ismask;
                        		if (newlay->ismask) {
                        			newlay->parentlayer = lay->parentlayer;
                        		}

                        		if (lay == mainprogram->loadlay) {
                        			mainprogram->loadlay = newlay;
                        		}
								newlay->currclip->type = ELEM_LAYER;
                        		lay->tagged = false;
                        		newlay->tagged = true;
                        		lay = newlay;
                        	}
                        }
                    	lay->clips->clear();
                    	if (backlay->clips->size() > 1)
                    	{
                    		for (int j = 0; j < backlay->clips->size(); j++) {
                    			lay->clips->push_back((*(backlay->clips))[j]->copy());
                    		}
                    	}
                    }
                    // (a layer that wipes in first becomes the current layer when the swap block swaps)
                    if (std::find(lay->layers->begin(), lay->layers->end(), lay) != lay->layers->end()) {
                        mainmix->currlay[!mainprogram->prevmodus] = lay;
                        mainmix->currlays[!mainprogram->prevmodus][k] = lay;
                    }
                    mainmix->begin_mask_hold(lay);
                }
                elem->get_state(key).layIds.clear();
                elem->get_state(key).clayers.clear();
                elem->get_state(key).nblayers.clear();
                mainmix->set_prevshelfdragelem_layers(elem, lay);
            }

            if (clays[k]->deck == 0) {
                auto lvec = mainmix->editedmask[!mainprogram->prevmodus][0] ? mainmix->editedmask[!mainprogram->prevmodus][0]->masks : choose_layers(0);
                lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][0] ? mainmix->editedmaskeff[!mainprogram->prevmodus][0]->masks : lvec;
				laydeck0 = lvec[0];
            }
            if (clays[k]->deck == 1) {
                auto lvec = mainmix->editedmask[!mainprogram->prevmodus][1] ? mainmix->editedmask[!mainprogram->prevmodus][1]->masks : choose_layers(1);
                lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][1] ? mainmix->editedmaskeff[!mainprogram->prevmodus][1]->masks : lvec;
				laydeck1 = lvec[0];
            }
        }


        std::vector<Layer *> decklays;
        if (deck != -1) {
            if (mainmix->editedmaskeff[!mainprogram->prevmodus][deck]) {
                decklays.push_back(mainmix->editedmaskeff[!mainprogram->prevmodus][deck]->masks[0]);
            } else if (mainmix->editedmask[!mainprogram->prevmodus][deck]) {
                decklays.push_back(mainmix->editedmask[!mainprogram->prevmodus][deck]->masks[0]);
            } else {
                decklays.push_back(choose_layers(deck)[0]);
            }
        } else {
            decklays.push_back(laydeck0);
            decklays.push_back(laydeck1);
        }
        for (int k = 0; k < decklays.size(); k++) {
            if (decklays[k] == nullptr) continue;
            if (elem->type == ELEM_DECK) {
                mainmix->mousedeck = decklays[k]->deck;
                if (checkeddeck == decklays[k]->deck)
                    continue;
                checkeddeck = decklays[k]->deck;

                auto lvec2 = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck]->masks : choose_layers(mainmix->mousedeck);
                lvec2 = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck]->masks : lvec2;
                void* key = ShelfElement::stack_key(!mainprogram->prevmodus, mainmix->mousedeck);
                //bool done = elem->get_state(key).done;
            	bool done = false;
                if (done) {
                    mainmix->set_layers(elem, (bool) mainmix->mousedeck);
                }
                else {
                    // (prepared in advance by shelf_cache_service(); null when not ready yet or the file changed)
                    std::shared_ptr<ShelfCache> shcache = elem->get_cache();
                    mainmix->open_deck(elem->path, true, true, 0, shcache.get());
                    // (deck is -1 when the element is triggered for both decks: index with the deck being loaded)
                    elem->get_state(key).scrollpos[mainmix->mousedeck] = mainmix->scenes[mainmix->mousedeck][mainmix->currscene[mainmix->mousedeck]]->scrollpos;
                    std::vector<Layer *> &lvecpre = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck]->masks : mainmix->newlrs[!mainprogram->prevmodus * 2 + mainmix->mousedeck];
                    std::vector<Layer *> &lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck]->masks : lvecpre;
                    // When loading a deck into a mask stack, layers are placed directly (no swapmap),
                    // so newmasks/neweffmasks are empty.  Fall back to the mask vector itself.
                    if (lvec.empty()) {
                        if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck]) {
                            lvec = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck]->masks;
                        } else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck]) {
                            lvec = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck]->masks;
                        }
                    }
                    if (shcache && elem->launchtype == 0) {
                        // show the cached frames until the layers' own decoders are up (launch types that continue
                        // from the previous state set the frame themselves below, so not for those)
                        for (Layer *flay : lvec) shelf_apply_firstframes(shcache.get(), flay);
                    }
                    for (int i = 0; i < (int)lvec.size(); i++) {
                    	Layer *lay = lvec[i];
                    	for (int j = 0; j < lay->clips->size(); j++)
                    	{
                    		(*lay->clips)[j]->pos = j;
                    	}
                    	Layer *backlay = nullptr;
						if (elem->launchtype == 1 && i < (int)elem->get_state(key).clayers.size()) {
                    		for (auto testlay : elem->get_state(key).clayers)
                    		{
                    			if (testlay->layerId == elem->get_state(key).layIds[lay->pos])
                    			{
                    				backlay = testlay;
                    			}
                    		}
                    	} else if (elem->launchtype == 2 && i < (int)elem->get_state(key).nblayers.size())
                    	{
                    		for (auto testlay : elem->get_state(key).nblayers)
                    		{
                    			if (testlay->layerId == elem->get_state(key).layIds[lay->pos])
                    			{
                    				backlay = testlay;
                    			}
                    		}
                    	}
                    	if (elem->launchtype != 0 && backlay) {
                    		lay->frame = backlay->frame.load();
                    		lay->playbut->value = backlay->playbut->value;
                    		lay->revbut->value = backlay->revbut->value;
                    		lay->bouncebut->value = backlay->bouncebut->value;
                        	if (backlay->filename != lay->filename && backlay->filename != "" && lay->filename != "")
                        	{
                        		if (backlay->type == ELEM_IMAGE || backlay->type == ELEM_FILE || backlay->type == ELEM_LAYER) {
                        			int currl1 = (std::find(mainmix->currlays[!mainprogram->prevmodus].begin(),
															mainmix->currlays[!mainprogram->prevmodus].end(), lay) -
												  mainmix->currlays[!mainprogram->prevmodus].begin());
                        			if (currl1 == mainmix->currlays[!mainprogram->prevmodus].size()) currl1 = -1;
                        			bool currl2 = (lay == mainmix->currlay[!mainprogram->prevmodus]);
                        			Layer *newlay = nullptr;
                        			for (auto clip : *lay->clips)
                        			{
                        				if (clip->pos == backlay->currclip->pos)
                        				{
                        					newlay = mainmix->open_layerfile(clip->path, lay, true, false);
                        				}
                        			}
                        			if (currl1 != -1) mainmix->currlays[!mainprogram->prevmodus][currl1] = newlay;
                        			if (currl2) mainmix->currlay[!mainprogram->prevmodus] = newlay;

                        			lvec[i] = newlay;
                                    if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck])
                                    {
	                                    newlay->layers = lay->layers;
                                    }
                        			else
                        			{
                        				mainmix->swapmap[!mainprogram->prevmodus * 2 + mainmix->mousedeck][lay->pos][1] = newlay;
                        			}
                        			newlay->pos = lay->pos;
                        			newlay->ismask = lay->ismask;
                        			if (newlay->ismask) {
                        				newlay->parentlayer = lay->parentlayer;
                        			}

                        			if (lay == mainprogram->loadlay) {
                        				mainprogram->loadlay = newlay;
                        			}
									newlay->currclip->type = ELEM_LAYER;
                        			lay->tagged = false;
                        			newlay->tagged = true;
                        			lay = newlay;
                        		}
                        	}
                    		lay->clips->clear();
                    		if (backlay->clips->size() > 1)
                    		{
                    			for (int j = 0; j < backlay->clips->size(); j++) {
                    				lay->clips->push_back((*(backlay->clips))[j]->copy());
                    			}
                    		}
                    	}

                    	if (shcache && elem->launchtype == 1) {
                            // Continue: the layer has its resume frame now (set above); that frame was cached when
                            // the layer was overwritten
                            shelf_apply_firstframes(shcache.get(), lay);
                        }
                    	mainmix->reconnect_mask_children(lay);
                        mainmix->begin_mask_hold(lay);
                    }
                }
            	elem->get_state(key).layIds.clear();
            	elem->get_state(key).clayers.clear();
            	elem->get_state(key).nblayers.clear();
            	auto lvec3 = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->newmasks[!mainprogram->prevmodus * 2 + mainmix->mousedeck] : mainmix->newlrs[!mainprogram->prevmodus * 2 + mainmix->mousedeck];
            	lvec3 = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mousedeck] ? mainmix->neweffmasks[!mainprogram->prevmodus * 2 + mainmix->mousedeck] : lvec3;
            	// (lvec3 is empty when the deck could not be loaded: indexing it would read garbage)
            	if (!lvec3.empty() && lvec3[0]) mainmix->set_prevshelfdragelem_layers(elem, lvec3[0]);
            }
        }

        if (elem->type == ELEM_MIX) {
            if (!mainmix->editedmask[!mainprogram->prevmodus][0] && !mainmix->editedmask[!mainprogram->prevmodus][1]) {
                if (!mainmix->editedmaskeff[!mainprogram->prevmodus][0] &&
                    !mainmix->editedmaskeff[!mainprogram->prevmodus][1]) {
                    void* key = ShelfElement::stack_key(!mainprogram->prevmodus, 0);
                    //bool done = elem->get_state(key).done;
                	bool done = false;
                    if (done) {
                        mainmix->set_layers(elem, 0);
                        mainmix->set_layers(elem, 1);
                        if (mainprogram->prevmodus) {
                            mainmix->crossfade->value = elem->crossfade;
                        } else {
                            mainmix->crossfadecomp->value = elem->crossfade;
                        }
                    } else {
                        for (int m = 0; m < 2; ++m) {
                            bool comp = !mainprogram->prevmodus;
                            auto &lvecpre2 = mainmix->editedmask[comp][m] ? mainmix->editedmask[comp][m]->masks : choose_layers(m);
                            auto &lvec2 = mainmix->editedmaskeff[comp][m] ? mainmix->editedmaskeff[comp][m]->masks : lvecpre2;
                        }
                        std::shared_ptr<ShelfCache> shcache = elem->get_cache();    // (see open_deck above)
                        mainmix->open_mix(elem->path, true, true, shcache.get());  // dont load loopstation events from shelf ever
                        if (mainprogram->prevmodus) {
                            elem->crossfade = mainmix->crossfade->value;
                        } else {
                            elem->crossfade = mainmix->crossfadecomp->value;
                        }
                        elem->get_state(key).scrollpos[0] = mainmix->scenes[0][mainmix->currscene[0]]->scrollpos;
                        elem->get_state(key).scrollpos[1] = mainmix->scenes[1][mainmix->currscene[1]]->scrollpos;
                        int clayer_idx = 0;
                        if (shcache && elem->launchtype == 0) {
                            for (int dk = 0; dk < 2; dk++) {
                                for (Layer *flay : mainmix->newlrs[!mainprogram->prevmodus * 2 + dk]) {
                                    shelf_apply_firstframes(shcache.get(), flay);
                                }
                            }
                        }
                        std::vector<Layer *> lvec1 = mainmix->newlrs[!mainprogram->prevmodus * 2];
                    	for (int i = 0; i < (int)lvec1.size(); i++) {
                    		Layer *lay = lvec1[i];
                        	for (int j = 0; j < lay->clips->size(); j++)
                        	{
                        		(*lay->clips)[j]->pos = j;
                        	}
                        	Layer *backlay = nullptr;
                            if (elem->launchtype == 1 && clayer_idx < (int)elem->get_state(key).clayers.size()) {
                                for (auto testlay : elem->get_state(key).clayers) {
                                    if (testlay->layerId == elem->get_state(key).layIds[lay->pos]) {
                                        backlay = testlay;
                                    }
                                }
                            } else if (elem->launchtype == 2 && clayer_idx < (int)elem->get_state(key).nblayers.size()) {
                                for (auto testlay : elem->get_state(key).nblayers) {
                                    if (testlay->layerId == elem->get_state(key).layIds[lay->pos]) {
                                        backlay = testlay;
                                    }
                                }
                            }
                            if (elem->launchtype != 0 && backlay) {
                                lay->frame = backlay->frame.load();
                                lay->playbut->value = backlay->playbut->value;
                                lay->revbut->value = backlay->revbut->value;
                                lay->bouncebut->value = backlay->bouncebut->value;
                                lay->clips->clear();
                                for (int j = 0; j < backlay->clips->size(); j++) {
                                    lay->clips->push_back((*(backlay->clips))[j]->copy());
                                }
                        	if (backlay->filename != lay->filename && backlay->filename != "" && lay->filename != "")
                        	{
                        		if (backlay->type == ELEM_IMAGE || backlay->type == ELEM_FILE || backlay->type == ELEM_LAYER) {
                        			int currl1 = (std::find(mainmix->currlays[!mainprogram->prevmodus].begin(),
															mainmix->currlays[!mainprogram->prevmodus].end(), lay) -
												  mainmix->currlays[!mainprogram->prevmodus].begin());
                        			if (currl1 == mainmix->currlays[!mainprogram->prevmodus].size()) currl1 = -1;
                        			bool currl2 = (lay == mainmix->currlay[!mainprogram->prevmodus]);
                        			Layer *newlay = nullptr;
                        			for (auto clip : *lay->clips)
                        			{
                        				if (clip->pos == backlay->currclip->pos)
                        				{
                        					newlay = mainmix->open_layerfile(clip->path, lay, true, false);
                        				}
                        			}
                        			if (currl1 != -1) mainmix->currlays[!mainprogram->prevmodus][currl1] = newlay;
                        			if (currl2) mainmix->currlay[!mainprogram->prevmodus] = newlay;

                        			lvec1[i] = newlay;
                                    if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck])
                                    {
	                                    newlay->layers = lay->layers;
                                    }
                        			else
                        			{
                        				mainmix->swapmap[!mainprogram->prevmodus * 2 + mainmix->mousedeck][lay->pos][1] = newlay;
                        			}
                        			newlay->pos = lay->pos;
                        			newlay->ismask = lay->ismask;
                        			if (newlay->ismask) {
                        				newlay->parentlayer = lay->parentlayer;
                        			}

                        			if (lay == mainprogram->loadlay) {
                        				mainprogram->loadlay = newlay;
                        			}
									newlay->currclip->type = ELEM_LAYER;
                        			lay->tagged = false;
                        			newlay->tagged = true;
                        			lay = newlay;
                        		}
                        	}
                    		lay->clips->clear();
                    		if (backlay->clips->size() > 1)
                    		{
                    			for (int j = 0; j < backlay->clips->size(); j++) {
                    				lay->clips->push_back((*(backlay->clips))[j]->copy());
                    			}
                    		}
                            }
                            clayer_idx++;
                            if (shcache && elem->launchtype == 1) shelf_apply_firstframes(shcache.get(), lay);   // (resume frame, see deck)
                            mainmix->reconnect_mask_children(lay);
                            mainmix->begin_mask_hold(lay);
                        }
                        std::vector<Layer *> lvec2 = mainmix->newlrs[!mainprogram->prevmodus * 2 + 1];
                    	for (int i = 0; i < (int)lvec2.size(); i++) {
                    		Layer *lay = lvec2[i];
                        	for (int j = 0; j < lay->clips->size(); j++)
                        	{
                        		(*lay->clips)[j]->pos = j;
                        	}
                        	Layer *backlay = nullptr;
                            if (elem->launchtype == 1 && clayer_idx < (int)elem->get_state(key).clayers.size()) {
                                for (auto testlay : elem->get_state(key).clayers) {
                                    if (testlay->layerId == elem->get_state(key).layIds[lay->pos]) {
                                        backlay = testlay;
                                    }
                                }
                            } else if (elem->launchtype == 2 && clayer_idx < (int)elem->get_state(key).nblayers.size()) {
                                for (auto testlay : elem->get_state(key).nblayers) {
                                    if (testlay->layerId == elem->get_state(key).layIds[lay->pos]) {
                                        backlay = testlay;
                                    }
                                }
                            }
                            if (elem->launchtype != 0 && backlay) {
                                lay->frame = backlay->frame.load();
                                lay->playbut->value = backlay->playbut->value;
                                lay->revbut->value = backlay->revbut->value;
                                lay->bouncebut->value = backlay->bouncebut->value;
                                lay->clips->clear();
                                for (int j = 0; j < backlay->clips->size(); j++) {
                                    lay->clips->push_back((*(backlay->clips))[j]->copy());
                                }
                        	if (backlay->filename != lay->filename && backlay->filename != "" && lay->filename != "")
                        	{
                        		if (backlay->type == ELEM_IMAGE || backlay->type == ELEM_FILE || backlay->type == ELEM_LAYER) {
                        			int currl1 = (std::find(mainmix->currlays[!mainprogram->prevmodus].begin(),
															mainmix->currlays[!mainprogram->prevmodus].end(), lay) -
												  mainmix->currlays[!mainprogram->prevmodus].begin());
                        			if (currl1 == mainmix->currlays[!mainprogram->prevmodus].size()) currl1 = -1;
                        			bool currl2 = (lay == mainmix->currlay[!mainprogram->prevmodus]);
                        			Layer *newlay = nullptr;
                        			for (auto clip : *lay->clips)
                        			{
                        				if (clip->pos == backlay->currclip->pos)
                        				{
                        					newlay = mainmix->open_layerfile(clip->path, lay, true, false);
                        				}
                        			}
                        			if (currl1 != -1) mainmix->currlays[!mainprogram->prevmodus][currl1] = newlay;
                        			if (currl2) mainmix->currlay[!mainprogram->prevmodus] = newlay;

                        			lvec2[i] = newlay;
                                    if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mousedeck])
                                    {
	                                    newlay->layers = lay->layers;
                                    }
                        			else
                        			{
                        				mainmix->swapmap[!mainprogram->prevmodus * 2 + mainmix->mousedeck][lay->pos][1] = newlay;
                        			}
                        			newlay->pos = lay->pos;
                        			newlay->ismask = lay->ismask;
                        			if (newlay->ismask) {
                        				newlay->parentlayer = lay->parentlayer;
                        			}

                        			if (lay == mainprogram->loadlay) {
                        				mainprogram->loadlay = newlay;
                        			}
									newlay->currclip->type = ELEM_LAYER;
                        			lay->tagged = false;
                        			newlay->tagged = true;
                        			lay = newlay;
                        		}
                        	}
                    		lay->clips->clear();
                    		if (backlay->clips->size() > 1)
                    		{
                    			for (int j = 0; j < backlay->clips->size(); j++) {
                    				lay->clips->push_back((*(backlay->clips))[j]->copy());
                    			}
                    		}
                            }
                            clayer_idx++;
                            if (shcache && elem->launchtype == 1) shelf_apply_firstframes(shcache.get(), lay);   // (resume frame, see deck)
                            mainmix->reconnect_mask_children(lay);
                            mainmix->begin_mask_hold(lay);
                        }
                    }
                	elem->get_state(key).layIds.clear();
                	elem->get_state(key).clayers.clear();
                	elem->get_state(key).nblayers.clear();
                	mainmix->set_prevshelfdragelem_layers(elem, mainmix->newlrs[!mainprogram->prevmodus * 2 + mainmix->mousedeck][0]);
                }
            }
        }
    }
    mainprogram->midishelfelem = nullptr;
}




Boxx::Boxx() {
    this->vtxcoords = new BOX_COORDS;
    this->scrcoords = new BOX_COORDS;
}

Boxx::~Boxx() {
    delete this->vtxcoords;
    delete this->scrcoords;
}

Button::Button(bool state) {
    this->box = new Boxx;
    this->value = state;
    this->ccol[3] = 1.0f;
}

Button::~Button() {
    delete this->box;
    this->deautomate();
    // don't leave dangling pointers in the MIDI registrations
    if (mainmix) mainmix->forget_midi_target(this);
    if (mainprogram) {
        if (mainprogram->prevmodus) {
            if (lp->allbuttons.contains(this)) {
                lp->allbuttons.erase(this);
            }
        }
        else {
            if (lpc->allbuttons.contains(this)) {
                lpc->allbuttons.erase(this);
            }
        }
    }
}

bool Program::handle_button(Button *but, bool circlein) {
    bool ret = this->handle_button(but, circlein, true);
    return ret;
}

bool Program::handle_button(Button *but, bool circlein, bool automation, bool copycomp) {
    bool changed = false;
    if (but->box->in()) {
        if (mainprogram->leftmouse || mainprogram->orderleftmouse) {
            but->oldvalue = but->value;
            but->value++;
            if (but->value > but->toggle) but->value = 0;
            if (but->toggle == 0) but->value = 1;
            if (automation) {
                for (int i = 0; i < loopstation->elements.size(); i++) {
                    if (loopstation->elements[i]->recbut->value) {
                        loopstation->elements[i]->add_button_automationentry(but);
                    }
                }
            }
            if (!copycomp) mainprogram->register_undo(nullptr, but);
            mainprogram->leftmouse = false;
            //mainprogram->orderleftmouse = false;
            changed = true;
        }
        if (mainprogram->menuactivation && !mainprogram->menuondisplay) {
            if (loopstation->butelemmap.find(but) != loopstation->butelemmap.end()) mainprogram->parammenu4->state = 2;
            else mainprogram->parammenu3->state = 2;
            mainmix->learnparam = nullptr;
            mainmix->learnbutton = but;
            mainprogram->lpstmenuon = true;
            //mainprogram->menuactivation = false;
        }
        but->box->acolor[0] = 0.5f;
        but->box->acolor[1] = 0.5f;
        but->box->acolor[2] = 1.0f;
        but->box->acolor[3] = 1.0f;
    }
    else if (but->value && !circlein) {
        but->box->acolor[0] = but->tcol[0];
        but->box->acolor[1] = but->tcol[1];
        but->box->acolor[2] = but->tcol[2];
        but->box->acolor[3] = but->tcol[3];
    }
    else {
        but->box->acolor[0] = 0.0f;
        but->box->acolor[1] = 0.0f;
        but->box->acolor[2] = 0.0f;
        but->box->acolor[3] = 1.0f;
    }
    draw_box(but->box, -1);

    if (circlein) {
        float radx = but->box->vtxcoords->w / 2.0f;
        float rady = but->box->vtxcoords->h / 2.0f;
        if (but->value) {
            int cs = 1;
            if (but == mainmix->recbutS || but == mainmix->recbutQ) {
                if ((int)(mainmix->time * 10) % 10 > 5) cs = 2;
            }
            draw_box(but->ccol, but->box->vtxcoords->x1 + radx, but->box->vtxcoords->y1 + rady, 0.0225f, cs);
        }
        else draw_box(but->ccol, but->box->vtxcoords->x1 + radx, but->box->vtxcoords->y1 + rady, 0.0225f, 2);
        std::vector<float> tws = render_text(but->name[0], nullptr, white, 0.0f, 0.0f, radx / 50.0f, rady / 50.0f, 0, 0, 0);
        float x = 0.0f;
        if (tws.size()) {
            x = tws[0] / 2.0f;
        }
        render_text(but->name[0], white, but->box->vtxcoords->x1 - x + radx / 4.0f, but->box->vtxcoords->y1 - x * rady / radx + rady / 4.0f, radx / 50.0f, rady / 50.0f);
    }

    return changed;
}

bool Button::toggled() {
    if (this->value != this->oldvalue) {
        this->oldvalue = this->value;
        if (this->skiponetoggled) {
            this->skiponetoggled = false;
        }
        else {
            // UNDO registration
            //mainprogram->register_undo(nullptr, this);
        }
        return true;
    }
    else return false;
}

void Button::deautomate() {
    if (this) {
        LoopStationElement *elem = nullptr;
        if (loopstation->butelemmap.contains(this)) {
            elem = loopstation->butelemmap[this];
        }
        if (!elem) return;

        elem->buttons.erase(this);
        loopstation->allbuttons.erase(this);
        loopstation->butelemmap.erase(this);
        bool found = false;
        for (Button *but : loopstation->allbuttons) {
            if (but->layer == this->layer) {
                found = true;
            }
        }
        if (!found) elem->layers.erase(this->layer);

        for (int i = elem->eventlist.size() - 1; i >= 0; i--) {
            if (std::get<2>(elem->eventlist[i]) == this)
                elem->eventlist.erase(elem->eventlist.begin() + i);
        }
        if (elem->eventlist.size() == 0) {
            elem->loopbut->value = 0;
            elem->playbut->value = 0;
            elem->loopbut->oldvalue = 0;
            elem->playbut->oldvalue = 0;
        }
        loopstation->allbuttons.erase(this);
        loopstation->butelemmap.erase(this);
        this->box->acolor[0] = 0.2f;
        this->box->acolor[1] = 0.2f;
        this->box->acolor[2] = 0.2f;
        this->box->acolor[3] = 1.0f;
    }
}

void Button::register_midi() {
    this->midiport = canonical_midiport(this->midiport);  // device names saved by older versions
    if (this->midiport == "") return;
    // a button listens to one control only, but a control can drive any number of targets:
    // drop what this button was registered to before, and add it to the new control
    mainmix->unlink_midi_target(!mainprogram->prevmodus, this);
    mainmix->midi_registrations[!mainprogram->prevmodus][this->midi[0]][this->midi[1]][this->midiport].buts.push_back(this);
}

void Button::unregister_midi() {
    // remove all registrations of this button (both comp modes), independent of its current midi fields
    if (mainmix) mainmix->forget_midi_target(this);
}


void Boxx::upscrtovtx() {
    int hw = glob->w / 2;
    int hh = glob->h / 2;
    this->vtxcoords->x1 = ((this->scrcoords->x1 - hw) / hw);
    this->vtxcoords->y1 = ((this->scrcoords->y1 - hh) / -hh);
    this->vtxcoords->w = this->scrcoords->w / hw;
    this->vtxcoords->h = this->scrcoords->h / hh;
}

void Boxx::upvtxtoscr() {
    int hw, hh;
    bool inbin = false;
    if (binsmain) {
        if (binsmain->inbinwin) {
            inbin = true;
            hw = binsmain->globw / 2;
            hh = binsmain->globh / 2;
        }
    }
    if (!inbin) {
        if (mainprogram && mainprogram->insmall) {
            // insmall windows (quit_requester, preferences, config_midipresets)
            // are created and viewport-set at glob->w/2 x glob->h/2 (see
            // start.cpp), a quarter of the main canvas — not glob->w x
            // glob->h. Using the main canvas's half-width here mapped NDC
            // content meant for a glob->w-wide canvas onto a glob->w/2-wide
            // viewport, so only NDC -1..0 was ever actually visible.
            // trueH, not h: these are separate, full-size SDL windows that
            // were never shrunk for the webcam margin (only mainwindow's own
            // canvas is), so they must size off the true physical height.
            hw = glob->w / 4;
            hh = glob->trueH / 4;
        } else {
            hw = glob->w / 2;
            hh = glob->h / 2;
        }
    }
    this->scrcoords->x1 = ((this->vtxcoords->x1 * hw) + hw);
    this->scrcoords->h = this->vtxcoords->h * hh;
    this->scrcoords->y1 = ((this->vtxcoords->y1 * -hh) + hh);
    this->scrcoords->w = this->vtxcoords->w * hw;
}

bool Boxx::in(bool menu) {
    if (menu) return this->in();
    return false;
}

bool Boxx::in() {
    bool ret = this->in(mainprogram->mx, mainprogram->my);
    return ret;
}

bool Boxx::in(int mx, int my) {
    if (mainprogram->menuondisplay) return false;
    this->upvtxtoscr();
    if (this->scrcoords->x1 <= mx && mx <= this->scrcoords->x1 + this->scrcoords->w) {
        if (this->scrcoords->y1 - this->scrcoords->h <= my && my <= this->scrcoords->y1) {
            mainprogram->boxhit = true;
            if (mainprogram->showtooltips && !mainprogram->ttreserved) {
                if (mainprogram->tooltipbox) {
                    delete mainprogram->tooltipbox;
                }
                mainprogram->tooltipbox = this->copy();
                mainprogram->ttreserved = this->reserved;
            }
            else {
//                delete mainprogram->tooltipbox;
//                mainprogram->tooltipbox = nullptr;
            }
            mainprogram->inbox = true;
            return true;
        }
    }
    return false;
}

Boxx* Boxx::copy() {
    Boxx *box = new Boxx;
    box->lcolor[0] = this->lcolor[0];
    box->lcolor[1] = this->lcolor[1];
    box->lcolor[2] = this->lcolor[2];
    box->lcolor[3] = this->lcolor[3];
    box->acolor[0] = this->acolor[0];
    box->acolor[1] = this->acolor[1];
    box->acolor[2] = this->acolor[2];
    box->acolor[3] = this->acolor[3];
    box->vtxcoords->x1 = this->vtxcoords->x1;
    box->vtxcoords->y1 = this->vtxcoords->y1;
    box->vtxcoords->w = this->vtxcoords->w;
    box->vtxcoords->h = this->vtxcoords->h;
    box->scrcoords->x1 = this->scrcoords->x1;
    box->scrcoords->y1 = this->scrcoords->y1;
    box->scrcoords->w = this->scrcoords->w;
    box->scrcoords->h = this->scrcoords->h;
    box->tex = this->tex;
    box->tooltiptitle = this->tooltiptitle;
    box->tooltip = this->tooltip;
    return box;
}



// FFmpeg's log: the default output, except for the warnings of a webcam whose frames come in faster than they are taken
// ("real-time buffer [..] too full or near too full (89% of size ..)! frame dropped!"): they come by the hundred, and dropping a
// frame of a live source is what is meant to happen
void ewoc_av_log_callback(void *avcl, int level, const char *fmt, va_list vl) {
    if (fmt && level <= AV_LOG_WARNING && (strstr(fmt, "real-time buffer") || strstr(fmt, "frame dropped"))) return;
    av_log_default_callback(avcl, level, fmt, vl);
}

EWindow::~EWindow() {
    this->closethread = 1;
    while (this->closethread) {
        this->syncnow = true;
        this->sync.notify_all();
    }
    delete this->hdr;   // (the display thread has released its OpenGL side)
}

void output_video(EWindow* mwin) {

	// Create thread-local UniformCache for this output window's GL context
	// This avoids shared access to mainprogram->uniformCache
	GLuint shaderProgram;
	UniformCache* localUniformCache = nullptr;

	while (1) {
        SDL_GL_MakeCurrent(mwin->win, mwin->glc);

		std::unique_lock<std::mutex> lock(mwin->syncmutex);
		mwin->sync.wait(lock, [&] {return mwin->syncnow; });
		mwin->syncnow = false;
		lock.unlock();

		// receive end of thread signal
		if (mwin->closethread) {
			if (mwin->hdr) mwin->hdr->release_gl();
			if (mwin->sdrfbo) glDeleteFramebuffers(1, &mwin->sdrfbo);
			if (mwin->sdrtex) glDeleteTextures(1, &mwin->sdrtex);
			mwin->sdrfbo = mwin->sdrtex = 0;
			mwin->sdrw = mwin->sdrh = 0;
			mwin->closethread = false;
			if (localUniformCache) delete localUniformCache;
			return;
		}

		// Initialize UniformCache on first run with this context
		if (!localUniformCache) {
			GLint currentProgram;
			glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
			shaderProgram = currentProgram;
			localUniformCache = new UniformCache(shaderProgram);
		}

		// Use thread-safe copied data from renderData
		GLuint tex = mwin->renderData.tex;

		// Apply wipe effect if needed
		if (mwin->renderData.useWipe) {
			localUniformCache->setFloat("cf", mwin->renderData.cf);
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, mwin->renderData.tex1);
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, mwin->renderData.tex2);
			glActiveTexture(GL_TEXTURE0);
			localUniformCache->setInt("wipe", 1);
			localUniformCache->setInt("mixmode", 25);
			localUniformCache->setInt("wkind", mwin->renderData.wipeKind);
			localUniformCache->setInt("dir", mwin->renderData.wipeDir);
			localUniformCache->setFloat("xpos", mwin->renderData.wipeX);
			localUniformCache->setFloat("ypos", mwin->renderData.wipeY);
		}

		localUniformCache->setInt("down", 1);
		// The program's uniforms are shared with the main thread, which may have left a border on from a box it drew
		// (pixelw): off for this draw, and put back, as the main thread's UniformCache still counts on its value.
		const GLint pixelwloc = glGetUniformLocation(shaderProgram, "pixelw");
		GLfloat pixelw = 0.0f;
		glGetUniformfv(shaderProgram, pixelwloc, &pixelw);
		glUniform1f(pixelwloc, 0.0f);

		// HDR display: draw into a canvas that is presented through Direct3D instead of swapped
		const bool hdr = mwin->hdr && mwin->hdr->begin();
		// float pictures on a window that takes SDR: tone mapped in a second pass instead of clipped
		const bool sdrpass = mainprogram->hdroutput && !hdr && mwin->w > 0 && mwin->h > 0;
#ifndef USE_GLES
		if (sdrpass) {
			if (mwin->w != mwin->sdrw || mwin->h != mwin->sdrh) {
				if (mwin->sdrfbo) glDeleteFramebuffers(1, &mwin->sdrfbo);
				if (mwin->sdrtex) glDeleteTextures(1, &mwin->sdrtex);
				glCreateTextures(GL_TEXTURE_2D, 1, &mwin->sdrtex);
				glTextureStorage2D(mwin->sdrtex, 1, GL_RGBA16F, mwin->w, mwin->h);
				glTextureParameteri(mwin->sdrtex, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glCreateFramebuffers(1, &mwin->sdrfbo);
				glNamedFramebufferTexture(mwin->sdrfbo, GL_COLOR_ATTACHMENT0, mwin->sdrtex, 0);
				mwin->sdrw = mwin->w;
				mwin->sdrh = mwin->h;
			}
			glBindFramebuffer(GL_FRAMEBUFFER, mwin->sdrfbo);
		}
#endif

		glViewport(0.0f, 0.0f, mwin->w, mwin->h);
		glClearColor(0, 0, 0, 1);
		glClear(GL_COLOR_BUFFER_BIT);

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, tex);
		auto texsz = mainprogram->texsizemap.find(tex);
		int sw = (texsz != mainprogram->texsizemap.end()) ? texsz->second.first : 0;
		int sh = (texsz != mainprogram->texsizemap.end()) ? texsz->second.second : 0;
		if (sw !=0 && sh != 0) {
		    if ((float)mwin->w / (float)mwin->h < (float)sw / (float)sh) {
		        float hoff = (float)mwin->h - (float)mwin->h / (((float)sw * ((float)mwin->h / (float)sh)) / (float)mwin->w);
		        glViewport(0.0f, hoff / 2.0f, mwin->w, mwin->h - hoff);
		    }
		    else {
		        float woff = (float)mwin->w - (float)mwin->w / (((float)sh * ((float)mwin->w / (float)sw)) / (float)mwin->h);
		        glViewport(woff / 2.0f, 0.0f, mwin->w - woff, mwin->h);
		    }
		}
		glBindVertexArray(mwin->vao);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		if (sdrpass) {
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			glViewport(0, 0, mwin->w, mwin->h);
			draw_sdr(mwin->sdrtex);
		}
		glUniform1f(pixelwloc, pixelw);
		localUniformCache->setInt("down", 0);
		localUniformCache->setInt("wipe", 0);
		localUniformCache->setInt("mixmode", 0);
		// The draw above only has been queued: the GPU may still be reading the shared mix textures when the main
		// thread, released below, starts rendering the next frame into them (flickering outputs, depending on the
		// GPU load). Wait for the draw to finish before releasing it.
		glFinish();
		mwin->syncendnow = true;
		while (mwin->syncendnow) {
			mwin->syncend.notify_all();
		}
		if (hdr) mwin->hdr->present();
		else SDL_GL_SwapWindow(mwin->win);
	}
    glDeleteBuffers(1, &mwin->vbuf);
    glDeleteBuffers(1, &mwin->tbuf);
    glDeleteVertexArrays(1, &mwin->vao);
    if (localUniformCache) delete localUniformCache;
}


void handle_binwin() {
    SDL_GL_MakeCurrent(binsmain->win, binsmain->glc);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();

    binsmain->floatingsync = true;
    while (binsmain->floating) {
        std::unique_lock<std::mutex> lock(binsmain->syncmutex);
        binsmain->sync.wait(lock, [&] { return binsmain->syncnow; });
        binsmain->syncnow = false;
        lock.unlock();

        int bumx = mainprogram->mx;
        int bumy = mainprogram->my;
        bool buma = mainprogram->menuactivation;
        bool bulmo = mainprogram->lmover;
        if (mainprogram->binlmover) mainprogram->lmover = true;
        if (SDL_GetMouseFocus() == binsmain->win) {
            mainprogram->mx = mainprogram->binmx;
            mainprogram->my = mainprogram->binmy;
            mainprogram->menuactivation = mainprogram->binmenuactivation;
        }
        else if (SDL_GetMouseFocus() == mainprogram->mainwindow) {
            mainprogram->mx = 99999;
            mainprogram->my = 99999;
            mainprogram->menuactivation = false;
            mainprogram->rightmouse = false;
        }
        mainprogram->globw = glob->w;
        mainprogram->globh = glob->h;
    	mainprogram->bvao = mainprogram->binvao;
        mainprogram->bvbuf = mainprogram->binvbuf;
        mainprogram->btbuf = mainprogram->bintbuf;

        glViewport(0, 0, binsmain->globw, binsmain->globh);
        glClearColor(0.2f, 0.2f, 0.2f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        binsmain->inbin = true;
        binsmain->handle(true);

        if (mainprogram->dragbinel && mainprogram->layerdragmenu->state != 2) {
            // draw texture of element being dragged
            float boxwidth = 0.3f;
            float nmx = mainprogram->xscrtovtx(mainprogram->mx) + boxwidth / 2.0f;
            float nmy = 2.0 - mainprogram->yscrtovtx(mainprogram->my) - boxwidth / 2.0f;
            mainprogram->frontbatch = true;
            draw_box(nullptr, black, -1.0f - 0.5 * boxwidth + nmx, -1.0f - 0.5 * boxwidth + nmy, boxwidth, boxwidth, mainprogram->dragbinel->tex);
            mainprogram->frontbatch = false;
        }
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        // draw frontbatch one by one: lines, triangles, menus, drag tex
        for (int i = 0; i < mainprogram->binguielems.size(); i++) {
            GUI_Element *elem = mainprogram->binguielems[i];
            if (elem->type == GUI_LINE) {
                //draw_line(elem->line);
                delete elem->line;
            }
            else if (elem->type == GUI_TRIANGLE) {
                //draw_triangle(elem->triangle);
                delete elem->triangle;
            } else {
                if (!elem->box->circle && elem->box->text) {
                    mainprogram->uniformCache->setInt("textmode", 1);
                }
                draw_box(elem->box->linec, elem->box->areac, elem->box->x, elem->box->y, elem->box->wi,
                         elem->box->he, 0.0f, 0.0f, 1.0f, 1.0f, elem->box->circle, elem->box->tex, glob->w, glob->h,
                         elem->box->text, elem->box->vertical, elem->box->inverted);
                if (!elem->box->circle && elem->box->text) mainprogram->uniformCache->setInt("textmode", 0);
                delete elem->box;
            }
            delete elem;
        }
        mainprogram->binguielems.clear();

        mainprogram->bvao = mainprogram->boxvao;
        mainprogram->bvbuf = mainprogram->boxvbuf;
        mainprogram->btbuf = mainprogram->boxtbuf;
        if (SDL_GetMouseFocus() != mainprogram->mainwindow) {
            mainprogram->mx = -1;
            mainprogram->my = 100;
            mainprogram->menuactivation = false;
        }
        else {
            mainprogram->mx = bumx;
            mainprogram->my = bumy;
            mainprogram->menuactivation = buma;
        }
        mainprogram->lmover = bulmo;
        //glob->w = mainprogram->globw;
        //glob->h = mainprogram->globh;

        binsmain->inbin = false;

        {
            std::unique_lock<std::mutex> lock(binsmain->syncendmutex);
            binsmain->syncendnow = true;
        }
        binsmain->syncend.notify_all();

        SDL_GL_SwapWindow(binsmain->win);
    }
    binsmain->floatingsync = false;
    SDL_HideWindow(binsmain->win);

    binsmain->inbinwin = false;
}


#ifdef LINUX
void Program::stream_to_v4l2loopbacks() {

    for (auto entry : v4l2lbtexmap) {

        int output = this->v4l2lboutputmap[entry.first];

        size_t framesize;
        if (this->v4l2lbnewmap[entry.first] == 0) {
            framesize = this->set_v4l2format(output, entry.second);
            if (framesize == 0) return;
            this->v4l2lbnewmap[entry.first] = framesize;
        }
        framesize = this->v4l2lbnewmap[entry.first];

        char *data = (char *) calloc(framesize, 1);
        glBindTexture(GL_TEXTURE_2D, entry.second);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA_COMPAT, GL_UNSIGNED_BYTE, data);
        size_t written = write(output, data, framesize);
        free(data);
        if (written < 0) {
            std::cerr << "ERROR: could not write to output device!\n";
            close(output);
            break;
        }
    }
}
#endif


#ifdef WINDOWS
void SetProcessPriority(LPWSTR ProcessName, int Priority)
{
	PROCESSENTRY32 proc32;
	HANDLE hSnap;
	if (hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
	if (hSnap == INVALID_HANDLE_VALUE)
	{

	}
	else
	{
		proc32.dwSize = sizeof(PROCESSENTRY32);
		while ((Process32Next(hSnap, &proc32)) == TRUE)
		{
			if (_wcsicmp((wchar_t*)(proc32.szExeFile), ProcessName) == 0)
			{
				HANDLE h = OpenProcess(PROCESS_SET_INFORMATION, TRUE, proc32.th32ProcessID);
				SetPriorityClass(h, Priority);
				CloseHandle(h);
			}
		}
		CloseHandle(hSnap);
	}
}

// camera utility functions

HRESULT EnumerateDevices(REFGUID category, IEnumMoniker** ppEnum)
{
	// Create the System Device Enumerator.
	ICreateDevEnum* pDevEnum;
	HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr,
		CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pDevEnum));

	if (SUCCEEDED(hr))
	{
		// Create an enumerator for the category.
		hr = pDevEnum->CreateClassEnumerator(category, ppEnum, 0);
		if (hr == S_FALSE)
		{
			hr = VFW_E_NOT_FOUND;  // The category is empty. Treat as an error.
		}
		pDevEnum->Release();
	}
	return hr;
}

void DisplayDeviceInformation(IEnumMoniker* pEnum)
{
	IMoniker* pMoniker = nullptr;
	mainprogram->livedevices.clear();

	while (pEnum->Next(1, &pMoniker, nullptr) == S_OK)
	{
		IPropertyBag* pPropBag;
		HRESULT hr = pMoniker->BindToStorage(0, 0, IID_PPV_ARGS(&pPropBag));
		if (FAILED(hr))
		{
			pMoniker->Release();
			continue;
		}

		VARIANT var;
		VariantInit(&var);

		// Get description or friendly name.
		hr = pPropBag->Read(L"Description", &var, 0);
		if (FAILED(hr))
		{
			hr = pPropBag->Read(L"FriendlyName", &var, 0);
		}
		if (SUCCEEDED(hr))
		{
			//printf("%S\n", var.bstrVal);
			std::wstring string(var.bstrVal);
			mainprogram->livedevices.push_back(string);
			VariantClear(&var);
		}

		hr = pPropBag->Write(L"FriendlyName", &var);

		// WaveInID applies only to audio capture devices.
		hr = pPropBag->Read(L"WaveInID", &var, 0);
		if (SUCCEEDED(hr))
		{
			//printf("WaveIn ID: %d\n", var.lVal);
			VariantClear(&var);
		}

		hr = pPropBag->Read(L"DevicePath", &var, 0);
		if (SUCCEEDED(hr))
		{
			// The device path is not intended for display.
			//printf("Device path: %S\n", var.bstrVal);
			VariantClear(&var);
		}

		pPropBag->Release();
		pMoniker->Release();
	}
}
#endif

// functions that handle menus

#ifdef MACOS
// Support for get_cameras()'s avfoundation device enumeration below: parses
// the "[N] Name" lines FFmpeg's avfoundation demuxer logs when opened with
// list_devices=1 (see get_cameras() for why this replaces
// avdevice_list_input_sources(), which doesn't work for this demuxer).
// Must be free functions/static storage, not locals - av_log_set_callback
// takes a plain C function pointer, so the callback can't capture state.
static std::vector<std::pair<int, std::string>> s_avfVideoDevices;
static bool s_avfInVideoSection = false;

static void avf_list_devices_log_cb(void* avcl, int level, const char* fmt, va_list vl) {
    char buf[512];
    vsnprintf(buf, sizeof(buf), fmt, vl);
    std::string line(buf);
    if (line.find("AVFoundation video devices") != std::string::npos) {
        s_avfInVideoSection = true;
        return;
    }
    if (line.find("AVFoundation audio devices") != std::string::npos) {
        s_avfInVideoSection = false;
        return;
    }
    if (!s_avfInVideoSection) return;
    size_t open = line.find('[');
    size_t close = line.find(']');
    if (open == std::string::npos || close == std::string::npos || close <= open) return;
    try {
        int idx = std::stoi(line.substr(open + 1, close - open - 1));
        std::string name = line.substr(close + 1);
        while (!name.empty() && name.front() == ' ') name.erase(name.begin());
        while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) name.pop_back();
        // avfoundation appends "  [uid:...]" to disambiguate devices with
        // duplicate names - not useful/readable in a menu, drop it.
        size_t uidPos = name.find("  [uid:");
        if (uidPos != std::string::npos) name.erase(uidPos);
        s_avfVideoDevices.push_back({idx, name});
    } catch (...) {}
}
#endif

void get_cameras()
{
#ifdef WINDOWS
	HRESULT hr;
	if (1)
	{
		IEnumMoniker* pEnum;

		hr = EnumerateDevices(CLSID_VideoInputDeviceCategory, &pEnum);
		if (SUCCEEDED(hr))
		{
			DisplayDeviceInformation(pEnum);
			pEnum->Release();
		}
		//hr = EnumerateDevices(CLSID_AudioInputDeviceCategory, &pEnum);
		//if (SUCCEEDED(hr))
		//{
			//DisplayDeviceInformation(pEnum);
			//pEnum->Release();
		//}
		//CoUninitialize();
	}
#endif
#ifdef LINUX
    mainprogram->devvideomap.clear();
    mainprogram->livedevices.clear();
	std::unordered_map<std::string, std::wstring> map;
	std::filesystem::path dir("/sys/class/video4linux");
	for (std::filesystem::directory_iterator iter(dir), end; iter != end; ++iter) {
		std::ifstream name;
		name.open(iter->path().generic_string() + "/name");
		std::string istring;
		safegetline(name, istring);
		istring = istring.substr(0, istring.find(":"));
		std::wstring wstr(istring.begin(), istring.end());
		map["/dev/" + basename(iter->path().generic_string())] = wstr;
	}
    using convert_type = std::codecvt_utf8<wchar_t>;
    std::wstring_convert<convert_type, wchar_t> converter;
	std::unordered_map<std::string, std::wstring>::iterator it;
	for (it = map.begin(); it != map.end(); it++) {
		struct v4l2_capability cap;
		int fd = open(it->first.c_str(), O_RDONLY);
		ioctl(fd, VIDIOC_QUERYCAP, &cap);
		if (cap.device_caps & V4L2_CAP_VIDEO_CAPTURE) {
		    mainprogram->livedevices.push_back(it->second);
            mainprogram->devvideomap[converter.to_bytes(it->second)] = it->first;
		}
		close(fd);
	}
#endif
#ifdef MACOS
    mainprogram->devvideomap.clear();
    mainprogram->livedevices.clear();
    avdevice_register_all();
    const AVInputFormat* fmt = av_find_input_format("avfoundation");
    if (fmt) {
        // avdevice_list_input_sources() returns AVERROR(ENOSYS) for the
        // avfoundation demuxer - it has never implemented the structured
        // device-list callback that API needs (verified directly: always
        // -78/ENOSYS, device_list always null, regardless of camera
        // permission). The only way to enumerate AVFoundation devices is
        // FFmpeg's older convention for this specific demuxer: open with
        // list_devices=1, which intentionally fails but logs "[N] Name"
        // lines as a side effect. Capture those via a temporary log
        // callback instead of the unimplemented structured API.
        s_avfVideoDevices.clear();
        s_avfInVideoSection = false;
        av_log_set_callback(avf_list_devices_log_cb);

        AVDictionary* opts = nullptr;
        av_dict_set(&opts, "list_devices", "true", 0);
        AVFormatContext* fmtCtx = nullptr;
        avformat_open_input(&fmtCtx, "", fmt, &opts);  // intentionally fails
        if (fmtCtx) avformat_close_input(&fmtCtx);
        av_dict_free(&opts);

        av_log_set_callback(ewoc_av_log_callback);

        for (auto& [idx, desc] : s_avfVideoDevices) {
            std::wstring wdesc(desc.begin(), desc.end());
            mainprogram->livedevices.push_back(wdesc);
            // avfoundation opens by index
            mainprogram->devvideomap[desc] = std::to_string(idx);
        }
    }
#endif
}    //utility function



int Program::handle_menu(Menu* menu) {
	int ret = mainprogram->handle_menu(menu, 0.0f, 0.0f);
	return ret;
}

static int submenuDepth = 0;   // > 0 while a submenu is handled (it is placed by its parent menu, not clamped to the screen)

static float menu_needed_width(Menu *menu) {
    // find the widest item text by computing the string textures without displaying them; the sum of the returned
    // character widths is the text width.  The result is remembered while the entries stay the same.
    static std::map<Menu*, std::pair<size_t, float>> widthcache;
    size_t hash = menu->entries.size();
    for (const std::string &entry : menu->entries) {
        hash = hash * 1000003u + std::hash<std::string>()(entry);
    }
    auto found = widthcache.find(menu);
    float maxtextw = 0.0f;
    if (found != widthcache.end() && found->second.first == hash) {
        maxtextw = found->second.second;
    }
    else {
        for (const std::string &entry : menu->entries) {
            if (entry.empty() || entry.find("submenu") == 0) continue;
            std::vector<float> wvec = render_text(entry, nullptr, white, 0.0f, 0.0f, 0.00045f, 0.00075f, 0, false, false);
            maxtextw = std::max(maxtextw, textwvec_total(wvec));
        }
        widthcache[menu] = std::make_pair(hash, maxtextw);
    }
    // the text starts 0.0117 inside the item; leave a little room at the right as well
    float needed = (maxtextw + 0.0117f + 0.012f) / 1.5f;
    return std::min(needed, 0.65f);
}

static int menu_filtered_count(Menu *m) {
    // the number of (non submenu) entries that are displayed: all of them, or only those that start with the
    // character that was typed in the menu
    auto fit = mainprogram->menufilter.find(m);
    int cnt = 0;
    for (const std::string &entry : m->entries) {
        if (entry.find("submenu") == 0) continue;
        if (fit != mainprogram->menufilter.end() &&
            (entry.empty() || std::tolower((unsigned char) entry[0]) != fit->second)) continue;
        cnt++;
    }
    return cnt;
}

int Program::handle_menu(Menu* menu, float xshift, float yshift) {
    // The shared option-picker popup (mainprogram->optionmenu) is reused by every
    // FF_TYPE_OPTION param in the app - widen it only when it's currently showing one of the
    // videogen room's LoRA dropdowns (their "[online] <repo>" entries run long), and restore
    // it automatically on any exit path via RAII so it isn't left widened for every other
    // option param that reuses the same Menu object afterward.
    float savedMenuWidth = menu->width;
    // param / button menus of an empty loopstation line carry the long beatmatching entry: widen them meanwhile
    bool beatMenu = menu != mainprogram->lpstmenu && !menu->entries.empty() && menu->entries.back() == "Beatmatch (1 bar = 4 beats)";
    if (beatMenu) {
        menu->width = std::max(menu->width, 0.2f);
    }

    struct MenuWidthRestorer {
        Menu* menu; float saved; bool active;
        ~MenuWidthRestorer() { if (active) menu->width = saved; }
    } menuWidthRestorer{menu, savedMenuWidth};

    // Stretching to the widest item is temporary for this call: the menu is back at its normal width afterwards
    // (the shared option menu holds different entries every time).
    struct MenuStretchRestorer {
        Menu* menu; float width; float boxw; bool active;
        ~MenuStretchRestorer() {
            if (active) {
                menu->width = width;
                menu->box->vtxcoords->w = boxw;
                menu->box->upvtxtoscr();
            }
        }
    } menuStretchRestorer{menu, menu->width, menu->box ? menu->box->vtxcoords->w : 0.0f, false};

    if (menu->state == 2) {
        mainprogram->frontbatch = true;
        menu->box->upvtxtoscr();
        {
            float needed = menu_needed_width(menu);
            if (needed > menu->width) {
                menu->width = needed;
                menu->box->vtxcoords->w = needed * 1.5f;
                menu->box->upvtxtoscr();
                menuStretchRestorer.active = true;
            }
        }
        if (std::find(mainprogram->actmenulist.begin(), mainprogram->actmenulist.end(), menu) ==
            mainprogram->actmenulist.end()) {
            mainprogram->actmenulist.clear();
        }
        // Typing filters the entries of the latest menu (the one without an open submenu): only the entries that start
        // with the typed character (case insensitive) are shown, backspace shows them all again.  The event loop
        // (start.cpp) supplies the key in menukey and keeps other key functions from reacting while a menu is displayed.
        mainprogram->menusseen.insert(menu);
        if (menu->currsub < 0 && mainprogram->menukey != 0) {
            if (mainprogram->menukey < 0) {
                mainprogram->menufilter.erase(menu);
            }
            else {
                bool anymatch = false;
                for (const std::string &entry : menu->entries) {
                    if (entry.find("submenu") != 0 && !entry.empty() &&
                        std::tolower((unsigned char) entry[0]) == mainprogram->menukey) {
                        anymatch = true;
                        break;
                    }
                }
                if (anymatch) mainprogram->menufilter[menu] = mainprogram->menukey;  // (a character that nothing starts with is ignored)
            }
            mainprogram->menukey = 0;
        }
        // which entries are displayed; a "submenu" entry goes with the entry that follows it
        std::vector<char> shown(menu->entries.size(), 1);
        {
            auto fit = mainprogram->menufilter.find(menu);
            if (fit != mainprogram->menufilter.end()) {
                for (size_t k = 0; k < menu->entries.size(); k++) {
                    const std::string &entry = menu->entries[k];
                    if (entry.find("submenu") == 0) continue;
                    shown[k] = (!entry.empty() && std::tolower((unsigned char) entry[0]) == fit->second);
                }
                for (size_t k = 0; k < menu->entries.size(); k++) {
                    if (menu->entries[k].find("submenu") != 0) continue;
                    size_t j = k + 1;
                    while (j < menu->entries.size() && menu->entries[j].find("submenu") == 0) j++;
                    shown[k] = (j < menu->entries.size()) ? shown[j] : 0;
                }
            }
            // a submenu that is open from an entry that is filtered away closes
            if (menu->currsub >= 0 && menu->currsub < (int) shown.size() && !shown[menu->currsub]) {
                menu->currsub = -1;
            }
        }
        int size = menu_filtered_count(menu);
        if (size > 24) {
            menu->menuy = mainprogram->yvtxtoscr(mainprogram->layh / 2.0f) - mainprogram->yvtxtoscr(yshift);
        }
        float vmx, vmy;
        if (binsmain->inbinwin) {
            if (menu->menuy + mainprogram->yvtxtoscr(yshift) > binsmain->globh - size * mainprogram->yvtxtoscr(0.075f))
                menu->menuy = binsmain->globh - size * mainprogram->yvtxtoscr(0.075f) + mainprogram->yvtxtoscr(yshift);
            if (size > 24) {
                menu->menuy = mainprogram->yvtxtoscr(mainprogram->layh / 2.0f) - mainprogram->yvtxtoscr(yshift);
            }
            if (submenuDepth == 0) {
                // (a top level menu: all its columns have to fit on the screen)
                float menuScreenWidth = mainprogram->xvtxtoscr(menu->width * 1.5f) * std::max(1, (size + 23) / 24);
                if (menu->menux + menuScreenWidth > binsmain->globw)
                    menu->menux = std::max(0.0f, binsmain->globw - menuScreenWidth);
            }
            else if (size <= 24) {
                float menuScreenWidth = mainprogram->xvtxtoscr(menu->width * 1.5f);
                if (menu->menux + menuScreenWidth > binsmain->globw)
                    menu->menux = binsmain->globw - menuScreenWidth;
            }
            vmx = (float) menu->menux * 2.0 / binsmain->globw;
            vmy = (float) menu->menuy * 2.0 / binsmain->globh;
        } else {
            if (menu->menuy + mainprogram->yvtxtoscr(yshift) > glob->h - size * mainprogram->yvtxtoscr(0.075f))
                menu->menuy = glob->h - size * mainprogram->yvtxtoscr(0.075f) + mainprogram->yvtxtoscr(yshift);
            if (size > 24) {
                menu->menuy = mainprogram->yvtxtoscr(mainprogram->layh / 2.0f) - mainprogram->yvtxtoscr(yshift);
            }
            if (submenuDepth == 0) {
                // (a top level menu: all its columns have to fit on the screen)
                float menuScreenWidth = mainprogram->xvtxtoscr(menu->width * 1.5f) * std::max(1, (size + 23) / 24);
                if (menu->menux + menuScreenWidth > glob->w)
                    menu->menux = std::max(0.0f, glob->w - menuScreenWidth);
            }
            else if (size <= 24) {
                float menuScreenWidth = mainprogram->xvtxtoscr(menu->width * 1.5f);
                if (menu->menux + menuScreenWidth > glob->w)
                    menu->menux = glob->w - menuScreenWidth;
            }
            vmx = (float) menu->menux * 2.0 / glob->w;
            vmy = (float) menu->menuy * 2.0 / glob->h;
        }
        float lc[] = {0.0, 0.0, 0.0, 1.0};
        float ac1[] = {0.3, 0.3, 0.3, 1.0};
        float ac2[] = {0.5, 0.5, 1.0, 1.0};
        int numsubs = 0;
        int notsubk = 0;
        std::vector<std::string> entries = menu->entries;

        // Calculate column scrolling for wide menus
        int itemsPerColumn = 24;
        int totalColumns = (size + itemsPerColumn - 1) / itemsPerColumn;
        float columnWidth = menu->width * 1.5f;
        float screenWidth = binsmain->inbinwin ? binsmain->globw : glob->w;
        int maxVisibleColumns = (int)(screenWidth / mainprogram->xvtxtoscr(columnWidth));

        // Static scroll offset to persist between frames
        static int columnScrollOffset = 0;
        static Menu* lastScrolledMenu = nullptr;

        // Reset scroll when menu changes
        if (lastScrolledMenu != menu) {
            columnScrollOffset = 0;
            lastScrolledMenu = menu;
        }

        // Handle mousewheel scrolling for split submenus FIRST (before main menu consumes it)
        if (menu->splitNeedsScrolling && mainprogram->mousewheel != 0) {
            float colWidth = menu->width * 1.5f;
            // Subtract xvtxtoscr(0) to get relative offset (consistent with visibility section)
            float colScreenWidth = mainprogram->xvtxtoscr(colWidth);

            // Count total columns
            int submenuEntryCount = menu_filtered_count(menu);
            int submenuTotalColumns = (submenuEntryCount + itemsPerColumn - 1) / itemsPerColumn;
            int leftColumns = menu->splitColumnsOnLeft;
            int rightColumns = submenuTotalColumns - leftColumns;

            // Calculate available slots for each block (consistent with visibility section)
            float parentMenuScreenLeft = menu->menux + mainprogram->xvtxtoscr(xshift);
            float parentMenuScreenRight = parentMenuScreenLeft + mainprogram->xvtxtoscr(menu->splitGapWidth);
            int maxLeftSlots = std::max(0, (int)(parentMenuScreenLeft / colScreenWidth));
            int maxRightSlots = std::max(0, (int)((screenWidth - parentMenuScreenRight) / colScreenWidth));

            // Scroll limits based on new formula:
            // Left block: scrolledPos = posFromRight + scroll
            // Right block: scrolledPos = posFromLeft - scroll
            // Negative scroll shows leftmost content, positive scroll shows rightmost content
            int minScroll = std::min(0, maxLeftSlots - leftColumns);  // to see column 0 in left block
            int maxScroll = std::max(0, rightColumns - maxRightSlots);  // to see last column in right block

            if (mainprogram->mousewheel > 0) {
                // Scroll up = show more left content = decrease scroll offset
                menu->splitScrollOffset = std::max(minScroll, menu->splitScrollOffset - 1);
            } else {
                // Scroll down = show more right content = increase scroll offset
                menu->splitScrollOffset = std::min(maxScroll, menu->splitScrollOffset + 1);
            }

            mainprogram->mousewheel = 0;
        }

        // Handle mousewheel scrolling for main menu (only if submenu didn't consume it)
        if (totalColumns > maxVisibleColumns && mainprogram->mousewheel != 0) {
            if (mainprogram->mousewheel > 0) {
                columnScrollOffset = std::max(0, columnScrollOffset - 1);
            } else {
                columnScrollOffset = std::min(totalColumns - maxVisibleColumns, columnScrollOffset + 1);
            }
            mainprogram->mousewheel = 0;
        }

        int visk = 0;  // the position of the displayed entries (notsubk counts all of them, it is what is returned)
        for (int k = 0; k < entries.size(); k++) {
            float xoff = 0.0f;

            if (!shown[k]) {
                // filtered away
                if (menu->entries[k].find("submenu") != 0) notsubk++;
                else numsubs++;
                continue;
            }

            // Fixed column logic with scroll offset
            int column = visk / itemsPerColumn;
            int row = visk % itemsPerColumn;

            int displayColumn;
            bool skipColumn = false;

            // Handle scrolling for split submenus differently
            if (menu->splitNeedsScrolling) {
                // For split submenus, scroll each block within its available space
                // Left block: columns 0 to splitColumnsOnLeft-1, fills space left of parent menu
                // Right block: columns splitColumnsOnLeft to end, fills space right of parent menu
                float colWidth = menu->width * 1.5f;

                // Calculate available space for each block
                float colScreenWidth = mainprogram->xvtxtoscr(colWidth);
                float parentMenuScreenLeft = menu->menux + mainprogram->xvtxtoscr(xshift);
                float parentMenuScreenRight = parentMenuScreenLeft + mainprogram->xvtxtoscr(menu->splitGapWidth);
                // Use ceiling to include columns that mostly fit (avoids empty gaps)
                int maxLeftSlots = std::max(0, (int)(parentMenuScreenLeft / colScreenWidth));
                int maxRightSlots = std::max(0, (int)((screenWidth - parentMenuScreenRight) / colScreenWidth));

                if (column - menu->splitScrollOffset < menu->splitColumnsOnLeft) {
                    // Left block - scrolls within left space
                    // posFromRight: 0 = rightmost (next to parent), higher = further left
                    int posFromRight = menu->splitColumnsOnLeft - 1 - column;
                    // Scroll shifts which columns are visible
                    int scrolledPos = posFromRight + menu->splitScrollOffset;

                    // Skip if position is outside left block's available slots
                    if (scrolledPos < 0 || scrolledPos >= maxLeftSlots) {
                        skipColumn = true;
                    }
                    displayColumn = scrolledPos;
                } else {
                    // Right block - scrolls within right space
                    // posFromLeft: 0 = leftmost (next to parent), higher = further right
                    int posFromLeft = column - menu->splitColumnsOnLeft;
                    // Scroll shifts which columns are visible
                    int scrolledPos = posFromLeft - menu->splitScrollOffset;

                    // Skip if position is outside right block's available slots
                    if (scrolledPos < 0 || scrolledPos >= maxRightSlots) {
                        skipColumn = true;
                    }
                    displayColumn = scrolledPos;
                }
            } else {
                // Regular scrolling for non-split menus
                displayColumn = column - columnScrollOffset;

                // Skip items that are scrolled out of view
                if (displayColumn < 0 || displayColumn >= maxVisibleColumns) {
                    skipColumn = true;
                }
            }

            if (skipColumn) {
                std::size_t sub = menu->entries[k].find("submenu");
                if (sub != 0) {
                    notsubk++;
                    visk++;
                } else {
                    numsubs++;
                }
                continue;
            }

            // Position columns based on menu type
            if (menu->splitNeedsScrolling && menu->splitColumnsOnLeft >= 0) {
                // Split submenu: position based on displayColumn (scrolled slot position)
                // displayColumn is the slot position after scrolling
                float colWidth = menu->width * 1.5f;
                if (column - menu->splitScrollOffset < menu->splitColumnsOnLeft) {
                    // Left block: position from parent menu left edge going left
                    // displayColumn 0 = next to parent menu, higher = further left
                    xoff = xshift - (displayColumn + 1) * colWidth;
                } else {
                    // Right block: position from parent menu right edge going right
                    // displayColumn 0 = next to parent menu, higher = further right
                    xoff = xshift + menu->splitGapWidth + displayColumn * colWidth;
                }
            } else {
                // Regular menu or non-scrolling split: position left to right
                xoff = menu->width * displayColumn * 1.5f + xshift;

                // Handle split positioning for wide submenus (non-scrolling case)
                if (menu->splitColumnsOnLeft >= 0 && column >= menu->splitColumnsOnLeft) {
                    xoff += menu->splitGapWidth;
                }
            }

            std::size_t sub = menu->entries[k].find("submenu");
            if (sub != 0) {
                notsubk++;
                visk++;
                int boxw, boxh;
                if (binsmain->inbinwin) {
                    // trick
                    boxw = menu->box->scrcoords->w * glob->w / binsmain->globw;
                    boxh = menu->box->scrcoords->h * glob->h / binsmain->globh;
                }
                else {
                    boxw = menu->box->scrcoords->w;
                    boxh = menu->box->scrcoords->h;
                }
                if (menu->box->scrcoords->x1 + menu->menux + mainprogram->xvtxtoscr(xoff) < mainprogram->mx && mainprogram->mx < menu->box->scrcoords->x1 + boxw + menu->menux + mainprogram->xvtxtoscr(xoff) && menu->box->scrcoords->y1 - boxh + menu->menuy + row * mainprogram->yvtxtoscr(0.075f) - mainprogram->yvtxtoscr(yshift) < mainprogram->my && mainprogram->my < menu->box->scrcoords->y1 + menu->menuy + row * mainprogram->yvtxtoscr(0.075f) - mainprogram->yvtxtoscr(yshift)) {
                    draw_box(lc, ac2, menu->box->vtxcoords->x1 + vmx + xoff, menu->box->vtxcoords->y1 - row * 0.075f - vmy + yshift, menu->width * 1.5f, 0.075f, -1);
                    if (mainprogram->leftmousedown) mainprogram->leftmousedown = false;
                    if (mainprogram->lmover) {
                        for (int i = 0; i < mainprogram->menulist.size(); i++) {
                            mainprogram->menulist[i]->state = 0;
                            mainprogram->menulist[i]->currsub = -1;  // Reset all submenu states
                            mainprogram->menulist[i]->splitColumnsOnLeft = -1;  // Reset split positioning
                            mainprogram->menulist[i]->splitScrollOffset = 0;  // Reset scroll
                            mainprogram->menulist[i]->splitNeedsScrolling = false;  // Reset scrolling flag
                        }
                        mainprogram->menuchosen = true;
                        mainprogram->prevmenuchoices.clear();  // Clear submenu tracking
                        menu->currsub = -1;
                        mainprogram->frontbatch = false;
                        mainprogram->lmover = false;
                        mainprogram->leftmouse = false;
                    	mainprogram->nodouble = true;
                        mainprogram->recundo = false;
                        mainprogram->inbox = true;
                        return notsubk - 1;
                    }
                }
                else {
                    draw_box(lc, ac1, menu->box->vtxcoords->x1 + vmx + xoff, menu->box->vtxcoords->y1 - row * 0.075f - vmy + yshift, menu->width * 1.5f, 0.075f, -1);
                }
                render_text(menu->entries[k], white, menu->box->vtxcoords->x1 + vmx + 0.0117f + xoff, menu->box->vtxcoords->y1 - row * 0.075f - vmy + yshift + 0.0225f, 0.00045f, 0.00075f);
            }
            else {
                numsubs++;
                if (menu->currsub == k || (menu->box->scrcoords->x1 + menu->menux + mainprogram->xvtxtoscr(xoff) < mainprogram->mx && mainprogram->mx < menu->box->scrcoords->x1 + menu->box->scrcoords->w + menu->menux + mainprogram->xvtxtoscr(xoff) && menu->box->scrcoords->y1 - menu->box->scrcoords->h + menu->menuy + row * mainprogram->yvtxtoscr(0.075f) - mainprogram->yvtxtoscr(yshift) < mainprogram->my && mainprogram->my < menu->box->scrcoords->y1 + menu->menuy + row * mainprogram->yvtxtoscr(0.075f) - mainprogram->yvtxtoscr(yshift))) {
                    if (menu->currsub == k || mainprogram->lmover) {
                        if (menu->currsub != k)
                        {
	                        mainprogram->lmover = false;
                        	mainprogram->nodouble = true;
                        }
                        std::string name = menu->entries[k].substr(8, std::string::npos);
                        for (int i = 0; i < mainprogram->menulist.size(); i++) {
                            if (mainprogram->menulist[i]->name == name) {
                                menu->currsub = k;
                                mainprogram->menulist[i]->state = 2;
                                mainprogram->actmenulist.push_back(menu);
                                mainprogram->actmenulist.push_back(mainprogram->menulist[i]);

                                // Calculate submenu dimensions
                                // Count non-submenu entries in the submenu
                                int submenuEntryCount = menu_filtered_count(mainprogram->menulist[i]);

                                // Calculate number of columns the submenu needs
                                int submenuColumns = (submenuEntryCount + itemsPerColumn - 1) / itemsPerColumn;
                                if (submenuColumns == 0) submenuColumns = 1;  // At least 1 column

                                // Fixed submenu positioning logic
                                float xs;
                                float columnWidth = mainprogram->xvtxtoscr(menu->width * 1.5f);

                                // Calculate main menu dimensions
                                int mainMenuColumns = (size + itemsPerColumn - 1) / itemsPerColumn;

                                // (the columns of the top level menu that are shown: the submenu goes left and/or right of this
                                // whole block)
                                int shownColumns = std::max(1, std::min(mainMenuColumns, maxVisibleColumns));
                                float menuRightEdge = menu->menux + shownColumns * columnWidth;
                                float submenuWidth = submenuColumns * columnWidth;

                                // Check if submenu would go off the right edge of the screen
                                if (menuRightEdge + submenuWidth > screenWidth) {
                                    // Try placing submenu to the left
                                    float submenuLeftEdge = menu->menux + mainprogram->xvtxtoscr(xshift - submenuColumns * menu->width * 1.5f);

                                    // Check if submenu would go off the left edge
                                    if (submenuLeftEdge < 0) {
                                        // Submenu too wide - need to split around main menu
                                        // Calculate available space on left and right
                                        float colScreenWidth = mainprogram->xvtxtoscr(menu->width * 1.5f);
                                        float parentMenuScreenLeft = menu->menux + mainprogram->xvtxtoscr(xshift);
                                        float mainMenuWidth = mainMenuColumns * colScreenWidth;
                                        float parentMenuScreenRight = parentMenuScreenLeft + mainMenuWidth;
                                        float availableLeftSpace = parentMenuScreenLeft;
                                        float availableRightSpace = screenWidth - parentMenuScreenRight;

                                        // Use ceiling to include columns that mostly fit
                                        int maxColumnsOnLeft = std::max(0, (int)(availableLeftSpace / colScreenWidth));
                                        int maxColumnsOnRight = std::max(0, (int)(availableRightSpace / colScreenWidth));
                                        int totalVisibleColumns = maxColumnsOnLeft + maxColumnsOnRight;

                                        // Check if submenu needs scrolling even when split
                                        if (submenuColumns > totalVisibleColumns) {
                                            // Enable scrolling mode - anchor to parent menu edges
                                            // Only reset scroll offset when first entering scrolling mode
                                            if (!mainprogram->menulist[i]->splitNeedsScrolling) {
                                                mainprogram->menulist[i]->splitScrollOffset = 0;
                                            }
                                            mainprogram->menulist[i]->splitNeedsScrolling = true;
                                            mainprogram->menulist[i]->splitGapWidth = mainMenuColumns * menu->width * 1.5f;

                                            // Split point: how many columns on the left of parent menu
                                            mainprogram->menulist[i]->splitColumnsOnLeft = maxColumnsOnLeft;

                                            // Keep same coordinate system as parent menu
                                            xs = xshift;
                                            mainprogram->menulist[i]->menux = menu->menux;
                                        } else {
                                            // Submenu fits when split - no scrolling needed
                                            mainprogram->menulist[i]->splitNeedsScrolling = false;
                                            int columnsOnLeft = std::min(maxColumnsOnLeft, submenuColumns);

                                            mainprogram->menulist[i]->splitColumnsOnLeft = columnsOnLeft;
                                            mainprogram->menulist[i]->splitGapWidth = mainMenuColumns * menu->width * 1.5f;

                                            xs = xshift - columnsOnLeft * menu->width * 1.5f;
                                            mainprogram->menulist[i]->menux = menu->menux;
                                        }
                                    } else {
                                        // Submenu fits entirely on the left
                                        mainprogram->menulist[i]->splitColumnsOnLeft = -1;  // No split
                                        mainprogram->menulist[i]->splitNeedsScrolling = false;
                                        xs = xshift - submenuColumns * menu->width * 1.5f;
                                        mainprogram->menulist[i]->menux = menu->menux;
                                    }
                                }
                                else {
                                    // Submenu fits on the right (of the whole block of columns)
                                    mainprogram->menulist[i]->splitColumnsOnLeft = -1;  // No split
                                    mainprogram->menulist[i]->splitNeedsScrolling = false;
                                    xs = xshift + shownColumns * menu->width * 1.5f;
                                    mainprogram->menulist[i]->menux = menu->menux;
                                }

                                // start submenu
                                mainprogram->menulist[i]->menuy = menu->box->scrcoords->y1 - menu->box->scrcoords->h + menu->menuy + row * mainprogram->yvtxtoscr(0.075f) - mainprogram->yvtxtoscr(yshift);
                                submenuDepth++;
                                int ret = mainprogram->handle_menu(mainprogram->menulist[i], xs, yshift);
                                submenuDepth--;
                                this->prevmenuchoices.push_back(notsubk);
                                if (mainprogram->menuchosen) {
                                    // Reset all menu states when selection is made
                                    for (int j = 0; j < mainprogram->menulist.size(); j++) {
                                        mainprogram->menulist[j]->state = 0;
                                        mainprogram->menulist[j]->currsub = -1;  // Reset all submenu states
                                        mainprogram->menulist[j]->splitColumnsOnLeft = -1;  // Reset split positioning
                                        mainprogram->menulist[j]->splitScrollOffset = 0;  // Reset scroll
                                        mainprogram->menulist[j]->splitNeedsScrolling = false;  // Reset scrolling flag
                                    }
                                    mainprogram->prevmenuchoices.clear();  // Clear submenu tracking
                                    mainprogram->menuresults.insert(mainprogram->menuresults.begin(), ret);
                                    menu->currsub = -1;
                                    mainprogram->frontbatch = false;
                                    mainprogram->recundo = false;
                                    mainprogram->inbox = true;
			                        mainprogram->lmover = false;
			                        mainprogram->leftmouse = false;
                                    return notsubk;
                                }
                                else mainprogram->frontbatch = true;
                                mainprogram->menulist[i]->state = 0;
                                break;
                            }
                        }
                    }
                }
            }
        }

    	for (int i = 0; i < mainprogram->menulist.size(); i++) {
            if (std::find(mainprogram->actmenulist.begin(), mainprogram->actmenulist.end(), menu) == mainprogram->actmenulist.end()) {
                if (mainprogram->menulist[i] != menu) {
                    if (mainprogram->menulist[i] == mainprogram->filemenu) {
                        if (mainprogram->filemenu->state >= 2 && (mainprogram->editmenu->state >= 2 || mainprogram->roommenu->state >= 2 || mainprogram->helpmenu->state >= 2)) {
                            continue;
                        }
                    }
                    else if (mainprogram->menulist[i] == mainprogram->editmenu) {
                        if (mainprogram->editmenu->state >= 2 && (mainprogram->filemenu->state >= 2 || mainprogram->roommenu->state >= 2 || mainprogram->helpmenu->state >= 2)) {
                            continue;
                        }
                    }
                    else if (mainprogram->menulist[i] == mainprogram->roommenu) {
                        if (mainprogram->roommenu->state >= 2 && (mainprogram->filemenu->state >= 2 || mainprogram->editmenu->state >= 2 || mainprogram->helpmenu->state >= 2)) {
                            continue;
                        }
                    }
                    else if (mainprogram->menulist[i] == mainprogram->helpmenu) {
                        if (mainprogram->helpmenu->state >= 2 && (mainprogram->filemenu->state >= 2 || mainprogram->editmenu->state >= 2 || mainprogram->roommenu->state >= 2)) {
                            continue;
                        }
                    }
                    mainprogram->menulist[i]->state = 0;
                    mainprogram->menulist[i]->currsub = -1;  // Reset submenu state for inactive menus
                    mainprogram->menulist[i]->splitColumnsOnLeft = -1;  // Reset split positioning
                    mainprogram->menulist[i]->splitScrollOffset = 0;  // Reset scroll
                    mainprogram->menulist[i]->splitNeedsScrolling = false;  // Reset scrolling flag
                }
            }
        }
        mainprogram->frontbatch = false;
    }
    return -1;
}

void Program::handle_mixenginemenu() {
	int k = -1;
	// Do mainprogram->mixenginemenu
	k = mainprogram->handle_menu(mainprogram->mixenginemenu);
	if (k == 0) {
        if (mainmix->mousenode && mainprogram->menuresults.size()) {
            if (mainprogram->menuresults[0] > 22) {
                BlendNode *bnode = (BlendNode *) mainmix->mousenode;
                if (mainprogram->menuresults[0] < mainprogram->ffglmixernames.size() + 23) {
                    bnode->set_ffglmixer(mainprogram->menuresults[0] - 23);
                } else if (mainprogram->menuresults[0] >= mainprogram->ffglmixernames.size() + 23) {
                    int isfpos = mainprogram->menuresults[0] - mainprogram->ffglmixernames.size() - 23;
                    if (isfpos < mainprogram->isfmixmodemixernrs.size()) {
                        bnode->set_isfmixer(mainprogram->isfmixmodemixernrs[isfpos]);
                    }
                }
            } else if (mainmix->mousenode->type == BLEND) {
                BlendNode *bnode = (BlendNode *) mainmix->mousenode;
                bnode->set_native_blendtype((BLEND_TYPE) (mainprogram->menuresults[0] + 1));
            }
        }
        mainmix->mousenode = nullptr;
    }
	else if (k == 1) {
		if (mainmix->mousenode) {
			if (mainmix->mousenode->type == BLEND) {
				if (mainprogram->menuresults.size()) {
					if (mainprogram->menuresults[0] == 0) {
						((BlendNode*)mainmix->mousenode)->set_native_blendtype(MIXING);
					}
					else {
						if (mainprogram->menuresults.size() == 2) {
                            ((BlendNode *) mainmix->mousenode)->set_native_blendtype(WIPE);
                            ((BlendNode *) mainmix->mousenode)->wipetype = mainprogram->menuresults[0] - 1;
                            ((BlendNode *) mainmix->mousenode)->wipedir = mainprogram->menuresults[1];
                        }
						else if (mainprogram->menuresults.size() == 1 && mainprogram->menuresults[0] >= mainprogram->mixwipebase) {
							// ISF PROGRESS mixer as layer wipe, driven by the layer's Factor slider
							int isfwipe = mainprogram->menuresults[0] - mainprogram->mixwipebase;
							if (isfwipe < mainprogram->isfwipemixernrs.size()) {
								((BlendNode *) mainmix->mousenode)->set_isfmixer(mainprogram->isfwipemixernrs[isfwipe]);
							}
						}
					}
				}
			}
			mainmix->mousenode = nullptr;
		}
	}
	if (mainprogram->menuchosen) {
		mainprogram->menuchosen = false;
		mainprogram->menuactivation = 0;
		mainprogram->menuresults.clear();
        mainprogram->recundo = true;
	}
}

void Program::handle_globeffectmenu() {
	int k = -1;
	// Draw and handle mainprogram->globeffectmenu
    if (this->globeffectmenu->state == 2) {
        this->ineffmenu = true;
    }
	k = this->handle_menu(this->globeffectmenu);
	if (k > -1 && (this->menuresults.empty() || !mainmix->mouselayer ||
	               (k == 0 && (this->menuresults[0] < 0 || this->menuresults[0] >= (int) this->abeffects.size())))) {
		// the submenu's own header (EFFECT / the plugin list name) was clicked: no entry was chosen, so there is
		// nothing to add or replace (menuresults is empty)
		k = -1;
	}
	if (k > -1) {
        if (k == 0) {
            std::vector<Effect *> &evec = mainmix->mouselayer->choose_effects();
            int ffglnr = -1;
            int isfnr = -1;
            if (mainmix->insert) {
                if (this->abeffects[this->menuresults[0]] >= 1000 && this->abeffects[this->menuresults[0]] < 2000) {
                    ffglnr = this->abeffects[this->menuresults[0]] - 1000;
                }
                if (this->abeffects[this->menuresults[0]] >= 2000 && this->abeffects[this->menuresults[0]] < 3000) {
                    isfnr = this->abeffects[this->menuresults[0]] - 2000;
                }
                mainmix->mouselayer->add_effect((EFFECT_TYPE) this->abeffects[this->menuresults[0]], mainmix->mouseeffect,
                                                mainprogram->effcat[mainmix->mouselayer->deck]->value, ffglnr, isfnr,
                                                -1);
            } else {
                if (this->abeffects[this->menuresults[0]] >= 1000 && this->abeffects[this->menuresults[0]] < 2000) {
                    ffglnr = this->abeffects[this->menuresults[0]] - 1000;
                }
                if (this->abeffects[this->menuresults[0]] >= 2000 && this->abeffects[this->menuresults[0]] < 3000) {
                    isfnr = this->abeffects[this->menuresults[0]] - 2000;
                }
                mainmix->mouselayer->replace_effect((EFFECT_TYPE) this->abeffects[this->menuresults[0]], mainmix->mouseeffect, ffglnr,
                                                    isfnr, -1);
            }
            mainmix->mouselayer = nullptr;
            mainmix->mouseeffect = -1;
        }
        else if (k == 1) {
            std::vector<Effect*>& evec = mainmix->mouselayer->choose_effects();
            if (mainmix->insert) {
                mainmix->mouselayer->add_effect((EFFECT_TYPE)(3000 + this->menuresults[0] - 1), mainmix->mouseeffect, mainprogram->effcat[mainmix->mouselayer->deck]->value, -1, -1, this->menuresults[0] - 1);
            }
            else {
                mainmix->mouselayer->replace_effect((EFFECT_TYPE)(3000 + this->menuresults[0] - 1), mainmix->mouseeffect, -1, -1, this->menuresults[0] - 1);
            }
            mainmix->mouselayer = nullptr;
            mainmix->mouseeffect = -1;
        }
	}
	if (this->menuchosen) {
        this->menuchosen = false;
        this->menuactivation = 0;
        this->menuresults.clear();
        this->recundo = true;
	}
 }

void Program::handle_layerdragmenu() {
	int k = -1;
	// Draw and handle mainprogram->layerdragmenu
	Layer* dlay = mainmix->moving;
	if (this->layerdragmenu->state == 2 && dlay &&
		(dlay->isfsourcenr != -1 || dlay->ffglsourcenr != -1 || dlay->compsourcenr != -1 ||
		 dlay->type == ELEM_NDI || dlay->type == ELEM_LIVE)) {
		// generated sources (ISF, FFGL, compute) and NDI/LIVE inputs have no video/image file: always take the LAYER file
		this->layerdragmenu->state = 0;
		this->menuchosen = true;
		k = 0;
	}
	else {
		k = this->handle_menu(this->layerdragmenu);
	}
	if (k > -1) {
        if (k == 0) {
        	if (mainprogram->layerdragshelfelem)
        	{
        		mainprogram->layerdragshelfelem->path = mainprogram->dragbinel->path;
        		mainprogram->layerdragshelfelem->name = mainprogram->dragbinel->name;
        		if (mainprogram->dragbinel->name == "") {
        			mainprogram->layerdragshelfelem->name = remove_extension(basename(mainprogram->layerdragshelfelem->path));
        		}
        		mainprogram->layerdragshelfelem->type = mainprogram->dragbinel->type;
        		mainprogram->add_to_texpool(mainprogram->layerdragshelfelem->tex);
        		mainprogram->layerdragshelfelem->tex = copy_tex(mainprogram->dragbinel->tex);
        		// the original texture was parked in oldtex by Shelf::handle() while the menu was up
        		mainprogram->add_to_texpool(mainprogram->layerdragshelfelem->oldtex);
        		mainprogram->layerdragshelfelem->oldtex = (GLuint)-1;
				mainprogram->layerdragshelfelem->stack_states.clear();
        		if (mainprogram->layerdragshelf) {
        			// copy .layer file to persistent shelf dir so path survives temp cleanup on restart
        			std::string newpath = find_unused_filename("shelf_" + basename(mainprogram->layerdragshelfelem->path),
        				mainprogram->project->shelfdir + mainprogram->layerdragshelf->basepath + "/",
        				".layer");
        			copy_file(mainprogram->layerdragshelfelem->path, newpath);
        			mainprogram->layerdragshelfelem->path = newpath;
        			mainprogram->layerdragshelf->prevnum = -1;
        			mainprogram->layerdragshelf = nullptr;
        		}
        		mainprogram->layerdragshelfelem->jpegpath = find_unused_filename(basename(mainprogram->layerdragshelfelem->path), mainprogram->temppath, ".jpg");
        		save_thumb(mainprogram->layerdragshelfelem->jpegpath, mainprogram->layerdragshelfelem->tex);
        		mainprogram->layerdragshelfelem = nullptr;
        	}
        	else
        	{
        		binsmain->menubinel->type = mainprogram->dragbinel->type;
        		binsmain->menubinel->path = mainprogram->dragbinel->path;
        		binsmain->menubinel->name = mainprogram->dragbinel->name;
       			binsmain->menubinel->tex = copy_tex(mainprogram->dragbinel->tex);
        		std::string p1 = mainmix->moving->filename;
        		binsmain->menubinel->path = find_unused_filename(basename(p1),
															 mainprogram->project->binsdir + binsmain->currbin->name +
															 "/", ""
																  ".layer");
        		if (mainprogram->dragbinel->name == "") {
        			binsmain->menubinel->name = remove_extension(basename(binsmain->menubinel->path));
        		}
        		binsmain->menubinel->temp = true;
        		mainmix->save_layerfile(binsmain->menubinel->path, mainmix->moving, 1, 0);
        		binsmain->menubinel->absjpath = mainprogram->project->binsdir + binsmain->currbin->name + "/" + binsmain->menubinel->name + ".jpeg";
        		binsmain->menubinel->jpegpath = binsmain->menubinel->absjpath;
        		binsmain->menubinel->reljpath = safe_relative(binsmain->menubinel->absjpath, mainprogram->project->binsdir);
        		save_thumb(binsmain->menubinel->absjpath, binsmain->menubinel->tex);
        		binsmain->menubinel->full = true;
        		binsmain->menubinel = nullptr;
        	}
        	mainprogram->draglay->vidmoving = false;
        	mainmix->moving = nullptr;
        	enddrag();
        }
        else if (k == 1)
        {
	        if (mainprogram->layerdragshelfelem)
	        {
	        	mainmix->mouseshelf = mainprogram->layerdragshelf;
	        	mainmix->mouseshelfelem = mainprogram->layerdragshelfelem->pos;
		        {
	        		std::lock_guard<std::mutex> lock(mainprogram->pathmutex);
	        		mainprogram->paths = {mainmix->moving->filename};
	        		mainprogram->path = (char*)"ENTER";
	        		mainprogram->counting = 0;
		        }
	        	mainprogram->pathto = "OPENFILESSHELF";
	        	mainprogram->layerdragshelfelem = nullptr;
	        }
	        else
	        {
	        	binsmain->menuactbinel = binsmain->menubinel;
		        {
	        		std::lock_guard<std::mutex> lock(mainprogram->pathmutex);
	        		mainprogram->paths = {mainmix->moving->filename};
	        		mainprogram->path = (char*)"ENTER";
	        		mainprogram->counting = 0;
		        }
	        	mainprogram->pathto = "OPENFILESBIN";
	        	binsmain->menubinel = nullptr;
	        }
        	mainprogram->draglay->vidmoving = false;
        	mainmix->moving = nullptr;
        	enddrag();
        }
	}
	if (this->menuchosen) {
        this->menuchosen = false;
        this->menuactivation = 0;
        this->menuresults.clear();
        this->recundo = true;
	}
 }

static LoopStationElement* empty_lpst_line_of_target() {
    // the empty loopstation line whose rec / loop / play button, speed or position box was rightclicked:
    // its menu gets the beatmatching entry too (like the menu of the number box), so the beats of the line can be set
    // before anything is recorded (or a curve made); only pointers are compared, learnparam / learnbutton can be stale
    Button* but = mainmix->learnbutton;
    Param* par = mainmix->learnparam;
    if (!but && !par) return nullptr;
    for (LoopStationElement* e : loopstation->elements) {
        if (!e->eventlist.empty()) continue;
        if ((but && (but == e->recbut || but == e->loopbut || but == e->playbut)) ||
            (par && (par == e->speed || par == e->scritch))) {
            return e;
        }
    }
    return nullptr;
}

static const std::vector<std::string> lpstbeattail = {"submenu beatmenu", "Beatmatch (1 bar = 4 beats)"};

static void apply_lpst_beatmatch(LoopStationElement* e) {
    // the choice in the beatmatching submenu (same as in handle_lpstmenu())
    if (!e || !mainprogram->menuresults.size()) return;
    if (mainprogram->menuresults[0] == 0) {
        e->beats = 0;
        e->speed->value = e->buspeed;
    }
    else {
        e->beats = pow(2, mainprogram->menuresults[0] - 1) / 2.0f;
        e->buspeed = e->speed->value;
    }
}

static int prepare_param_curve_menu(Menu *menu, const std::vector<std::string> &base, std::vector<int> &opts,
                                    const std::vector<std::string> &tail = {}, bool withreset = true) {
    // builds the param / button menu: base entries, the curve entries that apply to the right-clicked Param or Button,
    // "Reset to default" last (Params only), then the tail entries
    // opts: 0 curve automation, 1 copy curve (only when it has a curve), 2 paste curve (only when a curve was copied)
    Param *par = mainmix->learnparam;
    Button *but = par ? nullptr : mainmix->learnbutton;
    opts.clear();
    // the controls of an empty loopstation line get no curve or FFT automation
    // (only pointers are compared, see below)
    bool emptyline = false;
    for (LoopStationElement *e : loopstation->elements) {
        if (!e->eventlist.empty()) continue;
        if ((par && (par == e->speed || par == e->scritch)) ||
            (but && (but == e->recbut || but == e->loopbut || but == e->playbut))) {
            emptyline = true;
            break;
        }
    }
    if (emptyline) {
        par = nullptr;
        but = nullptr;
    }
    if ((par && par != mainprogram->beatthres) || (!par && but && button_curvable(but))) {
        opts.push_back(0);
        if (target_has_curve(par, but)) opts.push_back(1);
        if (lpcurveclipvalid) opts.push_back(2);
    }
    // FFT automation (3): Params only, just before "Reset to default"
    // (par is not dereferenced here: this runs every frame and learnparam can be stale; open_fft() rejects colour Params)
    if (par && par != mainprogram->beatthres) opts.push_back(3);
    menu->entries = base;
    for (int opt : opts) {
        menu->entries.push_back(opt == 0 ? "Curve automation" : (opt == 1 ? "Copy curve" : (opt == 2 ? "Paste curve" : "FFT automation")));
    }
    if (withreset) menu->entries.push_back("Reset to default");
    for (const std::string &t : tail) menu->entries.push_back(t);
    return base.size();
}

static int resolve_param_curve_menu(int k, int nbase, const std::vector<int> &opts) {
    // executes a chosen curve entry (returns -1), otherwise returns the index the handler knows:
    // base entries unchanged, "Reset to default" as nbase
    if (k < nbase) return k;
    if (k < nbase + (int)opts.size()) {
        Param *par = mainmix->learnparam;
        Button *but = par ? nullptr : mainmix->learnbutton;
        if (par || but) {
            int opt = opts[k - nbase];
            if (opt == 0) lpcurveeditor()->open(par, but);
            else if (opt == 1) target_copy_curve(par, but);
            else if (opt == 2) target_paste_curve(par, but);
            else if (opt == 3 && par) lpcurveeditor()->open_fft(par);
        }
        return -1;
    }
    // "Reset to default" becomes nbase, entries after it follow on
    return nbase + (k - nbase - (int)opts.size());
}

void Program::handle_parammenu1() {
    // Draw and Program::handle mainprogram->parammenu1
    int k = -1;
    std::vector<int> curveopts;
    LoopStationElement* beatline = empty_lpst_line_of_target();
    int nbase = prepare_param_curve_menu(mainprogram->parammenu1, {"MIDI Learn"}, curveopts,
                                         beatline ? lpstbeattail : std::vector<std::string>());
    k = resolve_param_curve_menu(mainprogram->handle_menu(mainprogram->parammenu1), nbase, curveopts);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            mainmix->learnparam->value = mainmix->learnparam->deflt;
        }
        else if (k == 2 && beatline) {
            apply_lpst_beatmatch(beatline);
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu2() {
    int k = -1;
    // Draw and Program::handle mainprogram->parammenu2 (with automation removal)
    std::vector<int> curveopts;
    int nbase = prepare_param_curve_menu(mainprogram->parammenu2, {"MIDI Learn", "Remove automation"}, curveopts);
    k = resolve_param_curve_menu(mainprogram->handle_menu(mainprogram->parammenu2), nbase, curveopts);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            if (mainmix->learnparam) {
                LoopStationElement* elem = loopstation->parelemmap[mainmix->learnparam];
                elem->params.erase(mainmix->learnparam);
                if (mainmix->learnparam->effect) elem->layers.erase(mainmix->learnparam->effect->layer);
                for (int i = elem->eventlist.size() - 1; i >= 0; i--) {
                    if (std::get<1>(elem->eventlist[i]) == mainmix->learnparam) elem->eventlist.erase(elem->eventlist.begin() + i);
                }
                loopstation->parelemmap.erase(mainmix->learnparam);
                mainmix->learnparam->box->acolor[0] = 0.2f;
                mainmix->learnparam->box->acolor[1] = 0.2f;
                mainmix->learnparam->box->acolor[2] = 0.2f;
                mainmix->learnparam->box->acolor[3] = 1.0f;
            }
            else if (mainmix->learnbutton) {
                LoopStationElement* elem = loopstation->butelemmap[mainmix->learnbutton];
                elem->buttons.erase(mainmix->learnbutton);
                if (mainmix->learnbutton->layer) elem->layers.erase(mainmix->learnbutton->layer);
                for (int i = elem->eventlist.size() - 1; i >= 0; i--) {
                    if (std::get<2>(elem->eventlist[i]) == mainmix->learnbutton) elem->eventlist.erase(elem->eventlist.begin() + i);
                }
                loopstation->butelemmap.erase(mainmix->learnbutton);
                mainmix->learnbutton->box->acolor[0] = 0.2f;
                mainmix->learnbutton->box->acolor[1] = 0.2f;
                mainmix->learnbutton->box->acolor[2] = 0.2f;
                mainmix->learnbutton->box->acolor[3] = 1.0f;
            }
        }
        else if (k == 2) {
            if (mainmix->learnparam->type == FF_TYPE_TEXT || mainmix->learnparam->type == FF_TYPE_FILE) {
                mainmix->learnparam->valuestr = mainmix->learnparam->defltchar;
            }
            else {
                mainmix->learnparam->value = mainmix->learnparam->deflt;
            }
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu1b() {
    // Draw and Program::handle mainprogram->parammenu1b
    int k = -1;
    std::vector<int> curveopts;
    int nbase = prepare_param_curve_menu(mainprogram->parammenu1b, {"MIDI Learn"}, curveopts, {"Toggle lock"});
    k = resolve_param_curve_menu(mainprogram->handle_menu(mainprogram->parammenu1b), nbase, curveopts);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            if (mainmix->learnparam->type == FF_TYPE_TEXT || mainmix->learnparam->type == FF_TYPE_FILE) {
                mainmix->learnparam->valuestr = mainmix->learnparam->defltchar;
            }
            else {
                mainmix->learnparam->value = mainmix->learnparam->deflt;
            }
        }
        else if (k == 2) {
            mainmix->menulayer->lockspeed = !mainmix->menulayer->lockspeed;
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu2b() {
    int k = -1;
    // Draw and Program::handle mainprogram->parammenu2b (with automation removal)
    std::vector<int> curveopts;
    int nbase = prepare_param_curve_menu(mainprogram->parammenu2b, {"MIDI Learn", "Remove automation"}, curveopts, {"Toggle lock"});
    k = resolve_param_curve_menu(mainprogram->handle_menu(mainprogram->parammenu2b), nbase, curveopts);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            if (mainmix->learnparam) {
                LoopStationElement* elem = loopstation->parelemmap[mainmix->learnparam];
                elem->params.erase(mainmix->learnparam);
                if (mainmix->learnparam->effect) elem->layers.erase(mainmix->learnparam->effect->layer);
                for (int i = elem->eventlist.size() - 1; i >= 0; i--) {
                    if (std::get<1>(elem->eventlist[i]) == mainmix->learnparam) elem->eventlist.erase(elem->eventlist.begin() + i);
                }
                loopstation->parelemmap.erase(mainmix->learnparam);
                mainmix->learnparam->box->acolor[0] = 0.2f;
                mainmix->learnparam->box->acolor[1] = 0.2f;
                mainmix->learnparam->box->acolor[2] = 0.2f;
                mainmix->learnparam->box->acolor[3] = 1.0f;
            }
            else if (mainmix->learnbutton) {
                LoopStationElement* elem = loopstation->butelemmap[mainmix->learnbutton];
                elem->buttons.erase(mainmix->learnbutton);
                if (mainmix->learnbutton->layer) elem->layers.erase(mainmix->learnbutton->layer);
                for (int i = elem->eventlist.size() - 1; i >= 0; i--) {
                    if (std::get<2>(elem->eventlist[i]) == mainmix->learnbutton) elem->eventlist.erase(elem->eventlist.begin() + i);
                }
                loopstation->butelemmap.erase(mainmix->learnbutton);
                mainmix->learnbutton->box->acolor[0] = 0.2f;
                mainmix->learnbutton->box->acolor[1] = 0.2f;
                mainmix->learnbutton->box->acolor[2] = 0.2f;
                mainmix->learnbutton->box->acolor[3] = 1.0f;
            }
        }
        else if (k == 2) {
            if (mainmix->learnparam->type == FF_TYPE_TEXT || mainmix->learnparam->type == FF_TYPE_FILE) {
                mainmix->learnparam->valuestr = mainmix->learnparam->defltchar;
            }
            else {
                mainmix->learnparam->value = mainmix->learnparam->deflt;
            }
        }
        else if (k == 3) {
            mainmix->menulayer->lockspeed = !mainmix->menulayer->lockspeed;
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu3() {
    // Draw and Program::handle mainprogram->parammenu3
    int k = -1;
    std::vector<int> curveopts;
    LoopStationElement* beatline = empty_lpst_line_of_target();
    int nbase = prepare_param_curve_menu(mainprogram->parammenu3, {"MIDI Learn"}, curveopts,
                                         beatline ? lpstbeattail : std::vector<std::string>(), false);
    k = resolve_param_curve_menu(mainprogram->handle_menu(mainprogram->parammenu3), nbase, curveopts);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1 && beatline) {
            apply_lpst_beatmatch(beatline);
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu4() {
    int k = -1;
    // Draw and Program::handle mainprogram->parammenu4 (with automation removal)
    std::vector<int> curveopts;
    int nbase = prepare_param_curve_menu(mainprogram->parammenu4, {"MIDI Learn", "Remove automation"}, curveopts, {}, false);
    k = resolve_param_curve_menu(mainprogram->handle_menu(mainprogram->parammenu4), nbase, curveopts);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            mainmix->learnparam->deautomate();
            mainmix->learnbutton->deautomate();
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu5() {
    // Draw and Program::handle mainprogram->parammenu5
    int k = -1;
    k = mainprogram->handle_menu(mainprogram->parammenu5);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            // lock zoom and pan
            mainmix->menulayer->lockzoompan = !mainmix->menulayer->lockzoompan;
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_parammenu6() {
    // Draw and Program::handle mainprogram->parammenu6
    int k = -1;
    k = mainprogram->handle_menu(mainprogram->parammenu6);
    if (k > -1) {
        if (k == 0) {
            mainmix->learn = true;
        }
        else if (k == 1) {
            mainmix->learnparam->deautomate();
            mainmix->learnbutton->deautomate();
        }
        else if (k == 2) {
            // lock zoom and pan
            mainmix->menulayer->lockzoompan = !mainmix->menulayer->lockzoompan;
        }
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

extern void set_genmidi_recursive(Layer *lay, bool deck);	// mixer.cpp

void Program::handle_genmidimenu() {
	// popup for the layer/deck general MIDI preset buttons (see Mixer::open_genmidimenu)
	int k = mainprogram->handle_menu(mainprogram->genmidimenu);
	if (k > -1) {
		int val = (k == 4) ? 0 : k + 1;	// entries A-D = presets 1-4, "Off" = 0
		if (mainmix->genmidimenulay) {
			Layer *lay = mainmix->genmidimenulay;
			lay->genmidibut->value = val;
			lay->genmidibut->oldvalue = val;
			for (int i = 0; i < mainmix->currlays[!mainprogram->prevmodus].size(); i++) {
				mainmix->currlays[!mainprogram->prevmodus][i]->genmidibut->value = val;
				mainmix->currlays[!mainprogram->prevmodus][i]->set_clones();
			}
		}
		else {
			int deck = mainmix->genmidimenudeck;
			Button *but = mainmix->genmidi[deck];
			but->value = val;
			but->oldvalue = val;
			std::vector<Layer*>& lvec = choose_layers(deck);
			for (int j = 0; j < lvec.size(); j++) {
				lvec[j]->genmidibut->value = val;
				set_genmidi_recursive(lvec[j], deck);
			}
		}
		mainmix->genmidimenulay = nullptr;
	}
}

void Program::handle_loopmenu(int forcek) {
	int k = -1;
	// Draw and Program::handle mainprogram->loopmenu
	if (forcek > -1) k = forcek;
	else k = mainprogram->handle_menu(mainprogram->loopmenu);
	if (k > -1) {
		if (k == 0) {
		    // set start of playloop to frame position
			mainmix->mouselayer->startframe->value = mainmix->mouselayer->frame;
			if (mainmix->mouselayer->startframe->value > mainmix->mouselayer->endframe->value) {
				mainmix->mouselayer->endframe->value = mainmix->mouselayer->startframe->value;
			}
			mainmix->mouselayer->set_clones();
		}
		else if (k == 1) {
            // set end of playloop to frame position
			mainmix->mouselayer->endframe->value = mainmix->mouselayer->frame;
			if (mainmix->mouselayer->startframe->value > mainmix->mouselayer->endframe->value) {
				mainmix->mouselayer->startframe->value = mainmix->mouselayer->endframe->value;
			}
			mainmix->mouselayer->set_clones();
		}
		else if (k == 2) {
		    // copy playloop duration
			float fac;
			if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
				fac = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
			}
			else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
				fac = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
			}
			else {
				fac = mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
			}
			if (mainmix->mouselayer->clonesetnr != -1) {
				std::unordered_set<Layer*>::iterator it;
				for (it = mainmix->clonesets[mainmix->mouselayer->clonesetnr]->begin(); it != mainmix->clonesets[mainmix->mouselayer->clonesetnr]->end(); it++) {
					Layer* lay = *it;
					if (lay->deck == !mainmix->mouselayer->deck) {
						if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
							fac *= mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
						}
						else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
							fac *= mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
						}
						else {
							fac *= mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
						}
					}
                }
                mainmix->mouselayer->speed->value = sqrt(
                        ((mainmix->mouselayer->endframe->value - mainmix->mouselayer->startframe->value) *
                         mainmix->mouselayer->millif) / mainmix->cbduration / (fac * fac));
                mainmix->mouselayer->set_clones();
            }
			mainmix->cbduration = ((mainmix->mouselayer->endframe->value - mainmix->mouselayer->startframe->value) * mainmix->mouselayer->millif) / (mainmix->mouselayer->speed->value * mainmix->mouselayer->speed->value * fac * fac);
			int dummy = 0;
		}
		else if (k == 3) {
			// paste playloop duration by changing the speed
			if (mainmix->cbduration > 0.0f) {
				float fac;
				if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
					fac = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
				}
				else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
					fac = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
				}
				else {
					fac = mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
				}
				if (mainmix->mouselayer->clonesetnr != -1) {
					std::unordered_set<Layer*>::iterator it;
					for (it = mainmix->clonesets[mainmix->mouselayer->clonesetnr]->begin(); it != mainmix->clonesets[mainmix->mouselayer->clonesetnr]->end(); it++) {
						Layer* lay = *it;
						if (lay->deck == !mainmix->mouselayer->deck) {
							if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
								fac *= mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
							}
							else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
								fac *= mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
							}
							else {
								fac *= mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
							}
						}
					}
					mainmix->mouselayer->speed->value = sqrt(
							((mainmix->mouselayer->endframe->value - mainmix->mouselayer->startframe->value) *
							 mainmix->mouselayer->millif) / mainmix->cbduration / (fac * fac));
					mainmix->mouselayer->set_clones();
				}
				mainmix->mouselayer->speed->value = sqrt(
						((mainmix->mouselayer->endframe->value - mainmix->mouselayer->startframe->value) *
						 mainmix->mouselayer->millif) / mainmix->cbduration / (fac * fac));
				mainmix->mouselayer->set_clones();
			}
		}
		else if (k == 4) {
		    // paste playloop duration by changing the duration itself
            if (mainmix->cbduration > 0.0f) {
                float sf, ef;
                float loop = mainmix->mouselayer->endframe->value - mainmix->mouselayer->startframe->value;
            	float dsp;
            	if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
            		dsp = mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
            	}
            	else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
            		dsp = mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
            	}
            	else {
            		dsp = mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
            	}
                if (mainmix->mouselayer->clonesetnr != -1) {
                    std::unordered_set<Layer *>::iterator it;
                    for (it = mainmix->clonesets[mainmix->mouselayer->clonesetnr]->begin();
                         it != mainmix->clonesets[mainmix->mouselayer->clonesetnr]->end(); it++) {
                        Layer *lay = *it;
                        if (lay->deck == !mainmix->mouselayer->deck) {
                        	if (mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
                        		dsp *= mainmix->editedmaskeff[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
                        	}
                        	else if (mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]) {
                        		dsp *= mainmix->editedmask[!mainprogram->prevmodus][mainmix->mouselayer->deck]->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
                        	}
                        	else {
                        		dsp *= mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
                        	}
                        	break;
                        }
                    }
                }
                float fac = ((loop * mainmix->mouselayer->millif) / mainmix->cbduration) /
                            (mainmix->mouselayer->speed->value * mainmix->mouselayer->speed->value * dsp * dsp);
                float end = (mainmix->mouselayer->numf - 1) - (mainmix->mouselayer->startframe->value + loop / fac);
                if (end > 0) {
                    mainmix->mouselayer->endframe->value = mainmix->mouselayer->startframe->value + loop / fac;
                } else {
                    mainmix->mouselayer->endframe->value = mainmix->mouselayer->numf - 1;
                    float start = mainmix->mouselayer->startframe->value + end;
                    if (start > 0) {
                        mainmix->mouselayer->startframe->value += end;
                    } else {
                        mainmix->mouselayer->startframe->value = 0.0f;
                        mainmix->mouselayer->endframe->value = mainmix->mouselayer->numf - 1;
                        mainmix->mouselayer->speed->value *= sqrt(
                                (float) mainmix->mouselayer->numf / ((float) mainmix->mouselayer->numf - start));
                    }
                }
                mainmix->mouselayer->set_clones();
            }
		}
        else if (k == 5) {
            // beatmatching
            if (mainprogram->menuresults.size()) {
                if (mainprogram->menuresults[0] == 0) {
                    mainmix->mouselayer->loopbeats = 0;
                    mainmix->mouselayer->speed->value = mainmix->mouselayer->buspeed;
                }
                else {
                    mainmix->mouselayer->loopbeats = pow(2, mainprogram->menuresults[0] - 1) / 2.0f;
                    mainmix->mouselayer->buspeed = mainmix->mouselayer->speed->value;
                }
                // force re-baseline so the new interval (and its speed) take effect immediately
                // instead of waiting on a boundary computed against the old interval
                mainmix->mouselayer->loopbeat_group = -1;
            }
        }
        else if (k == 6) {
            mainmix->learn = true;
        }
	}
	if (forcek < 0 && mainprogram->menuchosen) {
		mainprogram->menuchosen = false;
		mainprogram->menuactivation = 0;
		mainprogram->menuresults.clear();
        mainprogram->recundo = true;
	}
}

void Program::make_mixtargetmenu() {
    // the output display menu (SDL doesn't allow hotplugging screens...
    int numd = 0;
    {
        SDL_DisplayID* ids = SDL_GetDisplays(&numd);
        if (ids) SDL_free(ids);
    }
    std::vector<std::string> mixtargets;
    if (numd == 1)
    {
    	mainprogram->nomixtargets = true;
	    mixtargets.push_back("No external displays");
    }
	else
	{
		mainprogram->nomixtargets = false;
	}
    for (int i = 1; i < numd; i++) {
        std::string dname = SDL_GetDisplayName(EWOC_DisplayIndexToID(i));
        bool active = false;
        for (int j = 0; j < mainprogram->outputentries.size(); j++) {
            if (dname == SDL_GetDisplayName(EWOC_DisplayIndexToID(mainprogram->outputentries[j]->screen))) {
                bool cond;
                if (mainprogram->monitormenu->value == 4) {
                    cond = (mainprogram->outputentries[j]->win->lay == mainmix->mouselayer);
                }
                else{
                    cond = (mainprogram->outputentries[j]->win->mixid == mainprogram->monitormenu->value);
                }
                if  (cond) {
                    active = true;
                    break;
                }
            }
        }
        if (active) {
            mixtargets.push_back("v " + dname);
        } else {
            mixtargets.push_back("  " + dname);
        }
    }
    mainprogram->make_menu("mixtargetmenu", mainprogram->mixtargetmenu, mixtargets);
}

void Program::handle_monitormenu(int forcek) {
    int k = -1;
    // draw and handle monitormenu
    // forcek >= 0 (OSC): carry out this entry of the monitor menu for the monitor in monitormenu->value (see
    // Program::handle_laymenu1 for the same idea), with menuresults[0] as the choice in its submenu where it has one
    std::vector<OutputEntry*> currentries;
    std::vector<OutputEntry*> takenentries;
    GLuint tex;
    MixNode *mnode;
    int numd = 0;
    {
        SDL_DisplayID* ids = SDL_GetDisplays(&numd);
        if (ids) SDL_free(ids);
    }
    if (forcek > -1 || mainprogram->monitormenu->state > 1) {
        if (mainprogram->monitormenu->value == 3) {
            mnode = mainprogram->nodesmain->mixnodes[1][2];
        }
        else {
            mnode = mainprogram->nodesmain->mixnodes[!mainprogram->prevmodus][mainprogram->monitormenu->value];
        }
        // the output display menu (SDL_GetNumVideoDisplays() doesn't allow hotplugging screens...
        std::vector<std::string> monitors;
        monitors.push_back("View fullscreen");
        monitors.push_back("submenu wipemenu");
        monitors.push_back("Choose wipe");
        monitors.push_back("MIDI learn wipe position");
        monitors.push_back("submenu mixtargetmenu");
        monitors.push_back("Show on display");
        monitors.push_back("submenu stylemenu");
        monitors.push_back("Apply style");
        if (mnode->ndioutput != nullptr) {
            monitors.push_back("Toggle NDI output off");
        }
        else {
            monitors.push_back("Toggle NDI output on");
        }
        monitors.push_back("Mapping");
        mainprogram->make_menu("monitormenu", mainprogram->monitormenu, monitors);

        mainprogram->make_mixtargetmenu();

        for (int i = 0; i < mainprogram->outputentries.size(); i++) {
            bool cond;
            if (mainprogram->outputentries[i]->win->mixid == 4) {
                cond = false;
            }
            else {
                cond = (mainprogram->outputentries[i]->win->mixid == mainprogram->monitormenu->value);
            }
            if (cond) {
                currentries.push_back(mainprogram->outputentries[i]);
            } else {
                takenentries.push_back(mainprogram->outputentries[i]);
            }
        }
#ifdef LINUX
        // handle selection of active v4l2loopback devices used to stream video at
        if (mainprogram->monitormenu->value == 3) {
            tex = mainprogram->nodesmain->mixnodes[0][0]->mixtex;
        }
        else {
            tex = mainprogram->nodesmain->mixnodes[!mainprogram->prevmodus][mainprogram->monitormenu->value]->mixtex;
        }
        this->register_v4l2lbdevices(monitors, tex);

        mainprogram->make_menu("monitormenu", mainprogram->monitormenu, monitors);
#endif
    }
    if (forcek > -1) k = forcek;
    else k = mainprogram->handle_menu(mainprogram->monitormenu);
    if (k > -1) {
        if (k == 0) {
            mainprogram->fullscreen = mainprogram->monitormenu->value;
        	mainprogram->fullscreenlay = nullptr;
        }
        else if (k == 1) {
            int comp = !mainprogram->prevmodus;
            if (mainprogram->menuresults.size() == 2) {
                if (mainprogram->menuresults[0] != 0) {
                    mainmix->wipe[comp] = mainprogram->menuresults[0] - 1;
                    mainmix->wipedir[comp] = mainprogram->menuresults[1];
                    mainmix->set_mixwipeisf(comp, -1);
                }
            }
            if (mainprogram->menuresults.size() == 1) {
                if (mainprogram->menuresults[0] == 0) {
                    mainmix->wipe[comp] = -1;
                    mainmix->set_mixwipeisf(comp, -1);
                }
                else if (mainprogram->menuresults[0] >= mainprogram->mixwipebase) {
                    // ISF PROGRESS mixer as wipe
                    int isfwipe = mainprogram->menuresults[0] - mainprogram->mixwipebase;
                    if (isfwipe < mainprogram->isfwipemixernrs.size()) {
                        mainmix->wipe[comp] = -1;
                        mainmix->set_mixwipeisf(comp, mainprogram->isfwipemixernrs[isfwipe]);
                		BlendNode dummybnode;
                		dummybnode.set_isfmixer(mainprogram->isfwipemixernrs[isfwipe]);
                    	mainmix->isfparams = dummybnode.isfparams;
                    }
                }
            }
        }
        else if (k == 2) {
            mainmix->learn = true;
            mainmix->learnbutton = nullptr;
            if (mainprogram->monitormenu->value > 1) {
                mainmix->learnparam = mainmix->wipex[mainprogram->monitormenu->value - 2];
            }
            else {
                mainmix->learnparam = mainmix->currlay[!mainprogram->prevmodus]->blendnode->wipex;
            }
        }
        else if (k == 3) {
            if (numd > 1) {
                // chosen output screen already used? re-use window
                int currdisp = EWOC_DisplayIDToIndex(SDL_GetDisplayForWindow(mainprogram->mainwindow));
                int disp = mainprogram->menuresults[0] + (mainprogram->menuresults[0] >= currdisp);
                bool switched = false;
                for (int i = 0; i < takenentries.size(); i++) {
                    if (takenentries[i]->screen == disp) {
                        takenentries[i]->win->mixid = mainprogram->monitormenu->value;
                        takenentries[i]->win->lay = nullptr;
                        switched = true;
                    }
                }
                if (switched) {
                } else {
                    int swoff = -1;
                    for (int i = 0; i < currentries.size(); i++) {
                        if (currentries[i]->screen == disp) {
                            swoff = i;
                            break;
                        }
                    }

                    // stop output display of chosen mixwindow on chosen screen
                    if (swoff != -1) {
                        currentries[swoff]->win->lay = nullptr;
                        SDL_GL_MakeCurrent(currentries[swoff]->win->win, NULL);
                        glFinish();
                        SDL_GL_DestroyContext(currentries[swoff]->win->glc);
                        SDL_HideWindow(currentries[swoff]->win->win);
                        SDL_Delay(10);
                        mainprogram->outputentries.erase(
                                std::find(mainprogram->outputentries.begin(), mainprogram->outputentries.end(),
                                          currentries[swoff]));
                        mainprogram->add_to_winpool(currentries[swoff]->win->win, currentries[swoff]->win->w, currentries[swoff]->win->h);
                        mainprogram->mixwindows.erase(std::remove(mainprogram->mixwindows.begin(), mainprogram->mixwindows.end(),
                                                                  currentries[swoff]->win), mainprogram->mixwindows.end());
                        delete currentries[swoff]->win;
                        // (SDL_GL_MakeCurrent(win, NULL) above left this thread without a context: the main one is needed again,
                        // else the next glClientWaitSync fails for ever)
                        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
                    } else {
                        // open new window on chosen output screen and start display thread (synced at end of the_loop)
                        /*if (binsmain->floating && binsmain->screen == disp) {
                            SDL_DestroyWindow(binsmain->win);
                            binsmain->floating = false;
                        }*/
                        EWindow *mwin = new EWindow;
                        mwin->mixid = mainprogram->monitormenu->value;
                        OutputEntry *entry = new OutputEntry;
                        entry->screen = disp;
                        entry->win = mwin;
                        mainprogram->outputentries.push_back(entry);
                        SDL_Rect rc1;
                        SDL_GetDisplayBounds(EWOC_DisplayIndexToID(disp), &rc1);
                        SDL_Rect rc2;
                        SDL_GetDisplayUsableBounds(EWOC_DisplayIndexToID(disp), &rc2);
                        mwin->w = rc1.w;
                        mwin->h = rc1.h;
                        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
                        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
                        mwin->win = this->grab_from_winpool(mwin->w, mwin->h);
                        if (mwin->win == nullptr) {
                            mwin->win = mainprogram->create_output_window([&]() {
                                return SDL_CreateWindow(PROGRAM_NAME, mwin->w, mwin->h,
                                                        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
                                                        SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS |
                                                        SDL_WINDOW_HIGH_PIXEL_DENSITY);
                            });
                        }
                        mainprogram->place_output_window(mwin->win, rc1);
                        //SDL_RaiseWindow(mainprogram->mainwindow);
                        mainprogram->mixwindows.push_back(mwin);
                        maskmap_hide_pointer(mwin->win, true);   // (no mouse pointer on an output window)
                        mwin->glc = SDL_GL_CreateContext(mwin->win);
                        SDL_GL_MakeCurrent(mwin->win, mwin->glc);
                        if (mainprogram->hdroutput) mwin->hdr = HdrPresent::attach(mwin->win, EWOC_DisplayIndexToID(disp));

                        GLfloat vcoords1[8];
                        GLfloat *p = vcoords1;
                        *p++ = -1.0f;
                        *p++ = 1.0f;
                        *p++ = -1.0f;
                        *p++ = -1.0f;
                        *p++ = 1.0f;
                        *p++ = 1.0f;
                        *p++ = 1.0f;
                        *p++ = -1.0f;
                        GLfloat tcoords[] = {0.0f, 0.0f,
                                             0.0f, 1.0f,
                                             1.0f, 0.0f,
                                             1.0f, 1.0f};
                        glGenBuffers(1, &mwin->vbuf);
                        glBindBuffer(GL_ARRAY_BUFFER, mwin->vbuf);
                        glBufferData(GL_ARRAY_BUFFER, 32, vcoords1, GL_DYNAMIC_DRAW);
                        glGenBuffers(1, &mwin->tbuf);
                        glBindBuffer(GL_ARRAY_BUFFER, mwin->tbuf);
                        glBufferData(GL_ARRAY_BUFFER, 32, tcoords, GL_DYNAMIC_DRAW);
                        glGenVertexArrays(1, &mwin->vao);
                        glBindVertexArray(mwin->vao);
                        glBindBuffer(GL_ARRAY_BUFFER, mwin->vbuf);
                        glEnableVertexAttribArray(0);
                        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
                        glBindBuffer(GL_ARRAY_BUFFER, mwin->tbuf);
                        glEnableVertexAttribArray(1);
                        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
                        //SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);

                        glUseProgram(mainprogram->ShaderProgram);

                        std::thread vidoutput(output_video, mwin);
                        vidoutput.detach();

                        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
                    }
                }
            }
        }
        else if (k == 4) {
            // entry 0 of the style menu is NONE
            Program::set_mixnode_aistyle((MixNode *) mainmix->mousenode, mainprogram->menuresults[0] - 1);
        }
        else if (k == 5) {
            if (mnode->ndioutput == nullptr) {
                // create NDI output
                std::string name;
                if (mainprogram->monitormenu->value == 3) {
                    name = "EWOCvj2 - Main Output (Preview)";
                }
                else if (mainprogram->monitormenu->value == 2) {
                    if (!mainprogram->prevmodus) {
                        name = "EWOCvj2 - Main Output";
                    }
                    else {
                        name = "EWOCvj2 - Preview Output";
                    }
                }
                else {
                    std::string deckstr;
                    if (mainprogram->monitormenu->value == 0) {
                        deckstr = "A";
                    }
                    else {
                        deckstr = "B";
                    }
                    if (!mainprogram->prevmodus) {
                        name = "EWOCvj2 - Main Monitor " + deckstr;
                    }
                    else {
                        name = "EWOCvj2 - Preview Monitor " + deckstr;
                    }
                }
                if (mainprogram->monitormenu->value == 3) {
                    mnode->ndioutput = mainprogram->ndimanager.createOutput(name,
                                                                            mainprogram->ow[1],
                                                                            mainprogram->oh[1],
                                                                            30.0f);
                }
                else {
                    mnode->ndioutput = mainprogram->ndimanager.createOutput(name,
                                                                            mainprogram->ow[!mainprogram->prevmodus],
                                                                            mainprogram->oh[!mainprogram->prevmodus],
                                                                            30.0f);
                }
                mnode->ndioutput->startStream();
            }
            else {
                mnode->ndioutput->stopStream();
                mnode->ndioutput = nullptr;
            }
        }
        else if (k == 6) {
            // the Mapping view: this monitor on stored beamer masks
            maskmap_enter_monitor(mainprogram->monitormenu->value);
        }
#ifdef LINUX
        else if (k == 7) {
            // start up v4l2 loopback device (when one was picked in the submenu)
            if (!mainprogram->menuresults.empty() && mainprogram->loopbackmenu && mainprogram->menuresults[0] >= 0 &&
                mainprogram->menuresults[0] < (int)mainprogram->loopbackmenu->entries.size()) {
                std::string device = mainprogram->loopbackmenu->entries[mainprogram->menuresults[0]];
                device = device.substr(2, device.size() - 2);
                this->v4l2_start_device(device, tex);
            }
        }
#endif
    }
    if (forcek < 0 && mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_bintargetmenu() {
    int k = -1;
    // handle bintargetmenu
    k = mainprogram->handle_menu(mainprogram->bintargetmenu);
    if (k > -1) {
        binsmain->floating = true;
        mainprogram->binsroom = false;
        if (!binsmain->floatset) {
            k++;
            binsmain->screen = k;
            SDL_Rect rc1;
            SDL_GetDisplayBounds(EWOC_DisplayIndexToID(k), &rc1);
            SDL_Rect rc2;
            SDL_GetDisplayUsableBounds(EWOC_DisplayIndexToID(k), &rc2);
            int w = rc2.w;
            int h = rc2.h;
            w = std::min(rc1.w, rc2.w);
            h = std::min(rc1.h, rc2.h);
            SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
            SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
            binsmain->win = SDL_CreateWindow(PROGRAM_NAME, w, h,
                                             SDL_WINDOW_OPENGL | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS |
                                             SDL_WINDOW_HIGH_PIXEL_DENSITY);
            SDL_SetWindowPosition(binsmain->win, rc1.x, rc1.y);
            binsmain->glc = SDL_GL_CreateContext(binsmain->win);
            SDL_GL_MakeCurrent(binsmain->win, binsmain->glc);
            int wi, he;
            SDL_GetWindowSizeInPixels(binsmain->win, &wi, &he);
            binsmain->globw = (float) wi;
            binsmain->globh = (float) he;

            glUseProgram(mainprogram->ShaderProgram);

            glGenBuffers(1, &mainprogram->binvbuf);
            glGenBuffers(1, &mainprogram->bintbuf);
            glGenVertexArrays(1, &mainprogram->binvao);
            glBindVertexArray(mainprogram->binvao);
            glBindBuffer(GL_ARRAY_BUFFER, mainprogram->binvbuf);
            glBufferData(GL_ARRAY_BUFFER, 48, nullptr, GL_DYNAMIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
            glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bintbuf);
            glBufferData(GL_ARRAY_BUFFER, 32, nullptr, GL_DYNAMIC_DRAW);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
            binsmain->floatset = true;
        }
        else {
            SDL_ShowWindow(binsmain->win);
        }

        std::thread binwin(handle_binwin);
        binwin.detach();

        SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_wipemenu() {
	int k = -1;
	// Draw and Program::handle wipemenu
	k = mainprogram->handle_menu(mainprogram->wipemenu);

    if (k > 0) {
		if (mainprogram->menuresults.size()) {
			mainmix->wipe[!mainprogram->prevmodus] = k - 1;
			mainmix->wipedir[!mainprogram->prevmodus] = mainprogram->menuresults[0];
		}
	}
	else if (k == 0) {
		mainmix->wipe[!mainprogram->prevmodus] = -1;
	}

	if (mainprogram->menuchosen) {
		mainprogram->menuchosen = false;
		mainprogram->menuactivation = 0;
		mainprogram->menuresults.clear();
        mainprogram->recundo = true;
	}
}


void Program::handle_transmenu() {
	// layer transition wipe menu: entry 0 = NONE, then the wipes (entry k = wipe k-1, CROSSFADE = 0); a submenu choice is the direction
	if (!this->transmenu) return;
	int k = this->handle_menu(this->transmenu);
	if (k >= 0 && mainmix->mouseparam && mainmix->mouseparam->layer &&
		mainmix->mouseparam == mainmix->mouseparam->layer->transwipe) {
		int dir = 0;
		if (this->menuresults.size()) dir = this->menuresults[0];
		mainmix->mouseparam->layer->set_transition(k - 1, dir);
		mainmix->mouseparam = nullptr;
	}
	if (this->menuchosen && k >= 0) {
		this->menuchosen = false;
		this->menuactivation = 0;
		this->menuresults.clear();
		this->recundo = true;
	}
}

void copy_ndi(Layer *src, Layer *dest) {
    dest->type = ELEM_NDI;
    dest->filename = src->ndisource->getSourceInfo().name;
    dest->ndiparentlay = src;
    dest->changeinit = 2;
    {
        std::lock_guard<std::mutex> lock(src->decresult_mutex);
        dest->decresult->width = src->decresult->width;
        dest->decresult->height = src->decresult->height;
    }
    dest->initialized = true;
    dest->newtexdata = true;
}

void get_all_layers(Layer *lay)
{
	mainmix->alllayers.push_back(lay);
	for (auto masklay : lay->masks)
	{
		get_all_layers(masklay);
	}
	for (int m = 0; m < 2; m++)
	{
		for (auto eff : lay->effects[m])
		{
			for (auto effmasklay : eff->masks)
			{
				get_all_layers(effmasklay);
			}
		}
	}
}

// an NDI layer must not keep an ISF/FFGL source (e.g. the default solid color of a mask layer): those are drawn
// instead of the NDI frames of a layer that borrows its source from another layer
static void release_generator_source(Layer *lay) {
    lay->release_compsource();
    if (lay->isfsourcenr != -1) {
        lay->numefflines[0] = std::max(0, lay->numefflines[0] - lay->numrows); lay->numefflines[1] = std::max(0, lay->numefflines[1] - lay->numrows);
        if (lay->isfpluginnr != -1) {
            std::lock_guard<std::mutex> lock(mainprogram->isfinstances_mutex);
            auto shader = mainprogram->isfloader.getShader(lay->isfpluginnr);
            shader->releaseInstance(mainprogram->isfinstances[lay->isfpluginnr][lay->isfinstancenr]);
        }
        lay->isfsourcenr = -1;
        lay->isfpluginnr = -1;
        lay->isfinstancenr = -1;
        lay->numrows = 0;
    }
    if (lay->ffglsourcenr != -1) {
        lay->numefflines[0] = std::max(0, lay->numefflines[0] - lay->numrows); lay->numefflines[1] = std::max(0, lay->numefflines[1] - lay->numrows);
        auto shader = mainprogram->ffglsourceplugins[lay->ffglsourcenr];
        std::shared_ptr<FFGLPluginInstance> instance;
        {
            std::lock_guard<std::mutex> lock(shader->instancesMutex_);
            instance = reinterpret_cast<const std::shared_ptr<FFGLPluginInstance> &>(shader->instances[lay->ffglinstancenr]);
        }
        shader->releaseInstance(instance);
        lay->ffglsourcenr = -1;
        lay->numrows = 0;
    }
}

void set_ndi(Layer *ndilay) {
    if (mainprogram->menuresults.size()) {
        if (Layer *nl = ndilay->source_transition_target()) {
            // layer transition: the NDI source goes to the new layer, which wipes in
            set_ndi(nl);
            return;
        }
        release_generator_source(ndilay);
        bool cond = (ndilay->ndisource != nullptr);
        bool brk = false;
    	mainmix->alllayers.clear();
    	for (auto lays : mainmix->layers)
        {
	        for (auto lay : lays)
	        {
		        get_all_layers(lay);
	        }
        }
		for (auto srclay: mainmix->alllayers) {
            if (srclay == ndilay) continue;
            if (srclay->ndisource && srclay->ndisource->isConnected() && !srclay->ndisource->isRemoteDisconnected()) {
                if (srclay->ndisource->getSourceInfo().name ==
                    mainprogram->ndisourcenames[mainprogram->menuresults[0]]) {
                    // Another layer already owns this source — become a child of it
                    if (ndilay->ndisource != nullptr) {
                        ndilay->ndisource->releaseReference();
                        ndilay->ndisource = nullptr;
                    }
                    copy_ndi(srclay, ndilay);
                    ndilay->type = ELEM_NDI;
                    ndilay->filename = mainprogram->ndisourcenames[mainprogram->menuresults[0]];
                    ndilay->ndiparentlay = srclay;
                    ndilay->changeinit = 2;
                    {
                        std::lock_guard<std::mutex> lock(srclay->decresult_mutex);
                        ndilay->decresult->width = srclay->decresult->width;
                        ndilay->decresult->height = srclay->decresult->height;
                    }
                	//ndilay->aspectratio = RATIO_OUTPUT;
                    if (ndilay->decresult->width > 0 && ndilay->decresult->height > 0) {
                        ndilay->set_aspectratio(ndilay->decresult->width, ndilay->decresult->height);
                    }
                    ndilay->initialized = true;
                    ndilay->newtexdata = true;
                    brk = true;
                    break;
                }
            }
        }
        if (!brk) {
            ELEM_TYPE butype = ndilay->type;

            // Store old source temporarily to avoid dangling pointer during switch
            auto old_source = ndilay->ndisource;

            // Create and connect new source FIRST
            auto new_source = mainprogram->ndimanager.createSource(
                    mainprogram->ndisourcenames[mainprogram->menuresults[0]]);
            new_source->connect();

            // Now atomically switch to new source
            ndilay->type = ELEM_NDI;
            ndilay->ndisource = new_source;
            ndilay->ndiparentlay = nullptr;
        	//ndilay->aspectratio = RATIO_OUTPUT;
            ndilay->filename = ndilay->ndisource->getSourceInfo().name;

            // Release old source after new one is ready
            if (old_source != nullptr) {
                old_source->releaseReference();
            }

            if (cond) {
                if (ndilay->clonesetnr != -1) {
                    std::unordered_set cpset = *mainmix->clonesets[ndilay->clonesetnr];
                    for (auto it: cpset) {
                        Layer *lay = it;
                        if (lay->pos == ndilay->pos && lay->deck == ndilay->deck && lay->comp == ndilay->comp) {
                            continue;
                        }
                        copy_ndi(ndilay, lay);
                    }
                }
            } else if (butype == ELEM_NDI) {
                if (ndilay->clonesetnr != -1) {
                    std::unordered_set cpset = *mainmix->clonesets[ndilay->clonesetnr];
                    for (auto it: cpset) {
                        Layer *lay = it;
                        if (lay->pos == ndilay->pos && lay->deck == ndilay->deck && lay->comp == ndilay->comp) {
                            continue;
                        }
                        if (lay->ndisource != nullptr) {
                            lay->ndisource->releaseReference();
                            lay->ndisource = nullptr;
                        }
                        copy_ndi(ndilay, lay);
                    }
                }
            }
        }
    	{
    		std::lock_guard<std::recursive_mutex> lk(mainprogram->busylayers_mutex);
    		int pos = std::find(mainprogram->busylayers.begin(), mainprogram->busylayers.end(), ndilay) -
    				  mainprogram->busylayers.begin();
    		if (pos != mainprogram->busylayers.size()) {
    			bool found = ndilay->find_new_live_base(pos);
    			if (!found) {
    				mainprogram->busylayers.erase(mainprogram->busylayers.begin() + pos);
    				mainprogram->busylist.erase(mainprogram->busylist.begin() + pos);
    			}
    		}
    	}
    }
}

void create_ndi_submenu() {
	// first the NDI source submenu
	auto sources = mainprogram->ndimanager.discoverSources();
	mainprogram->ndisourcenames.clear();
	for (auto elem : sources) {
		if (mainmix->mouselayer && mainmix->mouselayer->ndioutput) {
			if (elem.name.find(mainmix->mouselayer->ndioutput->name) == std::string::npos)
			{
				mainprogram->ndisourcenames.push_back(elem.name);
			}
		}
		else {
			mainprogram->ndisourcenames.push_back(elem.name);
		}
	}
	mainprogram->make_menu("ndisourcemenu", mainprogram->ndisourcemenu, mainprogram->ndisourcenames);
}

void Program::handle_laymenu1(int forceopt) {
    // forceopt >= 0 (OSC): carry out this entry (a LAYMENU_OPTION) of the layer menu on mainmix->mouselayer as if it had
    // been chosen from the menu, with menuresults[0] as the choice in its submenu where it has one
    GLuint tex;
	int k = forceopt >= 0 ? 0 : -1;
	// Draw and Program::handle mainprogram->laymenu1 (with clone layer) and laymenu2 (without)
	std::vector<LAYMENU_OPTION> forcedoptions;
	if (forceopt >= 0) forcedoptions.push_back((LAYMENU_OPTION)forceopt);
	std::vector<LAYMENU_OPTION> &options = forceopt >= 0 ? forcedoptions : ((this->laymenu2->state == 2) ? this->laymenu2options : this->laymenuoptions);
	if (this->laymenu1->state > 1 || this->laymenu2->state > 1 || this->newlaymenu->state > 1 || this->clipmenu->state > 1) {
		if (!this->submenuscreated) {
			get_cameras();
			this->devices.clear();
			int numd = this->livedevices.size();
			if (numd == 0) this->devices.push_back("No live devices");
			else this->devices.push_back("Connect live to:");
			for (int i = 0; i < numd; i++) {
				std::string str(this->livedevices[i].begin(), this->livedevices[i].end());
				this->devices.push_back(str);
			}
			this->make_menu("livemenu", this->livemenu, this->devices);
			this->livemenu->box->upscrtovtx();
			create_ndi_submenu();
			this->submenuscreated = true;
		}
    }
	else {
		this->submenuscreated = false;
	}

    if (forceopt < 0 && this->laymenu1->entries.back() == "Send to v4l2 loopback device") {
    	this->laymenu1->entries.pop_back();
    	this->laymenu1->entries.pop_back();
    	options.pop_back();
    }

    if (forceopt < 0 && mainmix->mouselayer && (this->laymenu1->state > 1 || this->laymenu2->state > 1)) {
        // "Record and replace" makes no sense for a generator (ISF/FFGL) or a non-animated image: take it out of the menu
        Layer *ml = mainmix->mouselayer;
        bool wantrecrep = !(ml->ffglsourcenr != -1 || ml->isfsourcenr != -1 || ml->compsourcenr != -1 || (ml->type == ELEM_IMAGE && ml->numf <= 1));
        Menu *recmenu = (this->laymenu2->state > 1) ? this->laymenu2 : this->laymenu1;
        auto eit = std::find(recmenu->entries.begin(), recmenu->entries.end(), "Record and replace");
        auto oit = std::find(options.begin(), options.end(), REC_REP);
        if (!wantrecrep && eit != recmenu->entries.end() && oit != options.end()) {
            recmenu->entries.erase(eit);
            options.erase(oit);
        }
        else if (wantrecrep && eit == recmenu->entries.end() && oit == options.end()) {
            // put it back right before "Mapping"
            auto emap = std::find(recmenu->entries.begin(), recmenu->entries.end(), "Mapping");
            auto omap = std::find(options.begin(), options.end(), MAPPING);
            if (emap != recmenu->entries.end() && omap != options.end()) {
                recmenu->entries.insert(emap, "Record and replace");
                options.insert(omap, REC_REP);
            }
        }
    }

    if (forceopt < 0 && mainmix->mouselayer && (this->laymenu1->state > 1 || this->laymenu2->state > 1)) {
        // "Trim video" is only offered for a video whose loop is not the full video range: take it out of the menu
        // otherwise, and put it back right after "Aspect ratio"
        bool wanttrim = mainmix->mouselayer->can_trim();
        Menu *trimmenu = (this->laymenu2->state > 1) ? this->laymenu2 : this->laymenu1;
        auto eit = std::find(trimmenu->entries.begin(), trimmenu->entries.end(), "Trim video");
        auto oit = std::find(options.begin(), options.end(), TRIM_VIDEO);
        if (!wanttrim && eit != trimmenu->entries.end() && oit != options.end()) {
            trimmenu->entries.erase(eit);
            options.erase(oit);
        }
        else if (wanttrim && eit == trimmenu->entries.end() && oit == options.end()) {
            auto easp = std::find(trimmenu->entries.begin(), trimmenu->entries.end(), "Aspect ratio");
            auto oasp = std::find(options.begin(), options.end(), ASPECT_RATIO);
            if (easp != trimmenu->entries.end() && oasp != options.end()) {
                trimmenu->entries.insert(easp + 1, "Trim video");
                options.insert(oasp + 1, TRIM_VIDEO);
            }
        }
    }

    bool encode = false;
	if (forceopt >= 0) {
        // no menu: only set up what the entries below take from the menu code
        this->monitormenu->value = 4;
        this->make_mixtargetmenu();
	}
	else if (this->laymenu1->state > 1) {
        if (mainmix->mouselayer->vidformat == AV_CODEC_ID_HAP ||
        mainmix->mouselayer->filename == "" || mainmix->mouselayer->type == ELEM_IMAGE || mainmix->mouselayer->type
                                                                                          == ELEM_LIVE || mainmix->mouselayer->type
                                                                                                          == ELEM_NDI) {
            if (this->laymenu1->entries.back() == "HAP encode on-the-fly") {
                this->laymenu1->entries.pop_back();
            	options.pop_back();
            }
            encode = false;
        }
        else {
            if (this->laymenu1->entries.back() != "HAP encode on-the-fly") {
                this->laymenu1->entries.push_back("HAP encode on-the-fly");
            	options.push_back(HAP_ENCODE);
            }
            encode = true;
        }

        this->monitormenu->value = 4;
        this->make_mixtargetmenu();

        tex = layerwarp_tex(mainmix->mouselayer, mainmix->mouselayer->fbotex);
#ifdef LINUX
        // (only when the entry was really added: without a loopback device an option pushed every frame
        // would pile up, and the entries and options would no longer line up - e.g. "HAP encode on-the-fly"
        // then ran the v4l2 handler)
        if (this->register_v4l2lbdevices(this->laymenu1->entries, tex)) {
            this->laymenuoptions.push_back(V4L2_LOOPBACK);
        }
#endif
        k = this->handle_menu(this->laymenu1);
	}
	else if (this->laymenu2->state > 1) {
        this->monitormenu->value = 4;
        this->make_mixtargetmenu();

        k = this->handle_menu(this->laymenu2);
		// (k is an index into laymenu2options: no correction)
	}


    std::vector<OutputEntry*> currentries;
    std::vector<OutputEntry*> takenentries;
    for (int i = 0; i < this->outputentries.size(); i++) {
        bool cond;
        if (this->outputentries[i]->win->mixid == 4) {
            cond = (this->outputentries[i]->win->lay == mainmix->mouselayer);
        }
        else {
            cond = (this->outputentries[i]->win->mixid == this->monitormenu->value);
        }
        if (cond) {
            currentries.push_back(this->outputentries[i]);
        } else {
            takenentries.push_back(this->outputentries[i]);
        }
    }


	if (k > -1) {
		if (options[k] == CONNECT_LIVE) {
			if (this->menuresults.size()) {
				if (this->menuresults[0] > 0) {
#ifdef WINDOWS
					std::string livename = "video=" + this->devices[this->menuresults[0]];
#elif defined(LINUX)
                    std::string livename = this->devvideomap[this->livemenu->entries[this->menuresults[0]]];
#elif defined(MACOS)
                    std::string livename = this->devvideomap[this->livemenu->entries[this->menuresults[0]]];
#else
                    std::string livename;
#endif
					mainmix->mouselayer->set_live_base(livename);
				}
			}
		}
        if (options[k] == OPEN_STACK) {
            this->pathto = "OPENFILESLAYER";
            this->loadlay = mainmix->mouselayer;
            mainmix->addlay = false;
            std::thread filereq(&Program::get_multinname, this, "Open video/image/layer file", "", this->currfilesdir_checked());
            filereq.detach();
        }
        if (options[k] == OPEN_QUEUE) {
            this->pathto = "OPENFILESQUEUE";
            this->loadlay = mainmix->mouselayer;
            std::thread filereq(&Program::get_multinname, this, "Open video/image/layer file", "", this->currfilesdir_checked());
            filereq.detach();
        }
		if (options[k] == INSERT_BEFORE) {
			this->pathto = "OPENFILESSTACK";
			this->loadlay = mainmix->mouselayer;
            mainmix->addlay = false;
            mainmix->addbefore = true;
			std::thread filereq(&Program::get_multinname, this, "Open video/image/layer file", "", std::filesystem::canonical(this->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (options[k] == SAVE_LAYER) {
			this->pathto = "SAVELAYFILE";
			std::thread filereq(&Program::get_outname, this, "Save layer file", "application/ewocvj2-layer", std::filesystem::canonical(this->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (options[k] == NEW_DECK) {
			mainmix->new_file(mainmix->mousedeck, 1, true);
		}
		else if (options[k] == OPEN_DECK) {
			this->pathto = "OPENDECK";
			std::thread filereq(&Program::get_inname, this, "Open deck file", "application/ewocvj2-deck", std::filesystem::canonical(this->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (options[k] == SAVE_DECK) {
			this->pathto = "SAVEDECK";
			std::thread filereq(&Program::get_outname, this, "Save deck file", "application/ewocvj2-deck", std::filesystem::canonical(this->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (options[k] == NEW_MIX) {
			mainmix->new_file(2, 1, true);
		}
		else if (options[k] == OPEN_MIX) {
			this->pathto = "OPENMIX";
			std::thread filereq(&Program::get_inname, this, "Open mix file", "application/ewocvj2-mix", std::filesystem::canonical(this->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (options[k] == SAVE_MIX) {
			this->pathto = "SAVEMIX";
			std::thread filereq(&Program::get_outname, this, "Save mix file", "application/ewocvj2-mix",
                       std::filesystem::canonical(this->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (options[k] == DELETE_LAYER) {
			if (std::find(mainmix->layers[0].begin(), mainmix->layers[0].end(), mainmix->mouselayer) != mainmix->layers[0].end()) {
				mainmix->delete_layer(mainmix->layers[0], mainmix->mouselayer, true);
			}
			else if (std::find(mainmix->layers[1].begin(), mainmix->layers[1].end(), mainmix->mouselayer) != mainmix->layers[1].end()) {
				mainmix->delete_layer(mainmix->layers[1], mainmix->mouselayer, true);
			}
			else if (std::find(mainmix->layers[2].begin(), mainmix->layers[2].end(), mainmix->mouselayer) != mainmix->layers[2].end()) {
				mainmix->delete_layer(mainmix->layers[2], mainmix->mouselayer, true);
			}
			else if (std::find(mainmix->layers[3].begin(), mainmix->layers[3].end(), mainmix->mouselayer) != mainmix->layers[3].end()) {
				mainmix->delete_layer(mainmix->layers[3], mainmix->mouselayer, true);
			}
		}
        else if (options[k] == DUP_LAYER) {
            // duplicate layer
            Layer* lay = mainmix->mouselayer->clone(true);
        	lay->set_aspectratio(lay->iw, lay->ih);
            if (lay->pos == mainmix->scenes[lay->deck][mainmix->currscene[lay->deck]]->scrollpos + 3) {
                mainmix->scenes[lay->deck][mainmix->currscene[lay->deck]]->scrollpos++;
            }
            Layer *duplay = lay;
            if (mainmix->mouselayer->ndisource != nullptr) {
                copy_ndi(mainmix->mouselayer, lay);
            }
            else if (mainmix->mouselayer->type == ELEM_NDI) {
                copy_ndi(mainmix->mouselayer->ndiparentlay, lay);
            }
            else {
                lay->isclone = false;
                lay->dontcloseclips = true;
                lay->transfered = true;
                if (mainmix->mouselayer->ffglsourcenr != -1) {
                    lay->set_ffglsource(mainmix->mouselayer->ffglsourcenr);
                    for (int i = 0; i < lay->ffglparams.size(); i++) {
                        Param *parsource = mainmix->mouselayer->ffglparams[i];
                        Param *pardest = lay->ffglparams[i];
                        if (parsource->type == FF_TYPE_EVENT) {
                            // no value
                        } else if (pardest->type == FF_TYPE_TEXT || pardest->type == FF_TYPE_FILE) {
                            pardest->valuestr = parsource->valuestr;
                        } else {
                            pardest->value = parsource->value;
                        }
                    }
                    // Note: FFGL source plugins use internal timing and cannot be synchronized
                    // copyTimingFrom would have no effect since we don't call setTime
                    // if (mainmix->mouselayer->instance && lay->instance) {
                    //     lay->instance->copyTimingFrom(mainmix->mouselayer->instance.get());
                    // }
                } else if (mainmix->mouselayer->isfsourcenr != -1) {
                    lay->set_isfsource(mainmix->mouselayer->isfsourcenr);
                    for (int i = 0; i < lay->isfparams.size(); i++) {
                        Param *parsource = mainmix->mouselayer->isfparams[i];
                        Param *pardest = lay->isfparams[i];
                        if (parsource->type == ISFLoader::PARAM_EVENT) {
                            // no value
                        } else {
                            pardest->value = parsource->value;
                        }
                    }
                    // Copy timing state from source instance to duplicate
                    if (mainmix->mouselayer->isfinstancenr != -1 && lay->isfinstancenr != -1) {
                        auto sourceInstance = mainprogram->isfinstances[mainmix->mouselayer->isfpluginnr][mainmix->mouselayer->isfinstancenr];
                        auto destInstance = mainprogram->isfinstances[lay->isfpluginnr][lay->isfinstancenr];
                        if (sourceInstance && destInstance) {
                            destInstance->copyTimingFrom(sourceInstance, mainmix->time);
                        }
                    }
                } else if (mainmix->mouselayer->compsourcenr != -1) {
                    // compute generator: the duplicate gets its own, freshly seeded simulation
                    lay->set_compsource(mainmix->mouselayer->compsourcenr);
                    for (int i = 0; i < lay->compparams.size() && i < mainmix->mouselayer->compparams.size(); i++) {
                        Param *parsource = mainmix->mouselayer->compparams[i];
                        Param *pardest = lay->compparams[i];
                        if (parsource->type == ISFLoader::PARAM_EVENT) {
                            // no value
                        } else {
                            pardest->value = parsource->value;
                            for (int c = 0; c < 3; c++) pardest->colvalue[c] = parsource->colvalue[c];
                        }
                    }
                } else if (lay->type == ELEM_IMAGE) {
                    duplay = lay->open_image(lay->filename, true, true);
                    {
                        std::lock_guard<std::mutex> lock(duplay->decresult_mutex);
                        duplay->decresult->width = mainmix->mouselayer->iw;
                        duplay->decresult->height = mainmix->mouselayer->ih;
                    }
                    duplay->vidformat = mainmix->mouselayer->vidformat;
                } else {
                    duplay = lay->open_video(lay->frame, lay->filename, false, true);
                    {
                        std::lock_guard<std::mutex> lock(duplay->decresult_mutex);
                        duplay->decresult->width = mainmix->mouselayer->iw;
                        duplay->decresult->height = mainmix->mouselayer->ih;
                    }
                    duplay->vidformat = mainmix->mouselayer->vidformat;
                }
            }
            duplay->shiftx->value = mainmix->mouselayer->shiftx->value;
            duplay->shifty->value = mainmix->mouselayer->shifty->value;
            duplay->scale->value = mainmix->mouselayer->scale->value;
            duplay->speed->value = mainmix->mouselayer->speed->value;
            duplay->opacity->value = mainmix->mouselayer->opacity->value;
            duplay->playbut->value = mainmix->mouselayer->playbut->value;
            duplay->revbut->value = mainmix->mouselayer->revbut->value;
            duplay->bouncebut->value = mainmix->mouselayer->bouncebut->value;
            duplay->genmidibut->value = mainmix->mouselayer->genmidibut->value;
            duplay->frame = mainmix->mouselayer->frame.load();
            duplay->startframe->value = mainmix->mouselayer->startframe->value;
            duplay->endframe->value = mainmix->mouselayer->endframe->value;
            //duplay->isduplay = mainmix->mouselayer;
        }
        else if (options[k] == CLONE_LAYER) {
            // clone layer
            Layer *lay = mainmix->mouselayer->clone(false);
			lay->set_aspectratio(lay->iw, lay->ih);
            Layer *clonelay = lay;
        	int *scrollpos = nullptr;
        	if (lay->ismask) {
        		scrollpos = &lay->parentlayer->maskscrollpos;
        		if (lay->parenteffect)
        		{
        			scrollpos = &lay->parenteffect->maskscrollpos;
        		}
        		if (lay->pos == *scrollpos + 3) {
	                (*scrollpos)++;
	            }
        	}
        	else {
        		scrollpos = &mainmix->scenes[lay->deck][mainmix->currscene[lay->deck]]->scrollpos;
        		if (lay->pos == *scrollpos + 3) {
        			mainmix->scenes[lay->deck][mainmix->currscene[lay->deck]]->scrollpos++;
        		}
        	}
            if (mainmix->mouselayer->ndisource != nullptr) {
                copy_ndi(mainmix->mouselayer, lay);
            }
            else if (mainmix->mouselayer->type == ELEM_NDI) {
                copy_ndi(mainmix->mouselayer->ndiparentlay, lay);
            }
            else {
                lay->dontcloseclips = true;
                lay->transfered = true;
                if (mainmix->mouselayer->ffglsourcenr != -1) {
                    lay->ffglsourcenr = mainmix->mouselayer->ffglsourcenr;
                    lay->instance = mainmix->mouselayer->instance;
                    lay->ffglinstancenr = mainmix->mouselayer->ffglinstancenr;
                    lay->ffglparams = mainmix->mouselayer->ffglparams;
                } else if (mainmix->mouselayer->isfsourcenr != -1) {
                    lay->isfsourcenr = mainmix->mouselayer->isfsourcenr;
                    lay->instance = mainmix->mouselayer->instance;
                    lay->isfinstancenr = mainmix->mouselayer->isfinstancenr;
                    lay->isfpluginnr = mainmix->mouselayer->isfpluginnr;
                    lay->isfparams = mainmix->mouselayer->isfparams;
                } else if (mainmix->mouselayer->compsourcenr != -1) {
                    // the clone shares the simulation (and its parameters) of the original
                    lay->compsourcenr = mainmix->mouselayer->compsourcenr;
#ifndef USE_GLES
                    lay->compinstance = mainmix->mouselayer->compinstance;
#endif
                    lay->compparams = mainmix->mouselayer->compparams;
                } else if (lay->type == ELEM_IMAGE) {
                    clonelay = lay->open_image(lay->filename, true, true);
                } else {
                    clonelay = lay->open_video(lay->frame, lay->filename, false, true);
                }
            }
            if (mainmix->mouselayer->clonesetnr == -1) {
                mainmix->mouselayer->clonesetnr = mainmix->clonesets.size();
                //mainmix->firstlayers[mainmix->mouselayer->clonesetnr] = mainmix->mouselayer;      set in Layer::load_frame()
                std::unordered_set<Layer *> *uset = new std::unordered_set<Layer *>;
                mainmix->clonesets[mainmix->mouselayer->clonesetnr] = uset;
                mainmix->cloneprogresscount[mainmix->mouselayer->clonesetnr] = 0;
                uset->emplace(mainmix->mouselayer);
            }
            clonelay->clonesetnr = mainmix->mouselayer->clonesetnr;
            mainmix->clonesets[mainmix->mouselayer->clonesetnr]->emplace(clonelay);
            if (clonelay->ismask) {
                clonelay->parentlayer = mainmix->mouselayer->parentlayer;
            } else {
                clonelay->parentlayer = clonelay;
            }
        	clonelay->shiftx->value = mainmix->mouselayer->shiftx->value;
            clonelay->shifty->value = mainmix->mouselayer->shifty->value;
            clonelay->scale->value = mainmix->mouselayer->scale->value;
            clonelay->opacity->value = mainmix->mouselayer->opacity->value;
        	clonelay->iw = mainmix->mouselayer->iw;
        	clonelay->ih = mainmix->mouselayer->ih;
        	clonelay->set_aspectratio(clonelay->iw, clonelay->ih);
        }
		else if (options[k] == ASPECT_RATIO) {
            // set aspect ratio
			mainmix->mouselayer->aspectratio = (RATIO_TYPE)this->menuresults[0];
			if (mainmix->mouselayer->type == ELEM_IMAGE) {
				if (mainmix->mouselayer->loadedImage) {
					mainmix->mouselayer->set_aspectratio(
					    mainmix->mouselayer->loadedImage->getFrameWidth((int)mainmix->mouselayer->frame),
					    mainmix->mouselayer->loadedImage->getFrameHeight((int)mainmix->mouselayer->frame));
				}
				{
					std::lock_guard<std::mutex> lock(mainmix->mouselayer->decresult_mutex);
					mainmix->mouselayer->decresult->newdata = true;
				}
			}
			else if (mainmix->mouselayer->type == ELEM_NDI) {
                if (mainmix->mouselayer->iw > 0) {
                    mainmix->mouselayer->set_aspectratio(mainmix->mouselayer->iw, mainmix->mouselayer->ih);
                } else if (mainmix->mouselayer->ndisource && mainmix->mouselayer->ndiintex.getWidth() > 0) {
                    mainmix->mouselayer->set_aspectratio(mainmix->mouselayer->ndiintex.getWidth(),
                                                         mainmix->mouselayer->ndiintex.getHeight());
                } else if (mainmix->mouselayer->ndiparentlay && mainmix->mouselayer->ndiparentlay->ndiintex.getWidth() > 0) {
                    mainmix->mouselayer->set_aspectratio(mainmix->mouselayer->ndiparentlay->ndiintex.getWidth(),
                                                         mainmix->mouselayer->ndiparentlay->ndiintex.getHeight());
                }
            }
			else {
                if (mainmix->mouselayer->video_dec_ctx) {
                    mainmix->mouselayer->set_aspectratio(mainmix->mouselayer->vid_w(),
                                                         mainmix->mouselayer->vid_h());
                }
            }
		}
        else if (options[k] == FULL_SCREEN) {
        	// display layer fullscreen
        	mainprogram->fullscreen = 5;
        	mainprogram->fullscreenlay = mainmix->mouselayer;
        	mainprogram->leftmouse = false;
        }
        else if (options[k] == SHOW_DISPLAY) {
        	// show layer on external display
            // chosen output screen already used? re-use window
			if (!this->nomixtargets)
			{
				int currdisp = EWOC_DisplayIDToIndex(SDL_GetDisplayForWindow(this->mainwindow));
				int disp = this->menuresults[0] + (this->menuresults[0] >= currdisp);
				bool switched = false;
				for (int i = 0; i < takenentries.size(); i++) {
					if (takenentries[i]->screen == disp) {
						takenentries[i]->win->mixid = 4;
						takenentries[i]->win->lay = mainmix->mouselayer;
						switched = true;
					}
				}
				if (switched) {}
				else {
					int swoff = -1;
					for (int i = 0; i < currentries.size(); i++) {
						if (currentries[i]->screen == disp) {
							swoff = i;
							break;
						}
					}

					// stop output display of chosen mixwindow on chosen screen
					if (swoff != -1) {
						SDL_GL_MakeCurrent(currentries[swoff]->win->win, NULL);
						glFinish();
						SDL_GL_DestroyContext(currentries[swoff]->win->glc);
						SDL_HideWindow(currentries[swoff]->win->win);
						SDL_Delay(10);
						this->outputentries.erase(
								std::find(this->outputentries.begin(), this->outputentries.end(),
										  currentries[swoff]));
						delete currentries[swoff]->win;
					} else {
						// open new window on chosen output screen and start display thread (synced at end of the_loop)
						EWindow *mwin = new EWindow;
						mwin->mixid = 4;
						OutputEntry *entry = new OutputEntry;
						entry->screen = disp;
						entry->win = mwin;
						mwin->lay = mainmix->mouselayer;
						this->outputentries.push_back(entry);
						SDL_Rect rc1;
						SDL_GetDisplayBounds(EWOC_DisplayIndexToID(disp), &rc1);
						SDL_Rect rc2;
						SDL_GetDisplayUsableBounds(EWOC_DisplayIndexToID(disp), &rc2);
						mwin->w = rc1.w;
						mwin->h = rc1.h;
						SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
						SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
						mwin->win = this->grab_from_winpool(mwin->w, mwin->h);
						if (mwin->win == nullptr) {
							mwin->win = mainprogram->create_output_window([&]() {
								return SDL_CreateWindow(PROGRAM_NAME, mwin->w, mwin->h,
														SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN |
														SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS |
														SDL_WINDOW_HIGH_PIXEL_DENSITY);
							});
						}
						mainprogram->place_output_window(mwin->win, rc1);
						//SDL_RaiseWindow(this->mainwindow);
						this->mixwindows.push_back(mwin);
						maskmap_hide_pointer(mwin->win, true);   // (no mouse pointer on an output window)
						mwin->glc = SDL_GL_CreateContext(mwin->win);
						SDL_GL_MakeCurrent(mwin->win, mwin->glc);
						if (this->hdroutput) mwin->hdr = HdrPresent::attach(mwin->win, EWOC_DisplayIndexToID(disp));

						GLfloat vcoords1[8];
						GLfloat *p = vcoords1;
						*p++ = -1.0f;
						*p++ = 1.0f;
						*p++ = -1.0f;
						*p++ = -1.0f;
						*p++ = 1.0f;
						*p++ = 1.0f;
						*p++ = 1.0f;
						*p++ = -1.0f;
						GLfloat tcoords[] = {0.0f, 0.0f,
											 0.0f, 1.0f,
											 1.0f, 0.0f,
											 1.0f, 1.0f};
						glGenBuffers(1, &mwin->vbuf);
						glBindBuffer(GL_ARRAY_BUFFER, mwin->vbuf);
						glBufferData(GL_ARRAY_BUFFER, 32, vcoords1, GL_DYNAMIC_DRAW);
						glGenBuffers(1, &mwin->tbuf);
						glBindBuffer(GL_ARRAY_BUFFER, mwin->tbuf);
						glBufferData(GL_ARRAY_BUFFER, 32, tcoords, GL_DYNAMIC_DRAW);
						glGenVertexArrays(1, &mwin->vao);
						glBindVertexArray(mwin->vao);
						glBindBuffer(GL_ARRAY_BUFFER, mwin->vbuf);
						glEnableVertexAttribArray(0);
						glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
						glBindBuffer(GL_ARRAY_BUFFER, mwin->tbuf);
						glEnableVertexAttribArray(1);
						glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
						//SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);

						glUseProgram(this->ShaderProgram);

						std::thread vidoutput(output_video, mwin);
						vidoutput.detach();

						SDL_GL_MakeCurrent(this->mainwindow, glc);
					}
				}
			}
        }
        else if (options[k] == REC_REP) {
            // record and replace layer
            if (!mainmix->reclay && mainmix->mouselayer->ffglsourcenr == -1 && mainmix->mouselayer->isfsourcenr == -1 && mainmix->mouselayer->compsourcenr == -1) {
                if (mainmix->mouselayer->clips->size() == 1) {
                    if (!mainmix->recording[0]) {
                        // start recording layer with all effects, settings,... and replace with recorded video
                        mainmix->reclay = mainmix->mouselayer;
                        mainmix->reccodec = "hap";
                        mainmix->reckind = 0;
                        mainmix->recrep = true;
                        mainmix->start_recording();
                    } else {
                        mainmix->recording[0] = false;
                    }
                }
            }
        }
        else if (options[k] == TRIM_VIDEO) {
            // save the loop range of the video as a separate HAP video and replace the layer's video by it
            if (mainmix->mouselayer && mainmix->mouselayer->can_trim()) {
                mainmix->mouselayer->start_trim();
            }
        }
        else if (options[k] == MAPPING) {
            // the Mapping view: this layer on stored beamer masks
            if (mainmix->mouselayer) maskmap_enter_layer(mainmix->mouselayer);
        }
        else if (options[k] == SOURCE_PLUGIN) {
            // switch layer to generator type
            if (this->menuresults.size()) {
                // (a transition hands the source to a new layer without effects; in place, effects go unless kept)
                if (!mainmix->mouselayer->transition_wanted()) {
                    mainmix->mouselayer->drop_masks_unless_kept();   // (masks of effects first: before the effects go)
                    mainmix->mouselayer->drop_effects_unless_kept();
                }
                if (this->absources[this->menuresults[0]] >= 1000 && this->absources[this->menuresults[0]] < 2000) {
                    int ffglnr = this->absources[this->menuresults[0]] - 1000;
                    mainmix->mouselayer->set_ffglsource(ffglnr);
                }
                if (this->absources[this->menuresults[0]] >= 2000 && this->absources[this->menuresults[0]] < 3000) {
                    int isfnr = this->absources[this->menuresults[0]] - 2000;
                    mainmix->mouselayer->set_isfsource(isfnr);
                }
                if (this->absources[this->menuresults[0]] >= 3000 && this->absources[this->menuresults[0]] < 4000) {
                    int compnr = this->absources[this->menuresults[0]] - 3000;
                    mainmix->mouselayer->set_compsource(compnr);
                }
                // (with a layer transition the source went to a new layer: this one is still shown, wiping out, and keeps
                // its NDI source until it is swapped out)
                bool wipingout = false;
                for (int m = 0; m < 12 && !wipingout; m++) {
                    std::vector<std::vector<Layer*>> &pend = m < 4 ? mainmix->swapmap[m] : (m < 8 ? mainmix->swapmaskmap[m - 4] : mainmix->swapmaskeffmap[m - 8]);
                    for (std::vector<Layer*> &lv : pend) {
                        if (lv.size() > 1 && lv[0] == mainmix->mouselayer && lv[1] && lv[1]->trans) {
                            wipingout = true;
                            break;
                        }
                    }
                }
                if (!wipingout && mainmix->mouselayer->ndisource != nullptr) {
                    mainmix->mouselayer->ndisource->releaseReference();
                    mainmix->mouselayer->ndisource = nullptr;
                }
            }
        }
        else if (options[k] == NDI_SOURCE) {
            // select NDI source
            set_ndi(mainmix->mouselayer);
        }
        else if (options[k] == NDI_OUTPUT) {
            if (mainmix->mouselayer->ndioutput == nullptr) {
                // create NDI output
            	int count = 1;
            	std::string name = "";
            	while (1) {
            		if (!mainprogram->takennumbers.contains(count)) {
            			mainprogram->takennumbers.emplace(count);
            			name = "EWOCvj2 - Layer " + std::to_string(count);
            			break;
            		}
            		count++;
                }
            	mainmix->mouselayer->ndioutput = mainprogram->ndimanager.createOutput(name,
                                                                                      mainprogram->ow[!mainprogram->prevmodus],
                                                                                      mainprogram->oh[!mainprogram->prevmodus],
                                                                                      30.0f);
            	mainmix->mouselayer->ndioutput->number = count;
            	mainmix->mouselayer->ndiaspected = false;
                mainmix->mouselayer->ndioutput->startStream();
            }
            else {
                mainmix->mouselayer->ndioutput->stopStream();
                mainmix->mouselayer->ndioutput = nullptr;
            }
        }
        else if (options[k] == HAP_ENCODE) {
            BinElement *binel = new BinElement;
            binel->bin = nullptr;
            binel->type = ELEM_FILE;
            binel->path = mainmix->mouselayer->filename;
            binel->relpath = safe_relative(mainmix->mouselayer->filename, this->project->binsdir);
            if (mainmix->mouselayer->isclone) {
                mainmix->mouselayer = mainmix->firstlayers[mainmix->mouselayer->clonesetnr];
            }
            binel->otflay = mainmix->mouselayer;
            mainmix->mouselayer->hapbinel = binel;
            binsmain->hap_binel(binel, nullptr);
        }
#ifdef LINUX
        else if (options[k] == V4L2_LOOPBACK) {  // reminder : test
            // start up v4l2 loopback device (when one was picked in the submenu)
            if (!this->menuresults.empty() && this->loopbackmenu && this->menuresults[0] >= 0 &&
                this->menuresults[0] < (int)this->loopbackmenu->entries.size()) {
                std::string device = this->loopbackmenu->entries[this->menuresults[0]];
                device = device.substr(2, device.size() - 2);
                this->v4l2_start_device(device, tex);
            }
        }
#endif
	}

	if (forceopt < 0 && this->menuchosen) {
		this->menuchosen = false;
		this->menuactivation = 0;
		this->menuresults.clear();
        this->recundo = true;
	}
}

void Program::handle_newlaymenu() {
	if (this->newlaymenu->state > 1) {
		if (!this->submenuscreated) {
			create_ndi_submenu();
			this->submenuscreated = true;
		}
	}
	int k = -1;
	k = mainprogram->handle_menu(mainprogram->newlaymenu);
	if (k > -1) {
		bool comp =!mainprogram->prevmodus;
		std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][mainmix->mousedeck] ? mainmix->editedmask[comp][mainmix->mousedeck]->masks : choose_layers(mainmix->mousedeck);
		std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][mainmix->mousedeck] ? mainmix->editedmaskeff[comp][mainmix->mousedeck]->masks : lvecpre;
		if (this->newlayoptions[k] == CONNECT_LIVE) {
			if (mainprogram->menuresults.size()) {
				if (mainprogram->menuresults[0] > 0) {
					mainmix->mouselayer = mainmix->add_layer(lvec, lvec.size());
					mainmix->mouselayer->ismask = lvec[0]->ismask;
					// (a toplevel layer is its own parent; only masks share the parent of their stack)
					mainmix->mouselayer->parentlayer = lvec[0]->ismask ? lvec[0]->parentlayer : mainmix->mouselayer;
					mainmix->mouselayer->parenteffect = lvec[0]->parenteffect;
#ifdef WINDOWS
					std::string livename = "video=" + mainprogram->devices[mainprogram->menuresults[0]];
#elif defined(LINUX)
                    std::string livename = mainprogram->devvideomap[mainprogram->livemenu->entries[mainprogram->menuresults[0]]];
#elif defined(MACOS)
                    std::string livename = mainprogram->devvideomap[mainprogram->livemenu->entries[mainprogram->menuresults[0]]];
#else
                    std::string livename;
#endif
					mainmix->mouselayer->set_live_base(livename);
				}
			}
		}
		 if (this->newlayoptions[k] == OPEN_STACK) {
			mainprogram->pathto = "OPENFILESSTACK";
			mainmix->addlay = true;
			mainmix->mouselayer = nullptr;
			std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "", mainprogram->currfilesdir_checked());
			filereq.detach();
		}
		else if (this->newlayoptions[k] == NEW_DECK) {
			mainmix->new_file(mainmix->mousedeck, 1, true);
		}
		else if (this->newlayoptions[k] == OPEN_DECK) {
			mainprogram->pathto = "OPENDECK";
			std::thread filereq(&Program::get_inname, mainprogram, "Open deck file", "application/ewocvj2-deck", std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (this->newlayoptions[k] == SAVE_DECK) {
			mainprogram->pathto = "SAVEDECK";
			std::thread filereq(&Program::get_outname, mainprogram, "Save deck file", "application/ewocvj2-deck", std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (this->newlayoptions[k] == NEW_MIX) {
			mainmix->new_file(2, 1, true);
		}
		else if (this->newlayoptions[k] == OPEN_MIX) {
			mainprogram->pathto = "OPENMIX";
			std::thread filereq(&Program::get_inname, mainprogram, "Open mix file", "application/ewocvj2-mix", std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
			filereq.detach();
		}
		else if (this->newlayoptions[k] == SAVE_MIX) {
			mainprogram->pathto = "SAVEMIX";
			std::thread filereq(&Program::get_outname, mainprogram, "Save mix file", "application/ewocvj2-mix", std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
			filereq.detach();
		}
         else if (this->newlayoptions[k] == SOURCE_PLUGIN) {
             // switch layer to generator type
         	 Layer *lay = mainmix->add_layer(lvec, lvec.size());
         	 lay->ismask = lvec[0]->ismask;
         	 // (a toplevel layer is its own parent; only masks share the parent of their stack)
         	 lay->parentlayer = lvec[0]->ismask ? lvec[0]->parentlayer : lay;
         	 lay->parenteffect = lvec[0]->parenteffect;
             if (this->menuresults.size()) {
                 if (this->absources[this->menuresults[0]] >= 1000 && this->absources[this->menuresults[0]] < 2000) {
                     int ffglnr = this->absources[this->menuresults[0]] - 1000;
                     lay->set_ffglsource(ffglnr);
                 }
                 if (this->absources[this->menuresults[0]] >= 2000 && this->absources[this->menuresults[0]] < 3000) {
                     int isfnr = this->absources[this->menuresults[0]] - 2000;
                     lay->set_isfsource(isfnr);
                 }
                 if (this->absources[this->menuresults[0]] >= 3000 && this->absources[this->menuresults[0]] < 4000) {
                     int compnr = this->absources[this->menuresults[0]] - 3000;
                     lay->set_compsource(compnr);
                 }
                 if (lay->ndisource != nullptr) {
                     lay->ndisource->releaseReference();
                     lay->ndisource = nullptr;
                 }
             }
         }
         else if (this->newlayoptions[k] == NDI_SOURCE) {
             // select NDI source
         	 if (this->menuresults.size()) {
	         	 bool comp =!mainprogram->prevmodus;
         	 	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][mainmix->mousedeck] ? mainmix->editedmask[comp][mainmix->mousedeck]->masks : choose_layers(mainmix->mousedeck);
         	 	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][mainmix->mousedeck] ? mainmix->editedmaskeff[comp][mainmix->mousedeck]->masks : lvecpre;
         	 	Layer *lay = mainmix->add_layer(lvec, lvec.size());
         	 	lay->ismask = lvec[0]->ismask;
         	 	lay->parentlayer = lvec[0]->ismask ? lvec[0]->parentlayer : lay;
         	 	lay->parenteffect = lvec[0]->parenteffect;
         	 	set_ndi(lay);
         	 }
         }
	}


	if (mainprogram->menuchosen) {
		mainprogram->menuchosen = false;
		mainprogram->menuactivation = 0;
		mainprogram->menuresults.clear();
        mainprogram->recundo = true;
	}
}

void Program::handle_clipmenu() {
	int k = -1;
	// Draw and Program::handle clipmenu
	k = mainprogram->handle_menu(mainprogram->clipmenu);
	if (k > -1) {
		if (k == 0) {
			mainprogram->clipfilesclip = mainmix->mouseclip;
			mainprogram->clipfileslay = mainmix->mouselayer;
			mainprogram->pathto = "OPENFILESCLIP";
			std::thread filereq(&Program::get_multinname, mainprogram, "Open clip video file", "", mainprogram->currfilesdir_checked());
			filereq.detach();
		}
		if (k == 1) {
			int pos = std::find(mainmix->mouselayer->clips->begin(), mainmix->mouselayer->clips->end(), mainmix->mouseclip) - mainmix->mouselayer->clips->begin();
			if (pos < mainmix->mouselayer->clips->size() - 1)
			{
				mainmix->mouselayer->clips->erase(mainmix->mouselayer->clips->begin() + pos);
				delete mainmix->mouseclip;
			}
		}
		if (mainprogram->menuchosen) {
			mainprogram->menuchosen = false;
			mainprogram->menuactivation = 0;
			mainprogram->menuresults.clear();
            mainprogram->recundo = true;
		}
	}
}

void Program::handle_mainmenu() {
    this->create_auinmenu();
	int k = -1;
	// Draw and Program::handle mainmenu
	k = this->handle_menu(this->mainmenu);
	if (k == 0) {
		this->pathto = "NEWPROJECT";
		std::string reqdir = this->projdir;
		if (reqdir.substr(0, 1) == ".") reqdir.erase(0, 2);
		std::string path;
        std::string name = "Untitled_0";
        int count = 0;
        while (1) {
            path = this->projdir + name;
            if (!exists(path)) {
                break;
            }
            count++;
            name = remove_version(name) + "_" + std::to_string(count);
        }
		std::thread filereq(&Program::get_outname, this, "New project", "application/ewocvj2-project", std::filesystem::absolute(reqdir + name).generic_string());
		filereq.detach();
	}
	else if (k == 1) {
		this->pathto = "OPENPROJECT";
        std::thread filereq(&Program::get_inname, this, "Open project", "application/ewocvj2-project", std::filesystem::canonical(this->currprojdir).generic_string());
        filereq.detach();
	}
	else if (k == 2) {
        if (this->project->path.find("autosave") != std::string::npos) {
            this->path = this->project->bupp;
            this->pathto = "SAVEPROJECT";
        }
        else {
            this->project->save(this->project->path);
        }
	}
	else if (k == 3) {
		this->pathto = "SAVEPROJECT";
        std::string path = find_unused_filename(basename(this->project->path), this->currprojdir, "");
		std::thread filereq(&Program::get_outname, this, "Save project file", "", path);
		filereq.detach();
	}
    else if (k == 4) {
        // load autosave
        this->pathto = "OPENAUTOSAVE";
        std::thread filereq(&Program::get_inname, this, "Open autosaved project", "application/ewocvj2-project", std::filesystem::canonical(this->project->autosavedir).generic_string());
        filereq.detach();
    }
	else if (k == 5) {
		mainmix->new_state();
	}
     else if (k == 6) {
		if (!this->prefon) {
			this->prefon = true;
			this->enteringprefs = true;
			// consume the click that opened this window so it isn't
			// immediately reinterpreted as a click inside the new window
			this->leftmouse = false;

            std::string tt = "EWOCvj2 Preferences";
            this->show_aux_window_to_front(tt, this->prefwindow);

            for (int i = 0; i < this->prefs->items.size(); i++) {
				PrefCat* item = this->prefs->items[i];
				if (item->name != "Invisible") item->box->upvtxtoscr();
			}
		}
		else {
			SDL_RaiseWindow(this->prefwindow);
		}
	}
	else if (k == 7) {
		if (!this->midipresets) {
			this->midipresets = true;
			this->leftmouse = false;

            std::string tt = "Tune MIDI";
            this->show_aux_window_to_front(tt, this->config_midipresetswindow);

            this->tmcat[0]->upvtxtoscr();
            this->tmcat[1]->upvtxtoscr();
            this->tmcat[2]->upvtxtoscr();
            this->tmcat[3]->upvtxtoscr();
            this->tmset[0]->upvtxtoscr();
            this->tmset[1]->upvtxtoscr();
            this->tmset[2]->upvtxtoscr();
            this->tmset[3]->upvtxtoscr();
            this->tmscratch1->upvtxtoscr();
            this->tmscratch2->upvtxtoscr();
			this->tmfreeze->upvtxtoscr();
			this->tmplay->upvtxtoscr();
			this->tmbackw->upvtxtoscr();
			this->tmfrforw->upvtxtoscr();
			this->tmfrbackw->upvtxtoscr();
			this->tmspeed->upvtxtoscr();
			this->tmspeedzero->upvtxtoscr();
            this->tmopacity->upvtxtoscr();
            this->tmcross->upvtxtoscr();
		}
		else {
			SDL_RaiseWindow(this->config_midipresetswindow);
		}
	}
    else if (k == 8) {  // reminder : move to preferences
        if (this->menuresults.size()) {
            this->auinitialized = false;
            this->audevice = this->auindevices[this->menuresults[0]];
            this->audioinit = true;
            for (PrefCat *cat : this->prefs->items) {
                for (PrefItem *item: cat->items) {
                    if (item->name == "Audio input device") {
                        item->audevice = this->audevice;
                    }
                }
            }
            this->prefs->save();
        }
    }
    else if (k == 9) {
        // the optional AI install screen, drawn over the running program by the_loop()
        this->displayplugins = 1;
        this->aiinstallscroll = 0;
        this->leftmouse = false;
    }
    else if (k == 10) {
        this->quitting = "quitted";
    }

	if (this->menuchosen) {
		this->menuchosen = false;
		this->menuactivation = 0;
		this->menuresults.clear();
        mainprogram->recundo = true;
	}
}

void Program::handle_shelfmenu(int forcek) {
	int k = -1;
	// Draw and Program::handle shelfmenu
	// forcek >= 0 (OSC): carry out this entry on mainmix->mouseshelf / mouseshelfelem as if it had been chosen
	if (forcek > -1) k = forcek;
	else k = mainprogram->handle_menu(mainprogram->shelfmenu);
	if (k == 0) {
	    // open media into shelf
        mainprogram->pathto = "OPENFILESSHELF";
        std::thread filereq(&Program::get_multinname, mainprogram, "Load media in shelf", "", mainprogram->currfilesdir_checked());
        filereq.detach();
    }
    else if (k == 1) {
        // new shelf
        mainmix->mouseshelf->erase();
        for (auto elem: mainmix->mouseshelf->elements) {
            elem->kill_clayers();
        }
    }
	else if (k == 2) {
		mainprogram->pathto = "OPENSHELF";
		std::thread filereq(&Program::get_inname, mainprogram, "Open shelf file", "application/ewocvj2-shelf", std::filesystem::canonical(mainprogram->currshelfdir).generic_string());
		filereq.detach();
	}
	else if (k == 3) {
		mainprogram->pathto = "SAVESHELF";
		std::thread filereq(&Program::get_outname, mainprogram, "Save shelf file", "application/ewocvj2-shelf", std::filesystem::canonical(mainprogram->currshelfdir).generic_string());
		filereq.detach();
	}
	else if (k == 4 || k == 5) {
		// insert one of current decks into shelf element
		std::string path = find_unused_filename(basename(mainprogram->project->path), mainprogram->temppath, ".deck");
		mainmix->mousedeck = k - 4;
		mainmix->save_deck(path, false, true);
		mainmix->mouseshelf->insert_deck(path, k - 4, mainmix->mouseshelfelem);
        mainmix->mouseshelf->elements[mainmix->mouseshelfelem]->kill_clayers();
	}
	else if (k == 6) {
		// insert current mix into shelf element
        std::string path = find_unused_filename(basename(mainprogram->project->path), mainprogram->temppath, ".mix");
		mainmix->save_mix(path, mainprogram->prevmodus, false);
		mainmix->mouseshelf->insert_mix(path, mainmix->mouseshelfelem);
        mainmix->mouseshelf->elements[mainmix->mouseshelfelem]->kill_clayers();
	}
	else if (k == 7) {
		// insert entire shelf in a bin block
		binsmain->insertshelf = mainmix->mouseshelf;
		mainprogram->binsroom = true;
	}
    else if (k == 8) {
        // start renaming shelf element
        ShelfElement *elem = mainmix->mouseshelf->elements[mainmix->mouseshelfelem];
        mainprogram->renamingshelfelem = elem;
        mainprogram->renamingshelfelem->oldname = mainprogram->renamingshelfelem->name;
        std::string name = elem->name;
        mainprogram->inputtext = name;
        mainprogram->cursorpos0 = mainprogram->inputtext.length();
        SDL_StartTextInput(mainprogram->mainwindow);
        mainprogram->renaming = EDIT_SHELFELEMNAME;
    }
    else if (k == 9) {
        ShelfElement *elem = mainmix->mouseshelf->elements[mainmix->mouseshelfelem];
        elem->name = "";
        elem->path = "";
        elem->type = ELEM_FILE;
        elem->quantbeats = 0.0f; elem->thumbframe = 0.0f;
        blacken(elem->tex);
        blacken(elem->oldtex);
        elem->button->unregister_midi();
        elem->button->midi[0] = -1;
        elem->button->midi[1] = -1;
        elem->button->midiport = "";
        elem->kill_clayers();
    }
    else if (k == 10) {
        // quantize the launches of this element to the beat: the choice of the beatmenu, 0 being off
        if (mainprogram->menuresults.size()) {
            ShelfElement *elem = mainmix->mouseshelf->elements[mainmix->mouseshelfelem];
            int r = mainprogram->menuresults[0];
            elem->quantbeats = (r <= 0) ? 0.0f : pow(2, r - 1) / 2.0f;
        }
    }

	if (forcek < 0 && mainprogram->menuchosen) {
		mainprogram->menuchosen = false;
		mainprogram->menuactivation = 0;
		mainprogram->menuresults.clear();
        mainprogram->recundo = true;
	}
}

void Program::handle_filemenu() {
	int k = -1;
	// Draw and Program::handle filemenu
	if (mainprogram->filemenu->state > 1) {
		// make menus with layer numbers, one for each deck
		bool comp =!mainprogram->prevmodus;
		std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][0] ? mainmix->editedmask[comp][0]->masks : choose_layers(0);
		std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][0] ? mainmix->editedmaskeff[comp][0]->masks : lvecpre;
		std::vector<std::string> laylist1;
		for (int i = 0; i < lvec.size() + 1; i++) {
			laylist1.push_back("Layer slot " + std::to_string(i + 1));
		}
		mainprogram->make_menu("laylistmenu1", mainprogram->laylistmenu1, laylist1);
		std::vector<Layer*> &lvecpre2 = mainmix->editedmask[comp][1] ? mainmix->editedmask[comp][1]->masks : choose_layers(1);
		std::vector<Layer*> &lvec2 = mainmix->editedmaskeff[comp][1] ? mainmix->editedmaskeff[comp][1]->masks : lvecpre2;
		std::vector<std::string> laylist2;
		for (int i = 0; i < lvec2.size() + 1; i++) {
			laylist2.push_back("Layer slot " + std::to_string(i + 1));
		}
        mainprogram->make_menu("laylistmenu2", mainprogram->laylistmenu2, laylist2);
        laylist1.pop_back();
        mainprogram->make_menu("laylistmenu3", mainprogram->laylistmenu3, laylist1);
        laylist2.pop_back();
        mainprogram->make_menu("laylistmenu4", mainprogram->laylistmenu4, laylist2);
	}

	k = mainprogram->handle_menu(mainprogram->filemenu);
	if (k == 0) {
        if (mainprogram->menuresults.size()) {
            if (mainprogram->menuresults[0] == 0) {
                // new project
                mainprogram->pathto = "NEWPROJECT";
                std::string reqdir = mainprogram->projdir;
                if (reqdir.substr(0, 1) == ".") reqdir.erase(0, 2);
                std::string path;
                std::string name = "Untitled";
                int count = 0;
                while (1) {
                    path = mainprogram->projdir + name + ".ewocvj";
                    if (!exists(path)) {
                        break;
                    }
                    count++;
                    name = remove_version(name) + "_" + std::to_string(count);
                }
                std::thread filereq(&Program::get_outname, mainprogram, "New project", "application/ewocvj2-project",
                                    std::filesystem::absolute(reqdir + name).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 1) {
                // new mix
                mainmix->new_file(2, 1, true);
            } else if (mainprogram->menuresults[0] == 2) {
                // new deck in deck A
                mainmix->new_file(0, 1, true);
            } else if (mainprogram->menuresults[0] == 3) {
                // open deck in deck B
                mainmix->new_file(1, 1, true);
            } else if (mainprogram->menuresults[0] == 4) {
                // open new layer in deck A
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][0] ? mainmix->editedmask[comp][0]->masks : choose_layers(0);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][0] ? mainmix->editedmaskeff[comp][0]->masks : lvecpre;
            	mainmix->add_layer(lvec, mainprogram->menuresults[1]);
            } else if (mainprogram->menuresults[0] == 5) {
                // open new layer in deck B
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][1] ? mainmix->editedmask[comp][1]->masks : choose_layers(1);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][1] ? mainmix->editedmaskeff[comp][1]->masks : lvecpre;
            	mainmix->add_layer(lvec, mainprogram->menuresults[1]);
            }
        }
	}
	else if (k == 1) {
        if (mainprogram->menuresults.size()) {
            if (mainprogram->menuresults[0] == 0) {
                mainprogram->pathto = "OPENPROJECT";
                std::thread filereq(&Program::get_inname, mainprogram, "Open project", "application/ewocvj2-project",
                                    std::filesystem::canonical(mainprogram->currprojdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 1) {
                // open mix file
                mainprogram->pathto = "OPENMIX";
                std::thread filereq(&Program::get_inname, mainprogram, "Open mix file", "application/ewocvj2-mix",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 2) {
                // open deck file in deck A
                mainmix->mousedeck = 0;
                mainprogram->pathto = "OPENDECK";
                std::thread filereq(&Program::get_inname, mainprogram, "Open deck file", "application/ewocvj2-deck",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 3) {
                // open deck file in deck B
                mainmix->mousedeck = 1;
                mainprogram->pathto = "OPENDECK";
                std::thread filereq(&Program::get_inname, mainprogram, "Open deck file", "application/ewocvj2-deck",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 4) {
                // open files in deck A
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][0] ? mainmix->editedmask[comp][0]->masks : choose_layers(0);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][0] ? mainmix->editedmaskeff[comp][0]->masks : lvecpre;
            	mainmix->mousedeck = 0;
                mainprogram->pathto = "OPENFILESLAYER";
                if (mainprogram->menuresults[1] == lvec.size()) {
                    mainmix->addlay = true;
                } else {
                    mainprogram->loadlay = lvec[mainprogram->menuresults[1]];
                }
                std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "",
                                    mainprogram->currfilesdir_checked());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 5) {
                // open files in layer in deck B
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][1] ? mainmix->editedmask[comp][1]->masks : choose_layers(1);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][1] ? mainmix->editedmaskeff[comp][1]->masks : lvecpre;
            	mainmix->mousedeck = 1;
                mainprogram->pathto = "OPENFILESLAYER";
                if (mainprogram->menuresults[1] == lvec.size()) {
                    mainmix->addlay = true;
                } else {
                    mainprogram->loadlay = lvec[mainprogram->menuresults[1]];
                }
                std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "",
                                    mainprogram->currfilesdir_checked());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 6) {
                // open files in in deck A
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][0] ? mainmix->editedmask[comp][0]->masks : choose_layers(0);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][0] ? mainmix->editedmaskeff[comp][0]->masks : lvecpre;
            	mainmix->mousedeck = 0;
                mainprogram->pathto = "OPENFILESQUEUE";
                std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "",
                                    mainprogram->currfilesdir_checked());
                filereq.detach();
                if (mainprogram->menuresults[1] == lvec.size()) {
                    mainmix->addlay = true;
                } else {
                    mainprogram->loadlay = lvec[mainprogram->menuresults[1]];
                }
            } else if (mainprogram->menuresults[0] == 7) {
                // open files in layer in deck B
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][1] ? mainmix->editedmask[comp][1]->masks : choose_layers(1);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][1] ? mainmix->editedmaskeff[comp][1]->masks : lvecpre;
            	mainmix->mousedeck = 1;
                mainprogram->pathto = "OPENFILESQUEUE";
                std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "",
                                    mainprogram->currfilesdir_checked());
                filereq.detach();
                if (mainprogram->menuresults[1] == lvec.size()) {
                    mainmix->addlay = true;
                } else {
                    mainprogram->loadlay = lvec[mainprogram->menuresults[1]];
                }
            }
        }
	}
	else if (k == 2) {
        if (mainprogram->menuresults.size()) {
            if (mainprogram->menuresults[0] == 0) {
                mainprogram->pathto = "SAVEPROJECT";
                std::string path = find_unused_filename(basename(mainprogram->project->path), mainprogram->currprojdir,
                                                        "");
                std::thread filereq(&Program::get_outname, mainprogram, "Save project file",
                                    "application/ewocvj2-project", path);
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 1) {
                mainprogram->pathto = "SAVEMIX";
                std::thread filereq(&Program::get_outname, mainprogram, "Open mix file", "application/ewocvj2-mix",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 2) {
                mainmix->mousedeck = 0;
                mainprogram->pathto = "SAVEDECK";
                std::thread filereq(&Program::get_outname, mainprogram, "Save deck file", "application/ewocvj2-deck",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 3) {
                mainmix->mousedeck = 1;
                mainprogram->pathto = "SAVEDECK";
                std::thread filereq(&Program::get_outname, mainprogram, "Save deck file", "application/ewocvj2-deck",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 4) {
                // save layer from deck A
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][0] ? mainmix->editedmask[comp][0]->masks : choose_layers(0);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][0] ? mainmix->editedmaskeff[comp][0]->masks : lvecpre;
            	mainmix->mouselayer = lvec[mainprogram->menuresults[1]];
                mainprogram->pathto = "SAVELAYFILE";
                std::thread filereq(&Program::get_outname, mainprogram, "Save layer file", "application/ewocvj2-layer",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            } else if (mainprogram->menuresults[0] == 5) {
                // save layer from deck B
            	bool comp =!mainprogram->prevmodus;
            	std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][1] ? mainmix->editedmask[comp][1]->masks : choose_layers(1);
            	std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][1] ? mainmix->editedmaskeff[comp][1]->masks : lvecpre;
                mainmix->mouselayer = lvec[mainprogram->menuresults[1]];
                mainprogram->pathto = "SAVELAYFILE";
                std::thread filereq(&Program::get_outname, mainprogram, "Save layer file", "application/ewocvj2-layer",
                                    std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
                filereq.detach();
            }
        }
	}
    else if (k == 3) {
        if (this->project->path.find("autosave") != std::string::npos) {
            this->path = this->project->bupp;
            this->pathto = "SAVEPROJECT";
        }
        else {
            this->project->save(this->project->path);
        }
    }
    else if (k == 4) {
        mainprogram->quitting = "quitted";
    }

	if (mainprogram->menuchosen) {
		mainprogram->menuchosen = false;
		mainprogram->menuactivation = 0;
		mainprogram->menuresults.clear();
        mainprogram->recundo = true;
	}
}

void Program::handle_editmenu() {
    this->create_auinmenu();
    int k = -1;
    // Draw and Program::handle editmenu
    k = mainprogram->handle_menu(mainprogram->editmenu);
    if (k == 0) {
        if (!this->prefon) {
            this->prefon = true;
        	this->enteringprefs = true;
            this->leftmouse = false;

            std::string tt = "EWOCvj2 Preferences";
            this->show_aux_window_to_front(tt, this->prefwindow);

            for (int i = 0; i < this->prefs->items.size(); i++) {
                PrefCat* item = this->prefs->items[i];
                if (item->name != "Invisible") item->box->upvtxtoscr();
            }
        }
        else {
            SDL_RaiseWindow(this->prefwindow);
        }
    }
    else if (k == 1) {
        if (!mainprogram->midipresets) {
            mainprogram->leftmouse = false;

            std::string tt = "Tune MIDI";
            mainprogram->show_aux_window_to_front(tt, mainprogram->config_midipresetswindow);

            mainprogram->tmcat[0]->upvtxtoscr();
            mainprogram->tmcat[1]->upvtxtoscr();
            mainprogram->tmcat[2]->upvtxtoscr();
            mainprogram->tmcat[3]->upvtxtoscr();
            mainprogram->tmset[0]->upvtxtoscr();
            mainprogram->tmset[1]->upvtxtoscr();
            mainprogram->tmset[2]->upvtxtoscr();
            mainprogram->tmset[3]->upvtxtoscr();
            mainprogram->tmscratch1->upvtxtoscr();
            mainprogram->tmscratch2->upvtxtoscr();
            mainprogram->tmfreeze->upvtxtoscr();
            mainprogram->tmscrinvert->upvtxtoscr();
            mainprogram->tmplay->upvtxtoscr();
            mainprogram->tmbackw->upvtxtoscr();
            mainprogram->tmfrforw->upvtxtoscr();
            mainprogram->tmfrbackw->upvtxtoscr();
            mainprogram->tmspeed->upvtxtoscr();
            mainprogram->tmspeedzero->upvtxtoscr();
            mainprogram->tmopacity->upvtxtoscr();
            mainprogram->tmcross->upvtxtoscr();

            mainprogram->midipresets = true;
        }
        else {
            SDL_RaiseWindow(mainprogram->config_midipresetswindow);
        }
    }
    else if (k == 2) {  // reminder : move to preferences
        if (this->menuresults.size()) {
            this->auinitialized = false;
            this->audevice = this->auindevices[this->menuresults[0]];
            this->audioinit = true;
            for (PrefCat *cat : this->prefs->items) {
                for (PrefItem *item: cat->items) {
                    if (item->name == "Audio input device") {
                        item->audevice = this->audevice;
                    }
                }
            }
            this->prefs->save();
        }
    }
    else if (k == 3) {
        // the optional AI install screen, drawn over the running program by the_loop()
        this->displayplugins = 1;
        this->aiinstallscroll = 0;
        this->leftmouse = false;
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_roommenu()
{
	std::vector<std::string> rooms;
	this->roommenuoptions.clear();
	if (!this->mixroom)
	{
		rooms.push_back("Mix room");
		this->roommenuoptions.push_back(ROOM_MIX);
	}
	if (!this->binsroom)
	{
		rooms.push_back("Bins room");
		this->roommenuoptions.push_back(ROOM_BINS);
	}
	if (mainstyleroom->reconetInstalled && !this->styleroom) {
		rooms.push_back("Style room");
		this->roommenuoptions.push_back(ROOM_STYLE);
	}
	if (mainvideogenroom->anyBackendInstalled() && !this->genroom) {
		rooms.push_back("Gen room");
		this->roommenuoptions.push_back(ROOM_GEN);
	}
	if (mainsegmentationroom->samInstalled && !this->segmentationroom) {
		rooms.push_back("Segment room");
		this->roommenuoptions.push_back(ROOM_SEGMENT);
	}
	mainprogram->make_menu("roommenu", mainprogram->roommenu, rooms);

	int k = -1;
	// Draw and Program::handle editmenu
	k = mainprogram->handle_menu(mainprogram->roommenu);
	if (k > -1)
	{
		if (this->roommenuoptions[k] == ROOM_MIX)
		{
			mainprogram->mixroom = true;
			mainprogram->binsroom = false;
			mainprogram->styleroom = false;
			mainprogram->genroom = false;
			mainprogram->segmentationroom = false;
		}
		else if (this->roommenuoptions[k] == ROOM_BINS)
		{
			mainprogram->mixroom = false;
			mainprogram->binsroom = true;
			mainprogram->styleroom = false;
			mainprogram->genroom = false;
			mainprogram->segmentationroom = false;
		}
		else if (this->roommenuoptions[k] == ROOM_STYLE)
		{
			mainprogram->mixroom = false;
			mainprogram->binsroom = false;
			mainprogram->styleroom = true;
			mainprogram->genroom = false;
			mainprogram->segmentationroom = false;
		}
		else if (this->roommenuoptions[k] == ROOM_GEN)
		{
			mainprogram->mixroom = false;
			mainprogram->binsroom = false;
			mainprogram->styleroom = false;
			mainprogram->genroom = true;
			mainprogram->segmentationroom = false;
		}
		else if (this->roommenuoptions[k] == ROOM_SEGMENT)
		{
			mainprogram->mixroom = false;
			mainprogram->binsroom = false;
			mainprogram->styleroom = false;
			mainprogram->genroom = false;
			mainprogram->segmentationroom = true;
		}

		if (mainprogram->menuchosen) {
			mainprogram->menuchosen = false;
			mainprogram->menuactivation = 0;
			mainprogram->menuresults.clear();
			mainprogram->recundo = true;
		}
	}
}

void open_url_in_browser(const std::string& url) {
#ifdef WINDOWS
    std::thread([url]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }).detach();
#elif defined(MACOS)
    std::thread([url]() {
        system(("open \"" + url + "\"").c_str());
    }).detach();
#elif defined(LINUX)
    std::thread([url]() {
        system(("xdg-open \"" + url + "\"").c_str());
    }).detach();
#endif
}

void Program::handle_helpmenu() {
    int k = -1;
    k = mainprogram->handle_menu(mainprogram->helpmenu);
    if (k == 0) {
        open_url_in_browser("http://www.ewocprojects.com/build");
    }
    else if (k == 1) {
        open_url_in_browser("https://github.com/paleajed/EWOCvj2/issues");
    }
    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

// === Menu actions (native macOS menu bar — see MacMenuBar.mm) ===
// Same logic as the corresponding branches in handle_filemenu()/
// handle_editmenu()/handle_roommenu()/handle_helpmenu() above, extracted
// into directly callable methods since the native menu bar has no
// menuresults/menuchosen click-state-machine to drive those handlers with.

void Program::menuNewProject() {
    mainprogram->pathto = "NEWPROJECT";
    std::string reqdir = mainprogram->projdir;
    if (reqdir.substr(0, 1) == ".") reqdir.erase(0, 2);
    std::string path;
    std::string name = "Untitled";
    int count = 0;
    while (1) {
        path = mainprogram->projdir + name + ".ewocvj";
        if (!exists(path)) {
            break;
        }
        count++;
        name = remove_version(name) + "_" + std::to_string(count);
    }
    std::thread filereq(&Program::get_outname, mainprogram, "New project", "application/ewocvj2-project",
                        std::filesystem::absolute(reqdir + name).generic_string());
    filereq.detach();
}

void Program::menuNewMix() {
    mainmix->new_file(2, 1, true);
}

void Program::menuNewDeckA() {
    mainmix->new_file(0, 1, true);
}

void Program::menuNewDeckB() {
    mainmix->new_file(1, 1, true);
}

void Program::menuOpenProject() {
    mainprogram->pathto = "OPENPROJECT";
    std::thread filereq(&Program::get_inname, mainprogram, "Open project", "application/ewocvj2-project",
                        std::filesystem::canonical(mainprogram->currprojdir).generic_string());
    filereq.detach();
}

void Program::menuOpenMix() {
    mainprogram->pathto = "OPENMIX";
    std::thread filereq(&Program::get_inname, mainprogram, "Open mix file", "application/ewocvj2-mix",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

void Program::menuOpenDeckA() {
    mainmix->mousedeck = 0;
    mainprogram->pathto = "OPENDECK";
    std::thread filereq(&Program::get_inname, mainprogram, "Open deck file", "application/ewocvj2-deck",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

void Program::menuOpenDeckB() {
    mainmix->mousedeck = 1;
    mainprogram->pathto = "OPENDECK";
    std::thread filereq(&Program::get_inname, mainprogram, "Open deck file", "application/ewocvj2-deck",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

void Program::menuSaveProjectAs() {
    mainprogram->pathto = "SAVEPROJECT";
    std::string path = find_unused_filename(basename(mainprogram->project->path), mainprogram->currprojdir, "");
    std::thread filereq(&Program::get_outname, mainprogram, "Save project file", "application/ewocvj2-project", path);
    filereq.detach();
}

void Program::menuSaveMix() {
    mainprogram->pathto = "SAVEMIX";
    std::thread filereq(&Program::get_outname, mainprogram, "Open mix file", "application/ewocvj2-mix",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

void Program::menuSaveDeckA() {
    mainmix->mousedeck = 0;
    mainprogram->pathto = "SAVEDECK";
    std::thread filereq(&Program::get_outname, mainprogram, "Save deck file", "application/ewocvj2-deck",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

void Program::menuSaveDeckB() {
    mainmix->mousedeck = 1;
    mainprogram->pathto = "SAVEDECK";
    std::thread filereq(&Program::get_outname, mainprogram, "Save deck file", "application/ewocvj2-deck",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

void Program::menuSaveProject() {
    if (this->project->path.find("autosave") != std::string::npos) {
        this->path = this->project->bupp;
        this->pathto = "SAVEPROJECT";
    }
    else {
        this->project->save(this->project->path);
    }
}

void Program::menuQuit() {
    mainprogram->quitting = "quitted";
}

void Program::menuPreferences() {
    if (!this->prefon) {
        this->prefon = true;
        this->enteringprefs = true;
        this->leftmouse = false;

        std::string tt = "EWOCvj2 Preferences";
        this->show_aux_window_to_front(tt, this->prefwindow);

        for (int i = 0; i < this->prefs->items.size(); i++) {
            PrefCat* item = this->prefs->items[i];
            if (item->name != "Invisible") item->box->upvtxtoscr();
        }
    }
    else {
        SDL_RaiseWindow(this->prefwindow);
    }
}

void Program::menuConfigureMIDI() {
    if (!mainprogram->midipresets) {
        mainprogram->leftmouse = false;

        std::string tt = "Tune MIDI";
        mainprogram->show_aux_window_to_front(tt, mainprogram->config_midipresetswindow);

        mainprogram->tmcat[0]->upvtxtoscr();
        mainprogram->tmcat[1]->upvtxtoscr();
        mainprogram->tmcat[2]->upvtxtoscr();
        mainprogram->tmcat[3]->upvtxtoscr();
        mainprogram->tmset[0]->upvtxtoscr();
        mainprogram->tmset[1]->upvtxtoscr();
        mainprogram->tmset[2]->upvtxtoscr();
        mainprogram->tmset[3]->upvtxtoscr();
        mainprogram->tmscratch1->upvtxtoscr();
        mainprogram->tmscratch2->upvtxtoscr();
        mainprogram->tmfreeze->upvtxtoscr();
        mainprogram->tmscrinvert->upvtxtoscr();
        mainprogram->tmplay->upvtxtoscr();
        mainprogram->tmbackw->upvtxtoscr();
        mainprogram->tmfrforw->upvtxtoscr();
        mainprogram->tmfrbackw->upvtxtoscr();
        mainprogram->tmspeed->upvtxtoscr();
        mainprogram->tmspeedzero->upvtxtoscr();
        mainprogram->tmopacity->upvtxtoscr();
        mainprogram->tmcross->upvtxtoscr();

        mainprogram->midipresets = true;
    }
    else {
        SDL_RaiseWindow(mainprogram->config_midipresetswindow);
    }
}

std::vector<std::string> Program::menuAudioDeviceNames() {
    this->create_auinmenu();
    return this->auindevices;
}

void Program::menuSetBeatmatchDevice(int index) {
    if (index < 0 || index >= (int)this->auindevices.size()) return;
    this->auinitialized = false;
    this->audevice = this->auindevices[index];
    this->audioinit = true;
    for (PrefCat *cat : this->prefs->items) {
        for (PrefItem *item: cat->items) {
            if (item->name == "Audio input device") {
                item->audevice = this->audevice;
            }
        }
    }
    this->prefs->save();
}

bool Program::menuCanSwitchToRoom(ROOMMENU_OPTION room) {
    switch (room) {
        case ROOM_MIX: return !this->mixroom;
        case ROOM_BINS: return !this->binsroom;
        case ROOM_STYLE: return mainstyleroom->reconetInstalled && !this->styleroom;
        case ROOM_GEN: return mainvideogenroom->anyBackendInstalled() && !this->genroom;
        case ROOM_SEGMENT: return mainsegmentationroom->samInstalled && !this->segmentationroom;
    }
    return false;
}

void Program::menuSwitchRoom(ROOMMENU_OPTION room) {
    mainprogram->mixroom = (room == ROOM_MIX);
    mainprogram->binsroom = (room == ROOM_BINS);
    mainprogram->styleroom = (room == ROOM_STYLE);
    mainprogram->genroom = (room == ROOM_GEN);
    mainprogram->segmentationroom = (room == ROOM_SEGMENT);
}

void Program::menuBugReport() {
    open_url_in_browser("https://github.com/paleajed/EWOCvj2/issues");
}

void Program::menuDocumentation() {
#ifdef MACOS
    std::thread([]() {
        system("open \"http://www.ewocprojects.com/build\"");
    }).detach();
#endif
}

int Program::menuLayerCount(int deck) {
    bool comp = !mainprogram->prevmodus;
    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][deck] ? mainmix->editedmask[comp][deck]->masks : choose_layers(deck);
    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][deck] ? mainmix->editedmaskeff[comp][deck]->masks : lvecpre;
    return (int)lvec.size();
}

void Program::menuNewLayerInDeck(int deck, int slot) {
    bool comp = !mainprogram->prevmodus;
    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][deck] ? mainmix->editedmask[comp][deck]->masks : choose_layers(deck);
    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][deck] ? mainmix->editedmaskeff[comp][deck]->masks : lvecpre;
    mainmix->add_layer(lvec, slot);
}

void Program::menuOpenFilesIntoLayer(int deck, int slot) {
    bool comp = !mainprogram->prevmodus;
    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][deck] ? mainmix->editedmask[comp][deck]->masks : choose_layers(deck);
    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][deck] ? mainmix->editedmaskeff[comp][deck]->masks : lvecpre;
    mainmix->mousedeck = deck;
    mainprogram->pathto = "OPENFILESLAYER";
    if (slot == (int)lvec.size()) {
        mainmix->addlay = true;
    } else {
        mainprogram->loadlay = lvec[slot];
    }
    std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "",
                        mainprogram->currfilesdir_checked());
    filereq.detach();
}

void Program::menuOpenFilesIntoQueue(int deck, int slot) {
    bool comp = !mainprogram->prevmodus;
    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][deck] ? mainmix->editedmask[comp][deck]->masks : choose_layers(deck);
    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][deck] ? mainmix->editedmaskeff[comp][deck]->masks : lvecpre;
    mainmix->mousedeck = deck;
    mainprogram->pathto = "OPENFILESQUEUE";
    std::thread filereq(&Program::get_multinname, mainprogram, "Open video/image/layer file", "",
                        mainprogram->currfilesdir_checked());
    filereq.detach();
    if (slot == (int)lvec.size()) {
        mainmix->addlay = true;
    } else {
        mainprogram->loadlay = lvec[slot];
    }
}

void Program::menuSaveLayerAs(int deck, int slot) {
    bool comp = !mainprogram->prevmodus;
    std::vector<Layer*> &lvecpre = mainmix->editedmask[comp][deck] ? mainmix->editedmask[comp][deck]->masks : choose_layers(deck);
    std::vector<Layer*> &lvec = mainmix->editedmaskeff[comp][deck] ? mainmix->editedmaskeff[comp][deck]->masks : lvecpre;
    mainmix->mouselayer = lvec[slot];
    mainprogram->pathto = "SAVELAYFILE";
    std::thread filereq(&Program::get_outname, mainprogram, "Save layer file", "application/ewocvj2-layer",
                        std::filesystem::canonical(mainprogram->currelemsdir).generic_string());
    filereq.detach();
}

// === EWOCMenuActions:: (see MacMenuActions.h) — thin forwarders so
// MacMenuBar.mm can trigger these without including program.h (and thus
// without the Style/Cocoa typedef collision noted there). ===
namespace EWOCMenuActions {
    void newProject() { mainprogram->menuNewProject(); }
    void newMix() { mainprogram->menuNewMix(); }
    void newDeckA() { mainprogram->menuNewDeckA(); }
    void newDeckB() { mainprogram->menuNewDeckB(); }
    void openProject() { mainprogram->menuOpenProject(); }
    void openMix() { mainprogram->menuOpenMix(); }
    void openDeckA() { mainprogram->menuOpenDeckA(); }
    void openDeckB() { mainprogram->menuOpenDeckB(); }
    void saveProjectAs() { mainprogram->menuSaveProjectAs(); }
    void saveMix() { mainprogram->menuSaveMix(); }
    void saveDeckA() { mainprogram->menuSaveDeckA(); }
    void saveDeckB() { mainprogram->menuSaveDeckB(); }
    void saveProject() { mainprogram->menuSaveProject(); }
    void quit() { mainprogram->menuQuit(); }
    void preferences() { mainprogram->menuPreferences(); }
    void configureMIDI() { mainprogram->menuConfigureMIDI(); }
    std::vector<std::string> audioDeviceNames() { return mainprogram->menuAudioDeviceNames(); }
    std::string currentAudioDevice() { return mainprogram->audevice; }
    void setBeatmatchDevice(int index) { mainprogram->menuSetBeatmatchDevice(index); }
    bool canSwitchToRoom(int room) { return mainprogram->menuCanSwitchToRoom((ROOMMENU_OPTION)room); }
    void switchRoom(int room) { mainprogram->menuSwitchRoom((ROOMMENU_OPTION)room); }
    void documentation() { mainprogram->menuDocumentation(); }
    void bugReport() { mainprogram->menuBugReport(); }
    int layerCount(int deck) { return mainprogram->menuLayerCount(deck); }
    void newLayerInDeck(int deck, int slot) { mainprogram->menuNewLayerInDeck(deck, slot); }
    void openFilesIntoLayer(int deck, int slot) { mainprogram->menuOpenFilesIntoLayer(deck, slot); }
    void openFilesIntoQueue(int deck, int slot) { mainprogram->menuOpenFilesIntoQueue(deck, slot); }
    void saveLayerAs(int deck, int slot) { mainprogram->menuSaveLayerAs(deck, slot); }
}

void Program::handle_lpstmenu() {
	if (this->beatthres->box->in() && this->menuactivation)
	{
        this->parammenu1->state = 2;
		mainmix->learnbutton = nullptr;
		mainmix->learnparam = this->beatthres;
	}
    // the entries of the menu as it was made, for the entries that change per line
    static std::vector<std::string> lpstbase;
    if (lpstbase.empty() && this->lpstmenu->entries.size() >= 7) {
        lpstbase.assign(this->lpstmenu->entries.begin(), this->lpstmenu->entries.begin() + 7);
    }
    if (this->lpstemptyelem && this->lpstmenu->state != 2) {
        // the empty line menu was closed
        this->lpstemptyelem = nullptr;
        mainmix->mouselpstelem = nullptr;
    }
    if (this->lpstmultimenu) {
        // menu of the multiple line selection: just "MIDI Learn", which learns the selection's master Param
        if (this->lpstmenu->state != 2 || !mainmix->mouselpstelem) {
            this->lpstmultimenu = false;
            mainmix->mouselpstelem = nullptr;
        }
        else {
            LoopStation* sellpst = mainmix->mouselpstelem->lpst;
            this->lpstmenu->entries = {"MIDI Learn"};
            int mk = mainprogram->handle_menu(this->lpstmenu);
            if (mk == 0) {
                // learn either a slider / knob (the master Param) or a button (the master Button), whichever is
                // moved: forget both old controls first so only the new one is left
                sellpst->selmaster->unregister_midi();
                sellpst->selmaster->midi[0] = sellpst->selmaster->midi[1] = -1;
                sellpst->selmaster->midiport = "";
                sellpst->selmasterbut->unregister_midi();
                sellpst->selmasterbut->midi[0] = sellpst->selmasterbut->midi[1] = -1;
                sellpst->selmasterbut->midiport = "";
                sellpst->mastertargets = sellpst->selection;  // (these stay steered after the selection is cancelled)
                mainmix->learnbutton = sellpst->selmasterbut;
                mainmix->learnparam = sellpst->selmaster;
                mainmix->learn = true;
            }
            if (mainprogram->menuchosen) {
                mainprogram->menuchosen = false;
                mainprogram->menuactivation = 0;
                mainprogram->menuresults.clear();
                mainprogram->recundo = true;
            }
            return;
        }
    }
    if (!mainmix->mouselpstelem) return;
    bool emptyline = false;
    if (mainmix->mouselpstelem->eventlist.size() == 0) {
        LoopStationElement* me = mainmix->mouselpstelem;
        // Rightclick on the number box of an empty line: a menu with just the beatmatching entry, so the beats of the
        // line can be set before its curve is made (the curve editor then takes that number of beats as its length)
        if (me->colbox->in() && this->lpstmenu->state == 2 && this->lpstemptyelem != me) {
            this->lpstemptyelem = me;
            loopstation->currelem = me;  // (a curve made next goes on this line)
        }
        emptyline = (this->lpstemptyelem == me && this->lpstmenu->state == 2);
    }
    if (mainmix->mouselpstelem->eventlist.size() == 0 && !emptyline) {
        this->lpstemptyelem = nullptr;
        this->lpstmenu->state = 0;
        this->parammenu3->state = 2;
        if (mainmix->mouselpstelem->colbox->in()) {
            mainmix->learnbutton = nullptr;
            mainmix->learnparam = nullptr;
        }
        else if (mainmix->mouselpstelem->recbut->box->in()) {
            mainmix->learnbutton = mainmix->mouselpstelem->recbut;
            mainmix->learnparam = nullptr;
        }
        else if (mainmix->mouselpstelem->loopbut->box->in()) {
            mainmix->learnbutton = mainmix->mouselpstelem->loopbut;
            mainmix->learnparam = nullptr;
        }
        else if (mainmix->mouselpstelem->playbut->box->in()) {
            mainmix->learnbutton = mainmix->mouselpstelem->playbut;
            mainmix->learnparam = nullptr;
        }
        else if (mainmix->mouselpstelem->speed->box->in()) {
			this->parammenu3->state = 0;
			this->parammenu1->state = 2;
            mainmix->learnbutton = nullptr;
            mainmix->learnparam = mainmix->mouselpstelem->speed;
        }
        else if (mainmix->mouselpstelem->scritch->box->in()) {
            mainmix->learnbutton = nullptr;
            mainmix->learnparam = mainmix->mouselpstelem->scritch;
        }
        mainmix->mouselpstelem = nullptr;
    }
    int k = -1;
    // curve entries, for lines that hold recorded elements or a curve (a curve steers all elements of the line):
    // "Edit curve" (turns a recorded line into a curve line), "Copy curve" only for a curve line,
    // "Paste curve" when a curve was copied
    LoopStationElement* le = mainmix->mouselpstelem;
    bool hastarget = lpst_has_targets(le);
    bool hascurve = hastarget && le->curve;
    std::vector<int> curveopts;  // 0 edit, 1 copy, 2 paste, in menu order
    bool speedmenu = le && !emptyline && mainmix->learnparam == le->speed;
    int curvebase = speedmenu ? 7 : 6;  // menu result of the first curve entry
    if (hastarget) curveopts.push_back(0);
    if (hascurve) curveopts.push_back(1);
    if (lpcurveclipvalid && hastarget) curveopts.push_back(2);
    if (emptyline && lpstbase.size() == 7) {
        this->parammenu3->state = 0;
        this->lpstmenu->entries = {lpstbase[4], lpstbase[5]};  // "submenu beatmenu", "Beatmatch (1 bar = 4 beats)"
    }
    else {
        if (lpstbase.size() == 7) this->lpstmenu->entries = lpstbase;
        else this->lpstmenu->entries.resize(7);
        // rightclick on the speed slider: "Reset to default" follows "MIDI Learn"
        if (speedmenu) this->lpstmenu->entries.push_back("Reset to default");
        for (int opt : curveopts) {
            this->lpstmenu->entries.push_back(opt == 0 ? "Edit curve" : (opt == 1 ? "Copy curve" : "Paste curve"));
        }
    }
    // Draw and handle lpstmenu
    k = mainprogram->handle_menu(mainprogram->lpstmenu);
    if (emptyline) k = (k == 0) ? 4 : -1;  // (the beatmatching entry of the full menu)
    if (k == 0) {
        mainmix->mouselpstelem->erase_elem();
    }
    if (k == 1) {
        mainmix->cbduration = mainmix->mouselpstelem->totaltime / mainmix->mouselpstelem->speed->value;
    }
    else if (k == 2) {
        if (mainmix->cbduration > 0.0f) {
            float buspeed = mainmix->mouselpstelem->speed->value;
            mainmix->mouselpstelem->speed->value = mainmix->mouselpstelem->totaltime / mainmix->cbduration;
            mainmix->mouselpstelem->speedadaptedtime *= buspeed / mainmix->mouselpstelem->speed->value;
        }
    }
    else if (k == 3) {
        if (mainmix->cbduration > 0.0f) {
            mainmix->mouselpstelem->totaltime = mainmix->cbduration * mainmix->mouselpstelem->speed->value;
        }
    }
    else if (k == 4) {
        // beatmatching
        if (mainprogram->menuresults.size()) {
            if (mainprogram->menuresults[0] == 0) {
                mainmix->mouselpstelem->beats = 0;
                mainmix->mouselpstelem->speed->value = mainmix->mouselpstelem->buspeed;
            }
            else {
                mainmix->mouselpstelem->beats = pow(2, mainprogram->menuresults[0] - 1) / 2.0f;
                mainmix->mouselpstelem->buspeed = mainmix->mouselpstelem->speed->value;
            }
        }
    }
    else if (k == 5) {
        mainmix->learn = true;
    }
    else if (k == 6 && speedmenu) {
        le->speed->value = le->speed->deflt;
    }
    else if (k >= curvebase && k - curvebase < (int)curveopts.size()) {
        // curve entries (menu results do not count the "submenu beatmenu" entry)
        int opt = curveopts[k - curvebase];
        if (opt == 0) {
            // edit the curve of this line, a recorded line becomes a curve line steering all its elements
            lpcurveeditor()->open_row(le);
        }
        else if (opt == 1) {
            // copy the curve of this line
            if (le && le->curve) {
                lpcurveclip = *le->curve;
                lpcurveclipvalid = true;
            }
        }
        else if (opt == 2) {
            // paste the copied curve on all elements of this line (a recording is overwritten)
            lpst_paste_curve(le);
        }
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_beatmenu() {
    int k = -1;
    // Draw and handle beatmenu for beat switching the layer queues
    k = mainprogram->handle_menu(mainprogram->beatmenu);
    if (k > -1) {
        if (k == 0) {
            mainmix->mouselayer->beats = 0;
            if (mainmix->mouselayer->beatdetbut->value) {
                mainprogram->register_undo(nullptr, mainmix->mouselayer->beatdetbut);
            }
            mainmix->mouselayer->beatdetbut->value = false;
        } else {
            mainmix->mouselayer->beats = pow(2, k - 1) / 2.0f;
            mainmix->mouselayer->beatdet_group = -1;
            if (!mainmix->mouselayer->beatdetbut->value) {
                mainprogram->register_undo(nullptr, mainmix->mouselayer->beatdetbut);
            }
            mainmix->mouselayer->beatdetbut->value = true;
        }
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_sourcemenu() {
    int k = -1;
    // Draw and handle beatmenu for beat switching the layer queues
    k = mainprogram->handle_menu(mainprogram->sourcemenu);
    if (k > -1) {
        if (this->absources[k] >= 1000 && this->absources[k] < 2000) {
            int ffglnr = this->absources[k] - 1000;
            mainmix->mouselayer->set_ffglsource(ffglnr);
        }
        if (this->absources[k] >= 2000 && this->absources[k] < 3000) {
            int isfnr = this->absources[k] - 2000;
            mainmix->mouselayer->set_isfsource(isfnr);
        }
        if (this->absources[k] >= 3000 && this->absources[k] < 4000) {
            int compnr = this->absources[k] - 3000;
            mainmix->mouselayer->set_compsource(compnr);
        }
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_mixmodemenu() {
    int k = -1;
    // Draw and handle mixmodemenu
    k = mainprogram->handle_menu(mainprogram->mixmodemenu);
    if (k > -1) {
        if (mainmix->mousenode) {
            if (k > 21) {
                BlendNode *bnode = (BlendNode *) mainmix->mousenode;
                if (k < mainprogram->ffglmixernames.size() + 22) {
                    bnode->set_ffglmixer(k - 22);
                } else if (k >= mainprogram->ffglmixernames.size() + 22) {
                    int isfpos = k - mainprogram->ffglmixernames.size() - 22;
                    if (isfpos < mainprogram->isfmixmodemixernrs.size()) {
                        bnode->set_isfmixer(mainprogram->isfmixmodemixernrs[isfpos]);
                    }
                }
            } else if (mainmix->mousenode->type == BLEND) {
                BlendNode *bnode = (BlendNode *) mainmix->mousenode;
                bnode->set_native_blendtype((BLEND_TYPE) (k + 1));
            }
        }
        mainmix->mousenode = nullptr;
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = true;
    }
}

void Program::handle_optionmenu() {
    int k = -1;
    // Draw and handle ffglparameter optionmenu
    k = mainprogram->handle_menu(mainprogram->optionmenu);
    if (k > -1) {
        mainmix->mouseparam->oldvalue = mainmix->mouseparam->value;
        if (mainmix->mouseparam->type == FF_TYPE_OPTION) {
            mainmix->mouseparam->value = k;
        }
        else if (mainmix->mouseparam->type == ISFLoader::PARAM_LONG) {
            int cnt = 0;
            for (auto it : mainmix->mouseparam->isfoptions) {
                if (cnt == k) {
                    mainmix->mouseparam->value = it.first;
                    break;
                }
                cnt++;
            }
        } else {
            mainmix->mouseparam->value = k;
        }
        // UNDO registration (not for the layer warp controls: those have their own undo)
        if (!layerwarp_isparam(mainmix->mouseparam) && !projmap_isparam(mainmix->mouseparam) && !maskmap_isparam(mainmix->mouseparam) && !timecode_isparam(mainmix->mouseparam)) mainprogram->register_undo(mainmix->mouseparam, nullptr);
    }

    if (mainprogram->menuchosen) {
        mainprogram->menuchosen = false;
        mainprogram->menuactivation = 0;
        mainprogram->menuresults.clear();
        mainprogram->recundo = false;
    }
}

// end of menu code



void Program::preview_modus_buttons()
{
	// the timecode table covers all of these buttons (it is left with its X, or by changing to preview modus)
	if (this->timecodeview) return;
	// Draw and handle buttons
	/*if (mainprogram->prevmodus) {    //reminder : necessary? causes modusbut flash
		for (Layer *lay: mainmix->layers[0]) {
			if (lay->changeinit < 1 && lay->filename != "" && !lay->isclone &&
				!(lay->type == ELEM_IMAGE && lay->numf <= 1)) {
				return;
				}
		}
		for (Layer *lay: mainmix->layers[1]) {
			if (lay->changeinit < 1 && lay->filename != "" && !lay->isclone &&
				!(lay->type == ELEM_IMAGE && lay->numf <= 1))
				return;
		}
	}
	else {
		for (Layer *lay: mainmix->layers[2]) {
			if (lay->changeinit < 1 && lay->filename != "" && !lay->isclone &&
				!(lay->type == ELEM_IMAGE && lay->numf <= 1)) {
				return;
				}
		}
		for (Layer *lay: mainmix->layers[3]) {
			if (lay->changeinit < 1 && lay->filename != "" && !lay->isclone)
			{
				return;
			}
		}
	}*/
	if (mainprogram->prevmodus) {
		mainprogram->handle_button(mainprogram->toscreenA, false, false, true);
		if (mainprogram->toscreenA->toggled()) {
			mainprogram->toscreenA->value = 0;
			mainprogram->toscreenA->oldvalue = 0;
			// SEND UP button copies preview set entirely to comp set
			mainmix->copy_to_comp(true, false, true);
		}
		Boxx *box = mainprogram->toscreenA->box;
		register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f,
							   box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, UP, CLOSED);
		render_text(mainprogram->toscreenA->name[0], white, box->vtxcoords->x1 + 0.0117f, box->vtxcoords->y1 + 0.0225f,
					0.0006f, 0.001f);

		mainprogram->handle_button(mainprogram->toscreenB, false, false, true);
		if (mainprogram->toscreenB->toggled()) {
			mainprogram->toscreenB->value = 0;
			mainprogram->toscreenB->oldvalue = 0;
			// SEND UP button copies preview set entirely to comp set
			mainmix->copy_to_comp(false, true, true);
		}
		box = mainprogram->toscreenB->box;
		register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f,
							   box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, UP, CLOSED);
		render_text(mainprogram->toscreenB->name[0], white, box->vtxcoords->x1 + 0.0117f, box->vtxcoords->y1 + 0.0225f,
					0.0006f, 0.001f);

		mainprogram->handle_button(mainprogram->toscreenM, false, false, true);
		if (mainprogram->toscreenM->toggled()) {
			mainprogram->toscreenM->value = 0;
			mainprogram->toscreenM->oldvalue = 0;
			// SEND UP button copies preview set entirely to comp set
			mainmix->copy_to_comp(true, true, true);
		}
		box = mainprogram->toscreenM->box;
		register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f,
							   box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, UP, CLOSED);
		render_text(mainprogram->toscreenM->name[0], white, box->vtxcoords->x1 + 0.0117f, box->vtxcoords->y1 + 0.0225f,
					0.0006f, 0.001f);

		bool toggle[2][2][4];
		for (int n = 0; n < 2; n++) {
			for (int m = 0; m < 2; m++) {
				for (int i = 0; i < 3; i++) {
					mainprogram->handle_button(mainprogram->toscene[m][n][i], false, false, true);
					toggle[n][m][i] = mainprogram->toscene[m][n][i]->toggled();
				}
			}
		}
		for (int m = 0; m < 2; m++) {
			std::vector<int> scns;
			int bucurr = mainmix->currscene[m];
			for (int j = 0; j < 4; j++) {
				mainmix->scenes[m][j]->pos = j;
				if (j != mainmix->currscene[m]) {
					scns.push_back(j + 1);
				}
			}
			for (int i = 0; i < 3; i++) {
				if (toggle[0][m][i] || (toggle[0][!m][i] && mainprogram->shift)) {
					mainprogram->toscene[m][0][i]->value = 0;
					mainprogram->toscene[m][0][i]->oldvalue = 0;
					// SEND UP button copies deck preview set to scene
					Scene *scene = mainmix->scenes[m][scns[i] - 1];
					if (mainprogram->shift) {
						mainmix->deckcrossfade = mainmix->crossfade->value;
					}
					mainprogram->prevmodus = true;
					mainmix->mousedeck = m;
					mainmix->scenenum = -1;
					mainmix->save_deck(
							mainprogram->temppath + "tempdecksc_" + std::to_string(m) + std::to_string(scns[i] - 1) +
							".deck", false, true);

					mainprogram->prevmodus = false;
					loopstation = scene->lpst;
					std::vector<Layer*> bul[2];
					bul[0] = mainmix->layers[2];
					bul[1] = mainmix->layers[3];
					mainmix->scenenum = scene->pos;
					scene->switch_to(false);
					mainmix->open_deck(mainprogram->temppath + "tempdecksc_" + std::to_string(m) + std::to_string(scns[i] - 1) +".deck", true);
					scene->scnblayers = mainmix->newlrs[m + 2];
					mainmix->scenes[m][bucurr]->switch_to(false);
					mainmix->layers[2] = bul[0];
					mainmix->layers[3] = bul[1];
					for (Layer* lv : mainmix->layers[2]) lv->layers = &mainmix->layers[2];
					for (Layer* lv : mainmix->layers[3]) lv->layers = &mainmix->layers[3];
					if (mainprogram->shift) {
						scene->crossfade = mainmix->deckcrossfade;
					}
					for (Layer *lv : mainmix->newlrs[m + 2]) {
						if (lv && !lv->maskloading) {
							lv->initdeck = false;
						}
					}
					mainmix->swapmap[m + 2].clear();
					mainmix->scenenum = -1;

					// correct loopstation current times for deck saving/opening lag
					LoopStation *bunowlpst = lp;
					for (LoopStationElement *elem: loopstation->odelems) {
						elem->interimtime = bunowlpst->elements[elem->pos]->interimtime;
						elem->speedadaptedtime = bunowlpst->elements[elem->pos]->speedadaptedtime;
						elem->starttime = bunowlpst->elements[elem->pos]->starttime;
					}

					mainprogram->recundo = true;
					mainprogram->prevmodus = true;
				}
				box = mainprogram->toscene[m][0][i]->box;
				register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f,
									   box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, UP, CLOSED);
				render_text(std::to_string(scns[i]), white, box->vtxcoords->x1 + 0.0117f,
							box->vtxcoords->y1 + 0.0225f, 0.0006f, 0.001f);

				if (toggle[1][m][i] || (toggle[1][!m][i] && mainprogram->shift)) {
					mainprogram->swappingscene = true;
					mainprogram->toscene[m][1][i]->value = 0;
					mainprogram->toscene[m][1][i]->oldvalue = 0;

					// SEND DOWN button copies back scene to deck preview set
					Scene *scene = mainmix->scenes[m][scns[i] - 1];
					mainprogram->prevmodus = false;
					scene->switch_to(false);
					mainmix->currscene[m] = scns[i] - 1;
					mainmix->mousedeck = m;
					loopstation = scene->lpst;
					mainmix->scenenum = scene->pos;
					mainmix->deckcrossfade = scene->crossfade;
					mainmix->save_deck(
							mainprogram->temppath + "tempdecksc_" + std::to_string(m) +
							std::to_string(scns[i] - 1) +
							".deck", false, true);
					mainmix->scenes[m][bucurr]->switch_to(false);
					mainmix->currscene[m] = bucurr;

					mainprogram->prevmodus = true;
					loopstation = lp;
					mainmix->scenenum = -1;
					mainmix->open_deck(mainprogram->temppath + "tempdecksc_" + std::to_string(m) + std::to_string(scns[i] - 1) +".deck", true);
					mainmix->crossfade->value = mainmix->deckcrossfade;

					LoopStation *bulp = lp;

					// correct loopstation current times for deck saving/opening lag
					loopstation = lp;
					LoopStation *bunowlpst = scene->lpst;
					for (LoopStationElement *elem: loopstation->odelems) {
						elem->interimtime = bunowlpst->elements[elem->pos]->interimtime;
						elem->speedadaptedtime = bunowlpst->elements[elem->pos]->speedadaptedtime;
						elem->starttime = bunowlpst->elements[elem->pos]->starttime;
					}
					mainprogram->recundo = true;
				}

				box = mainprogram->toscene[m][1][i]->box;
				register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f,
									   box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, DOWN, CLOSED);
				render_text(std::to_string(scns[i]), white, box->vtxcoords->x1 + 0.0117f,
							box->vtxcoords->y1 + 0.0225f, 0.0006f, 0.001f);
			}
		}
	}
	if (mainprogram->prevmodus) {
		mainprogram->handle_button(mainprogram->backtopreA, false, false, true);
		if (mainprogram->backtopreA->toggled()) {
			mainprogram->backtopreA->value = 0;
			mainprogram->backtopreA->oldvalue = 0;
			// SEND DOWN button copies comp set entirely back to preview set
			mainmix->copy_to_comp(true, false, false);
		}
		Boxx* box = mainprogram->backtopreA->box;
		register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f, box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, DOWN, CLOSED);
		render_text(mainprogram->backtopreA->name[0], white, mainprogram->backtopreA->box->vtxcoords->x1 + 0.0117f, mainprogram->backtopreA->box->vtxcoords->y1 + 0.0225f, 0.0006, 0.001);

		mainprogram->handle_button(mainprogram->backtopreB, false, false, true);
		if (mainprogram->backtopreB->toggled()) {
			mainprogram->backtopreB->value = 0;
			mainprogram->backtopreB->oldvalue = 0;
			// SEND DOWN button copies comp set entirely back to preview set
			mainmix->copy_to_comp(false, true, false);
		}
		box = mainprogram->backtopreB->box;
		register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f, box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, DOWN, CLOSED);
		render_text(mainprogram->backtopreB->name[0], white, mainprogram->backtopreB->box->vtxcoords->x1 + 0.0117f, mainprogram->backtopreB->box->vtxcoords->y1 + 0.0225f, 0.0006, 0.001);

		mainprogram->handle_button(mainprogram->backtopreM, false, false, true);
		if (mainprogram->backtopreM->toggled()) {
			mainprogram->backtopreM->value = 0;
			mainprogram->backtopreM->oldvalue = 0;
			// SEND DOWN button copies comp set entirely back to preview set
			mainmix->copy_to_comp(true, true, false);
		}
		box = mainprogram->backtopreM->box;
		register_triangle_draw(white, white, box->vtxcoords->x1 + box->vtxcoords->w / 2.0f + 0.0117f, box->vtxcoords->y1 + 0.0225f, 0.0165f, 0.0312f, DOWN, CLOSED);
		render_text(mainprogram->backtopreM->name[0], white, mainprogram->backtopreM->box->vtxcoords->x1 + 0.0117f, mainprogram->backtopreM->box->vtxcoords->y1 + 0.0225f, 0.0006, 0.001);

	}

	if ((mainmix->moving || mainprogram->dragbinel) && mainprogram->modusbut->box->in())
	{
		if (mainprogram->overmodusbut == 0)
		{
			mainprogram->overmodusbut = 1;
			mainprogram->timeovermodusbut = mainmix->time;
		}
		if (mainprogram->overmodusbut == 1)
		{
			if (mainmix->time - mainprogram->timeovermodusbut > 1.0f)
			{
				mainprogram->modusbut->value = !mainprogram->modusbut->value;
				mainprogram->overmodusbut = 2;
				mainprogram->timeovermodusbut = 0.0f;
			}
		}
	}
	else
	{
		mainprogram->overmodusbut = 0;
		mainprogram->timeovermodusbut = 0.0f;
		{
			BoxRoundness round(mainprogram->paramroundness);
			mainprogram->handle_button(mainprogram->modusbut, false, false, true);
		}
	}

	if (mainprogram->modusbut->toggled()) {
		mainprogram->prevmodus = !mainprogram->prevmodus;
		std::swap(mainmix->swapscrollpos[0], mainmix->scenes[0][mainmix->currscene[0]]->scrollpos);
		std::swap(mainmix->swapscrollpos[1], mainmix->scenes[1][mainmix->currscene[1]]->scrollpos);
		//modusbut is button that toggles effect preview mode to performance mode and back
		for (int i = 0; i < 4; i++ ) {
			for (Layer *lay : mainmix->layers[i]) {
				if (lay->clips->size() > 1) {
					lay->compswitched = true;
					GLuint tex = copy_tex(lay->node->vidbox->tex, 192, 108);
					save_thumb(lay->currcliptexpath, tex);
				}
			}
		}
	}
	if (mainprogram->overmodusbut == 1) {
		render_text("Entering...", white, mainprogram->modusbut->box->vtxcoords->x1 + 0.0117f, mainprogram->modusbut->box->vtxcoords->y1 + 0.0225f, 0.00063, 0.00105);
	}
	else {
		render_text(mainprogram->modusbut->name[mainprogram->prevmodus], white, mainprogram->modusbut->box->vtxcoords->x1 + 0.0117f, mainprogram->modusbut->box->vtxcoords->y1 + 0.0225f, 0.00052, 0.00087);
	}

	// TIMECODE: opens the timecode table, in live modus only (preview modus has no timecode)
	if (!mainprogram->prevmodus) {
		{
			BoxRoundness round(mainprogram->paramroundness);
			mainprogram->handle_button(mainprogram->timecodebut, false, false, true);
		}
		if (mainprogram->timecodebut->toggled()) {
			if (mainprogram->timecodebut->value) timecode_view_enter();
			else timecode_view_leave();
		}
		render_text(mainprogram->timecodebut->name[0], white, mainprogram->timecodebut->box->vtxcoords->x1 + 0.0117f, mainprogram->timecodebut->box->vtxcoords->y1 + 0.0225f, 0.00052, 0.00087);
	}

	// LAYER WARP toggle
	{
		BoxRoundness round(mainprogram->paramroundness);
		mainprogram->handle_button(mainprogram->layerwarpbut, false, false, true);
	}
	if (mainprogram->layerwarpbut->toggled()) {
		mainprogram->layerwarp = (mainprogram->layerwarpbut->value != 0);
		if (mainprogram->layerwarp) {
			if (mainprogram->projmap) projmap_leave();
			if (mainprogram->mapview) maskmap_leave();
			layerwarp_enter();
		}
		else layerwarp_leave();
	}
	render_text(mainprogram->layerwarpbut->name[0], white, mainprogram->layerwarpbut->box->vtxcoords->x1 + 0.0117f, mainprogram->layerwarpbut->box->vtxcoords->y1 + 0.0225f, 0.00052, 0.00087);

	// MAPPING toggle: the detection needs SAM 3 and the AI Depth model (SAMInstaller::isSAMInstalled covers both)
	if (!mainsegmentationroom->samInstalled) return;
	{
		BoxRoundness round(mainprogram->paramroundness);
		mainprogram->handle_button(mainprogram->projmapbut, false, false, true);
	}
	if (mainprogram->projmapbut->toggled()) {
		mainprogram->projmap = (mainprogram->projmapbut->value != 0);
		if (mainprogram->projmap) {
			if (mainprogram->layerwarp) layerwarp_leave();
			if (mainprogram->mapview) maskmap_leave();
			projmap_enter();
		}
		else projmap_leave();
	}
	render_text(mainprogram->projmapbut->name[0], white, mainprogram->projmapbut->box->vtxcoords->x1 + 0.0117f, mainprogram->projmapbut->box->vtxcoords->y1 + 0.0225f, 0.00052, 0.00087);
}

void Program::preferences() {
	if (this->prefon) {
        this->directmode = true;
        SDL_GL_MakeCurrent(this->prefwindow, glc);
        if (!this->filereqon && mainprogram->infostr == "") {
            SDL_RaiseWindow(this->prefwindow);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
		// trueH, not h: prefwindow is a separate, full-size SDL window, not
		// shrunk for the webcam margin like mainwindow's own canvas is.
		glViewport(0, 0, glob->w / 2.0f, glob->trueH / 2.0f);
		glEnable(GL_BLEND);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		bool prret = this->preferences_handle();
		if (prret) {
			SDL_GL_SwapWindow(this->prefwindow);
		}
		SDL_GL_MakeCurrent(this->mainwindow, glc);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        if (this->prefoff) {
            this->prefoff = false;
        }
        this->directmode = false;
	}
	else {
	    this->prefoff = true;
	    this->prefsearchdirs = &retarget->globalsearchdirs;

        this->oldseatname = this->seatname;
	}
}

#ifdef POSIX
// std::cerr.rdbuf() redirection (used around RtMidiIn construction below)
// only catches C++ iostream output — it does nothing for the JACK client
// library's own logging ("Cannot connect to server socket", etc.), which
// writes directly via C-level fprintf(stderr, ...) straight to the raw
// file descriptor. Redirect the actual fd to silence it.
static void suppress_native_output(int &savedStdout, int &savedStderr) {
    fflush(stdout);
    fflush(stderr);
    savedStdout = dup(STDOUT_FILENO);
    savedStderr = dup(STDERR_FILENO);
    int devnull = open("/dev/null", O_WRONLY);
    if (devnull != -1) {
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        close(devnull);
    }
}

static void restore_native_output(int savedStdout, int savedStderr) {
    fflush(stdout);
    fflush(stderr);
    dup2(savedStdout, STDOUT_FILENO);
    dup2(savedStderr, STDERR_FILENO);
    close(savedStdout);
    close(savedStderr);
}
#endif

bool Program::preferences_handle() {
	int mx = -1;
	int my = -1;
	if (SDL_GetMouseFocus() == this->prefwindow) {
		//SDL_PumpEvents();
		float fmx = 0.0f, fmy = 0.0f;
		SDL_GetMouseState(&fmx, &fmy);
		mx = (int)fmx;
		my = (int)fmy;
		mx *= glob->dpiscale;
		my *= glob->dpiscale;
	}
	if (this->rightmouse) this->renaming = EDIT_CANCEL;

	this->insmall = true;
	float lightblue[] = { 0.5f, 0.5f, 1.0f, 1.0f };
	float green[] = { 0.0f, 0.7f, 0.0f, 1.0f };

	this->bvao = this->prboxvao;
	this->bvbuf = this->prboxvbuf;
	this->btbuf = this->prboxtbuf;
	glClear(GL_COLOR_BUFFER_BIT);

	for (int i = 1; i < this->prefs->items.size(); i++) {
		PrefCat* item = this->prefs->items[i];
		if (item->box->in(mx, my)) {
			{
				BoxRoundness round(1.0f);
				draw_box(white, lightblue, item->box, -1);
			}
			if (this->leftmouse && this->prefs->curritem != i) {
				this->renaming = EDIT_NONE;
				this->prefs->curritem = i;
			}
		}
		else if (this->prefs->curritem == i) {
			{
				BoxRoundness round(1.0f);
				draw_box(white, green, item->box, -1);
			}
		}
		else {
			{
				BoxRoundness round(1.0f);
				draw_box(white, black, item->box, -1);
			}
		}
		render_text(item->name, white, item->box->vtxcoords->x1 + 0.06f, item->box->vtxcoords->y1 + 0.06f, 0.0024f, 0.004f, 1, 0);
	}
	draw_box(white, nullptr, -0.5f, -1.0f, 1.5f, 2.0f, -1);

    PrefCat* mci = this->prefs->items[1];  // Project settings
    for (int i = 0; i < mci->items.size(); i++) {
        if (this->prefoff) {
            if (mci->items[i]->dest == &this->projname2) {
                mci->items[i]->str = this->projname2;
            } else if (mci->items[i]->dest == &this->projow[1]) {
                mci->items[i]->value = this->projow[1];
            } else if (mci->items[i]->dest == &this->projoh[1]) {
                mci->items[i]->value = this->projoh[1];
            }
        }
    }

	mci = this->prefs->items[this->prefs->curritem];
	if (mci->name == "Input Devices") {
        //this->create_auinmenu();
        ((PIDev*)mci)->populate();
    }
    else {
        //this->onoffscroll = 0;
    }
    int cnt = 0;
    this->prefonoff = false;
    bool brk = false;
	for (int i = 0; i < mci->items.size(); i++) {
	    if (mci->items[i]->name == "Project name") {
	        mci->items[i]->dest = &mainprogram->projname2;
	    }
	    if (mci->items[i]->name == "Project output video width") {
	        mci->items[i]->dest = &mainprogram->projow[1];
	    }
		if (mci->items[i]->name == "Project output video height") {
			mci->items[i]->dest = &mainprogram->projoh[1];
		}
		if (mci->items[i]->name == "Project target framerate") {
			if (mainprogram->enteringprefs)
			{
				mci->items[i]->value = mainprogram->projtargetframerate;
				mainprogram->enteringprefs = false;
			}
			mci->items[i]->dest = &mainprogram->projtargetframerate;
		}
		if (mci->items[i]->type == PREF_ONOFF) {
            this->prefonoff = true;
            cnt++;
            if (cnt < this->onoffscroll + 1) {
                continue;
            }
            if (cnt > this->onoffscroll + 8) {
                continue;
            }
            if (mci->items[i]->dest == &this->output10pref) {
                // only offered with 16-bit processing switched on, and not with HDR output
                bool deep = false, hdr = false;
                for (PrefItem *other : mci->items) {
                    if (other->dest == &this->deepcolorpref) deep = other->onoff;
                    if (other->dest == &this->hdroutputpref) hdr = other->onoff;
                }
                mci->items[i]->hidden = !deep || hdr;
            }
            if (!mci->items[i]->connected || mci->items[i]->hidden) continue;
        	mci->items[i]->valuebox->vtxcoords->y1 = 1.05f - (i + 1) * 0.2f + this->onoffscroll * 0.2f;
        	mci->items[i]->valuebox->upvtxtoscr();
			render_text(mci->items[i]->name, white, mci->items[i]->namebox->vtxcoords->x1 + 0.23f, mci->items[i]->valuebox->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);
			if (mci->items[i]->valuebox->in(mx, my)) {
				{
					BoxRoundness round(1.0f);
					draw_box(white, lightblue, mci->items[i]->valuebox->vtxcoords->x1, mci->items[i]->valuebox->vtxcoords->y1, mci->items[i]->valuebox->vtxcoords->w, mci->items[i]->valuebox->vtxcoords->h, -1);
				}
				if (this->leftmouse) {
					mci->items[i]->onoff = !mci->items[i]->onoff;
                    if (mci->name == "Input Devices" && mci->items[i] != ((PIDev*)mci)->clockitem) {
						PIDev* midici = (PIDev*)mci;
						PrefItem *pi = midici->items[i];
						auto onit = std::find(midici->onnames.begin(), midici->onnames.end(), pi->name);
						if (!pi->onoff) {
							if (onit != midici->onnames.end()) midici->onnames.erase(onit);
							close_midi_port(pi);
						}
						else {
                            if (onit == midici->onnames.end()) midici->onnames.push_back(pi->name);
                            if (pi->connected) open_midi_port(pi);
						}
					}
				}
			}
			else if (mci->items[i]->onoff)
			{
				{
					BoxRoundness round(1.0f);
					draw_box(white, green, mci->items[i]->valuebox->vtxcoords->x1, mci->items[i]->valuebox->vtxcoords->y1, mci->items[i]->valuebox->vtxcoords->w, mci->items[i]->valuebox->vtxcoords->h, -1);
				}
			}
			else
			{
				{
					BoxRoundness round(1.0f);
					draw_box(white, black, mci->items[i]->valuebox->vtxcoords->x1, mci->items[i]->valuebox->vtxcoords->y1, mci->items[i]->valuebox->vtxcoords->w, mci->items[i]->valuebox->vtxcoords->h, -1);
				}
			}
            if (mci->items[i]->onoff && mci->items[i]->dest == &this->server) {
                // set server ip pref to localip
                for (int j = 0; j < mci->items.size(); j++) {
                    if (mci->items[j]->dest == &this->serverip) {
                        mci->items[j]->path = this->localip;
                    }
                }
            }
		}
		else if (mci->items[i]->type == PREF_NUMBER) {
			draw_box(white, black, mci->items[i]->namebox, -1);
			render_text(mci->items[i]->name, white, mci->items[i]->namebox->vtxcoords->x1 + 0.23f, mci->items[i]->namebox->vtxcoords->y1 + 0.06f, 0.0024f, 0.004f, 1, 0);
			draw_box(white, black, mci->items[i]->valuebox, -1);
			if (mci->items[i]->renaming) {
				if (this->renaming == EDIT_NONE) {
					mci->items[i]->renaming = false;
					try {
						mci->items[i]->value = std::stoi(this->inputtext);
					}
					catch (...) {
						mci->items[i]->value = mci->items[i]->oldvalue;
					}
                    if (mci->items[i]->dest == &this->projow[1] || mci->items[i]->dest == &this->projoh[1]) {
                        this->saveproject = true;
                    }
				}
				else if (this->renaming == EDIT_CANCEL) {
					mci->items[i]->renaming = false;
				}
				else {
					do_text_input(mci->items[i]->valuebox->vtxcoords->x1 + 0.1f, mci->items[i]->valuebox->vtxcoords->y1 + 0.06f, 0.0024f, 0.004f, mx, my, this->xvtxtoscr(0.15f), 1, mci->items[i], true);
					mainprogram->directmode = true;
				}
			}
			else {
				render_text(std::to_string(mci->items[i]->value), white, mci->items[i]->valuebox->vtxcoords->x1 + 0.1f, mci->items[i]->valuebox->vtxcoords->y1 + 0.06f, 0.0024f, 0.004f, 1, 0);
			}
			if (mci->items[i]->valuebox->in(mx, my)) {
				if (this->leftmouse && this->renaming == EDIT_NONE) {
					mci->items[i]->renaming = true;
					mci->items[i]->oldvalue = mci->items[i]->value;
					this->renaming = EDIT_NUMBER;
					this->inputtext = std::to_string(mci->items[i]->value);
					this->cursorpos0 = this->inputtext.length();
					// This is the preferences window (a separate SDL window,
					// not mainwindow) - SDL_EVENT_TEXT_INPUT is only ever
					// delivered to a window that both has text input started
					// AND currently has keyboard focus. Starting it on
					// mainwindow while prefwindow is the focused window meant
					// typed characters never arrived (raw key events like
					// backspace aren't gated the same way, which is why those
					// worked).
					SDL_StartTextInput(mainprogram->prefwindow);
				}
			}
		}
        /*else if (mci->items[i]->type == PREF_MENU) {
            draw_box(white, black, mci->items[i]->namebox->vtxcoords->x1,
                     mci->items[i]->namebox->vtxcoords->y1, mci->items[i]->namebox->vtxcoords->w,
                     mci->items[i]->namebox->vtxcoords->h, -1);
            render_text(mci->items[i]->name, white, -0.5f + 0.1f,
                        mci->items[i]->namebox->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);
            draw_box(white, black, mci->items[i]->valuebox->vtxcoords->x1,
                     mci->items[i]->valuebox->vtxcoords->y1, mci->items[i]->valuebox->vtxcoords->w,
                     mci->items[i]->valuebox->vtxcoords->h, -1);
            render_text(mci->items[i]->audevice, white,
                        mci->items[i]->valuebox->vtxcoords->x1 + 0.1f,
                        mci->items[i]->valuebox->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);
            if (mci->items[i]->valuebox->in(mx, my)) {
                bool cond = false;
                if (this->leftmouse || this->rightmouse || this->auinmenu->state == 2) {
                    this->auinmenu->state = 2;
                    int k = -1;
                    k = mainprogram->handle_menu(this->auinmenu);
                    this->audevice = this->auindevices[k];
                    mci->items[i]->audevice = this->audevice;
                }
            }
        }*/
        else if (mci->items[i]->type == PREF_STRING) {
            draw_box(white, black, mci->items[i]->namebox->vtxcoords->x1,
                     mci->items[i]->namebox->vtxcoords->y1, mci->items[i]->namebox->vtxcoords->w,
                     mci->items[i]->namebox->vtxcoords->h, -1);
            render_text(mci->items[i]->name, white, -0.5f + 0.1f,
                        mci->items[i]->namebox->vtxcoords->y1 + 0.05f, 0.0024f, 0.004f, 1, 0);
            draw_box(white, black, mci->items[i]->valuebox->vtxcoords->x1,
                     mci->items[i]->valuebox->vtxcoords->y1, mci->items[i]->valuebox->vtxcoords->w,
                     mci->items[i]->valuebox->vtxcoords->h, -1);
            if (mci->items[i]->renaming == false) {
                render_text(mci->items[i]->str, white,
                            mci->items[i]->valuebox->vtxcoords->x1 + 0.1f,
                            mci->items[i]->valuebox->vtxcoords->y1 + 0.05f, 0.0024f, 0.004f, 1, 0);
            } else {
                if (this->renaming == EDIT_NONE) {
                    mci->items[i]->renaming = false;
                    mci->items[i]->str = this->inputtext;
                    if (mci->items[i]->dest == &this->projname2) {
                        std::string pathdir = dirname(this->project->path);
                        std::string newdir = dirname(pathdir.substr(0, pathdir.size() - 1)) + mci->items[i]->str;
                        if (exists(newdir)) {
                            if (!mainprogram->infoanswer) {
                                std::string newstr = find_unused_filename(mci->items[i]->str, dirname(newdir), "");
                                this->projname = basename(newstr);
                                mainprogram->infostr = "Project name already exists, changed to " + this->projname;
                                return true;
                            }
                        }
                        this->projnamechanged = true;
                        this->projname = mci->items[i]->str;
                        this->saveproject = true;
                    }
                } else if (this->renaming == EDIT_CANCEL) {
                    mci->items[i]->renaming = false;
                } else {
                    do_text_input(mci->items[i]->valuebox->vtxcoords->x1 + 0.1f,
                                  mci->items[i]->valuebox->vtxcoords->y1 + 0.05f, 0.0024f, 0.004f, mx, my,
                                  this->xvtxtoscr(0.7f), 1, mci->items[i], true);
					mainprogram->directmode = true;
                }
            }
            if (mci->items[i]->dest == &this->projname2) {
                if (mainprogram->infoanswer) {
                    mainprogram->infoanswer = false;
                    mci->items[i]->str = this->projname2;
                    this->projnamechanged = true;
                    this->projname = mci->items[i]->str;
                    this->saveproject = true;
                }
            }
            if (mci->items[i]->valuebox->in(mx, my)) {
                if (this->leftmouse) {
                    for (int i = 0; i < mci->items.size(); i++) {
                        if (mci->items[i]->renaming) {
                            mci->items[i]->renaming = false;
                            end_input();
                            break;
                        }
                    }
                    mci->items[i]->renaming = true;
                    this->renaming = EDIT_STRING;
                    this->inputtext = mci->items[i]->str;
                    this->cursorpos0 = this->inputtext.length();
                    SDL_StartTextInput(mainprogram->prefwindow);
                }
            }
        }

        if (mci->items[i]->type == PREF_PATH) {
            // display and handle directory item (list)
            std::string path = mci->items[i]->path;
            draw_box(white, black, mci->items[i]->namebox->vtxcoords->x1, mci->items[i]->namebox->vtxcoords->y1, mci->items[i]->namebox->vtxcoords->w, mci->items[i]->namebox->vtxcoords->h, -1);
            render_text(mci->items[i]->name, white, -0.5f + 0.1f, mci->items[i]->namebox->vtxcoords->y1 + 0.05f, 0.0024f, 0.004f, 1, 0);
            draw_box(white, black, mci->items[i]->valuebox->vtxcoords->x1, mci->items[i]->valuebox->vtxcoords->y1, mci->items[i]->valuebox->vtxcoords->w, mci->items[i]->valuebox->vtxcoords->h, -1);
            if (mci->items[i]->renaming == false) {
                render_text(path, white,
                            mci->items[i]->valuebox->vtxcoords->x1 + 0.05f, mci->items[i]->valuebox->vtxcoords->y1 + 0.05f, 0.0024f, 0.004f, 1, 0);
            }
            else {
                if (this->renaming == EDIT_NONE) {
                    mci->items[i]->renaming = false;
                    path = this->inputtext;
                    mci->items[i]->path = this->inputtext;
                }
                else if (this->renaming == EDIT_CANCEL) {
                    mci->items[i]->renaming = false;
                }
                else {
                    do_text_input(mci->items[i]->valuebox->vtxcoords->x1 + 0.05f, mci->items[i]->valuebox->vtxcoords->y1 + 0.05f, 0.0024f, 0.004f, mx, my, this->xvtxtoscr(0.7f), 1, mci->items[i], true);
					mainprogram->directmode = true;
                }
            }
            if (mci->items[i]->valuebox->in(mx, my)) {
                if (this->leftmouse) {
                    for (int i = 0; i < mci->items.size(); i++) {
                        if (mci->items[i]->renaming) {
                            mci->items[i]->renaming = false;
                            end_input();
                            break;
                        }
                    }
                    mci->items[i]->renaming = true;
                    this->renaming = EDIT_STRING;
                    this->inputtext = path;
                    this->cursorpos0 = this->inputtext.length();
                    SDL_StartTextInput(mainprogram->prefwindow);
                }
            }
            if (mci->items[i]->dest != &this->projname2) {
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.02f,
                         mci->items[i]->iconbox->vtxcoords->y1 + 0.05f, 0.06f, 0.07f, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.05f,
                         mci->items[i]->iconbox->vtxcoords->y1 + 0.11f, 0.025f, 0.03f, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1,
                         mci->items[i]->iconbox->vtxcoords->y1, mci->items[i]->iconbox->vtxcoords->w,
                         mci->items[i]->iconbox->vtxcoords->h, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.02f,
                         mci->items[i]->iconbox->vtxcoords->y1 + 0.05f, 0.06f, 0.07f, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.05f,
                         mci->items[i]->iconbox->vtxcoords->y1 + 0.11f, 0.025f, 0.03f, -1);
                if (mci->items[i]->iconbox->in(mx, my)) {
                    if (this->leftmouse) {
                        mci->items[i]->choosing = true;
                        this->pathto = "CHOOSEDIR";
                        std::string title = "Open " + mci->items[i]->name + " directory";
                        std::thread filereq(&Program::get_dir, this, title.c_str(),
                                            std::filesystem::canonical(mci->items[i]->path).generic_string());
                        filereq.detach();
                    }
                }
                if (mci->items[i]->choosing && this->choosedir != "") {
#ifdef WINDOWS
                    boost::replace_all(this->choosedir, "/", "\\");
#endif
                    path = this->choosedir;
                    this->choosedir = "";
                    mci->items[i]->choosing = false;
                }
            }
        }


        if (mci->items[i]->type == PREF_PATHS) {
            std::vector<std::string> *paths= this->prefsearchdirs;

            // mousewheel scroll
            this->pathscroll -= this->mousewheel;
            if (this->pathscroll < 0) this->pathscroll = 0;
            if (paths->size() > 6 && paths->size() - this->pathscroll < 6) {
                this->pathscroll = paths->size() - 5;
            }
            if (paths->size() < 6) {
                this->pathscroll = 0;
            }

            // GUI arrow scroll
            this->pathscroll = this->handle_scrollboxes(*this->defaultsearchscrollup,
                                                        *this->defaultsearchscrolldown,
                                                        paths->size(), this->pathscroll, 6,
                                                        mx, my);

            int size = std::min(5, (int) paths->size());

            for (int j = 0; j < size; j++) {
                // display and handle directory item(s) (list)
                std::string path = (*(paths))[j];
                draw_box(white, black, mci->items[i]->namebox->vtxcoords->x1, mci->items[i]->namebox->vtxcoords->y1 - j * 0.2f, mci->items[i]->namebox->vtxcoords->w, mci->items[i]->namebox->vtxcoords->h, -1);
                render_text(mci->items[i]->name, white, -0.5f + 0.1f, mci->items[i]->namebox->vtxcoords->y1 - j * 0.2f + 0.05f, 0.0024f, 0.004f, 1, 0);
                draw_box(white, black, mci->items[i]->valuebox->vtxcoords->x1, mci->items[i]->valuebox->vtxcoords->y1 - j * 0.2f, mci->items[i]->valuebox->vtxcoords->w, mci->items[i]->valuebox->vtxcoords->h, -1);
                if (this->pathrenaming != j) {
                    render_text((*(paths))[j + (this->pathscroll)], white,
                                mci->items[i]->valuebox->vtxcoords->x1 + 0.05f, mci->items[i]->valuebox->vtxcoords->y1 - j * 0.2f + 0.05f, 0.0024f, 0.004f, 1, 0);
                }
                else if (this->pathrenaming == j) {
                    if (this->renaming == EDIT_NONE) {
                        this->pathrenaming = -1;
                        (*(paths))[j + (this->pathscroll)] = this->inputtext;
                        if (size == 1) (*(paths))[j + (this->pathscroll)] = this->inputtext;
                    }
                    else if (this->renaming == EDIT_CANCEL) {
                        this->pathrenaming = -1;
                    }
                    else {
                        do_text_input(mci->items[i]->valuebox->vtxcoords->x1 + 0.05f, mci->items[i]->valuebox->vtxcoords->y1 - j * 0.2f + 0.05f, 0.0024f, 0.004f, mx, my, this->xvtxtoscr(0.6f), 1, mci->items[i], true);
						mainprogram->directmode = true;
                    }
                }
                if (mci->items[i]->valuebox->in(mx, my - yvtxtoscr(j * 0.2f))) {
                    if (this->leftmouse) {
                         if (this->pathrenaming == j) {
                            this->pathrenaming = -1;
                            end_input();
                            break;
                        }
                        this->pathrenaming = j;
                        this->renaming = EDIT_STRING;
                        this->inputtext = (*(paths))[j + (this->pathscroll)];
                        this->cursorpos0 = this->inputtext.length();
                        SDL_StartTextInput(mainprogram->prefwindow);
                    }
                }
                draw_box(white, black, mci->items[i]->rembox->vtxcoords->x1,
                         mci->items[i]->rembox->vtxcoords->y1 - j * 0.2f, mci->items[i]->rembox->vtxcoords->w,
                         mci->items[i]->rembox->vtxcoords->h, -1);
                render_text("X", white,
                            mci->items[i]->rembox->vtxcoords->x1 + 0.04f, mci->items[i]->rembox->vtxcoords->y1 - j * 0.2f + 0.07f, 0.0024f, 0.004f, 1, 0);
                if (mci->items[i]->rembox->in(mx, my - yvtxtoscr(j * 0.2f))) {
                    if (this->leftmouse) {
                        this->prefsearchdirs->erase((*(this->prefsearchdirs)).begin() + j + (this->pathscroll));
                        break;
                    }
                }
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.02f,
                         mci->items[i]->iconbox->vtxcoords->y1 - j * 0.2f + 0.05f, 0.06f, 0.07f, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.05f,
                         mci->items[i]->iconbox->vtxcoords->y1 - j * 0.2f + 0.11f, 0.025f, 0.03f, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1,
                         mci->items[i]->iconbox->vtxcoords->y1 - j * 0.2f, mci->items[i]->iconbox->vtxcoords->w,
                         mci->items[i]->iconbox->vtxcoords->h, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.02f,
                         mci->items[i]->iconbox->vtxcoords->y1 - j * 0.2f + 0.05f, 0.06f, 0.07f, -1);
                draw_box(white, black, mci->items[i]->iconbox->vtxcoords->x1 + 0.05f,
                         mci->items[i]->iconbox->vtxcoords->y1 - j * 0.2f + 0.11f, 0.025f, 0.03f, -1);
                if (mci->items[i]->iconbox->in(mx, my - yvtxtoscr(j * 0.2f))) {
                    if (this->leftmouse) {
                        this->filereqon = true;
                        this->choosing = j;
                        this->pathto = "CHOOSEDIR";
                        std::string title = "Open " + mci->items[i]->name + " directory";
                        std::thread filereq(&Program::get_dir, this, title.c_str(),
                                            std::filesystem::canonical(path).generic_string());
                        filereq.detach();
                    }
                }
                if (this->choosing == j && this->choosedir != "") {
#ifdef WINDOWS
                    boost::replace_all(this->choosedir, "/", "\\");
#endif
                    (*(paths))[j + (this->pathscroll)] = this->choosedir;
                    this->choosedir = "";
                    this->choosing = -1;
                    this->filereqon = false;
                }
            }
            std::unique_ptr <Boxx> box = std::make_unique <Boxx> ();
            box->vtxcoords->x1 = -0.3f;
            box->vtxcoords->y1 = -0.8f;
            box->vtxcoords->w = 0.5f;
            box->vtxcoords->h = 0.2f;
            box->upvtxtoscr();
	        {
		        BoxRoundness round(0.5f);
            	draw_box(white, black, box, -1);
	        }
            render_text("+ GLOBAL SEARCH DIR", white, -0.275f, -0.8f + 0.03f, 0.0024f, 0.004f, 1, 0);
            if (box->in(mx, my) && this->leftmouse) {
                this->pathto = "ADDSEARCHDIR";
                this->filereqon = true;
                std::thread filereq(&Program::get_dir, this, "Add a search location",
                                    this->currfilesdir_checked());
                filereq.detach();
            }
        }


        if (mci->items[i]->connected) mci->items[i]->namebox->in(mx, my); //trigger tooltip
	}

    if (this->prefonoff) {
        // prefonoff mousewheel scroll
        this->onoffscroll -= this->mousewheel;
        if (this->onoffscroll < 0) this->onoffscroll = 0;
        if (cnt > 9 && cnt - this->onoffscroll < 9) {
            this->onoffscroll = cnt - 8;
        }
        if (cnt < 9) {
            this->onoffscroll = 0;
        }

        // GUI arrow scroll
        this->onoffscroll = this->handle_scrollboxes(*this->defaultsearchscrollup,
                                                    *this->defaultsearchscrolldown,
                                                    cnt, this->onoffscroll, 8,
                                                    mx, my);
    }

    this->qualfr = std::clamp((int)this->qualfr, 1, 10);

    std::unique_ptr <Boxx> box = std::make_unique <Boxx> ();
	box->vtxcoords->x1 = 0.75f;
	box->vtxcoords->y1 = -1.0f;
	box->vtxcoords->w = 0.3f;
	box->vtxcoords->h = 0.2f;
	box->upvtxtoscr();
	draw_box(white, black, box, -1);
	if (box->in(mx, my)) {
		draw_box(white, lightblue, box, -1);
		if (this->leftmouse) {
			for (int i = 0; i < mci->items.size(); i++) {
				if (mci->items[i]->renaming) {
					mci->items[i]->renaming = false;
					end_input();
					break;
				}
			}
			this->renaming = EDIT_NONE;
			this->prefs->load();
			this->prefon = false;
			this->drawnonce = false;
            this->pathscroll = 0;  // needed after global search listing
			SDL_HideWindow(this->prefwindow);
			SDL_RaiseWindow(this->mainwindow);
		}
	}
	render_text("CANCEL", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);


	// SAVE
	box->vtxcoords->x1 = 0.45f;
	box->upvtxtoscr();
	{
		BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
		draw_box(white, black, box, -1);
		if (box->in(mx, my)) {
			draw_box(white, lightblue, box, -1);
			if (this->leftmouse) {
				for (int j = 1; j < this->prefs->items.size(); j++) {
					PrefCat *item = this->prefs->items[j];
					for (int i = 0; i < item->items.size(); i++) {
						if (item->items[i]->name == "Project output video width") {
							mainprogram->project->ow[1] = item->items[i]->value;
						}
						if (item->items[i]->name == "Project output video height") {
							mainprogram->project->oh[1] = item->items[i]->value;
						}
						if (item->items[i]->name == "Project target framerate") {
							mainprogram->project->targetframerate = item->items[i]->value;
							// Re-entering prefs re-populates this field from
							// mainprogram->projtargetframerate (see the
							// enteringprefs sync above), not from
							// project->targetframerate directly - without this,
							// saving updated the live framerate correctly but
							// left that shadow copy stale, so reopening prefs
							// showed the old value again.
							mainprogram->projtargetframerate = item->items[i]->value;
						}
						if (item->items[i]->name == "Autosave interval (minutes)") {
							// Nothing else ever writes this field's typed value into
							// the live mainprogram->asminutes (the fallback below only
							// fires if still mid-edit when Save is clicked, and even
							// then writes it as an int into what is actually a float).
							mainprogram->asminutes = item->items[i]->value;
						}
						if (item->items[i]->renaming) {
							if (item->items[i]->type == PREF_ONOFF) {
								*(bool *) item->items[i]->dest = item->items[i]->value;
								break;
							}
							if (item->items[i]->type == PREF_STRING) {
								item->items[i]->str = this->inputtext;
								end_input();
								*(std::string *) item->items[i]->dest = item->items[i]->str;
								break;
							}
							if (item->items[i]->type == PREF_PATH) {
								item->items[i]->path = this->inputtext;
								end_input();
								*(std::string *) item->items[i]->dest = item->items[i]->path;
								break;
							}
							if (item->items[i]->type == PREF_NUMBER) {
								try {
									item->items[i]->value = std::stoi(this->inputtext);
									*(int *) item->items[i]->dest = item->items[i]->value;
								}
								catch (...) {}
								end_input();
								break;
							}
						}

						/*if (item->items[i]->type == PREF_STRING) {
							*(std::string *) item->items[i]->dest = item->items[i]->str;
							break;
						}
						if (item->items[i]->type == PREF_PATH) {
							*(std::string *) item->items[i]->dest = item->items[i]->path;
							break;
						}
						if (item->items[i]->type == PREF_NUMBER) {
							*(float*) item->items[i]->dest = (float)item->items[i]->value;
						}*/

						if (item->items[i]->dest == &this->seatname) {
							if (item->items[i]->str != this->oldseatname) {
								if (this->server) {
									// tell all clients about the new name of the server
									this->net_broadcast(Program::net_frame("RENAMED", this->oldseatname + '\0' + this->seatname + '\0'));
								}
								else if (mainprogram->connected > 0 && this->clientsock != (SOCKET)-1) {
									this->net_send_async(this->clientsock, Program::net_frame("CHANGE_NAME", this->seatname + '\0'));
								}
							}
						}
					}
				}
				if (this->projnamechanged) {  // project name not included in preferences file, only change if
					// user clicks SAVE
					if (this->projname != remove_extension(basename(this->project->path))) {
						// project name changed
						// rename project file
						remove(this->project->path);

						for (std::filesystem::recursive_directory_iterator end_dir_it, it(this->project->autosavedir); it != end_dir_it; ++it) {
							// adapt autosave names
							std::string p = it->path().string();
							if (basename(p).find(this->project->name) != std::string::npos) {
								std::string p2 = p;
								p.replace(p.rfind(this->project->name), this->project->name.size(), this->projname);
								rename(p2, p);
							}
						}

						this->project->name = this->projname;
						std::string pathdir = dirname(this->project->path);
						std::string newdir = dirname(pathdir.substr(0, pathdir.size() - 1)) + this->project->name + "/";
						// rename project directory
						rename(pathdir, newdir);
						// adapt recent project list
						int pos = std::find(this->recentprojectpaths.begin(), this->recentprojectpaths.end(), this->project->path) - this->recentprojectpaths.begin();
						this->project->path = newdir +
													 this->project->name + ".ewocvj";
						if (pos < this->recentprojectpaths.size()) {
							this->recentprojectpaths[pos] = this->project->path;
							this->write_recentprojectlist();
						}
						std::string bubd = this->project->binsdir;
						std::string busd = this->project->shelfdir;
						std::string buad = this->project->autosavedir;
						std::string bued = this->project->elementsdir;
						this->project->binsdir = newdir + "bins/";
						this->project->recdir = newdir + "recordings/";
						this->project->shelfdir = newdir + "shelves/";
						this->project->autosavedir = newdir + "autosaves/";
						this->project->elementsdir = newdir + "elements/";
						for (int i = 0; i < binsmain->bins.size(); i++) {
							for (int j = 0; j < binsmain->bins[i]->elements.size(); j++) {
								std::string str = binsmain->bins[i]->elements[j]->path;
								if (str.find(bubd) != std::string::npos) {
									str.replace(str.find(bubd), bubd.size(), this->project->binsdir);
									binsmain->bins[i]->elements[j]->path = str;
									binsmain->bins[i]->elements[j]->relpath = safe_relative(str, mainprogram->project->binsdir);
								}
								std::string str2 = binsmain->bins[i]->elements[j]->absjpath;
								if (str2.find(bubd) != std::string::npos) {
									str2.replace(str2.find(bubd), bubd.size(), this->project->binsdir);
									binsmain->bins[i]->elements[j]->absjpath = str2;
									binsmain->bins[i]->elements[j]->reljpath = safe_relative(str2, mainprogram->project->binsdir);
									binsmain->bins[i]->elements[j]->jpegpath = str2;
								}
							}
						}
						for (int i = 0; i < 2; i++) {
							for (int b = 0; b < 4; b++)
							{
								for (int j = 0; j < this->shelves[i][b]->elements.size(); j++) {
									std::string str = this->shelves[i][b]->elements[j]->path;
									std::string jstr = this->shelves[i][b]->elements[j]->jpegpath;
									if (str.find(busd) != std::string::npos) {
										str = str.replace(str.find(busd), busd.size(), this->project->shelfdir);
										this->shelves[i][b]->elements[j]->path = str;
									}
									if (jstr.find(busd) != std::string::npos) {
										jstr = jstr.replace(jstr.find(busd), busd.size(), this->project->shelfdir);
										this->shelves[i][b]->elements[j]->jpegpath = jstr;
									}
								}
							}
						}
					}
				}

				retarget->globalsearchdirs = *this->prefsearchdirs;

				// set output resolution from project settings
				this->projnamechanged = false;
				this->renaming = EDIT_NONE;
				this->prefs->save();
				this->prefs->load();
				this->prefon = false;
				this->drawnonce = false;
				if ((this->deepcolorpref || this->hdroutput) != this->deepcolor ||
				    (this->deepcolorpref && this->output10pref && !this->hdroutput) != this->output10 ||
				    this->hdroutputpref != this->hdroutput) {
					this->infostr = "Restart EWOCvj2 to apply the 16-bit / 10-bit / HDR setting";
				}

				osc_apply_prefs();		// OSC on/off, ports, localhost only
                link_apply_prefs();		// Ableton Link on/off, quantum, latency offset
                midiclock_apply_prefs();	// MIDI clock in/out on/off, ports
                timecode_apply_prefs();	// timecode source, frame rate, offset

				this->beatdet = new BeatDetektor(this->minbpm, this->minbpm * 2, nullptr);
				this->austarttime = std::chrono::high_resolution_clock::now();

				if (this->saveproject) {
					if (this->project->path.find("autosave") != std::string::npos) {
						this->path = this->project->bupp;
						this->pathto = "SAVEPROJECT";
					} else {
						this->project->save(this->project->path);
					}
				}
				this->ow[1] = this->project->ow[1];
				this->oh[1] = this->project->oh[1];
				this->set_ow3oh3();
				this->handle_changed_owoh();

				SDL_HideWindow(this->prefwindow);
				SDL_RaiseWindow(this->mainwindow);
			}
		}
	}
	render_text("SAVE", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 1, 0);
    if (saveproject) render_text("+PROJECT", white, box->vtxcoords->x1 + 0.06f, box->vtxcoords->y1 + 0.1f, 0.0024f, 0.004f, 1, 0);

    this->tooltips_handle(1);

	this->bvao = this->boxvao;
	this->bvbuf = this->boxvbuf;
	this->btbuf = this->boxtbuf;
	this->middlemouse = false;
	this->rightmouse = false;
	this->menuactivation = false;
	this->mx = -1;
	this->my = -1;

	this->insmall = false;

	return true;
}

/*void Program::longtooltip_prepare(Boxx *box) {
    float fac = 1.0f;
    if (box->smflag) fac = 4.0f;

    std::vector<std::string> texts;
    int pos = 0;
    while (pos < box->tooltip.length() - 1) {
        int oldpos = pos;
        pos = box->tooltip.rfind(" ", pos + 58);
        if (pos == -1) break;
        texts.push_back(box->tooltip.substr(oldpos, pos - oldpos));
    }
    float x = 99.0f;  //first print offscreen
    float y = 99.0f;
    float textw = 0.5f * sqrt(1.0f);
    float texth = 0.092754f * sqrt(1.0f);
    render_text(box->tooltiptitle, orange, x, y, 0.00045f * fac, 0.00075f * fac, box->smflag, 0);
    for (int i = 0; i < texts.size(); i++) {
        render_text(texts[i], white, x, y, 0.00045f * fac, 0.00075f * fac, box->smflag, 0);
    }
    return;
}*/

void Program::tooltips_handle(int win) {
	// draw tooltip
	float orange[] = { 1.0f, 0.5f, 0.0f, 1.0f };
	float fac = 1.0f;

	mainprogram->frontbatch = true;

	if (mainprogram->prefon || mainprogram->midipresets) fac = 4.0f;

	if (mainprogram->tooltipmilli > 2000 && !mainprogram->menuondisplay) {
		if (mainprogram->longtooltips) {
			std::vector<std::string> texts;
			int pos = 0;

			while (pos < mainprogram->tooltipbox->tooltip.length() - 1) {
				int oldpos = pos;
				pos = mainprogram->tooltipbox->tooltip.rfind(" ", pos + 58);
				if (pos == -1) break;
				texts.push_back(mainprogram->tooltipbox->tooltip.substr(oldpos, pos - oldpos));
			}
			float x = mainprogram->tooltipbox->vtxcoords->x1 + mainprogram->tooltipbox->vtxcoords->w + 0.015f;
			float y = mainprogram->tooltipbox->vtxcoords->y1 - 0.015f * glob->w / glob->h - 0.015f;
			if (mainprogram->tooltipbox->vtxcoords->w == 2.2f)
			{
				// when in mainprogram->mainbox (main menu tooltip)
				x = mainprogram->xscrtovtx(mainprogram->mx) - 1.0f;
				y = mainprogram->yscrtovtx(glob->h - mainprogram->my) - 1.0f;
			}
			float textw = 0.4f * sqrt(fac);
			float texth = 0.092754f * sqrt(fac);
			if ((x + textw) > 1.0f) x = x - textw - ((mainprogram->tooltipbox->vtxcoords->w == 2.2f) * textw * 0.2f) - 0.03f - ((mainprogram->tooltipbox->vtxcoords->w != 2.2f) * mainprogram->tooltipbox->vtxcoords->w);
			if ((y - texth * (texts.size() + 1) - 0.015f) < -1.0f) y = -1.0f + texth * (texts.size() + 1) - 0.015f;
			if (x < -1.0f) x = -1.0f;
			{
				BoxRoundness round(1.0f, true, false, true, false);
				draw_box(black, black, x, y - texth, textw, texth + 0.015f, -1);
			}
			render_text(mainprogram->tooltipbox->tooltiptitle, orange, x + 0.0225f * sqrt(fac), y - texth + 0.045f * sqrt(fac), 0.00045f * fac, 0.00075f * fac, win, 0);
			for (int i = 0; i < texts.size(); i++) {
				y -= texth;
				{
					BoxRoundness round(1.0f, false, (i == texts.size() - 1), false, (i == texts.size() - 1));
					draw_box(black, black, x, y - texth, textw, texth + 0.015f, -1);
				}
				render_text(texts[i], white, x + 0.0225f * sqrt(fac), y - texth + 0.045f * sqrt(fac), 0.00045f * fac, 0.00075f * fac, win, 0);
			}
		}
		else {
			float x = mainprogram->xscrtovtx(mainprogram->mx) - 0.95f;
			float y = mainprogram->yscrtovtx(glob->h - mainprogram->my) - 1.05f;
			float textw = 0.4f * sqrt(fac);
			float texth = 0.092754f * sqrt(fac);
			if ((x + textw) > 1.0f) x = x - textw - ((mainprogram->tooltipbox->vtxcoords->w == 2.2f) * textw * 0.2f) - 0.03f - ((mainprogram->tooltipbox->vtxcoords->w != 2.2f) * mainprogram->tooltipbox->vtxcoords->w);
			if ((y - texth - 0.015f) < -1.0f) y = -1.0f + texth - 0.015f;
			if (x < -1.0f) x = -1.0f;
			{
				BoxRoundness round(1.0f);
				draw_box(black, black, x, y - 0.092754f, textw, 0.092754f + 0.015f, -1);
			}
			render_text(mainprogram->tooltipbox->tooltiptitle, orange, x + 0.0225f * sqrt(fac), y - 0.092754f + 0.045f * sqrt(fac), 0.00045f * fac, 0.00075f * fac, win, 0);
		}
	}

	mainprogram->frontbatch = false;
}

int Program::config_midipresets_handle() {
	int mx = -1;
	int my = -1;
	if (SDL_GetMouseFocus() == mainprogram->config_midipresetswindow) {
		SDL_PumpEvents();
		float fmx = 0.0f, fmy = 0.0f;
		SDL_GetMouseState(&fmx, &fmy);
		mx = (int)fmx;
		my = (int)fmy;
		mx *= glob->dpiscale;
		my *= glob->dpiscale;
	}

	mainprogram->insmall = true;

	mainprogram->directmode = true;

	SDL_GL_MakeCurrent(mainprogram->config_midipresetswindow, glc);
	mainprogram->bvao = mainprogram->tmboxvao;
	mainprogram->bvbuf = mainprogram->tmboxvbuf;
	mainprogram->btbuf = mainprogram->tmboxtbuf;
	glClear(GL_COLOR_BUFFER_BIT);

	if (mainprogram->rightmouse) {
		mainprogram->tmlearn = TM_NONE;
		mainprogram->menuactivation = false;
	}

	std::string lmstr;
	if (mainprogram->midipresetsset == 0) lmstr = "A";
	else if (mainprogram->midipresetsset == 1) lmstr = "B";
	else if (mainprogram->midipresetsset == 2) lmstr = "C";
	else if (mainprogram->midipresetsset == 3) lmstr = "D";
    if (mainprogram->tmlearn != TM_NONE) {
        std::string tempstr = "Creating settings for midideck " + lmstr;
        render_text(tempstr, white, -0.3f, 0.2f, 0.0024f, 0.004f, 2);
    }
	switch (mainprogram->tmlearn) {
	case TM_NONE:
		break;
	case TM_PLAY:
		render_text("Learn MIDI Play Forward", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	case TM_BACKW:
		render_text("Learn MIDI Play Backward", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	case TM_BOUNCE:
		render_text("Learn MIDI Play Bounce", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	case TM_FRFORW:
		render_text("Learn MIDI Frame Forward", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
    case TM_FRBACKW:
        render_text("Learn MIDI Frame Backward", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
        break;
    case TM_STOP:
        render_text("Learn MIDI Stop play", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
        break;
    case TM_LOOP:
        render_text("Learn MIDI Loop Play", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
        break;
	case TM_SPEED:
		render_text("Learn MIDI Set Play Speed", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	case TM_SPEEDZERO:
		render_text("Learn MIDI Set Play Speed to Zero", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	case TM_OPACITY:
		render_text("Learn MIDI Set Opacity", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	case TM_FREEZE:
		render_text("Learn MIDI Scratchwheel Freeze", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
    case TM_SCRATCH1:
        render_text("Learn MIDI Scratchwheel when wheel not touched", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
        break;
    case TM_SCRATCH2:
        render_text("Learn MIDI Scratchwheel when wheel touched", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
        break;
    case TM_CROSS:
		render_text("Learn MIDI Crossfade", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
    case TM_BEATTHRES:
		render_text("Learn MIDI Beat Detection Threshold", white, -0.3f, 0.0f, 0.0024f, 0.004f, 2);
		break;
	}
    if (mainprogram->tmlearn != TM_NONE) render_text("Rightmouse button cancels ", white, -0.3f, -0.2f, 0.0024f, 0.004f, 2);

    if (mainprogram->tmlearn == TM_NONE) {
        //draw config_midipresets_handle screen
        for (int i = 0; i < 4; i++) {
        	{
        		BoxRoundness round(mainprogram->paramroundness * 2.0f * (i == 3), false, true, false, true);
        		if (mainprogram->configcatmidi == i) draw_box(white, darkgreen1, mainprogram->tmcat[i], -1);
        		else draw_box(white, black, mainprogram->tmcat[i], -1);
        		if (mainprogram->tmcat[i]->in(mx, my)) {
        			draw_box(red, lightblue, mainprogram->tmcat[i], -1);
        			if (mainprogram->leftmouse) {
        				mainprogram->configcatmidi = i;
        			}
        		}
        	}
        }
        render_text("Layer controls", white, -0.25f, 0.945f, 0.0024f, 0.004f, 2);
        render_text("Shelf buttons", white, -0.25f, 0.865f, 0.0024f, 0.004f, 2);
        render_text("Loopstation buttons", white, -0.25f, 0.785f, 0.0024f, 0.004f, 2);
        render_text("Scene buttons", white, -0.25f, 0.705f, 0.0024f, 0.004f, 2);

        if (mainprogram->configcatmidi == 0) {
            for (int i = 0; i < 4; i++) {
	            {
		            BoxRoundness round(mainprogram->paramroundness * 2.0f * (i == 3), false, false, false, true);
	            	if (mainprogram->midipresetsset == i) draw_box(white, darkgreen1, mainprogram->tmset[i], -1);
	            	else draw_box(white, black, mainprogram->tmset[i], -1);
	            	if (mainprogram->tmset[i]->in(mx, my)) {
	            		draw_box(red, lightblue, mainprogram->tmset[i], -1);
	            		if (mainprogram->leftmouse) {
	            			mainprogram->midipresetsset = i;
	            		}
	            	}
	            }
            }
            render_text("Set A", white, 0.21f, 0.96f, 0.0018f, 0.003f, 2);
            render_text("Set B", white, 0.21f, 0.90f, 0.0018f, 0.003f, 2);
            render_text("Set C", white, 0.21f, 0.84f, 0.0018f, 0.003f, 2);
            render_text("Set D", white, 0.21f, 0.78f, 0.0018f, 0.003f, 2);
            LayMidi *lm = nullptr;
            if (mainprogram->midipresetsset == 0) lm = laymidiA;
            else if (mainprogram->midipresetsset == 1) lm = laymidiB;
            else if (mainprogram->midipresetsset == 2) lm = laymidiC;
            else if (mainprogram->midipresetsset == 3) lm = laymidiD;

        	float yoff = 0.025f;

            draw_box(white, black, mainprogram->tmplay, -1);
            // TM_PLAY learns genplay
            if (lm->genplay->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmplay, -1);
            if (mainprogram->tmplay->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmplay, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_PLAY;
                }
            }
            register_triangle_draw(white, white, -0.1f, -0.83f, 0.06f, 0.12f, RIGHT, CLOSED, true);

            draw_box(white, black, mainprogram->tmbackw, -1);
            // TM_BACKW learns genbackw
            if (lm->genbackw->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmbackw, -1);
            if (mainprogram->tmbackw->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmbackw, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_BACKW;
                }
            }
        	render_text("SWAP", white, -0.28f, -0.8f + yoff, 0.0024f, 0.004f, 2);
        	render_text("DIR", white, -0.28f, -0.87f + yoff, 0.0024f, 0.004f, 2);

            draw_box(white, black, mainprogram->tmfrforw, -1);
            if (lm->frforw->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmfrforw, -1);
            if (mainprogram->tmfrforw->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmfrforw, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_FRFORW;
                }
            }
            register_triangle_draw(white, white, 0.05f, -0.83f, 0.06f, 0.12f, RIGHT, OPEN, true);

            draw_box(white, black, mainprogram->tmstop, -1);
            if (lm->stop->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmstop, -1);
            if (mainprogram->tmstop->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmstop, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_STOP;
                }
            }
            draw_box(white, white, mainprogram->tmstop->vtxcoords->x1 + 0.04f,
                     mainprogram->tmstop->vtxcoords->y1 + 0.065f, 0.07f, 0.13f, -1);

            draw_box(white, black, mainprogram->tmloop, -1);
            if (lm->loop->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmloop, -1);
            if (mainprogram->tmloop->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmloop, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_LOOP;
                }
            }
            render_text("LP", white, mainprogram->tmloop->vtxcoords->x1 + 0.06f,
                        mainprogram->tmloop->vtxcoords->y1 + 0.1f, 0.0024f, 0.004f, 2);

            draw_box(white, black, mainprogram->tmfrbackw, -1);
            if (lm->frbackw->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmfrbackw, -1);
            if (mainprogram->tmfrbackw->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmfrbackw, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_FRBACKW;
                }
            }
            register_triangle_draw(white, white, -0.4f, -0.83f + yoff, 0.06f, 0.12f, LEFT, OPEN, true);

            draw_box(white, black, mainprogram->tmspeed, -1);
            if (lm->speed->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmspeed, -1);
            if (mainprogram->tmspeedzero->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmspeedzero, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_SPEEDZERO;
                }
            } else if (mainprogram->tmspeed->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmspeed, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_SPEED;
                }
                draw_box(white, black, mainprogram->tmspeedzero, -1);
                if (lm->speedzero->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmspeedzero, -1);
            } else {
                draw_box(white, black, mainprogram->tmspeedzero, -1);
                if (lm->speedzero->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmspeedzero, -1);
            }
            render_text("ONE", white, -0.755f, -0.08f + yoff, 0.0024f, 0.004f, 2);
            render_text("SPEED", white, -0.765f, -0.48f + yoff, 0.0024f, 0.004f, 2);

        	draw_box(white, black, mainprogram->tmcross, -1);
        	if (lm->crossfade->midi0 != -1) {
        		draw_box(white, darkgreen2, mainprogram->tmcross, -1);
        	}
        	if (mainprogram->tmcross->in(mx, my)) {
        		draw_box(white, lightblue, mainprogram->tmcross, -1);
        		if (mainprogram->leftmouse) {
        			mainprogram->tmlearn = TM_CROSS;
        		}
        	}
        	render_text("CROSSFADE", white, -0.195f, -0.48f + yoff, 0.0024f, 0.004f, 2);

        	draw_box(white, black, mainprogram->tmbeatthres, -1);
        	if (lm->beatthres->midi0 != -1) {
        		draw_box(white, darkgreen2, mainprogram->tmbeatthres, -1);
        	}
        	if (mainprogram->tmbeatthres->in(mx, my)) {
        		draw_box(white, lightblue, mainprogram->tmbeatthres, -1);
        		if (mainprogram->leftmouse) {
        			mainprogram->tmlearn = TM_BEATTHRES;
        		}
        	}
        	render_text("BEAT THRESHOLD", white, -0.195f, -0.63f + yoff, 0.0024f, 0.004f, 2);

        	draw_box(white, black, mainprogram->tmopacity, -1);
            if (lm->opacity->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmopacity, -1);
            if (mainprogram->tmopacity->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmopacity, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_OPACITY;
                }
            }
            render_text("OPACITY", white, 0.605f, -0.48f + yoff, 0.0024f, 0.004f, 2);

            if (lm->scrinvert) {
                draw_box(white, green, mainprogram->tmscrinvert, -1);
            }
            else {
                draw_box(white, black, mainprogram->tmscrinvert, -1);
            }
            if (mainprogram->tmscrinvert->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmscrinvert, -1);
                if (mainprogram->leftmouse) {
                    lm->scrinvert = !lm->scrinvert;
                }
            }
            render_text("INVERT", white, 0.26f, 0.12f + yoff, 0.0024f, 0.004f, 2);

            if (mainprogram->tmfreeze->in(mx, my)) {
                draw_box(white, lightblue, mainprogram->tmfreeze, -1);
                if (mainprogram->leftmouse) {
                    mainprogram->tmlearn = TM_FREEZE;
                }
            } else {
                if (lm->scratch1->midi0 != -1) draw_box(darkgreen2, 0.0f, 0.1f, 0.4f, 3, smw, smh);
                if (lm->scratch2->midi0 != -1) draw_box(darkgreen2, 0.0f, 0.1f, 0.4f, 4, smw, smh);
                if (sqrt(pow((mx / (glob->w / 2.0f) - 1.0f) * glob->w / glob->h, 2) +
                         pow((glob->h - my) / (glob->h / 2.0f) - 1.1f, 2)) < 0.4f) {
                    if (my < glob->h - mainprogram->yvtxtoscr(1.1f)) {
                        draw_box(lightblue, 0.0f, 0.1f, 0.4f, 3, smw, smh);
                        mainprogram->tmscratch1->in(mx, my);  //tooltip
                        if (mainprogram->leftmouse) {
                            mainprogram->tmlearn = TM_SCRATCH1;
                        }
                    }
                    else {
                        draw_box(lightblue, 0.0f, 0.1f, 0.4f, 4, smw, smh);
                        mainprogram->tmscratch2->in(mx, my);  //tooltip
                        if (mainprogram->leftmouse) {
                            mainprogram->tmlearn = TM_SCRATCH2;
                        }
                    }
                }
                register_line_draw(white, -0.2f, 0.1f, 0.2f, 0.1f, true);
                draw_box(white, black, mainprogram->tmfreeze, -1);
                if (lm->scratchtouch->midi0 != -1) draw_box(white, darkgreen2, mainprogram->tmfreeze, -1);
            }
            draw_box(white, 0.0f, 0.1f, 0.4f, 2, smw, smh);
            render_text("SCRATCH1", white, -0.1f, 0.35f + yoff, 0.0024f, 0.004f, 2);
            render_text("SCRATCH2", white, -0.1f, -0.2f + yoff, 0.0024f, 0.004f, 2);
            render_text("FREEZE", white, -0.08f, 0.12f + yoff, 0.0024f, 0.004f, 2);

            std::unique_ptr<Boxx> box = std::make_unique<Boxx>();
            box->vtxcoords->x1 = -1.0f;
            box->vtxcoords->y1 = -1.0f;
            box->vtxcoords->w = 0.3f;
            box->vtxcoords->h = 0.2f;
            box->upvtxtoscr();
	        {
		        BoxRoundness round(mainprogram->paramroundness, false, false, true, false);
            	draw_box(white, black, box, -1);
            	if (box->in(mx, my)) {
            		draw_box(white, lightblue, box, -1);
            		if (mainprogram->leftmouse) {
            			lm->play->midi0 = -1;
            			lm->backw->midi0 = -1;
            			lm->genplay->midi0 = -1;
            			lm->genbackw->midi0 = -1;
            			lm->bounce->midi0 = -1;
            			lm->frforw->midi0 = -1;
            			lm->frbackw->midi0 = -1;
            			lm->stop->midi0 = -1;
            			lm->loop->midi0 = -1;
            			lm->scratch1->midi0 = -1;
            			lm->scratch2->midi0 = -1;
            			lm->scratchtouch->midi0 = -1;
            			lm->speed->midi0 = -1;
            			lm->speedzero->midi0 = -1;
            			lm->opacity->midi0 = -1;
            			lm->play->midi1 = -1;
            			lm->backw->midi1 = -1;
            			lm->genplay->midi1 = -1;
            			lm->genbackw->midi1 = -1;
            			lm->bounce->midi1 = -1;
            			lm->frforw->midi1 = -1;
            			lm->frbackw->midi1 = -1;
            			lm->stop->midi1 = -1;
            			lm->loop->midi1 = -1;
            			lm->scratch1->midi1 = -1;
            			lm->scratch2->midi1 = -1;
            			lm->scratchtouch->midi1 = -1;
            			lm->speed->midi1 = -1;
            			lm->speedzero->midi1 = -1;
            			lm->opacity->midi1 = -1;
            			lm->play->unregister_midi();
            			lm->backw->unregister_midi();
            			lm->genplay->unregister_midi();
            			lm->genbackw->unregister_midi();
            			lm->bounce->unregister_midi();
            			lm->frforw->unregister_midi();
            			lm->frbackw->unregister_midi();
            			lm->stop->unregister_midi();
            			lm->loop->unregister_midi();
            			lm->scratch1->unregister_midi();
            			lm->scratch2->unregister_midi();
            			lm->scratchtouch->unregister_midi();
            			lm->speed->unregister_midi();
            			lm->speedzero->unregister_midi();
            			lm->opacity->unregister_midi();
            			return 0;
            		}
            	}
	        }
            render_text("NEW", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 2);
        }
    }


	if (mainprogram->configcatmidi == 1) {
	    for (int m = 0; m < 2; m++) {
            for (int j = 0; j < 4; j++) {
                for (int i = 0; i < 4; i++) {
                    ShelfElement *elem = mainprogram->shelves[m][mainmix->currbank[m]]->elements[j * 4 + i];
                    Boxx box;
                    box.vtxcoords->x1 = m + i * 0.16f - 0.8f;
                    box.vtxcoords->y1 = (3 - j) * 0.28f - 0.56f;
                    box.vtxcoords->w = 0.16f;
                    box.vtxcoords->h = 0.28f;
                    box.upvtxtoscr();
                    box.tooltiptitle = "Shelf button MIDI config ";
                    box.tooltip = "Leftclicking this box allows setting a MIDI control for this shelf element. ";
                    if (elem->button->midi[0] != -1) draw_box(white, darkgreen1, &box, -1);
                    else draw_box(white, black, &box, -1);
                    if (box.in(mx, my)) {
                        draw_box(white, lightblue, &box, -1);
                        if (mainprogram->leftmouse) {
                            mainmix->learn = true;
                            mainmix->learnparam = nullptr;
                            mainmix->learnbutton = mainprogram->shelves[m][mainmix->currbank[m]]->buttons[j * 4 + i];
                            mainmix->learndouble = true;
                        }
                    }
                }
            }
	    }
        if (mainmix->learn) {
            draw_box(red, blue, -0.3f, -0.0f, 0.6f, 0.3f, -1);
            render_text("Awaiting MIDI input.", white, -0.1f, 0.2f, 0.001f, 0.0016f);
            render_text("Rightclick cancels.", white, -0.1f, 0.06f, 0.001f, 0.0016f);
        }
	}

    if (mainprogram->configcatmidi == 2) {
        for (int i = 0; i < 8; i++) {
            LoopStationElement *elem = loopstation->elements[i + loopstation->confscrpos];
            loopstation->confscrpos = mainprogram->handle_scrollboxes(*loopstation->confupscrbox, *loopstation->confdownscrbox, loopstation->elements.size(), loopstation->confscrpos, 8, mx, my);

            Boxx box;
            box.vtxcoords->x1 = -0.33f;
            box.vtxcoords->y1 = 0.45f - 0.15f * i;
            box.vtxcoords->w = 0.08f;
            box.vtxcoords->h = 0.15f;
            box.upvtxtoscr();
            box.tooltiptitle = "Loopstation record button MIDI config ";
            box.tooltip = "Leftclicking this box allows setting a MIDI control for the record button of this loopstation element. ";
            float radx = box.vtxcoords->w / 2.0f;
            float rady = box.vtxcoords->h / 2.0f;
            if (elem->recbut->midi[0] != -1) draw_box(white, darkgreen1, &box, -1);
            else draw_box(white, black, &box, -1);
            if (box.in(mx, my)) {
                draw_box(white, lightblue, &box, -1);
                if (mainprogram->leftmouse) {
                    mainmix->learn = true;
                    mainmix->learnparam = nullptr;
                    mainmix->learnbutton = elem->recbut;
                    mainmix->learndouble = true;
                }
            }
            draw_box(red, box.vtxcoords->x1 + radx, box.vtxcoords->y1 + rady, 0.045f, 2, smw, smh);

            box.vtxcoords->x1 = -0.25f;
            box.upvtxtoscr();
            box.tooltiptitle = "Loopstation loop play button MIDI config ";
            box.tooltip = "Leftclicking this box allows setting a MIDI control for the loop play button of this loopstation element. ";
            if (elem->loopbut->midi[0] != -1) draw_box(white, darkgreen1, &box, -1);
            else draw_box(white, black, &box, -1);
            if (box.in(mx, my)) {
                draw_box(white, lightblue, &box, -1);
                if (mainprogram->leftmouse) {
                    mainmix->learn = true;
                    mainmix->learnparam = nullptr;
                    mainmix->learnbutton = elem->loopbut;
                    mainmix->learndouble = true;
                }
            }
            draw_box(green, box.vtxcoords->x1 + radx, box.vtxcoords->y1 + rady, 0.045f, 2, smw, smh);

            box.vtxcoords->x1 = -0.17f;
            box.upvtxtoscr();
            box.tooltiptitle = "Loopstation single shot play button MIDI config ";
            box.tooltip = "Leftclicking this box allows setting a MIDI control for the single shot play button of this loopstation element. ";
            if (elem->playbut->midi[0] != -1) draw_box(white, darkgreen1, &box, -1);
            else draw_box(white, black, &box, -1);
            if (box.in(mx, my)) {
                draw_box(white, lightblue, &box, -1);
                if (mainprogram->leftmouse) {
                    mainmix->learn = true;
                    mainmix->learnparam = nullptr;
                    mainmix->learnbutton = elem->playbut;
                    mainmix->learndouble = true;
                }
            }
            draw_box(blue, box.vtxcoords->x1 + radx, box.vtxcoords->y1 + rady, 0.045f, 2, smw, smh);

            render_text(std::to_string(i + loopstation->confscrpos + 1), white, box.vtxcoords->x1 - 0.3f, box.vtxcoords->y1 + 0.06f, 0.0024f, 0.004f, 2);
        }

        if (mainmix->learn) {
            draw_box(red, blue, -0.3f, -0.0f, 0.6f, 0.3f, -1);
            render_text("Awaiting MIDI input.", white, -0.1f, 0.2f, 0.001f, 0.0016f);
            render_text("Rightclick cancels.", white, -0.1f, 0.06f, 0.001f, 0.0016f);
        }
    }

    if (mainprogram->configcatmidi == 3) {
        render_text("Deck A", white, -0.3f, 0.5f, 0.0024f, 0.004f, 2);
        render_text("Deck B", white, 0.1f, 0.5f, 0.0024f, 0.004f, 2);
        for (int m = 0; m < 2; m++) {
            for (int j = 0; j < 4; j++) {
                Scene *scene = mainmix->scenes[m][j];
                Boxx box;
                box.vtxcoords->x1 = m * 0.4f - 0.4f;
                box.vtxcoords->y1 = (3 - j) * 0.22f - 0.44f;
                box.vtxcoords->w = 0.3f;
                box.vtxcoords->h = 0.22f;
                box.upvtxtoscr();
                box.tooltiptitle = "Scene button MIDI config ";
                box.tooltip = "Leftclicking this box allows setting a MIDI control for this scene button. ";
                if (scene->button->midi[0] != -1) draw_box(white, darkgreen1, &box, -1);
                else draw_box(white, black, &box, -1);
                if (box.in(mx, my)) {
                    draw_box(white, lightblue, &box, -1);
                    if (mainprogram->leftmouse) {
                        mainmix->learn = true;
                        mainmix->learnparam = nullptr;
                        mainmix->learnbutton = scene->button;
                        mainmix->learndouble = true;
                    }
                }
                render_text(std::to_string(j + 1), white, box.vtxcoords->x1 + box.vtxcoords->w * 0.5f - 0.01f, box.vtxcoords->y1 + box.vtxcoords->h * 0.5f - 0.02f, 0.0024f, 0.004f, 2);
            }
        }
        if (mainmix->learn) {
            draw_box(red, blue, -0.3f, -0.0f, 0.6f, 0.3f, -1);
            render_text("Awaiting MIDI input.", white, -0.1f, 0.2f, 0.001f, 0.0016f);
            render_text("Rightclick cancels.", white, -0.1f, 0.06f, 0.001f, 0.0016f);
        }
    }


    std::unique_ptr <Boxx> box = std::make_unique <Boxx> ();
	box->vtxcoords->x1 = 0.80f;
	box->vtxcoords->y1 = -1.0f;
	box->vtxcoords->w = 0.2f;
	box->vtxcoords->h = 0.2f;
	box->upvtxtoscr();
	draw_box(white, black, box, -1);
	if (box->in(mx, my)) {
		draw_box(white, lightblue, box, -1);
		if (mainprogram->leftmouse) {
            if (exists(mainprogram->docpath + "midiset.gm")) {
                open_genmidis(mainprogram->docpath + "midiset.gm");
            }
			mainprogram->tmlearn = TM_NONE;
			mainprogram->midipresets = false;
			SDL_HideWindow(mainprogram->config_midipresetswindow);
		}
	}
	render_text("CANCEL", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 2);
	box->vtxcoords->x1 = 0.60f;
	box->upvtxtoscr();
	{
		BoxRoundness round(mainprogram->paramroundness, true, false, false, false);
		draw_box(white, black, box, -1);
		if (box->in(mx, my))
		{
			draw_box(white, lightblue, box, -1);
			if (mainprogram->leftmouse) {
				save_genmidis(mainprogram->docpath + "midiset.gm");
				mainprogram->tmlearn = TM_NONE;
				mainprogram->midipresets = false;
				SDL_HideWindow(mainprogram->config_midipresetswindow);
			}
		}
	}
	render_text("SAVE", white, box->vtxcoords->x1 + 0.02f, box->vtxcoords->y1 + 0.03f, 0.0024f, 0.004f, 2);

	mainprogram->tooltips_handle(2);

	mainprogram->bvao = mainprogram->boxvao;
	mainprogram->bvbuf = mainprogram->boxvbuf;
	mainprogram->btbuf = mainprogram->boxtbuf;
	mainprogram->middlemouse = false;
	mainprogram->rightmouse = false;
	mainprogram->menuactivation = false;
	mainprogram->mx = -1;
	mainprogram->my = -1;

	mainprogram->insmall = false;

    mainprogram->directmode = false;

	return 1;
}


bool Program::config_midipresets_init() {
	if (mainprogram->midipresets) {
		mainprogram->directmode = true;
		if (mainprogram->waitmidi) {
			// wall clock time: clock() measures CPU time, which is not what we want to wait for
			double time_taken = std::chrono::duration<double>(std::chrono::steady_clock::now() - mainprogram->stt).count(); // in seconds
			if (time_taken > 0.1f) {
				mainprogram->waitmidi = 2;
				process_midi_message(
					(int)mainprogram->savedmessage.at(0),
					(int)mainprogram->savedmessage.at(1),
					(int)mainprogram->savedmessage.at(2),
					mainprogram->savedmidiport);
				mainprogram->waitmidi = 0;
			}
		}
		SDL_GL_MakeCurrent(mainprogram->config_midipresetswindow, glc);
        SDL_RaiseWindow(mainprogram->config_midipresetswindow);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        // trueH, not h: config_midipresetswindow is a separate, full-size SDL
        // window, not shrunk for the webcam margin like mainwindow's own canvas is.
        glViewport(0, 0, glob->w / 2.0f, glob->trueH / 2.0f);
		glEnable(GL_BLEND);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		bool ret = mainprogram->config_midipresets_handle();
		if (ret) {
			SDL_GL_SwapWindow(mainprogram->config_midipresetswindow);
		}
		SDL_GL_MakeCurrent(mainprogram->mainwindow, glc);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glViewport(0, 0, glob->w, glob->h);
        mainprogram->directmode = false;
	}
	return true;
}

void Program::pick_color(Layer* lay, Boxx* cbox, std::vector<float> &colvec) {
	if ((cbox && lay->pos > 0) || !cbox) {
        if (mainprogram->rightmouse && mainprogram->cwon) {
            // cancel color picking
            lay->cwon = false;
            mainprogram->cwon = false;
            this->colorpicking = false;
            mainprogram->cwjustactivated = false;
            mainprogram->selectingparcol = false;
            colvec[0] = lay->burgb[0];
            colvec[1] = lay->burgb[1];
            colvec[2] = lay->burgb[2];
        	if (cbox)
        	{
        		cbox->acolor[0] = lay->burgb[0];
        		cbox->acolor[1] = lay->burgb[1];
        		cbox->acolor[2] = lay->burgb[2];
        		cbox->acolor[3] = 1.0f;
        	}
        	mainmix->adaptparam = nullptr;
            return;
        }
		if ((cbox && cbox->in()) || (!cbox && !mainprogram->cwon)) {
			if (mainprogram->leftmouse || mainprogram->cwjustactivated) {
				mainprogram->cwjustactivated = false;
				lay->cwon = true;
				mainprogram->cwon = true;
				mainprogram->cwmouse = 1;
                if (!this->colorpicking) {
                    this->colorpicking = true;
                    lay->burgb[0] = colvec[0];
                    lay->burgb[1] = colvec[1];
                    lay->burgb[2] = colvec[2];
                }
				mainprogram->cwx = mainprogram->mx / glob->w;
				mainprogram->cwy = (glob->h - mainprogram->my) / glob->h - 0.15f;
				mainprogram->uniformCache->setFloat("cwx", mainprogram->cwx);
				mainprogram->uniformCache->setFloat("cwy", mainprogram->cwy);
				Boxx* box = mainprogram->cwbox;
				box->scrcoords->x1 = mainprogram->mx - (glob->w / 10.0f);
				box->scrcoords->y1 = mainprogram->my + (glob->w / 5.0f);
				box->upscrtovtx();
			}
		}
		if (lay->cwon) {
			float vx = mainprogram->mx - (glob->w / 2.0f);
			float vy = mainprogram->my - (glob->h / 2.0f);
			float length = sqrt(pow(abs(vx - (mainprogram->cwx - 0.5f) * glob->w), 2) + pow(abs(vy - (-mainprogram->cwy + 0.5f) * glob->h), 2));
			length /= glob->h / 8.0f;
			if (mainprogram->cwmouse) {
				if (mainprogram->lmover) {
					if (length > 0.75f && length < 1.0f) {
						mainprogram->cwmouse = 0;
					}
					else mainprogram->cwmouse = 3;
				}
				else {
					if (length > 0.75f && length < 1.0f) {
						mainprogram->uniformCache->setBool("cwmouse", true);
						mainprogram->cwmouse = 2;
						mainprogram->uniformCache->setFloat("mx", mainprogram->mx);
						mainprogram->uniformCache->setFloat("my", mainprogram->my);
					}
					else if (mainprogram->cwmouse == 3) {
						if (mainprogram->selectingparcol) {
							mainprogram->cwmouse = 1;
						} else {
							mainprogram->cwmouse = 0;
							mainprogram->uniformCache->setBool("cwmouse", false);
							this->colorpicking = false;
							lay->cwon = false;
							mainprogram->cwon = false;
						}
					}
				}
			}
			if (lay->cwon) {
				mainprogram->uniformCache->setFloat("globw", glob->w);
				mainprogram->uniformCache->setFloat("globh", glob->h);
				mainprogram->uniformCache->setFloat("cwx", mainprogram->cwx);
				mainprogram->uniformCache->setFloat("cwy", mainprogram->cwy);
				mainprogram->uniformCache->setBool("cwon", true);
				Boxx* box = mainprogram->cwbox;
				mainprogram->directmode = true;
				draw_box(nullptr, box->acolor, box->vtxcoords->x1, box->vtxcoords->y1, box->vtxcoords->w, box->vtxcoords->h, -1);
				mainprogram->directmode = false;
				mainprogram->uniformCache->setBool("cwon", false);
				if (SDL_GetMouseFocus() == mainprogram->mainwindow && (length <= 0.75f || length >= 1.0f)) {
				    glReadBuffer(GL_COLOR_ATTACHMENT0);
					glReadPixels(mainprogram->mx, glob->h - mainprogram->my, 1, 1, GL_RGBA, GL_FLOAT, colvec.data());
				}
				if (!cbox && mainprogram->lmover) {
					lay->cwon = false;
					mainprogram->cwon = false;
					this->colorpicking = false;
					mainprogram->selectingparcol = false;
					mainprogram->cwmouse = 0;
        			mainmix->adaptparam = nullptr;
				}
			}
		}
	}
}

unsigned long getFileLength(std::ifstream& file)
{
    if(!file.good()) return 0;

    unsigned long pos=file.tellg();
    file.seekg(0,std::ios::end);
    unsigned long len = file.tellg();
    file.seekg(std::ios::beg);

    return len;
}

int Program::load_shader(char* filename, char** ShaderSource, unsigned long len)
{
   std::ifstream file;
   file.open(filename, std::ios::in); // opens as ASCII!
   if(!file) return -1;

   len = getFileLength(file);

   if (len==0) return -2;   // Error: Empty File

   *ShaderSource = (char*)malloc(len+1);
   if (*ShaderSource == 0) return -3;   // can't reserve memory

    // len isn't always strlen cause some characters are stripped in ascii read...
    // it is important to 0-terminate the real length later, len is just max possible value...
   (*ShaderSource)[len] = 0;

   unsigned int i=0;
   while (file.good())
   {
       (*ShaderSource)[i] = file.get();       // get character from file.
       if (!file.eof())
        i++;
   }

   (*ShaderSource)[i] = 0;  // 0-terminate it at the correct position

   file.close();

   return 0; // No Error
}

void Program::set_shader_defaults() {
    // Set all shader.fs uniforms that have non-zero defaults but are not set
    // elsewhere in C++. Required for ES 3.1 (no shader-level uniform defaults).
    // Safe to call on desktop GL too — just overwrites with the same values.
    glUseProgram(this->ShaderProgram);
    this->uniformCache->setBool("xflip", true);       // CRITICAL: default true, not false
    this->uniformCache->setFloat("ymirror", 1.0f);
    this->uniformCache->setFloat("brightamount", 1.0f);
    this->uniformCache->setFloat4("lcolor", 1.0f, 1.0f, 1.0f, 1.0f);
    this->uniformCache->setFloat4("color", 0.0f, 0.0f, 0.0f, 1.0f);
    this->uniformCache->setFloat4("treshlowcol", 0.0f, 0.0f, 0.0f, 1.0f);
    this->uniformCache->setFloat("satamount", 4.0f);
    this->uniformCache->setFloat("dotsize", 300.0f);
    this->uniformCache->setFloat("colorrot", 0.5f);
    this->uniformCache->setFloat("nSamples", 10.0f);
    this->uniformCache->setFloat("glowblur", 10.0f);
    this->uniformCache->setFloat("glowfac", 1.2f);
    this->uniformCache->setFloat("scalefactor", 0.25f);
    this->uniformCache->setFloat("swradius", 0.5f);
    this->uniformCache->setFloat("swirlangle", 0.8f);
    this->uniformCache->setFloat("swirlx", 0.5f);
    this->uniformCache->setFloat("swirly", 0.5f);
    this->uniformCache->setFloat("numColors", 8.0f);
    this->uniformCache->setFloat("pixel_w", 32.0f);
    this->uniformCache->setFloat("pixel_h", 32.0f);
    this->uniformCache->setFloat("rotamount", 45.0f);
    this->uniformCache->setFloat("gamma", 0.6f);
    this->uniformCache->setFloat("hatchsize", 10.0f);
    this->uniformCache->setFloat("hatch_y_offset", 5.0f);
    this->uniformCache->setFloat("lum_threshold_1", 1.0f);
    this->uniformCache->setFloat("lum_threshold_2", 0.7f);
    this->uniformCache->setFloat("lum_threshold_3", 0.5f);
    this->uniformCache->setFloat("lum_threshold_4", 0.3f);
    this->uniformCache->setFloat("SepiaValue", 2.0f);
    this->uniformCache->setFloat("filmnoise", 2.0f);
    this->uniformCache->setFloat("ScratchValue", 2.0f);
    this->uniformCache->setFloat("InnerVignetting", 0.7f);
    this->uniformCache->setFloat("OuterVignetting", 1.0f);
    this->uniformCache->setFloat("TimeLapse", 0.1f);
    this->uniformCache->setFloat("radialwidth", 0.6f);
    this->uniformCache->setFloat("colhue", 0.5f);
    this->uniformCache->setFloat("noiselevel", 0.5f);
    this->uniformCache->setFloat("htdotsize", 1.48f);
    this->uniformCache->setFloat("hts", 100.0f);
    this->uniformCache->setFloat("jump", 20.0f);
    this->uniformCache->setFloat("vardotsize", 0.1f);
    this->uniformCache->setFloat("kalslices", 16.0f);
    this->uniformCache->setFloat("edge_thres", 0.2f);
    this->uniformCache->setFloat("edge_thres2", 5.0f);
    this->uniformCache->setFloat("radrad", -1.0f);
    this->uniformCache->setFloat("curve_height", 0.8f);
    this->uniformCache->setFloat("D_comp_ratio", 0.250f);
    this->uniformCache->setFloat("D_overshoot", 0.016f);
    this->uniformCache->setFloat("L_comp_ratio", 0.167f);
    this->uniformCache->setFloat("L_overshoot", 0.004f);
    this->uniformCache->setFloat("max_scale_lim", 10.0f);
    this->uniformCache->setFloat("dither_size", 4.9f);
    this->uniformCache->setFloat("asciisize", 50.0f);
    this->uniformCache->setFloat("bokehrad", 1.0f);
    this->uniformCache->setFloat("glitchstr", 1.0f);
    this->uniformCache->setFloat("glitchspeed", 1.0f);
    this->uniformCache->setFloat("xcntmirror", 0.5f);
    this->uniformCache->setFloat("ycntmirror", 0.5f);
    this->uniformCache->setFloat("mirax", 1.0f);
    this->uniformCache->setFloat("miray", 1.0f);
    this->uniformCache->setFloat("mirbx", 0.0f);
    this->uniformCache->setFloat("mirby", 0.0f);
    this->uniformCache->setFloat("mirfin", 0.0f);
    this->uniformCache->setFloat("maskax", 1.0f);
    this->uniformCache->setFloat("maskay", 1.0f);
    this->uniformCache->setFloat("maskbx", 0.0f);
    this->uniformCache->setFloat("maskby", 0.0f);
    this->uniformCache->setFloat("dryax", 1.0f);
    this->uniformCache->setFloat("dryay", 1.0f);
    this->uniformCache->setFloat("drybx", 0.0f);
    this->uniformCache->setFloat("dryby", 0.0f);
    this->uniformCache->setFloat("fishamount", 0.7f);
    this->uniformCache->setFloat("treshheight", 0.5f);
    this->uniformCache->setFloat("treshred1", 1.0f);
    this->uniformCache->setFloat("treshgreen1", 1.0f);
    this->uniformCache->setFloat("treshblue1", 1.0f);
    this->uniformCache->setFloat("strobered", 1.0f);
    this->uniformCache->setFloat("strobegreen", 1.0f);
    this->uniformCache->setFloat("strobeblue", 1.0f);
}

GLuint Program::set_shader() {
	GLuint program;
	GLuint vertexShaderObject = glCreateShader(GL_VERTEX_SHADER);
	GLuint fragmentShaderObject = glCreateShader(GL_FRAGMENT_SHADER);

	// Query the real per-fragment-shader-stage sampler limit before compiling, so
	// shader.fs's "boxSampler[]" array can be sized to actually fit it (see
	// maxboxtexes comment in program.h) instead of assuming every GPU/driver has
	// at least 64 - some report 32 and strictly enforce it at link time.
	glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &mainprogram->maxtexes);
#ifdef USE_GLES
	mainprogram->maxboxtexes = mainprogram->maxtexes - 2;
#else
	// shader.fs also declares Sampler0-3, endSampler0/1, fboSampler, boxcolSampler,
	// boxtexSampler, boxbrdSampler and texSampler (11 fixed samplers) alongside
	// boxSampler[], all counted against the same limit.
	mainprogram->maxboxtexes = std::max(1, (int)mainprogram->maxtexes - 11);
#endif

	unsigned long vlen = 0;
	unsigned long flen = 0;
	char *VShaderSource;
 	char *vshader = (char*)malloc(1024);
 	#ifdef WINDOWS
 	if (exists("./shader.vs")) strcpy (vshader, "./shader.vs");
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in current directory";
 	#elif defined(LINUX)
    std::string ddir (this->docpath);
    std::string vstr = mainprogram->appimagedir + "/usr/share/ewocvj2/shader.vs";
    if (exists(vstr)) strcpy (vshader, vstr.c_str());
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in " + ddir;
 	#elif defined(MACOS)
    std::string vstr = mainprogram->resourcedir + "/shader.vs";
    if (exists(vstr)) strcpy (vshader, vstr.c_str());
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in " + mainprogram->resourcedir;
 	#else
 	if (exists("./shader.vs")) strcpy (vshader, "./shader.vs");
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in current directory";
 	#endif
 	load_shader(vshader, &VShaderSource, vlen);
	char *FShaderSource;
 	char *fshader = (char*)malloc(1024);
 	#ifdef WINDOWS
 	if (exists("./shader.fs")) strcpy (fshader, "./shader.fs");
 	else mainprogram->quitting = "Unable to find fragment shader \"shader.fs\" in current directory";
 	#elif defined(LINUX)
    std::string fstr = mainprogram->appimagedir + "/usr/share/ewocvj2/shader.fs";
    if (exists(fstr)) strcpy (fshader, fstr.c_str());
 	else mainprogram->quitting = "Unable to find fragment shader \"shader.fs\" in " + ddir;
    printf("fragment shader %s\n", fstr.c_str());
 	#elif defined(MACOS)
    std::string fstr = mainprogram->resourcedir + "/shader.fs";
    if (exists(fstr)) strcpy (fshader, fstr.c_str());
 	else mainprogram->quitting = "Unable to find fragment shader \"shader.fs\" in " + mainprogram->resourcedir;
    printf("fragment shader %s\n", fstr.c_str());
 	#else
 	if (exists("./shader.fs")) strcpy (fshader, "./shader.fs");
 	else mainprogram->quitting = "Unable to find fragment shader \"shader.fs\" in current directory";
 	#endif
	load_shader(fshader, &FShaderSource, flen);
#ifdef USE_GLES
    const char* vsHeader = "#version 300 es\nprecision highp float;\n";
    const char* fsHeader = "#version 300 es\n"
                           "#define GLES\n"
                           "precision mediump float;\n"
                           "precision mediump sampler2DArray;\n";
#else
    const char* vsHeader = "#version 430 core\n";
    char fsHeaderBuf[128];
    snprintf(fsHeaderBuf, sizeof(fsHeaderBuf),
             "#version 430 core\n#pragma optionNV(inline 10)\n#define BOXTEX_COUNT %d\n",
             (int)mainprogram->maxboxtexes);
    const char* fsHeader = fsHeaderBuf;
#endif
    const char* vsSources[] = { vsHeader, VShaderSource };
    const char* fsSources[] = { fsHeader, FShaderSource };
	glShaderSource(vertexShaderObject, 2, vsSources, nullptr);
	glShaderSource(fragmentShaderObject, 2, fsSources, nullptr);
	glCompileShader(vertexShaderObject);
	glCompileShader(fragmentShaderObject);

	GLint maxLength = 0;
	glGetShaderiv(vertexShaderObject, GL_INFO_LOG_LENGTH, &maxLength);
	GLchar *vsInfolog = (GLchar*)calloc(maxLength + 1, 1);
	glGetShaderInfoLog(vertexShaderObject, maxLength, &maxLength, &(vsInfolog[0]));
	if (vsInfolog[0] != '\0') {
		printf("vertex shader compile log %s\n", vsInfolog);
	}
	free(vsInfolog);

	glGetShaderiv(fragmentShaderObject, GL_INFO_LOG_LENGTH, &maxLength);
 	GLchar *infolog = (GLchar*)calloc(maxLength, 1);
	glGetShaderInfoLog(fragmentShaderObject, maxLength, &maxLength, &(infolog[0]));
    if (strcmp(infolog, "") != 0) {
        printf("shader compile log %s\n", infolog);
    }

	program = glCreateProgram();
	glBindAttribLocation(program, 0, "Position");
	glBindAttribLocation(program, 1, "TexCoord");
	glAttachShader(program, vertexShaderObject);
	glAttachShader(program, fragmentShaderObject);
	glLinkProgram(program);

	maxLength = 1024;
 	infolog = (GLchar*)calloc(maxLength, 1);
	glGetProgramInfoLog(program, maxLength, &maxLength, &(infolog[0]));
    if (strcmp(infolog, "") != 0) {
        printf("shader linker log %s\n", infolog);
    }

	GLint isLinked = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
    if (isLinked) {
	    printf("The shader has been linked.\n");
        }
	fflush(stdout);

    free(VShaderSource);
    free(FShaderSource);
    free(vshader);
    free(fshader);

	return program;
}

GLuint Program::set_shader_from_files(const std::string& vsFilenameIn, const std::string& fsFilenameIn) {
	GLuint program;
	GLuint vertexShaderObject = glCreateShader(GL_VERTEX_SHADER);
	GLuint fragmentShaderObject = glCreateShader(GL_FRAGMENT_SHADER);
	unsigned long vlen = 0;
	unsigned long flen = 0;
	char *VShaderSource;
	char *vshader = (char*)malloc(1024);
	#ifdef WINDOWS
	// Unlike set_shader() (called once at startup, before anything else has a chance to touch
	// the process cwd), this can be called much later - e.g. from CameraPathEditor after the user
	// has opened/saved projects or content, which temporarily redirect the process's current
	// directory via std::filesystem::current_path() (bins.cpp, mixer.cpp, etc.) and don't always
	// restore it. Resolve against the exe's own directory (captured once at startup) instead of a
	// "./" relative path so this doesn't silently fail depending on what the user did beforehand.
	std::string vstr = mainprogram->exedir.empty() ? ("./" + vsFilenameIn) : (mainprogram->exedir + "/" + vsFilenameIn);
	if (exists(vstr)) strcpy(vshader, vstr.c_str());
	else mainprogram->quitting = "Unable to find vertex shader \"" + vsFilenameIn + "\" in " + (mainprogram->exedir.empty() ? "current directory" : mainprogram->exedir);
	#elif defined(LINUX)
	std::string ddir(this->docpath);
	std::string vstr = mainprogram->appimagedir + "/usr/share/ewocvj2/" + vsFilenameIn;
	if (exists(vstr)) strcpy(vshader, vstr.c_str());
	else mainprogram->quitting = "Unable to find vertex shader \"" + vsFilenameIn + "\" in " + ddir;
	#elif defined(MACOS)
	std::string vstr = mainprogram->resourcedir + "/" + vsFilenameIn;
	if (exists(vstr)) strcpy(vshader, vstr.c_str());
	else mainprogram->quitting = "Unable to find vertex shader \"" + vsFilenameIn + "\" in " + mainprogram->resourcedir;
	#else
	if (exists("./" + vsFilenameIn)) strcpy(vshader, ("./" + vsFilenameIn).c_str());
	else mainprogram->quitting = "Unable to find vertex shader \"" + vsFilenameIn + "\" in current directory";
	#endif
	// load_shader() leaves *ShaderSource completely untouched (garbage/uninitialized) if it
	// can't open the file - the original set_shader()/set_box_shader() never check its return
	// value, silently feeding that garbage pointer straight to glShaderSource() on a missing
	// file (producing exactly the kind of nonsense "unexpected $undefined"/"unexpected floating
	// point constant" syntax errors a real GLSL bug would never look like). Check it here so a
	// missing pointcloud.vs/.fs fails loudly with the actual resolved path instead.
	int vLoadResult = load_shader(vshader, &VShaderSource, vlen);
	if (vLoadResult != 0) {
		std::error_code ec;
		printf("[set_shader_from_files] Failed to load vertex shader '%s' (load_shader error %d, cwd=%s)\n",
		       vshader, vLoadResult, std::filesystem::current_path(ec).string().c_str());
		fflush(stdout);
		glDeleteShader(vertexShaderObject);
		glDeleteShader(fragmentShaderObject);
		free(vshader);
		return 0;
	}
	char *FShaderSource;
	char *fshader = (char*)malloc(1024);
	#ifdef WINDOWS
	std::string fvstr = mainprogram->exedir.empty() ? ("./" + fsFilenameIn) : (mainprogram->exedir + "/" + fsFilenameIn);
	if (exists(fvstr)) strcpy(fshader, fvstr.c_str());
	else mainprogram->quitting = "Unable to find fragment shader \"" + fsFilenameIn + "\" in " + (mainprogram->exedir.empty() ? "current directory" : mainprogram->exedir);
	#elif defined(LINUX)
	std::string fstr = mainprogram->appimagedir + "/usr/share/ewocvj2/" + fsFilenameIn;
	if (exists(fstr)) strcpy(fshader, fstr.c_str());
	else mainprogram->quitting = "Unable to find fragment shader \"" + fsFilenameIn + "\" in " + ddir;
	#elif defined(MACOS)
	std::string fstr = mainprogram->resourcedir + "/" + fsFilenameIn;
	if (exists(fstr)) strcpy(fshader, fstr.c_str());
	else mainprogram->quitting = "Unable to find fragment shader \"" + fsFilenameIn + "\" in " + mainprogram->resourcedir;
	#else
	if (exists("./" + fsFilenameIn)) strcpy(fshader, ("./" + fsFilenameIn).c_str());
	else mainprogram->quitting = "Unable to find fragment shader \"" + fsFilenameIn + "\" in current directory";
	#endif
	int fLoadResult = load_shader(fshader, &FShaderSource, flen);
	if (fLoadResult != 0) {
		std::error_code ec;
		printf("[set_shader_from_files] Failed to load fragment shader '%s' (load_shader error %d, cwd=%s)\n",
		       fshader, fLoadResult, std::filesystem::current_path(ec).string().c_str());
		fflush(stdout);
		glDeleteShader(vertexShaderObject);
		glDeleteShader(fragmentShaderObject);
		free(VShaderSource);
		free(vshader);
		free(fshader);
		return 0;
	}
#ifdef USE_GLES
    const char* vsHeader = "#version 300 es\nprecision highp float;\n";
    const char* fsHeader = "#version 300 es\n"
                           "#define GLES\n"
                           "precision mediump float;\n";
#else
    const char* vsHeader = "#version 430 core\n";
    const char* fsHeader = "#version 430 core\n#pragma optionNV(inline 10)\n";
#endif
    const char* vsSources[] = { vsHeader, VShaderSource };
    const char* fsSources[] = { fsHeader, FShaderSource };
	glShaderSource(vertexShaderObject, 2, vsSources, nullptr);
	glShaderSource(fragmentShaderObject, 2, fsSources, nullptr);
	glCompileShader(vertexShaderObject);
	glCompileShader(fragmentShaderObject);

	GLint maxLength = 0;
	glGetShaderiv(vertexShaderObject, GL_INFO_LOG_LENGTH, &maxLength);
	GLchar *vsInfolog = (GLchar*)calloc(maxLength + 1, 1);
	glGetShaderInfoLog(vertexShaderObject, maxLength, &maxLength, &(vsInfolog[0]));
	if (vsInfolog[0] != '\0') {
		printf("pointcloud vertex shader compile log %s\n", vsInfolog);
	}
	free(vsInfolog);

	glGetShaderiv(fragmentShaderObject, GL_INFO_LOG_LENGTH, &maxLength);
 	GLchar *infolog = (GLchar*)calloc(maxLength, 1);
	glGetShaderInfoLog(fragmentShaderObject, maxLength, &maxLength, &(infolog[0]));
    if (strcmp(infolog, "") != 0) {
        printf("pointcloud fragment shader compile log %s\n", infolog);
    }
    free(infolog);

    // The logs above print on ANY non-empty log (including warnings), not just failure - the
    // original set_shader() never actually checked compile/link status at all, silently handing
    // back a program handle that LOOKS valid (non-zero GLuint) even when compilation or linking
    // failed, which the caller's `if (!shaderProgram)` guard can't catch. glUseProgram()-ing and
    // drawing with such a program is undefined behavior - typically nothing renders, which is
    // exactly the "no pointcloud, no error" symptom this was chasing. Check the real status and
    // bail cleanly instead.
    GLint vsCompiled = 0, fsCompiled = 0;
    glGetShaderiv(vertexShaderObject, GL_COMPILE_STATUS, &vsCompiled);
    glGetShaderiv(fragmentShaderObject, GL_COMPILE_STATUS, &fsCompiled);
    if (!vsCompiled || !fsCompiled) {
        printf("[set_shader_from_files] pointcloud shader failed to compile (vs=%d fs=%d) - see logs above\n",
               vsCompiled, fsCompiled);
        fflush(stdout);
        glDeleteShader(vertexShaderObject);
        glDeleteShader(fragmentShaderObject);
        free(VShaderSource);
        free(FShaderSource);
        free(vshader);
        free(fshader);
        return 0;
    }

	program = glCreateProgram();
	glBindAttribLocation(program, 0, "Position");
	glBindAttribLocation(program, 1, "Color");
	glAttachShader(program, vertexShaderObject);
	glAttachShader(program, fragmentShaderObject);
	glLinkProgram(program);

	maxLength = 1024;
 	infolog = (GLchar*)calloc(maxLength, 1);
	glGetProgramInfoLog(program, maxLength, &maxLength, &(infolog[0]));
    if (strcmp(infolog, "") != 0) {
        printf("pointcloud shader linker log %s\n", infolog);
    }
    free(infolog);

	GLint isLinked = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
    if (isLinked) {
	    printf("The pointcloud shader has been linked.\n");
        }
	fflush(stdout);

    free(VShaderSource);
    free(FShaderSource);
    free(vshader);
    free(fshader);

    if (!isLinked) {
        glDeleteProgram(program);
        return 0;
    }

	return program;
}


#ifdef USE_GLES
GLuint Program::set_box_shader() {
	GLuint program;
	GLuint vertexShaderObject = glCreateShader(GL_VERTEX_SHADER);
	GLuint fragmentShaderObject = glCreateShader(GL_FRAGMENT_SHADER);
	unsigned long vlen = 0;
	unsigned long flen = 0;
	char *VShaderSource;
 	char *vshader = (char*)malloc(1024);
 	#ifdef WINDOWS
 	if (exists("./shader.vs")) strcpy (vshader, "./shader.vs");
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in current directory";
 	#elif defined(LINUX)
    std::string vstr = mainprogram->appimagedir + "/usr/share/ewocvj2/shader.vs";
    if (exists(vstr)) strcpy (vshader, vstr.c_str());
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in current directory";
 	#elif defined(MACOS)
    std::string vstr = mainprogram->resourcedir + "/shader.vs";
    if (exists(vstr)) strcpy (vshader, vstr.c_str());
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in " + mainprogram->resourcedir;
 	#else
 	if (exists("./shader.vs")) strcpy (vshader, "./shader.vs");
 	else mainprogram->quitting = "Unable to find vertex shader \"shader.vs\" in current directory";
 	#endif
 	load_shader(vshader, &VShaderSource, vlen);
	char *FShaderSource;
 	char *fshader = (char*)malloc(1024);
 	#ifdef WINDOWS
 	if (exists("./boxshader.fs")) strcpy (fshader, "./boxshader.fs");
 	else mainprogram->quitting = "Unable to find box fragment shader \"boxshader.fs\" in current directory";
 	#elif defined(LINUX)
    std::string fstr = mainprogram->appimagedir + "/usr/share/ewocvj2/boxshader.fs";
    if (exists(fstr)) strcpy (fshader, fstr.c_str());
 	else mainprogram->quitting = "Unable to find box fragment shader \"boxshader.fs\" in current directory";
 	#elif defined(MACOS)
    std::string fstr = mainprogram->resourcedir + "/boxshader.fs";
    if (exists(fstr)) strcpy (fshader, fstr.c_str());
 	else mainprogram->quitting = "Unable to find box fragment shader \"boxshader.fs\" in " + mainprogram->resourcedir;
 	#else
 	if (exists("./boxshader.fs")) strcpy (fshader, "./boxshader.fs");
 	else mainprogram->quitting = "Unable to find box fragment shader \"boxshader.fs\" in current directory";
 	#endif
	load_shader(fshader, &FShaderSource, flen);

    const char* vsHeader = "#version 300 es\nprecision highp float;\n";
    char fsHeaderBuf[192];
    snprintf(fsHeaderBuf, sizeof(fsHeaderBuf),
             "#version 300 es\n"
             "#define GLES\n"
             "#define BOXTEX_COUNT %d\n"
             "precision mediump float;\n"
             "precision mediump sampler2D;\n"
             "precision mediump usampler2D;\n",
             (int)mainprogram->maxboxtexes);
    const char* fsHeader = fsHeaderBuf;

    const char* vsSources[] = { vsHeader, VShaderSource };
    const char* fsSources[] = { fsHeader, FShaderSource };
	glShaderSource(vertexShaderObject, 2, vsSources, nullptr);
	glShaderSource(fragmentShaderObject, 2, fsSources, nullptr);
	glCompileShader(vertexShaderObject);
	glCompileShader(fragmentShaderObject);

	GLint maxLength = 0;
	glGetShaderiv(vertexShaderObject, GL_INFO_LOG_LENGTH, &maxLength);
	GLchar *vsInfolog = (GLchar*)calloc(maxLength + 1, 1);
	glGetShaderInfoLog(vertexShaderObject, maxLength, &maxLength, &(vsInfolog[0]));
	if (vsInfolog[0] != '\0') {
		printf("box vertex shader compile log %s\n", vsInfolog);
	}
	free(vsInfolog);

	glGetShaderiv(fragmentShaderObject, GL_INFO_LOG_LENGTH, &maxLength);
 	GLchar *infolog = (GLchar*)calloc(maxLength + 1, 1);
	glGetShaderInfoLog(fragmentShaderObject, maxLength, &maxLength, &(infolog[0]));
    if (infolog[0] != '\0') {
        printf("box shader compile log %s\n", infolog);
    }
	free(infolog);

	program = glCreateProgram();
	glBindAttribLocation(program, 0, "Position");
	glBindAttribLocation(program, 1, "TexCoord");
	glAttachShader(program, vertexShaderObject);
	glAttachShader(program, fragmentShaderObject);
	glLinkProgram(program);

	maxLength = 1024;
 	infolog = (GLchar*)calloc(maxLength, 1);
	glGetProgramInfoLog(program, maxLength, &maxLength, &(infolog[0]));
    if (infolog[0] != '\0') {
        printf("box shader linker log %s\n", infolog);
    }
	free(infolog);

	GLint isLinked = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
    if (isLinked) {
	    printf("The box shader has been linked.\n");
    }
	fflush(stdout);

    free(VShaderSource);
    free(FShaderSource);
    free(vshader);
    free(fshader);

	return program;
}
#endif


//  THINGS PROJECT RELATED



void Project::delete_dirs(std::string path) {
	//std::string dir = remove_extension(path);
	std::filesystem::directory_entry d{ path };
    for (auto &it : std::filesystem::directory_iterator(path)) {
        //std::string pp = it.path().stem().string();
        if (mainprogram->inautosave) {
            // dont overwrite autosaves dir when saving after autosave recovery
            std::string clearpath = it.path().string();
            if (clearpath.find("autosave") != std::string::npos) {
                continue;
            }
        }

        safe_remove_all(it.path());
    }
    std::filesystem::current_path(std::filesystem::current_path().parent_path().parent_path());
	for (int i = 0; i < binsmain->bins.size(); i++) {
		binsmain->bins[i]->path = path + "/bins/" + binsmain->bins[i]->name + ".bin";
	}
	binsmain->save_binslist();
}

void Project::copy_dirs(std::string path, bool rem) {
    namespace fs = std::filesystem;
    path = pathtoposix(path);
    if (exists(this->autosavedir + "temp")) {
        rename(this->autosavedir + "temp", path);
    }
    if (!exists(path)) fs::create_directory(fs::path(path));
    if (!exists(path + "/autosaves/")) fs::create_directory(fs::path(path + "/autosaves/"));
    copy_dir(pathtoposix(this->recdir), path + "/recordings", true);
    copy_dir(pathtoposix(this->shelfdir), path + "/shelves", true);
    copy_dir(pathtoposix(this->elementsdir), path + "/elements", true);
    if (mainprogram->inautosave) {
        copy_dir(pathtoposix(this->binsdir), path + "/bins", true);
    }
    this->binsdir = path + "/bins/";
    this->recdir = path + "/recordings/";
    this->shelfdir = path + "/shelves/";
    this->autosavedir = path + "/autosaves/";
    this->elementsdir = path + "/elements/";
}

void Project::create_dirs(const std::string path) {
    std::string dir = path;
    this->binsdir = dir + "/bins/";
    this->recdir = dir + "/recordings/";
    this->shelfdir = dir + "/shelves/";
    this->autosavedir = dir + "/autosaves/";
    this->elementsdir = dir + "/elements/";
    std::filesystem::path d{ dir };
    std::filesystem::create_directory(d);
    std::filesystem::path p1{ this->binsdir };
    std::filesystem::create_directory(p1);
    std::filesystem::path p2{ this->recdir };
    std::filesystem::create_directory(p2);
    std::filesystem::path p3{ this->shelfdir };
    std::filesystem::create_directory(p3);
    std::filesystem::path p4{ this->autosavedir };
    std::filesystem::create_directory(p4);
    std::filesystem::path p5{ this->elementsdir };
    std::filesystem::create_directory(p5);

    std::filesystem::create_directory(this->autosavedir + "temp/");
    std::filesystem::create_directory(this->autosavedir + "temp/bins");
}

bool Project::create_dirs_autosave(const std::string path) {
    std::string dir = path;
    if (exists(mainprogram->project->autosavedir + "temp")) {
        bool ret = rename(mainprogram->project->autosavedir + "temp", path);
        if (!ret) return false;
    }
    std::string buad = mainprogram->project->autosavedir;
    this->binsdir = dir + "/bins/";
    this->shelfdir = dir + "/shelves/";
    this->autosavedir = dir + "/autosaves/";
    this->recdir = dir + "recordings/";
    this->elementsdir = dir + "elements/";
    std::filesystem::path d{ dir };
    std::filesystem::create_directory(d);
    std::filesystem::path p1{ dir + "/bins/" };
    std::filesystem::create_directory(p1);
    std::filesystem::path p2{ dir + "/autosaves/" };
    std::filesystem::create_directory(p2);
    std::filesystem::path p3{ dir + "/shelves/" };
    std::filesystem::create_directory(p3);
    std::filesystem::path p4{ dir + "/recordings/" };
    std::filesystem::create_directory(p4);
    std::filesystem::path p5{ dir + "/elements/" };
    std::filesystem::create_directory(p5);

    std::filesystem::create_directory(buad + "temp/");
    std::filesystem::create_directory(buad + "temp/bins");

    return true;
}

void Project::newp(const std::string path) {
	std::string ext = path.substr(path.length() - 7, std::string::npos);
	std::string str;
	std::string path2;
	if (ext != ".ewocvj") {
	    str = path + ".ewocvj";
	    path2 = path;
	}
	else {
	    path2 = path.substr(0, path.size() - 7);
        str = path2 + "/" + basename(path) + ".ewocvj";
	}
	this->path = str;
	this->name = remove_extension(basename(this->path));

    mainprogram->newproject2 = true;

    // set project output width and height
    for (PrefCat *item : mainprogram->prefs->items) {
        // get the default output width and height
        for (PrefItem *pri : item->items) {
            if (pri->dest == &mainprogram->sow) {
                this->ow[1] = pri->value;
            } else if (pri->dest == &mainprogram->soh) {
            	this->oh[1] = pri->value;
	        } else if (pri->dest == &mainprogram->targetframerate) {
        		this->targetframerate = pri->value;
	        }
	    }
    }
    for (PrefCat *item : mainprogram->prefs->items) {
        // set the preferences destinations for project output width and height
        for (PrefItem *pri : item->items) {
            if (pri->dest == &mainprogram->projow[1]) {
                pri->dest = &this->ow[1];
                pri->value = this->ow[1];
            } else if (pri->dest == &mainprogram->projoh[1]) {
                pri->dest = &this->oh[1];
                pri->value = this->oh[1];
            }
        }
    }

	this->create_dirs(dirname(path2));
	for (int i = 0; i < binsmain->bins.size(); i++) {
		delete binsmain->bins[i];
	}
	binsmain->bins.clear();
	binsmain->new_bin("this is a bin");
    binsmain->save_bin(binsmain->bins[0]->path);
	binsmain->save_binslist();
	for (int m = 0; m < 2; m++)
	{
		for (int b = 0; b < 4; b++)
		{
			mainprogram->shelves[m][b]->erase();
			mainprogram->shelves[m][b]->basepath = "shelfs_" + std::to_string(m) + "_" + std::to_string(b);
			mainprogram->shelves[m][b]->save(mainprogram->project->shelfdir + "shelfs_" + std::to_string(m) + "_" + std::to_string(b));
		}
	}

    // make init layer stacks
    for (int n = 0; n < 2; n++) {
        for (int m = 0; m < 2; m++) {
            for (Layer *lay : mainmix->layers[n * 2 + m]) {
                lay->close();
            }
            mainmix->layers[n * 2 + m].clear();
            std::vector<Layer *> &lvec = mainmix->layers[n * 2 + m];
            Layer *lay = mainmix->add_layer(lvec, 0);
            lay->filename = "";
        }
    }
    // make init scene layers stacks
    for (int n = 1; n < 4; n++) {
        for (int m = 0; m < 2; m++) {
            for (Layer *lay : mainmix->scenes[m][n]->scnblayers) {
                lay->close();
            }
            mainmix->scenes[m][n]->scnblayers.clear();
            std::vector<Layer *> &lvec = mainmix->scenes[m][n]->scnblayers;
            Layer *lay = mainmix->add_layer(lvec, 0);
            lay->filename = "";
            // (add_layer finds the deck by comparing the contents of the vector with the deck layer stacks, which
            // can't recognise a scene stack: every layer of a scene would end up on deck B)
            lay->deck = m;
        }
    }
    mainmix->reconnect_all(mainmix->layers[!mainprogram->prevmodus * 2]);
    mainmix->reconnect_all(mainmix->layers[!mainprogram->prevmodus * 2 + 1]);

    mainmix->currlays[0].clear();
    mainmix->currlays[1].clear();
    std::vector<Layer*> &lvec1 = choose_layers(0);
    mainmix->currlays[!mainprogram->prevmodus].push_back(lvec1[0]);
    mainmix->currlay[!mainprogram->prevmodus] = lvec1[0];
    mainprogram->prevmodus = !mainprogram->prevmodus;
    std::vector<Layer*> &lvec2 = choose_layers(0);
    mainmix->currlays[!mainprogram->prevmodus].push_back(lvec2[0]);
    mainmix->currlay[!mainprogram->prevmodus] = lvec2[0];
    mainprogram->prevmodus = !mainprogram->prevmodus;
	this->targetframerate = mainprogram->targetframerate;
	mainprogram->projtargetframerate = mainprogram->targetframerate;
    mainprogram->project->save(this->path);

	// starting a new project resets all undo state
	mainprogram->undopos = 0;
	mainprogram->undopbpos = 0;
	mainprogram->undoparams.clear();
	mainprogram->undobuttons.clear();
	mainprogram->undomapvec.clear();
	mainprogram->undopaths.clear();
	for (const auto& entry : std::filesystem::directory_iterator(mainprogram->temppath))
	{
		if (entry.path().string().substr(0, 10) == "UNDO_state")
		{
			remove(entry.path());
		}
	}
	mainprogram->undowaiting = 2;
	binsmain->clear_undo();
	mainprogram->undo_redo_save();
}
	
namespace {
    // caches media path lookups for the duration of Project::open() (see fscache_begin() in start.cpp)
    struct FsCacheScope {
        bool on = true;
        FsCacheScope() { fscache_begin(); }
        void end() { if (on) { fscache_end(); on = false; } }
        ~FsCacheScope() { end(); }
    };
}

bool Project::open(std::string path, bool autosave, bool newp, bool undo) {
    // no jpeg flush: the bins of the project being replaced are about to be deleted, and the autosave jpegs
    // of the new bins are made lazily by save_binjpegs() in the main loop (Project::autosave() waits for them)
    this->wait_for_copyover(undo, false);
    FsCacheScope fscache;

	std::string result = mainprogram->deconcat_files(path);
	bool concat = (result != "");
	std::ifstream rfile;
	if (concat) rfile.open(result);
	else rfile.open(path);

    for (int c = 0; c < 2; c++) {
        for (int d = 0; d < 2; d++) {
            mainmix->editedmask[c][d] = nullptr;
            mainmix->editedmaskeff[c][d] = nullptr;
        }
    }

    if (autosave) {
        for (Bin *bin : binsmain->bins) {
            mainprogram->oldbins.push_back(bin->path);
        }
        mainprogram->inautosave = true;
    }

    mainprogram->project->path = path;
    if (!exists(path)) {
        mainprogram->infostr = "Project at " + path + " doesn't exist";
        return false;
    }

    /*if (!newp && !undo && mainprogram->pathto != "OPENPROJECT") {
        // remove unsaved bins
        std::vector<Bin *> bins = binsmain->bins;
        int correct = 0;
        for (int i = 0; i < bins.size(); i++) {
            mainprogram->remove(bins[i]->path);
            safe_remove_all(mainprogram->project->binsdir + bins[i]->name);
            correct++;
        }
        binsmain->save_binslist();
        if (binsmain->bins.size() == 0) {
            mainprogram->remove(mainprogram->project->binsdir + "bins.list");
        }
    }*/

    mainprogram->project->name = remove_extension(basename(path));
    mainprogram->projname2 = mainprogram->project->name;
    std::string dir = dirname(path);
    this->binsdir = dir + "bins/";
    this->recdir = dir + "recordings/";
    this->shelfdir = dir + "shelves/";
    if (!mainprogram->inautosave) {
        this->autosavedir = dir + "autosaves/";
    }
    this->elementsdir = dir + "elements/";
    if (!undo) {
        if (!exists(mainprogram->currfilesdir)) mainprogram->currfilesdir = this->elementsdir;
        mainprogram->currelemsdir = this->elementsdir;
    }

    mainprogram->set_ow3oh3();
    //mainmix->new_state();
    mainmix->open_state(result + "_0.file", undo);

    std::string istring;
	safegetline(rfile, istring);
	maskmap_project_reset();   // (a project without mappings has no assignments)
	timecode_project_reset();  // (and a project without timecode cues has none)

	while (safegetline(rfile, istring)) {
		if (istring == "ENDOFFILE") break;
        else if (istring == "PREVMODUS") {
            safegetline(rfile, istring);
            mainprogram->prevmodus = std::stoi(istring);
        }
        else if (istring == "binsroom") {
            safegetline(rfile, istring);
            //mainprogram->binsroom = std::stoi(istring);
        }
        else if (istring == "SWAPSCROLLPOS") {
            safegetline(rfile, istring);
            mainmix->swapscrollpos[0] = std::stoi(istring);
            safegetline(rfile, istring);
            mainmix->swapscrollpos[1] = std::stoi(istring);
        }
        else if (istring == "OUTPUTWIDTH") {
            safegetline(rfile, istring);
            int width_value = std::stoi(istring);
            this->ow[1] = width_value;
        	mainprogram->projow[1] = this->ow[1];
            mainprogram->ow[1] = width_value;
        }
		else if (istring == "OUTPUTHEIGHT") {
			safegetline(rfile, istring);
            int height_value = std::stoi(istring);
            this->oh[1] = height_value;
			mainprogram->projoh[1] = this->oh[1];
            mainprogram->oh[1] = height_value;
		}
		else if (istring == "TARGETFRAMERATE") {
			safegetline(rfile, istring);
			this->targetframerate = std::stof(istring);
			mainprogram->projtargetframerate = this->targetframerate;
		}
		else if (istring == "BEATSOURCE") {
			safegetline(rfile, istring);
			mainprogram->beatsource = std::min(2, std::max(0, std::stoi(istring)));
		}
		else if (istring == "CURRBINSDIR") {
			safegetline(rfile, istring);
			if (!mainmix->retargeting) mainprogram->currbinsdir = istring;
		}
		else if (istring == "CURRSHELFDIR") {
			safegetline(rfile, istring);
            if (istring != "") {
                if (!mainmix->retargeting) mainprogram->currshelfdir = istring;
            }
		}
        else if (istring == "CURRRECDIR") {
			safegetline(rfile, istring);
            if (!mainmix->retargeting) mainprogram->currrecdir = istring;
		}
        else if (maskmap_project_tag(istring, rfile)) {
            // (the Mapping view: the mapping file and the assignments of layers / mix monitors to its masks)
        }
        else if (timecode_project_tag(istring, rfile)) {
            // (the timecode cue list)
        }
	}
    mainprogram->set_ow3oh3();
    mainprogram->handle_changed_owoh();

	rfile.close();

	if (!autosave && !undo) {
        int pos = std::find(mainprogram->recentprojectpaths.begin(), mainprogram->recentprojectpaths.end(), path) -
                  mainprogram->recentprojectpaths.begin();
        mainprogram->recentprojectpaths.insert(mainprogram->recentprojectpaths.begin(), path);
        if (pos < mainprogram->recentprojectpaths.size() - 1) {
            mainprogram->recentprojectpaths.erase(mainprogram->recentprojectpaths.begin() + pos + 1);
        }
        mainprogram->write_recentprojectlist();
    }

    if (!undo) {
        // Clear stale per-element pointers before bins are deleted by read_binslist()
        binsmain->currbinel = nullptr;
        binsmain->prevbinel = nullptr;
        binsmain->movingbinel = nullptr;
        binsmain->backupbinel = nullptr;
        binsmain->menubinel = nullptr;
        binsmain->menuactbinel = nullptr;
        binsmain->previewbinel = nullptr;
        binsmain->movingtex = -1;
        // do NOT call bins.clear() here — read_binslist() has its own delete loop
        int cb = binsmain->read_binslist();
        for (int i = 0; i < binsmain->bins.size(); i++) {
            std::string binname = this->binsdir + binsmain->bins[i]->name + ".bin";
            if (exists_cached(binname)) {
                binsmain->open_bin(binname, binsmain->bins[i]);
            }
        }
        if (binsmain->bins.size()) {
            binsmain->make_currbin(cb);
        }
        else {
            binsmain->new_bin("this is a bin");
            binsmain->make_currbin(0);
        }
    }

    // make set of paths in bins
    this->pathsinbins.clear();
    for (Bin *bin: binsmain->bins) {
        for (BinElement *elem: bin->elements) {
            if (elem->path != "") {
                if (is_layerfile_type(elem->type) || elem->type == ELEM_DECK || elem->type == ELEM_MIX) {
                    this->pathsinbins.emplace(pathtoplatform(elem->path));
                }
            }
            if (elem->jpegpath != "") {
                this->pathsinbins.emplace(pathtoplatform(elem->jpegpath));
            }
        }
    }

    fscache.end();

    if (!undo) {
        // for initial bin screen entry speedup
        binsmain->handle(0);

    	// opening a project resets all undo state
    	mainprogram->undopos = 0;
    	mainprogram->undopbpos = 0;
    	mainprogram->undoparams.clear();
    	mainprogram->undobuttons.clear();
    	mainprogram->undomapvec.clear();
		mainprogram->undopaths.clear();
    	for (const auto& entry : std::filesystem::directory_iterator(mainprogram->temppath))
    	{
    		if (entry.path().string().substr(0, 10) == "UNDO_state")
    		{
    			remove(entry.path());
    		}
    	}
    }

    std::vector<LoopStation*> lpsts;
    lpsts.push_back(lp);
    lpsts.push_back(lpc);
    for (int m = 0; m < 2; m++) {
        for (int k = 0; k < 4; k++) {
            lpsts.push_back(mainmix->scenes[m][k]->lpst);
        }
    }
    for (LoopStation *lpst : lpsts) {
        // correct loopstation current times for deck saving/opening lag
        LoopStation *bunowlpst = lpst;
        std::chrono::high_resolution_clock::time_point now = std::chrono::high_resolution_clock::now();
        for (LoopStationElement *elem: lpst->odelems) {
        	std::chrono::system_clock::time_point::duration back = std::chrono::milliseconds((long long) (elem->interimtime));
            elem->starttime = now - back;
        }
    }

	mainprogram->undowaiting = 2;
	if (!undo) {
		binsmain->clear_undo();  // reset bins undo stack and save initial basepoint
	} else {
		mainprogram->binsroom = true;
		mainprogram->undo_redo_save();
		mainprogram->binsroom = false;
	}
	mainprogram->undo_redo_save();
	//mainprogram->inautosave = false;
	return true;
}

void Project::save(std::string path, bool autosave, bool undo, bool nocheck) {
    if (!nocheck) this->wait_for_copyover(undo);

    if (undo) {
        mainprogram->undoing = true;
    }

    while (mainprogram->concatting || mainprogram->startsolo) {
        Sleep(100);
    }

    if (undo) {
        mainprogram->concatlimit = 10;
    }
    else {
        mainprogram->concatlimit = 18;
    }
    mainprogram->goconcat = false;

    path = pathtoplatform(path);  // avoid duplicate names in recentprojectslist

    // save project file: if autosave is true
	std::string ext = path.substr(path.length() - 7, std::string::npos);
	std::string str;
	if (ext != ".ewocvj") str = path + ".ewocvj";
	else str = path;
	std::ofstream wfile;
	wfile.open(str);
	std::vector<std::string> filestoadd;

	wfile << "EWOCvj PROJECT V0.98\n";
    wfile << "PREVMODUS\n";
    wfile << std::to_string(mainprogram->prevmodus);
    wfile << "\n";
    wfile << "binsroom\n";
    wfile << std::to_string(mainprogram->binsroom);
    wfile << "\n";
    wfile << "SWAPSCROLLPOS\n";
    wfile << std::to_string(mainmix->swapscrollpos[0]);
    wfile << "\n";
    wfile << std::to_string(mainmix->swapscrollpos[1]);
    wfile << "\n";
    wfile << "OUTPUTWIDTH\n";
    wfile << std::to_string((int)this->ow[1]);
    wfile << "\n";
	wfile << "OUTPUTHEIGHT\n";
	wfile << std::to_string((int)this->oh[1]);
	wfile << "\n";
	wfile << "TARGETFRAMERATE\n";
	wfile << std::to_string(this->targetframerate);
	wfile << "\n";
	wfile << "BEATSOURCE\n";
	wfile << std::to_string(mainprogram->beatsource);
	wfile << "\n";
	wfile << "CURRBINSDIR\n";
	wfile << mainprogram->currbinsdir;
	wfile << "\n";
	wfile << "CURRSHELFDIR\n";
	wfile << mainprogram->currshelfdir;
	wfile << "\n";
	wfile << "CURRRECDIR\n";
	wfile << mainprogram->currrecdir;
	wfile << "\n";
	maskmap_project_save(wfile);
	timecode_project_save(wfile);

	wfile.close();

    while(!autosave && mainprogram->autosaving) {
        // wait for possible current autosaving to end
        Sleep(10);
    }

    // save main state file: is concatted in project file
	mainmix->save_state(mainprogram->temppath + "current.state", autosave, undo);
	filestoadd.push_back(mainprogram->temppath + "current.state");

    if (!undo) {
        // rename bin element jpeg paths and element paths of renamed bins
        for (int k = 0; k < binsmain->bins.size(); k++) {
            if (!binsmain->binrenamemap.count(binsmain->bins[k]->name)) {
                continue;
            }
            std::vector<std::string> bup1;
            std::vector<std::string> bup2;
            for (int j = 0; j < 12; j++) {
                for (int i = 0; i < 12; i++) {
                    BinElement *binel = binsmain->bins[k]->elements[i * 12 + j];
                    std::string s =
                            this->binsdir + binsmain->bins[k]->name + "/";
                    if (binel->absjpath != "") {
                        // rename jpeg
                        binel->absjpath = s + basename(binel->absjpath);
                        binel->jpegpath = binel->absjpath;
                        binel->reljpath = safe_relative(binel->absjpath, s);
                    }
                    if (is_layerfile_type(binel->type) || binel->type == ELEM_DECK || binel->type == ELEM_MIX) {
                        // rename path
                        binel->path = s + basename(binel->path);
                    }
                }
            }
        }

        //save bins
        std::unordered_map<std::string, std::string> bubinrenamemap;
        if (!autosave) {
            bubinrenamemap = binsmain->binrenamemap;
        }
        std::unordered_map<std::string, std::string> itbinrenamemap = binsmain->binrenamemap;
        while (itbinrenamemap.size()) {
            for (auto it: binsmain->binrenamemap) {
                // rename bin file+dir to new name
                if (exists(this->binsdir + it.second)) {
                    rename(this->binsdir + it.second, this->binsdir + it.first);
                    rename(this->binsdir + it.second + ".bin",
                           this->binsdir + it.first + ".bin");
                }
                itbinrenamemap.erase(it.first);
            }
        }
        if (autosave) {
            binsmain->binrenamemap = bubinrenamemap;
        }
        int cbin = binsmain->currbin->pos;
        for (int i = 0; i < binsmain->bins.size(); i++) {
            binsmain->make_currbin(i);
            std::filesystem::path p1(this->binsdir + binsmain->bins[i]->name);
            if (!exists(p1)) {
                std::filesystem::create_directories(p1);
            }
            binsmain->save_bin(dirname(path) + "bins/" + binsmain->bins[i]->name + ".bin");
        }
        binsmain->make_currbin(cbin);
        binsmain->save_binslist();
    }

    // concat everyting in project file except for bins, they are saved separately
    std::vector<std::vector<std::string>> filestoadd2;
	filestoadd2.push_back(filestoadd);
    std::string tcppath = mainprogram->temppath + "tempconcatproject_" + "_" + std::to_string(mainprogram->concatsuffix++);

    int concat_count;
    {
        std::lock_guard<std::mutex> lock(mainprogram->concatlock);
        concat_count = mainprogram->concatting++;
    }
    std::thread concat = std::thread(&Program::concat_files, mainprogram, tcppath,
                                     str, filestoadd2, concat_count, false);
    concat.detach();

	if (!autosave && !undo) {
        // remember recent project files
        int pos = std::find(mainprogram->recentprojectpaths.begin(), mainprogram->recentprojectpaths.end(), str) - mainprogram->recentprojectpaths.begin();
        if (pos < mainprogram->recentprojectpaths.size()) {
            mainprogram->recentprojectpaths.erase(std::find(mainprogram->recentprojectpaths.begin(), mainprogram->recentprojectpaths.end(), str));
        }
        mainprogram->recentprojectpaths.insert(mainprogram->recentprojectpaths.begin(), str);
        while (mainprogram->recentprojectpaths.size() > 10) {
            mainprogram->recentprojectpaths.pop_back();
        }
#ifdef WINDOWS
        std::string dir = mainprogram->docpath;
#else
#ifdef MACOS
        // programData/EWOCvj2 (~/Library/Application Support/EWOCvj2) is
        // guaranteed to already exist (created in Program::Program()) —
        // unlike ~/.ewocvj2/ (the Linux convention, never created on
        // macOS), which would make the open() retry loop below spin
        // forever since the parent directory never exists.
        std::string dir = mainprogram->programData + "/EWOCvj2/";
#elif defined(POSIX)
        std::string homedir(getenv("HOME"));
        std::string dir = homedir + "/.ewocvj2/";
#endif
#endif
        do {
            wfile.open(dir + "recentprojectslist");
        } while (!wfile.is_open());
        if (!wfile.fail()) {
            wfile << "EWOCvj RECENTPROJECTS V0.1\n";
            for (int i = 0; i < mainprogram->recentprojectpaths.size(); i++) {
                wfile << mainprogram->recentprojectpaths[i];
                wfile << "\n";
            }
            wfile << "ENDOFFILE\n";
            wfile.close();
        }
        else {
            printf("Failed opening recentprojectlist\n");
        }
    }

    if (!undo && !autosave) {
        //remove redundant bin files
        this->pathsinbins.clear();
        std::unordered_set<std::string> allbincontent;
        for (std::filesystem::recursive_directory_iterator end_dir_it, it(this->binsdir); it != end_dir_it; ++it) {
            std::string p = it->path().string();
            if (p.rfind(".") != std::string::npos) {
                if (p.substr(p.rfind(".")) == ".list") continue;
                if (p.substr(p.rfind(".")) == ".bin") continue;
            }
            if (std::filesystem::is_directory(it->path())) continue;
            allbincontent.emplace(pathtoplatform(p));
        }

        for (Bin *bin: binsmain->bins) {
            for (BinElement *elem: bin->elements) {
                // only keep paths that are not in any bin
                if (elem->path != "") {
                    int comp = allbincontent.size();
                    allbincontent.erase(pathtoplatform(elem->path));
                    if (comp != allbincontent.size()) {
                        this->pathsinbins.emplace(pathtoplatform(elem->path));
                    }
                }
                if (elem->jpegpath != "") {
                    int comp = allbincontent.size();
                    allbincontent.erase(pathtoplatform(elem->jpegpath));
                    if (comp != allbincontent.size()) {
                        this->pathsinbins.emplace(pathtoplatform(elem->jpegpath));
                    }
                }
            }
        }
        for (auto &it: allbincontent) {
            mainprogram->remove(it);
            mainprogram->remove(mainprogram->project->autosavedir + "temp/bins/" + basename(dirname(it).substr(0, dirname(it).size() - 1)) + basename(it));
        }
    }
}

void Project::wait_for_copyover(bool undo, bool flushjpegs) {
    if (this->copyingover) {
        std::unique_lock<std::mutex> lock(this->copyovermutex);
        this->copyovervar.wait(lock, [&] { return this->copiedover; });
        lock.unlock();
        this->copiedover = false;
    }
    if (!undo && flushjpegs) {
        for (auto bin: binsmain->bins) {
            for (BinElement *binel: bin->elements) {
                if (binel->path != "") {
                    while (!binel->autosavejpegsaved) {
                        binsmain->save_binjpegs();
                    }
                }
            }
        }
    }
}

void Project::copy_over(std::string path, std::string path2, std::string oldprdir) {
    this->copyingover = true;
    if (exists(path2)) {
        this->delete_dirs(path2);
        if (!mainprogram->inautosave) {
            safe_remove_all(path2);
        }
    }
    //this->create_dirs(path2);
    mainprogram->project->copy_dirs(path2, false);

    if (mainprogram->inautosave) {
        if (!std::filesystem::is_empty(path + "/autosaves/")) {
            // adapt autosave entries
            std::unordered_map<std::string, std::string> smap;
            // change autosave directory names
            for (const auto &dirEnt: std::filesystem::directory_iterator{
                    path + "/autosaves/"}) {
                const auto &path = dirEnt.path();
                auto pathstr = path.generic_string();
                if (basename(pathstr) == "temp") continue;
                size_t start_pos = pathstr.rfind(oldprdir);
                if (start_pos == std::string::npos) continue;
                std::string newstr = pathstr;
                newstr.replace(start_pos, oldprdir.length(), basename(path2));
                smap[pathstr] = newstr;
            }
            std::unordered_map<std::string, std::string>::iterator it;
            for (it = smap.begin(); it != smap.end(); it++) {
                if (!exists(it->second)) {
                    rename(it->first, it->second);
                } else {
                    safe_remove_all(it->first);
                }
            }
            // change autosave project file names
            smap.clear();
            for (const auto &dirEnt: std::filesystem::recursive_directory_iterator{
                    mainprogram->project->autosavedir}) {
                const auto &path = dirEnt.path();
                //if (std::filesystem::is_directory(path)) continue;
                auto pathstr = path.generic_string();
                std::string ext2 = pathstr.substr(pathstr.length() - 7, std::string::npos);
                if (ext2 != ".ewocvj") continue;
                size_t start_pos = pathstr.rfind(oldprdir);
                if (start_pos == std::string::npos) continue;
                std::string newstr = pathstr;
                newstr.replace(start_pos, oldprdir.length(), basename(path2));
                smap[pathstr] = newstr;
            }
            for (it = smap.begin(); it != smap.end(); it++) {
                rename(it->first, it->second);
            }
        }
    }
    {
        std::unique_lock<std::mutex> lock(this->copyovermutex);
        this->copiedover = true;
    }
    this->copyovervar.notify_all();

    this->copyingover = false;
}

void Project::save_as() {
    this->wait_for_copyover(false);

    std::string path2;
    std::string str;
    std::string bubinsdir = pathtoplatform(this->binsdir);
    std::string buaddir = this->autosavedir;
    if (dirname(mainprogram->project->path) != "") {
        std::string oldprdir = mainprogram->project->name;
        mainprogram->currprojdir = dirname(mainprogram->project->path);
        std::string ext = mainprogram->path.substr(mainprogram->path.length() - 7, std::string::npos);
        if (ext != ".ewocvj") {
            str = mainprogram->path + "/" + basename(mainprogram->path) + ".ewocvj";
            path2 = mainprogram->path;
        } else {
            path2 = dirname(mainprogram->path.substr(0, mainprogram->path.size() - 7));
            path2 = path2.substr(0, path2.size() - 1);
            str = mainprogram->path;
            mainprogram->path = path2;
        }

        std::string path3 = dirname(mainprogram->project->path);
        path3 = path3.substr(0, path3.size() - 1);
        if (path3 != path2) {
            this->copy_over(path3, path2, oldprdir);
            std::filesystem::create_directory(buaddir + "temp/");
            std::filesystem::create_directory(buaddir + "temp/bins");
        }

        // rename bin element jpeg paths and element paths of source project for saving project as with new locations
        for (int k = 0; k < binsmain->bins.size(); k++) {
            std::vector<std::string> bup1;
            std::vector<std::string> bup2;
            for (int j = 0; j < 12; j++) {
                for (int i = 0; i < 12; i++) {
                    BinElement *binel = binsmain->bins[k]->elements[i * 12 + j];
                    std::string s =
                            mainprogram->path + "/bins/" + binsmain->bins[k]->name + "/";
                    if (binel->absjpath != "") {
                        // rename jpeg
                        binel->absjpath = s + basename(binel->absjpath);
                        binel->jpegpath = binel->absjpath;
                        binel->reljpath = safe_relative(binel->absjpath, s);
                    }
                    std::string s1 = pathtoplatform(dirname(dirname(binel->path).substr(0, dirname(binel->path).size() - 1)));
                    if (s1 == bubinsdir) {
                        // rename path
                        binel->path = s + basename(binel->path);
                    }
                }
            }
        }
        // rename shelf element and jpeg paths of source project for saving project
    	for (int p = 0; p < 2; p++)
    	{
    		for (int b = 0; b < 4; b++)
    		{
    			for (int i = 0; i < 16; i++)
    			{
    				ShelfElement *shel = mainprogram->shelves[p][b]->elements[i];
    				if (is_layerfile_type(shel->type) || shel->type == ELEM_DECK || shel->type == ELEM_MIX) {
    					std::string p = pathtoposix(shel->path);
    					int pos1 = p.find("autosaves/autosave_");
    					if (pos1 != std::string::npos)
    					{
    						int pos2 = p.find("/", pos1 + 19);  // absolute pos of "/" after "autosave_XXXXX"
    						shel->path = shel->path.substr(0, pos1 - 1) + shel->path.substr(pos2);
    						copy_file(p, shel->path);
    					}
    				}
    				std::string p = pathtoposix(shel->jpegpath);
    				int pos1 = p.find("autosaves/autosave_");
    				if (pos1 != std::string::npos)
    				{
    					int pos2 = p.find("/", pos1 + 19);  // absolute pos of "/" after "autosave_XXXXX"
    					shel->jpegpath = shel->jpegpath.substr(0, pos1 - 1) + shel->jpegpath.substr(pos2);
    					copy_file(p, shel->jpegpath);
    				}
    			}
    		}
    	}
    }
    if (exists(str)) {
        mainprogram->remove(str);
    }
    // save project as...
    mainprogram->saveas = true;
    mainprogram->project->path = str;
    mainprogram->project->name = remove_extension(basename(str));
    mainprogram->project->save(str, false, false, true);
    for (Bin *bin: binsmain->bins) {
        for (BinElement *binel: bin->elements) {
            // all bin element jpegs should be saved to new temp folder
            binel->autosavejpegsaved = false;
        }
    }
    mainprogram->saveas = false;

    mainprogram->project->bupp = "";
    mainprogram->project->bupn = "";
    mainprogram->project->bubd = "";
    mainprogram->project->busd = "";
    mainprogram->project->burd = "";
    mainprogram->project->buad = "";
    mainprogram->project->bued = "";

    for (Bin *bin: binsmain->bins) {
        for (BinElement *binel: bin->elements) {
            // all bin element jpegs should be saved to new temp folder
            binel->autosavejpegsaved = false;
        }
    }

    mainprogram->inautosave = false;
}

void Project::autosave() {
    std::vector<std::vector<Layer*>> *tempmap;
    for (int i = 0; i < 4; i++) {
        if (i == 0) {
            tempmap = &mainmix->swapmap[0];
        } else if (i == 1) {
            tempmap = &mainmix->swapmap[1];
        } else if (i == 2) {
            tempmap = &mainmix->swapmap[2];
        } else if (i == 3) {
            tempmap = &mainmix->swapmap[3];
        }
        if (tempmap->size()) {
            return;
        }
    }
    if (binsmain->openfilesbin || binsmain->importbins || mainprogram->openfilesshelf || mainprogram->openfileslayers || mainprogram->openfilesqueue || mainprogram->concatting) {
        return;
    }
    bool found = false;
    for (Bin *bin : binsmain->bins) {
        if (bin->open_positions.size()) {
            found = true;
            break;
        }
    }
    if (found) return;
    for (Bin *bin : binsmain->bins) {
        for (BinElement *binel: bin->elements) {
            if (!binel->autosavejpegsaved && binel->jpegpath != "") {
                return;
            }
        }
    }

    bool bupm = mainprogram->prevmodus;

    mainprogram->astimestamp = (int) mainmix->time;

    std::string p1;
    if (!mainprogram->inautosave) {
        p1 = find_unused_filename("autosave_" + remove_extension(basename(this->path)) + "_0", this->autosavedir, "");
    }
    else {
        p1 = find_unused_filename("autosave_" + remove_extension(basename(this->bupp)) + "_0", this->autosavedir, "");
    }

    std::string bubinsdir = pathtoplatform(this->binsdir);
    std::string bupp = this->path;
    std::string bupn = this->name;
    std::string bubd = this->binsdir;
    std::string busd = this->shelfdir;
    std::string burd = this->recdir;
    std::string buad = this->autosavedir;
    std::string bued = this->elementsdir;
    bool ret = mainprogram->project->create_dirs_autosave(p1);
    if (!ret) {
        return;
    }
    mainprogram->autosaving = true;
    std::vector<std::vector<std::string>> bupaths;

    // rename bin element jpeg paths and element paths of source project for saving project as with new locations
    std::vector<std::vector<std::string>> bupaths1;
    std::vector<std::vector<std::string>> bupaths2;
    for (int k = 0; k < binsmain->bins.size(); k++) {
        std::vector<std::string> bup1;
        std::vector<std::string> bup2;
        for (int j = 0; j < 12; j++) {
            for (int i = 0; i < 12; i++) {
                BinElement *binel = binsmain->bins[k]->elements[i * 12 + j];

                // copy composite elements
                //if (binel->type == ELEM_LAYER || binel->type == ELEM_DECK || binel->type == ELEM_MIX) {
                    // we are autosaving, copy media elements
                //    std::string p = mainprogram->project->binsdir + binsmain->bins[k]->name + "/" + basename(binel->path);
                //    std::filesystem::copy(binel->path, p);
                    //std::filesystem::copy(binel->absjpath, remove_extension(p) + basename(binel->absjpath));
                //}

                std::string s =
                        p1 + "/bins/" + binsmain->bins[k]->name + "/";
                bup1.push_back(binel->absjpath);
                if (binel->absjpath != "") {
                    // rename jpeg
                    binel->absjpath = s + basename(binel->absjpath);
                    binel->jpegpath = binel->absjpath;
                    binel->reljpath = safe_relative(binel->absjpath, s);
                }
                bup2.push_back(binel->path);
                std::string s1 = pathtoplatform(dirname(dirname(binel->path).substr(0, dirname(binel->path).size() - 1)));
                if (s1 == bubinsdir) {
                    // rename path
                    binel->path = s + basename(binel->path);
                }
            }
        }
        // backup source project jpeg paths
        bupaths1.push_back(bup1);
        // backup source project binel paths
        bupaths2.push_back(bup2);
    }

    printf("autosaving\n");

    mainprogram->project->save(p1 + "/" + basename(p1) + ".ewocvj", true);

    // reset binel paths and jpeg paths for current project (source)
    for (int k = 0; k < binsmain->bins.size(); k++) {
        for (int j = 0; j < 12; j++) {
            for (int i = 0; i < 12; i++) {
                BinElement *binel = binsmain->bins[k]->elements[i * 12 + j];
                binel->path = bupaths2[k][j * 12 + i];
                binel->absjpath = bupaths1[k][j * 12 + i];
                binel->jpegpath = binel->absjpath;
                binel->reljpath = safe_relative(binel->absjpath,
                                                            mainprogram->project->binsdir);
            }
        }
    }

    mainprogram->autosaving = false;
    this->binsdir = bubd;
    this->shelfdir = busd;
    this->recdir = burd;
    this->autosavedir = buad;
    this->elementsdir = bued;
    this->path = bupp;
    this->name = bupn;

    mainprogram->prevmodus = bupm;

    for (Bin *bin: binsmain->bins) {
        for (BinElement *binel: bin->elements) {
            // all bin element jpegs should be saved to new temp folder
            binel->autosavejpegsaved = false;
        }
    }
}



//  THINGS PREFERENCES RELATED


Preferences::Preferences() {
    PIInvisible *piin = new PIInvisible;
    this->items.push_back(piin);
    PIProj *pipr = new PIProj;
    pipr->box = new Boxx;
    pipr->box->smflag = 1;
    pipr->box->tooltiptitle = "Project settings ";
    pipr->box->tooltip = "Left click to set project related preferences ";
    this->items.push_back(pipr);
    PIVid *pvi = new PIVid;
    pvi->box = new Boxx;
    pvi->box->smflag = 1;
    pvi->box->tooltiptitle = "Video settings ";
    pvi->box->tooltip = "Left click to set video related preferences ";
    this->items.push_back(pvi);
    PIInt *pii = new PIInt;
    pii->box = new Boxx;
    pii->box->smflag = 1;
    pii->box->tooltiptitle = "Interface settings ";
    pii->box->tooltip = "Left click to set interface related preferences ";
    this->items.push_back(pii);
    PIProg *pip = new PIProg;
    pip->box = new Boxx;
    pip->box->smflag = 1;
    pip->box->tooltiptitle = "Program settings ";
    pip->box->tooltip = "Left click to set program related preferences ";
    this->items.push_back(pip);
    PIDirs *pidirs = new PIDirs;
    pidirs->box = new Boxx;
    pidirs->box->smflag = 1;
    pidirs->box->tooltiptitle = "Directory settings ";
    pidirs->box->tooltip = "Left click to set default directories ";
    this->items.push_back(pidirs);
    PIDev *pimidi = new PIDev;
    pimidi->populate();
    pimidi->box = new Boxx;
    pimidi->box->smflag = 1;
    pimidi->box->tooltiptitle = "Input device settings ";
    pimidi->box->tooltip = "Left click to set MIDI device and audio device related preferences ";
    this->items.push_back(pimidi);
    PIOSC *pioscp = new PIOSC;
    pioscp->box = new Boxx;
    pioscp->box->smflag = 1;
    pioscp->box->tooltiptitle = "OSC settings ";
    pioscp->box->tooltip = "Left click to set OSC (remote control) related preferences ";
    this->items.push_back(pioscp);
    for (int i = 0; i < this->items.size(); i++) {
        PrefCat *item = this->items[i];
        if (item->name == "Invisible") continue;
        item->box->smflag = 1;
        item->box->vtxcoords->x1 = -1.0f;
        item->box->vtxcoords->y1 = 1.1f - i * 0.3f;
        item->box->vtxcoords->w = 0.4f;
        item->box->vtxcoords->h = 0.16f;
    }
}

void Preferences::load() {
    std::ifstream rfile;
#ifdef WINDOWS
    std::string prstr = mainprogram->docpath + "preferences.prefs";
#else
#ifdef MACOS
    // ~/.ewocvj2/ is the Linux convention and is never created on macOS —
    // programData/EWOCvj2 (~/Library/Application Support/EWOCvj2) is
    // guaranteed to already exist. Without this, preferences never loaded
    // on macOS (exists() on the wrong path was always false).
    std::string prstr = mainprogram->programData + "/EWOCvj2/preferences.prefs";
#elif defined(POSIX)
    std::string homedir (getenv("HOME"));
    std::string prstr = homedir + "/.ewocvj2/preferences.prefs";
#endif
#endif
    if (!exists(prstr)) return;
    rfile.open(prstr);
    std::string istring;
    safegetline(rfile, istring);
    while (safegetline(rfile, istring)) {
        if (istring == "ENDOFFILE") break;

        else if (istring == "PREFCAT") {
            while (safegetline(rfile, istring)) {
                if (istring == "ENDOFPREFCAT") break;
                bool brk = false;
                for (int i = 0; i < mainprogram->prefs->items.size(); i++) {
                    if (mainprogram->prefs->items[i]->name == istring) {
                        std::string catname = istring;
                        if (istring == "Input Devices") {
                            ((PIDev*)(mainprogram->prefs->items[i]))->populate();
                        }
                        while (safegetline(rfile, istring)) {
                            if (istring == "ENDOFPREFCAT") {
                                brk = true;
                                break;
                            }
                            // device names saved by older versions
                            if (catname == "Input Devices") istring = canonical_midiport(istring);
                            int foundpos = -1;
                            PrefItem *pi = nullptr;
                            for (int j = 0; j < mainprogram->prefs->items[i]->items.size(); j++) {
                                pi = mainprogram->prefs->items[i]->items[j];
                                if (pi->name == istring && pi->connected) {
                                    foundpos = j;
                                    safegetline(rfile, istring);
                                    if (pi->type == PREF_ONOFF) {
                                        pi->onoff = std::stoi(istring);
                                        if (pi->dest) *(bool*)pi->dest = (bool)pi->onoff;
                                    }
                                    else if (pi->type == PREF_NUMBER) {
                                        pi->value = std::stof(istring);
                                        if (pi->dest) *(float*)pi->dest = (float)pi->value;
                                    }
                                    else if (pi->type == PREF_STRING) {
                                        pi->str = istring;
                                        if (pi->dest) *(std::string*)pi->dest = pi->str;
                                    }
                                    else if (pi->type == PREF_PATH) {
                                        std::filesystem::path p(istring);
                                        if (!std::filesystem::exists(p)) {
                                            pi->path = *(std::string*)pi->dest;
                                            continue;
                                        }
                                        pi->path = istring;
                                        std::string lastchar = pi->path.substr(pi->path.length() - 1, std::string::npos);
                                        if (lastchar != "/" && lastchar != "\\") pi->path += "/";
                                        if (pi->dest) *(std::string*)pi->dest = pi->path;
                                    }
                                    else if (pi->type == PREF_PATHS) {
                                        if (istring == "PATHS") {
                                            retarget->globalsearchdirs.clear();
                                            while (safegetline(rfile, istring)) {
                                                if (istring == "ENDPATHS") break;
                                                if (exists(istring)) {
                                                    retarget->globalsearchdirs.push_back(istring);
                                                    make_searchbox(1);
                                                }
                                            }
                                        }
                                    }
                                    break;
                                }
                            }
                            if (catname == "Input Devices") {
                                PIDev *pim = (PIDev*)mainprogram->prefs->items[i];
                                if (foundpos == -1) {
                                    std::string name = istring;
                                    safegetline(rfile, istring);
                                    bool onoff = std::stoi(istring);
                                    PrefItem *pmi = new PrefItem(mainprogram->prefs->items[i], mainprogram->prefs->items[i]->items.size(), name, PREF_ONOFF, nullptr);
                                    if (onoff) {
                                        if (std::find(pim->onnames.begin(), pim->onnames.end(), pmi->name) ==
                                            pim->onnames.end()) {
                                            pim->onnames.push_back(pmi->name);
                                        }
                                    }
                                    mainprogram->prefs->items[i]->items.push_back(pmi);
                                    pmi->onoff = onoff;
                                    pmi->connected = false;
                                }
                                else if (pim->items[foundpos] != pim->clockitem) {
                                    pi = pim->items[foundpos];
                                    auto onit = std::find(pim->onnames.begin(), pim->onnames.end(), pi->name);
                                    if (!pi->onoff) {
                                        if (onit != pim->onnames.end()) pim->onnames.erase(onit);
                                        close_midi_port(pi);
                                    }
                                    else {
                                        if (onit == pim->onnames.end()) pim->onnames.push_back(pi->name);
                                        open_midi_port(pi);
                                    }
                                }
                            }
                        }
                        if (brk) break;
                    }
                }
                if (brk) break;
            }
        }
        if (istring == "CURRFILESDIR") {
            safegetline(rfile, istring);
            std::filesystem::path p(istring);
            if (std::filesystem::exists(p)) mainprogram->currfilesdir = istring;
        }
        else if (istring == "CURRELEMSDIR") {
            safegetline(rfile, istring);
            std::filesystem::path p(istring);
            if (std::filesystem::exists(p)) mainprogram->currelemsdir = istring;
        }
        else if (istring == "EXPOSURE") {
            safegetline(rfile, istring);
            projmap_set_exposure(std::stof(istring));
        }
    }

    mainprogram->set_ow3oh3();
    rfile.close();
}

void Preferences::save() {
    std::ofstream wfile;
#ifdef WINDOWS
    std::string prstr = mainprogram->docpath + "preferences.prefs";
#else
#ifdef MACOS
    std::string prstr = mainprogram->programData + "/EWOCvj2/preferences.prefs";
#elif defined(POSIX)
    std::string homedir (getenv("HOME"));
    std::string prstr = homedir + "/.ewocvj2/preferences.prefs";
#endif
#endif
    wfile.open(prstr);
    wfile << "EWOCvj Preferences V0.2\n";

    for (PrefCat *cat : mainprogram->prefs->items) {
        if (cat->name == "Invisible") {
            for (PrefItem *item : cat->items) {
                if (item->name == "Server IP") {
                    item->str = mainprogram->serverip;
                }
                else if (item->name == "Seat name") {
                    item->str = mainprogram->seatname;
                }
                else if (item->name == "Audio input device") {
                    item->str = mainprogram->audevice;
                }
                else if (item->name == "Link latency offset (ms)") {
                    item->value = (int)std::lround(mainprogram->linkoffset);
                }
                else if (item->name == "MIDI clock latency offset (ms)") {
                    item->value = (int)std::lround(mainprogram->midiclockoffset);
                }
                else if (item->name == "Timecode source") {
                    item->value = (int)std::lround(mainprogram->tcsource);
                }
                else if (item->name == "Timecode frame rate") {
                    item->value = (int)std::lround(mainprogram->tcfpsidx);
                }
                else if (item->name == "Timecode offset (ms)") {
                    item->value = (int)std::lround(mainprogram->tcoffset);
                }
                else if (item->name == "Timecode layer chase") {
                    item->value = (int)std::lround(mainprogram->tcchase);
                }
                else if (item->name == "Timecode pre-roll (ms)") {
                    item->value = (int)std::lround(mainprogram->tcpreroll);
                }
                else if (item->name == "Timecode output") {
                    item->value = (int)std::lround(mainprogram->tcoutmode);
                }
                else if (item->name == "Timecode freewheel (ms)") {
                    item->value = (int)std::lround(mainprogram->tcfreewheel);
                }
                else if (item->name == "Timecode LTC input device") {
                    item->str = mainprogram->ltcdevice;
                }
                else if (item->name == "Timecode LTC channel") {
                    item->value = (int)std::lround(mainprogram->tcltcchan);
                }
                else if (item->name == "Timecode MTC input port") {
                    item->str = mainprogram->mtcinport;
                }
                else if (item->name == "Timecode Art-Net sender") {
                    item->str = mainprogram->artnetsender;
                }
                else if (item->name == "Timecode MTC output port") {
                    item->str = mainprogram->mtcoutport;
                }
                else if (item->name == "Timecode LTC output device") {
                    item->str = mainprogram->ltcoutdevice;
                }
            }
        }
    }

    std::vector<std::string> mds;
    for (int i = 0; i < mainprogram->prefs->items.size(); i++) {
        PrefCat *pc = mainprogram->prefs->items[i];
        wfile << "PREFCAT\n";
        wfile << pc->name;
        wfile << "\n";
        for (int j = 0; j < pc->items.size(); j++) {
            if (!pc->items[j]->onfile) continue;
            if (pc->name == "Input Devices") {
                if (std::find(mds.begin(), mds.end(), pc->items[j]->name) != mds.end()) {
                    continue;
                }
                mds.push_back(pc->items[j]->name);
            }
            wfile << pc->items[j]->name;
            wfile << "\n";
            if (pc->items[j]->type == PREF_ONOFF) {
                wfile << std::to_string(pc->items[j]->onoff);
                wfile << "\n";
            }
            else if (pc->items[j]->type == PREF_NUMBER) {
                wfile << std::to_string(pc->items[j]->value);
                wfile << "\n";
            }
            else if (pc->items[j]->type == PREF_STRING) {
                wfile << pc->items[j]->str;
                wfile << "\n";
            }
            else if (pc->items[j]->type == PREF_PATH) {
                wfile << pc->items[j]->path;
                wfile << "\n";
            }
            else if (pc->items[j]->type == PREF_PATHS) {
                wfile << "PATHS\n";
                for (std::string path : retarget->globalsearchdirs) {
                    wfile << path;
                    wfile << "\n";
                }
                wfile << "ENDPATHS\n";
            }
        }
        wfile << "ENDOFPREFCAT\n";
    }

    wfile << "CURRFILESDIR\n";
    wfile << mainprogram->currfilesdir;
    wfile << "\n";
    wfile << "CURRELEMSDIR\n";
    wfile << mainprogram->currelemsdir;
    wfile << "\n";
    wfile << "EXPOSURE\n";
    wfile << std::to_string(projmap_exposure());
    wfile << "\n";

    wfile << "ENDOFFILE\n";
    wfile.close();
}

// legacy MIDI device name -> current name, filled in by PIDev::populate() for connected devices
static std::unordered_map<std::string, std::string> midiport_migration;

std::string canonical_midiport(const std::string &port) {
    // translate a MIDI device name saved by an older version (see PIDev::populate()) to the current one
    auto it = midiport_migration.find(port);
    if (it != midiport_migration.end()) return it->second;
    return port;
}

void add_midiport_migration(const std::string &legacy, const std::string &current) {
    auto it = midiport_migration.find(legacy);
    if (it != midiport_migration.end()) return;  // already known and migrated
    midiport_migration[legacy] = current;

    // move everything already loaded under the legacy name over to the current name;
    // whatever is loaded later is translated by canonical_midiport() in the register_midi() functions
    // general MIDI elements are matched on their fields, registered or not
    for (LayMidi *lm : {laymidiA, laymidiB, laymidiC, laymidiD}) {
        if (!lm) continue;
        for (MidiElement *elem : {lm->play, lm->backw, lm->genplay, lm->genbackw, lm->pausestop, lm->bounce, lm->frforw, lm->frbackw,
                                  lm->stop, lm->loop, lm->scratch1, lm->scratch2, lm->scratchtouch, lm->speed,
                                  lm->speedzero, lm->opacity, lm->setcue, lm->tocue, lm->crossfade, lm->beatthres}) {
            if (elem->midiport == legacy) elem->midiport = current;
        }
    }

    if (!mainprogram || !mainmix) return;
    std::vector<std::pair<bool, registered_midi>> moved;
    for (auto &comp : mainmix->midi_registrations) {
        for (auto &m0 : comp.second) {
            for (auto &m1 : m0.second) {
                auto pit = m1.second.find(legacy);
                if (pit != m1.second.end()) {
                    moved.emplace_back(comp.first, pit->second);
                    m1.second.erase(pit);
                }
            }
        }
    }
    bool bupm = mainprogram->prevmodus;
    for (auto &mv : moved) {
        // registrations are stored under !prevmodus
        mainprogram->prevmodus = !mv.first;
        registered_midi &rm = mv.second;
        for (Button *but : rm.buts) {
            but->midiport = current;
            but->register_midi();
        }
        for (Param *par : rm.pars) {
            par->midiport = current;
            par->register_midi();
        }
        if (rm.midielem) {
            rm.midielem->midiport = current;
            rm.midielem->register_midi();
        }
    }
    mainprogram->prevmodus = bupm;
}

void midi_error_callback(RtMidiError::Type type, const std::string &errorText, void *userData) {
    // without an error callback RtMidi throws on errors, also from ~RtMidiIn() (noexcept -> terminate),
    // e.g. when closing the port of an unplugged device: report instead
    if (type == RtMidiError::DEBUG_WARNING) return;
    std::cerr << "RtMidi: " << errorText << std::endl;
}

bool open_midi_port(PrefItem *pi) {
    // open the MIDI input port belonging to device pref item pi (no-op when already open)
    if (pi->midiin) return true;
    if (pi->rawportname == "") return false;

    RtMidiIn *midiin = nullptr;
#ifdef POSIX
    int savedStdout, savedStderr;
    suppress_native_output(savedStdout, savedStderr);
#else
    std::streambuf* original_cerr = std::cerr.rdbuf();
    std::ofstream null_stream;
    null_stream.open("NUL");
    std::cerr.rdbuf(null_stream.rdbuf());
#endif
    try {
        // Create the RtMidiIn instance (warning will be suppressed)
        midiin = new RtMidiIn(EWOC_RTMIDI_API);
    }
    catch (RtMidiError &) {
        midiin = nullptr;
    }
#ifdef POSIX
    restore_native_output(savedStdout, savedStderr);
#else
    std::cerr.rdbuf(original_cerr);
#endif
    if (!midiin) return false;
    midiin->setErrorCallback(&midi_error_callback);
    // active sensing stays ignored; timing (MIDI clock, MTC quarter frames) and sysex (MTC full frame) are let
    // through; midi_callback() drops clock unless this port is the clock source, and MTC unless the timecode
    // source is MTC (other sysex is dropped there)
    midiin->ignoreTypes(false, false, true);

    // port numbers shift when devices are (un)plugged: look the port up by its name
    // instead of trusting the index it had when the device list was built
    int portnr = -1;
    try {
        int nports = midiin->getPortCount();
        int dup = 0;
        for (int i = 0; i < nports; i++) {
            if (midiin->getPortName(i) == pi->rawportname) {
                if (dup == pi->rawportdup) {
                    portnr = i;
                    break;
                }
                dup++;
            }
        }
        if (portnr == -1) {
            delete midiin;
            return false;
        }
        midiin->openPort(portnr);
    }
    catch (RtMidiError &) {
        delete midiin;
        return false;
    }
    // with the error callback set, a failing openPort() reports instead of throwing
    if (!midiin->isPortOpen()) {
        delete midiin;
        return false;
    }

    // the callback gets its own copy of the port name: the PrefItem itself can be replaced
    // (see PIDev::populate()) while the port stays open
    pi->midictx = new std::string(pi->name);
    midiin->setCallback(&midi_callback, (void *)pi->midictx);
    pi->midiin = midiin;
    mainprogram->openports.push_back(pi->name);
    return true;
}

void close_midi_port(PrefItem *pi) {
    // close the MIDI input port belonging to device pref item pi (no-op when not open)
    if (pi->midiin) {
        pi->midiin->cancelCallback();
        delete pi->midiin;  // closes the port: no callbacks run after this
        pi->midiin = nullptr;
        if (mainprogram) {
            auto &op = mainprogram->openports;
            auto it = std::find(op.begin(), op.end(), pi->name);
            if (it != op.end()) op.erase(it);
        }
    }
    // only freed after the port is closed, the callback uses it
    delete pi->midictx;
    pi->midictx = nullptr;
}

void Preferences::init_midi_devices() {
    PIDev *pim = (PIDev*)mainprogram->prefs->items[6];
    // rebuild the device list: ports of devices that disappeared are closed in there
    pim->populate();
    for (auto pi : pim->items) {
        if (!pi->connected) continue;  // skip non-connected devices
        if (pi == pim->clockitem) continue;  // (not a device)
        if (!pi->onoff) {
            auto onit = std::find(pim->onnames.begin(), pim->onnames.end(), pi->name);
            if (onit != pim->onnames.end()) pim->onnames.erase(onit);
            close_midi_port(pi);
        }
        else {
            // only creates a new RtMidiIn if this port isn't already open
            open_midi_port(pi);
        }
    }
}


PrefItem::PrefItem(PrefCat *cat, int pos, std::string name, PREF_TYPE type, void *dest) {
    this->name = name;
    this->type = type;
    this->dest = dest;
    this->namebox = new Boxx;
    this->namebox->smflag = 1;
    this->namebox->vtxcoords->x1 = -0.5f;
    this->namebox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
    this->namebox->vtxcoords->w = 1.5f;
    if (type == PREF_STRING || type == PREF_PATH || type == PREF_PATHS || type == PREF_MENU) this->namebox->vtxcoords->w = 0.6f;
    this->namebox->vtxcoords->h = 0.2f;
    this->namebox->upvtxtoscr();
    this->valuebox = new Boxx;
    this->valuebox->smflag = 1;
    if (type == PREF_ONOFF) {
        this->valuebox->vtxcoords->x1 = -0.425f;
        this->valuebox->vtxcoords->y1 = 1.05f - (pos + 1) * 0.2f;
        this->valuebox->vtxcoords->w = 0.1f;
        this->valuebox->vtxcoords->h = 0.1f;
    }
    else if (type == PREF_NUMBER) {
        this->valuebox->vtxcoords->x1 = 0.25f;
        this->valuebox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->valuebox->vtxcoords->w = 0.3f;
        this->valuebox->vtxcoords->h = 0.2f;
    }
    else if (type == PREF_STRING || type == PREF_MENU) {
        this->valuebox->vtxcoords->x1 = 0.1f;
        this->valuebox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->valuebox->vtxcoords->w = 0.8f;
        this->valuebox->vtxcoords->h = 0.2f;
    }
    else if (type == PREF_PATH) {
        this->valuebox->vtxcoords->x1 = 0.1f;
        this->valuebox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->valuebox->vtxcoords->w = 0.8f;
        this->valuebox->vtxcoords->h = 0.2f;
        this->iconbox = new Boxx;
        this->iconbox->smflag = 1;
        this->iconbox->vtxcoords->x1 = 0.9f;
        this->iconbox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->iconbox->vtxcoords->w = 0.1f;
        this->iconbox->vtxcoords->h = 0.2f;
        this->iconbox->upvtxtoscr();
    }
    else if (type == PREF_PATHS) {
        this->valuebox->vtxcoords->x1 = 0.1f;
        this->valuebox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->valuebox->vtxcoords->w = 0.7f;
        this->valuebox->vtxcoords->h = 0.2f;
        this->rembox = new Boxx;
        this->rembox->smflag = 1;
        this->rembox->vtxcoords->x1 = 0.8f;
        this->rembox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->rembox->vtxcoords->w = 0.1f;
        this->rembox->vtxcoords->h = 0.2f;
        this->rembox->upvtxtoscr();
        this->iconbox = new Boxx;
        this->iconbox->smflag = 1;
        this->iconbox->vtxcoords->x1 = 0.9f;
        this->iconbox->vtxcoords->y1 = 1.0f - (pos + 1) * 0.2f;
        this->iconbox->vtxcoords->w = 0.1f;
        this->iconbox->vtxcoords->h = 0.2f;
        this->iconbox->upvtxtoscr();
    }
    this->valuebox->upvtxtoscr();
}

PrefItem::~PrefItem() {
    delete namebox;
    delete valuebox;
    if (iconbox) delete iconbox;
    if (rembox) delete rembox;
    close_midi_port(this);
}


PIProj::PIProj() {
    // Set all preferences items that appear under the Directories tab
    PrefItem *pip;
    int pos = 0;
    this->name = "Project";

    pip = new PrefItem(this, pos, "Project name", PREF_STRING, (void *) &mainprogram->projname2);
    pip->namebox->tooltiptitle = "Project name ";
    pip->namebox->tooltip = "Name of current project. ";
    pip->valuebox->tooltiptitle = "Set name of current project ";
    pip->valuebox->tooltip = "Leftclick starts keyboard entry of current project name. It also changes the name of "
                             "the project on disk. ";

    pip->onfile = false;  // isn't saved on main prefs file but in the project
    this->items.push_back(pip);
    pos++;

    pip = new PrefItem(this, pos, "Project output video width", PREF_NUMBER, (void*)&mainprogram->projow[1]);
    pip->namebox->tooltiptitle = "Project output video width ";
    pip->namebox->tooltip = "Sets the width in pixels of the video stream sent to the output for this project. ";
    pip->valuebox->tooltiptitle = "Project output video width ";
    pip->valuebox->tooltip = "Leftclicking the value allows setting the width in pixels of the video stream sent to the output for this project. ";
    pip->onfile = false;  // isn't saved on main prefs file but in the project
    this->items.push_back(pip);
    pos++;

	pip = new PrefItem(this, pos, "Project output video height", PREF_NUMBER, (void*)&mainprogram->projoh[1]);
	pip->namebox->tooltiptitle = "Project output video height ";
	pip->namebox->tooltip = "Sets the height in pixels of the video stream sent to the output for this project. ";
	pip->valuebox->tooltiptitle = "Project output video height ";
	pip->valuebox->tooltip = "Leftclicking the value allows setting the height in pixels of the video stream sent to the output for this project. ";
	pip->onfile = false;  // isn't saved on main prefs file but in the project
	this->items.push_back(pip);
	pos++;

	pip = new PrefItem(this, pos, "Project target framerate", PREF_NUMBER, (void*)&mainprogram->projtargetframerate);
	pip->namebox->tooltiptitle = "Project target framerate ";
	pip->namebox->tooltip = "Sets the target framerate of the project: processing will try to match this. ";
	pip->valuebox->tooltiptitle = "Project target framerate ";
	pip->valuebox->tooltip = "Leftclicking the value allows setting the target framerate of this project. ";
	pip->onfile = false;  // isn't saved on main prefs file but in the project
	pip->value = 60.0f;
	mainprogram->projtargetframerate = pip->value;
	this->items.push_back(pip);
	pos++;

	pip = new PrefItem(this, pos, "Seat name", PREF_STRING, (void *) &mainprogram->seatname);
    pip->namebox->tooltiptitle = "Name of this program seat ";
    pip->namebox->tooltip = "This is the name other seats can send bin information to. ";
    pip->valuebox->tooltiptitle = "Set program seat name ";
    pip->valuebox->tooltip = "Leftclick starts keyboard entry of program seat name. ";
    pip->str = "SEAT";
    mainprogram->seatname = pip->str;
    this->items.push_back(pip);
    pos++;

    pip = new PrefItem(this, pos, "Handshake password", PREF_STRING, (void *) &mainprogram->netpassword);
    pip->namebox->tooltiptitle = "Network handshake password ";
    pip->namebox->tooltip = "Seats can only connect to a server seat that has the same password set. Empty is no password. Sent as plain text over the network and stored as plain text in the preferences file; use it together with a firewall. Set it on all seats, and restart the connection (or the program) after changing it. ";
    pip->valuebox->tooltiptitle = "Set handshake password ";
    pip->valuebox->tooltip = "Leftclick starts keyboard entry of the handshake password. ";
    pip->str = "";
    mainprogram->netpassword = pip->str;
    this->items.push_back(pip);
    pos++;

}


PIDirs::PIDirs() {
    // Set all preferences items that appear under the Directories tab
    PrefItem *pdi;
    int pos = 0;
    this->name = "Directories";

    pdi = new PrefItem(this, pos, "Projects", PREF_PATH, (void*)&mainprogram->projdir);
    pdi->namebox->tooltiptitle = "Projects directory ";
    pdi->namebox->tooltip = "Directory where new projects will be created in. ";
    pdi->valuebox->tooltiptitle = "Set projects directory ";
    pdi->valuebox->tooltip = "Leftclick starts keyboard entry of location of projects directory. ";
    pdi->iconbox->tooltiptitle = "Browse to set projects directory ";
    pdi->iconbox->tooltip = "Leftclick allows browsing for location of projects directory. ";
#ifdef WINDOWS
    pdi->path = mainprogram->docpath + "projects/";
#elif defined(MACOS)
    pdi->path = mainprogram->homedir + "/Documents/EWOCvj2/projects/";
#elif defined(LINUX)
    pdi->path = mainprogram->docpath + "projects/";
#endif
    mainprogram->projdir = pdi->path;
    this->items.push_back(pdi);
    pos++;


    pdi = new PrefItem(this, pos, "Content root", PREF_PATH, (void*)&mainprogram->contentpath);
    pdi->namebox->tooltiptitle = "Content root directory ";
    pdi->namebox->tooltip = "Root directory relative to which referenced content will be searched and where CPU compressed videos will be placed after HAP conversion. ";
    pdi->valuebox->tooltiptitle = "Set content root directory ";
    pdi->valuebox->tooltip = "Leftclick starts keyboard entry of location of content root directory. ";
    pdi->iconbox->tooltiptitle = "Browse to set content root directory ";
    pdi->iconbox->tooltip = "Leftclick allows browsing for location of content root directory. ";
#ifdef WINDOWS
    pdi->path = mainprogram->contentpath;
#elif defined(MACOS)
    pdi->path = mainprogram->homedir + "/Movies/";
#elif defined(LINUX)
    pdi->path = mainprogram->contentpath;
#endif
    this->items.push_back(pdi);
    pos++;


	pdi = new PrefItem(this, pos, "Generations", PREF_PATH, (void*)&mainprogram->gendir);
	pdi->namebox->tooltiptitle = "Generations directory ";
	pdi->namebox->tooltip = "Directory where new AI generations will be created in. ";
	pdi->valuebox->tooltiptitle = "Set generations directory ";
	pdi->valuebox->tooltip = "Leftclick starts keyboard entry of location of generations directory. ";
	pdi->iconbox->tooltiptitle = "Browse to set generations directory ";
	pdi->iconbox->tooltip = "Leftclick allows browsing for location of generations directory. ";
#ifdef WINDOWS
	pdi->path = mainprogram->docpath + "generations/";
#elif defined(MACOS)
	pdi->path = mainprogram->homedir + "/Documents/EWOCvj2/generations/";
#elif defined(LINUX)
	pdi->path = mainprogram->docpath + "generations/";
#endif
	mainprogram->gendir = pdi->path;
	this->items.push_back(pdi);
	pos++;


	pdi = new PrefItem(this, pos, "Global search", PREF_PATHS, (void*)&retarget->globalsearchdirs);
    pdi->namebox->tooltiptitle = "Global search directories ";
    pdi->namebox->tooltip = "Global search directories in which lost content will be searched. ";
    pdi->valuebox->tooltiptitle = "Set global search directories ";
    pdi->valuebox->tooltip = "Leftclick starts keyboard entry of location of this global search directory. ";
    pdi->iconbox->tooltiptitle = "Browse to set global search directory ";
    pdi->iconbox->tooltip = "Leftclick allows browsing for location of this global search directory. ";
    this->items.push_back(pdi);
    pos++;
}

PIDev::PIDev() {
    // Set all preferences items that appear under the Input Devices tab
    this->name = "Input Devices";

    // first in the list, ahead of the devices that populate() adds
    this->clockitem = new PrefItem(this, 0, "Use MIDI clock", PREF_ONOFF, (void*)&mainprogram->midiclockin);
    this->clockitem->onoff = 0;
    this->clockitem->namebox->tooltiptitle = "Use MIDI clock ";
    this->clockitem->namebox->tooltip = "Syncs the tempo and the beat to MIDI clock (24 PPQN) received from the MIDI devices that are on, and sends MIDI clock to the first MIDI output. When Ableton Link is on as well, Link is used, unless you click the Link/MIDI clock status box above the loopstation. ";
    this->clockitem->valuebox->tooltiptitle = "Use MIDI clock toggle ";
    this->clockitem->valuebox->tooltip = "Leftclick to turn MIDI clock sync on(green) or off(black).  Takes effect when the preferences are saved. ";
    mainprogram->midiclockin = this->clockitem->onoff;
    this->items.push_back(this->clockitem);

    /*PrefItem *pidev;
    int pos = 0;

    pidev = new PrefItem(this, pos, "Audio input device", PREF_MENU, (void *) &mainprogram->audevice);
    pidev->namebox->tooltiptitle = "Audio input device ";
    pidev->namebox->tooltip = "Audio input device used for beatmatching. ";
    pidev->valuebox->tooltiptitle = "Set audio input device used for beatmatching ";
    pidev->valuebox->tooltip = "Leftclick/rightclick starts a menu in which you choose the audio input device (for beatmatching). ";

    pidev->audevice = "";  // isn't saved on main prefs file but in the project
    this->items.push_back(pidev);
    pos++;*/
}

void PIDev::populate() {
    //PrefItem *aud = this->items[0];
    //this->items.erase(this->items.begin());
    std::vector<PrefItem*> ncitems;
    for (int i = 0; i < this->items.size(); i++) {
        if (!this->items[i]->connected) ncitems.push_back(this->items[i]);

    }

#ifdef POSIX
    int savedStdout, savedStderr;
    suppress_native_output(savedStdout, savedStderr);
#else
    std::streambuf* original_cerr = std::cerr.rdbuf();
    std::ofstream null_stream;
    null_stream.open("NUL");
    std::cerr.rdbuf(null_stream.rdbuf());
#endif
    // Create the RtMidiIn instance (warning will be suppressed). Must pass
    // EWOC_RTMIDI_API explicitly — the default (no-arg) constructor uses
    // RtMidi::UNSPECIFIED, which probes every compiled backend including
    // JACK, spamming "jack server is not running" on macOS.
    RtMidiIn midiin(EWOC_RTMIDI_API);
#ifdef POSIX
    restore_native_output(savedStdout, savedStderr);
#else
    std::cerr.rdbuf(original_cerr);
#endif

    int nPorts = midiin.getPortCount();
    std::vector<PrefItem*> intrmitems;
    std::vector<PrefItem*> itemsleft = this->items;

    // device names: port name without its last word (the port number suffix RtMidi adds on Windows),
    // numbered to keep equally named devices apart
    std::vector<std::string> rawnames;
    std::vector<std::string> names;
    std::vector<std::string> legacynames;
    std::unordered_map<std::string, int> allmap;
    std::unordered_map<std::string, int> legacymap;
    for (int i = 0; i < nPorts; i++) {
        std::string rawnm = midiin.getPortName(i);
        size_t pos = rawnm.find_last_of(" ");
        std::string nm = (pos == std::string::npos) ? rawnm : rawnm.substr(0, pos);
        nm += " " + std::to_string(++allmap[nm]);
        // older versions also cut off the character before the last space: this is the name
        // under which such versions saved this device and its MIDI mappings
        int ipos = (int)pos;
        std::string legacynm = rawnm.substr(0, ipos - 1);
        legacynm += " " + std::to_string(++legacymap[legacynm]);
        rawnames.push_back(rawnm);
        names.push_back(nm);
        legacynames.push_back(legacynm);
    }
    for (int i = 0; i < nPorts; i++) {
        // migrate legacy device names, unless the legacy name is the name of another connected device
        const std::string &legacynm = legacynames[i];
        const std::string &nm = names[i];
        if (legacynm == nm) continue;
        if (std::find(names.begin(), names.end(), legacynm) != names.end()) continue;
        auto onit = std::find(this->onnames.begin(), this->onnames.end(), legacynm);
        if (onit != this->onnames.end()) {
            this->onnames.erase(onit);
            if (std::find(this->onnames.begin(), this->onnames.end(), nm) == this->onnames.end()) {
                this->onnames.push_back(nm);
            }
        }
        add_midiport_migration(legacynm, nm);
    }

    std::unordered_map<std::string, int> rawmap;
    for (int i = 0; i < nPorts; i++) {
        // Set all preferences items that appear under the Input Devices tab
        std::string nm = names[i];
        std::string rawnm = rawnames[i];
        PrefItem *pmi = new PrefItem(this, i, nm, PREF_ONOFF, nullptr);
        pmi->onoff = (std::find(this->onnames.begin(), this->onnames.end(), pmi->name) != this->onnames.end());
        pmi->connected = true;
        pmi->rawportname = rawnm;
        pmi->rawportdup = rawmap[rawnm]++;
        pmi->namebox->tooltiptitle = "MIDI device ";
        pmi->namebox->tooltip = "Name of a connected MIDI device. ";
        pmi->valuebox->tooltiptitle = "MIDI device on/off ";
        pmi->valuebox->tooltip = "Leftclicking toggles if this MIDI device is used by EWOCvj2. ";
        for (int j = 0; j < itemsleft.size(); j++) {
            if (itemsleft[j]->connected && itemsleft[j]->name == pmi->name) {
                // already opened ports, just transfer ownership (callback context included)
                pmi->midiin = itemsleft[j]->midiin;
                pmi->midictx = itemsleft[j]->midictx;
                itemsleft[j]->midiin = nullptr;
                itemsleft[j]->midictx = nullptr;
                break;
            }
        }
        std::vector<PrefItem*> itemslefttemp = itemsleft;
        while (itemslefttemp.size()) {
            if (itemslefttemp.back()->name == pmi->name) {
                // items already in list
                // erase from itemsleft to allow for multiple same names
                itemsleft.erase(itemsleft.begin() + itemslefttemp.size() - 1);
            }
            itemslefttemp.pop_back();
        }
        intrmitems.push_back(pmi);
    }
    // Delete old connected items: still open ports were transferred to the new items above,
    // whatever is left belongs to devices that disappeared and gets closed by the destructor
    for (int i = 0; i < this->items.size(); i++) {
        if (this->items[i]->connected && this->items[i] != this->clockitem) {
            delete this->items[i];
        }
    }
    this->items = intrmitems;
    this->items.insert(this->items.begin(), this->clockitem);

    // Remove non-connected items that are now connected (they got promoted)
    std::vector<PrefItem*> keepnc;
    for (auto nc : ncitems) {
        bool nowConnected = false;
        for (auto ci : this->items) {
            if (ci->name == canonical_midiport(nc->name)) {
                nowConnected = true;
                break;
            }
        }
        if (nowConnected) {
            delete nc;
        } else {
            keepnc.push_back(nc);
        }
    }
    // Append remaining non-connected items so they survive for save/load
    this->items.insert(this->items.end(), keepnc.begin(), keepnc.end());
}

PIInt::PIInt() {
    // Set all preferences items that appear under the Interface tab

    this->name = "Interface";
    PrefItem *pii;
    int pos = 0;

    pii = new PrefItem(this, pos, "Select needs click", PREF_ONOFF, (void*)&mainprogram->needsclick);
    pii->onoff = 0;
    pii->namebox->tooltiptitle = "Select needs click ";
    pii->namebox->tooltip = "Toggles if layer selection needs a click or not. ";
    pii->valuebox->tooltiptitle = "Select needs click ";
    pii->valuebox->tooltip = "Toggles if layer selection needs a click or not. ";
    mainprogram->needsclick = pii->onoff;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Show tooltips", PREF_ONOFF, (void*)& mainprogram->showtooltips);
    pii->onoff = 1;
    pii->namebox->tooltiptitle = "Show tooltips toggle ";
    pii->namebox->tooltip = "Toggles if tooltips will be shown when hovering mouse over an interface element. ";
    pii->valuebox->tooltiptitle = "Show tooltips toggle ";
    pii->valuebox->tooltip = "Toggles if tooltips will be shown when hovering mouse over an interface element. ";
    mainprogram->showtooltips = pii->onoff;
    this->items.push_back(pii);

    pos++;

    pii = new PrefItem(this, pos, "Long tooltips", PREF_ONOFF, (void*)& mainprogram->longtooltips);
    pii->onoff = 1;
    pii->namebox->tooltiptitle = "Long tooltips toggle ";
    pii->namebox->tooltip = "Toggles if tooltips will be long, if off only tooltip titles will be shown. ";
    pii->valuebox->tooltiptitle = "Long tooltips toggle ";
    pii->valuebox->tooltip = "Toggles if tooltips will be long, if off only tooltip titles will be shown. ";
    mainprogram->showtooltips = pii->onoff;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Autostart playback by default", PREF_ONOFF, (void*)&mainprogram->autoplay);
    pii->onoff = 1;
    pii->namebox->tooltiptitle = "Autostart playback by default ";
    pii->namebox->tooltip = "Sets autostarting video playback at video load as default. ";
    pii->valuebox->tooltiptitle = "Autostart playback by default toggle ";
    pii->valuebox->tooltip = "Leftclick to set autostart video playback by default to on(green) or off(black). ";
    mainprogram->autoplay = pii->onoff;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Looped playback by default", PREF_ONOFF, (void*)&mainprogram->repeatdefault);
    pii->onoff = 1;
    pii->namebox->tooltiptitle = "Looped playback by default ";
    pii->namebox->tooltip = "Sets looped video playback by default. ";
    pii->valuebox->tooltiptitle = "Looped playback by default toggle ";
    pii->valuebox->tooltip = "Leftclick to set looped video playback by default to on(green) or off(black). ";
    mainprogram->repeatdefault = pii->onoff;
    this->items.push_back(pii);
    pos++;

	pii = new PrefItem(this, pos, "Keep masks on video change", PREF_ONOFF, (void*)&mainprogram->keepmaskpref);
	pii->onoff = 1;
	pii->namebox->tooltiptitle = "Keep masks ";
	pii->namebox->tooltip = "Keep masks on video change ";
	pii->valuebox->tooltiptitle = "Keep masks on video change. ";
	pii->valuebox->tooltip = "Leftclick to change if masks of a layer are kept on video change. ";
	mainprogram->keepeffpref = pii->onoff;
	this->items.push_back(pii);
	pos++;

	pii = new PrefItem(this, pos, "Keep effects on video change", PREF_ONOFF, (void*)&mainprogram->keepeffpref);
	pii->onoff = 1;
	pii->namebox->tooltiptitle = "Keep effects ";
	pii->namebox->tooltip = "Keep effects on video change ";
	pii->valuebox->tooltiptitle = "Keep effects on video change. ";
	pii->valuebox->tooltip = "Leftclick to change if effects of a layer are kept on video change. ";
	mainprogram->keepeffpref = pii->onoff;
	this->items.push_back(pii);
	pos++;

	pii = new PrefItem(this, pos, "Loopstation element stepping", PREF_ONOFF, (void*)&mainprogram->steplprow);
	pii->onoff = 1;
	pii->namebox->tooltiptitle = "Loopstation element stepping ";
	pii->namebox->tooltip = "Sets Loopstation element stepping mode. ";
	pii->valuebox->tooltiptitle = "Loopstation element stepping toggle ";
	pii->valuebox->tooltip = "Leftclick makes the current loopstation element step one further on record end. ";
	mainprogram->steplprow = pii->onoff;
	this->items.push_back(pii);
	pos++;

	pii = new PrefItem(this, pos, "Show EWOCvj2 logo text", PREF_ONOFF, (void*)&mainprogram->logotext);
	pii->onoff = 1;
	pii->namebox->tooltiptitle = "Show EWOCvj2 logo text ";
	pii->namebox->tooltip = "Sets if EWOCvj2 logo text is shown. ";
	pii->valuebox->tooltiptitle = "Show EWOCvj2 logo text toggle ";
	pii->valuebox->tooltip = "Leftclick toggles display of mixscreen EWOCvj2 logo text. ";
	mainprogram->logotext = pii->onoff;
	this->items.push_back(pii);
	pos++;
}

PIOSC::PIOSC() {
    // Set all preferences items that appear under the OSC tab.  The settings are applied by osc_apply_prefs() (osc.cpp)
    // when the program starts and when the preferences are saved.

    this->name = "OSC";
    PrefItem *poi;
    int pos = 0;

    poi = new PrefItem(this, pos, "OSC Control", PREF_ONOFF, (void*)&mainprogram->osccontrol);
    poi->onoff = 1;
    poi->namebox->tooltiptitle = "OSC control ";
    poi->namebox->tooltip = "Sets if EWOCvj2 can be controlled by OSC messages from other programs and controllers. ";
    poi->valuebox->tooltiptitle = "OSC control toggle ";
    poi->valuebox->tooltip = "Leftclick to turn OSC control on(green) or off(black).  Takes effect when the preferences are saved. ";
    mainprogram->osccontrol = poi->onoff;
    this->items.push_back(poi);
    pos++;

    poi = new PrefItem(this, pos, "OSC port", PREF_NUMBER, (void*)&mainprogram->oscport);
    poi->value = 9000;
    poi->namebox->tooltiptitle = "OSC port ";
    poi->namebox->tooltip = "Sets the UDP port that EWOCvj2 listens on for OSC messages. ";
    poi->valuebox->tooltiptitle = "OSC port ";
    poi->valuebox->tooltip = "Leftclicking the value allows setting the UDP port number for incoming OSC messages (1 to 65535).  Takes effect when the preferences are saved. ";
    mainprogram->oscport = poi->value;
    this->items.push_back(poi);
    pos++;

    poi = new PrefItem(this, pos, "OSC Feedback port", PREF_NUMBER, (void*)&mainprogram->oscfeedbackport);
    poi->value = 9001;
    poi->namebox->tooltiptitle = "OSC feedback port ";
    poi->namebox->tooltip = "Sets the UDP port that EWOCvj2 sends its state to, on the computer that sends it OSC messages. ";
    poi->valuebox->tooltiptitle = "OSC feedback port ";
    poi->valuebox->tooltip = "Leftclicking the value allows setting the UDP port number that OSC feedback is sent to (1 to 65535).  Takes effect when the preferences are saved. ";
    mainprogram->oscfeedbackport = poi->value;
    this->items.push_back(poi);
    pos++;

    poi = new PrefItem(this, pos, "Localhost only", PREF_ONOFF, (void*)&mainprogram->osclocalhost);
    poi->onoff = 0;
    poi->namebox->tooltiptitle = "OSC localhost only ";
    poi->namebox->tooltip = "Sets if only OSC messages from this computer are accepted. ";
    poi->valuebox->tooltiptitle = "OSC localhost only toggle ";
    poi->valuebox->tooltip = "Leftclick to accept OSC messages only from this computer(green), or from every computer on the network(black).  Takes effect when the preferences are saved. ";
    mainprogram->osclocalhost = poi->onoff;
    this->items.push_back(poi);
    pos++;

    poi = new PrefItem(this, pos, "OSC Password", PREF_STRING, (void*)&mainprogram->oscpassword);
    poi->str = "";
    poi->namebox->tooltiptitle = "OSC password ";
    poi->namebox->tooltip = "Sets a password for OSC.  When set, a computer has to send it with /osc/auth before its messages are used, and feedback only goes to computers that did.  Empty is no password.  Stored as plain text in the preferences file; use it together with a firewall.  Takes effect when the preferences are saved. ";
    poi->valuebox->tooltiptitle = "OSC password ";
    poi->valuebox->tooltip = "Leftclick to edit the password. ";
    mainprogram->oscpassword = poi->str;
    this->items.push_back(poi);
    pos++;

    poi = new PrefItem(this, pos, "Safe mode", PREF_ONOFF, (void*)&mainprogram->oscsafemode);
    poi->onoff = 0;
    poi->namebox->tooltiptitle = "OSC safe mode ";
    poi->namebox->tooltip = "Sets if OSC messages that load, save, open, create, delete or rename files and content are ignored. ";
    poi->valuebox->tooltiptitle = "OSC safe mode toggle ";
    poi->valuebox->tooltip = "Leftclick to ignore OSC messages that touch files or erase content(green), or to allow them(black).  Takes effect when the preferences are saved. ";
    mainprogram->oscsafemode = poi->onoff;
    this->items.push_back(poi);
    pos++;

    poi = new PrefItem(this, pos, "Old hardware", PREF_ONOFF, (void*)&mainprogram->oscoldhw);
    poi->onoff = 0;
    poi->namebox->tooltiptitle = "OSC old hardware ";
    poi->namebox->tooltip = "Sets if OSC feedback is sent less often and with less detail, for slow computers or controllers. ";
    poi->valuebox->tooltiptitle = "OSC old hardware toggle ";
    poi->valuebox->tooltip = "Leftclick to send feedback 4 times per second and without effect and plugin parameters, playback positions, loopbox, queue names and shelf element names(green), or at full rate and detail(black).  Takes effect when the preferences are saved. ";
    mainprogram->oscoldhw = poi->onoff;
    this->items.push_back(poi);
    pos++;
}

PIVid::PIVid() {
    // Set all preferences items that appear under the Interface tab

    this->name = "Video";
    PrefItem *pvi;
    int pos = 0;

    pvi = new PrefItem(this, pos, "Default output video width", PREF_NUMBER, (void*)&mainprogram->sow);
    pvi->value = 1920;
    pvi->namebox->tooltiptitle = "Default output video width ";
    pvi->namebox->tooltip = "Sets the width in pixels of the video stream sent to the output for new projects. ";
    pvi->valuebox->tooltiptitle = "Default output video width ";
    pvi->valuebox->tooltip = "Leftclicking the value allows setting the width in pixels of the video stream sent to the output for new projects. ";
    mainprogram->ow[1] = pvi->value;
    this->items.push_back(pvi);
    pos++;

    pvi = new PrefItem(this, pos, "Default output video height", PREF_NUMBER, (void*)&mainprogram->soh);
    pvi->value = 1080;
    pvi->namebox->tooltiptitle = "Default output video height ";
    pvi->namebox->tooltip = "Sets the height in pixels of the video stream sent to the output for new projects. ";
    pvi->valuebox->tooltiptitle = "Default output video height ";
    pvi->valuebox->tooltip = "Leftclicking the value allows setting the height in pixels of the video stream sent to the output for new projects. ";
    mainprogram->oh[1] = pvi->value;
    this->items.push_back(pvi);
    pos++;

	pvi = new PrefItem(this, pos, "Default target framerate", PREF_NUMBER, (void*)&mainprogram->targetframerate);
	pvi->namebox->tooltiptitle = "Default target framerate ";
	pvi->namebox->tooltip = "Sets the default target framerate for projects: processing will try to match this. ";
	pvi->valuebox->tooltiptitle = "Default target framerate ";
	pvi->valuebox->tooltip = "Leftclicking the value allows setting the default target framerate for projects. ";
	pvi->value = 60.0f;
	mainprogram->targetframerate = pvi->value;
	this->items.push_back(pvi);
	pos++;

	/*pvi = new PrefItem(this, pos, "Highly compressed video quality", PREF_NUMBER, (void*)&mainprogram->qualfr);
    pvi->value = 1;
    pvi->namebox->tooltiptitle = "Video playback quality of highly compressed streams ";
    pvi->namebox->tooltip = "Sets the quality of the video stream playback for streams that don't have one keyframe per frame encoded. A tradeoff between quality and framerate. ";
    pvi->valuebox->tooltiptitle = "Video playback quality of highly compressed streams ";
    pvi->valuebox->tooltip = "Leftclicking the value allows setting the quality in the range of 1 to 10.  Lower is better quality and worse framerate/chopdier playback. ";
    mainprogram->qualfr = pvi->value;
    this->items.push_back(pvi);
    pos++;*/

    pvi = new PrefItem(this, pos, "Stash HAP encoded videos", PREF_ONOFF, (void*)&mainprogram->stashvideos);
    pvi->onoff = 0;
    pvi->namebox->tooltiptitle = "Stash HAP encoded videos ";
    pvi->namebox->tooltip = "The original videos are stashed in the EWOCvj2_CPU_vid_backups directory inside your Videos folder. ";
    pvi->valuebox->tooltiptitle = "Toggle encoded video stash ";
    pvi->valuebox->tooltip = "Leftclick toggles if, when HAP encoded in the program, the original videos are stashed in the EWOCvj2_CPU_vid_backups directory inside your Videos folder. ";
    mainprogram->stashvideos = pvi->onoff;
    this->items.push_back(pvi);
    pos++;

    pvi = new PrefItem(this, pos, "Cache first frames of shelf decks and mixes", PREF_ONOFF, (void*)&mainprogram->shelffirstframes);
    pvi->onoff = 1;
    pvi->namebox->tooltiptitle = "Cache first frames of shelf decks and mixes ";
    pvi->namebox->tooltip = "Decks and mixes in the shelves get their first frames decoded in advance and kept in memory (at most 4Gb, and only while at least 4Gb of memory is free), so that triggering them shows picture at once. Switch off to save memory and background processing. ";
    pvi->valuebox->tooltiptitle = "Toggle first frame caching ";
    pvi->valuebox->tooltip = "Leftclick toggles if the first frames of the decks and mixes in the shelves are cached in memory. ";
    mainprogram->shelffirstframes = pvi->onoff;
    this->items.push_back(pvi);
    pos++;

#ifndef USE_GLES    // (ES 3.0 can't render 16-bit integer textures)
    pvi = new PrefItem(this, pos, "16-bit processing (experimental)", PREF_ONOFF, (void*)&mainprogram->deepcolorpref);
    pvi->onoff = mainprogram->deepcolorpref;
    pvi->namebox->tooltiptitle = "16-bit processing (experimental) ";
    pvi->namebox->tooltip = "Layers, effects and mixes are processed with 16 instead of 8 bits per channel: less banding in fades, blends, effect chains and HDR video, at about twice the video memory use. Takes effect after restarting EWOCvj2. ";
    pvi->valuebox->tooltiptitle = "Toggle 16-bit processing ";
    pvi->valuebox->tooltip = "Leftclick toggles 16-bit processing. Takes effect after restarting EWOCvj2. ";
    this->items.push_back(pvi);
    pos++;

    pvi = new PrefItem(this, pos, "10-bit output (experimental)", PREF_ONOFF, (void*)&mainprogram->output10pref);
    pvi->onoff = mainprogram->output10pref;
    pvi->namebox->tooltiptitle = "10-bit output (experimental) ";
    pvi->namebox->tooltip = "Output windows are sent to the display with 10 bits per channel. The graphics driver and the display have to be set to 10 bpc too. This is not HDR output. Takes effect after restarting EWOCvj2. ";
    pvi->valuebox->tooltiptitle = "Toggle 10-bit output ";
    pvi->valuebox->tooltip = "Leftclick toggles 10-bit output. Takes effect after restarting EWOCvj2. ";
    this->items.push_back(pvi);
    pos++;

#ifdef WINDOWS
    pvi = new PrefItem(this, pos, "HDR output (experimental)", PREF_ONOFF, (void*)&mainprogram->hdroutputpref);
    pvi->onoff = mainprogram->hdroutputpref;
    pvi->namebox->tooltiptitle = "HDR output (experimental) ";
    pvi->namebox->tooltip = "Output windows and the control window are presented in HDR on displays that are in HDR mode, and processed in float, so HDR clips come out brighter than white. Work in progress: effects, recording and SDR displays are not adapted yet.Takes effect after restarting EWOCvj2. ";
    pvi->valuebox->tooltiptitle = "Toggle HDR output ";
    pvi->valuebox->tooltip = "Leftclick toggles HDR output. Takes effect after restarting EWOCvj2. ";
    this->items.push_back(pvi);
    pos++;
#endif
#endif
}

// ---- HDR -> SDR for everything that leaves as SDR ------------------------------------------------------

// The curve of tonemap_hdr() (mixer.cpp) with its knee at 0.9, so that SDR white stays almost white.  Source and
// target are the same size; nothing but the peak is set, as the program is shared between the output threads.
static const char* SDR_FS = R"GLSL(
uniform sampler2D tSrc;
uniform float peak;         // brightest value expected, 1.0 = SDR white
out vec4 FragColor;

void main() {
    vec4 t = texelFetch(tSrc, ivec2(gl_FragCoord.xy), 0);
    vec3 c = max(t.rgb, 0.0);
    vec3 light = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
    float m = max(light.r, max(light.g, light.b));
    if (m > 0.9) {
        float white = max(peak, 1.01);
        float u = (min(m, white) - 0.9) / 0.1;
        float uw = (white - 0.9) / 0.1;
        light *= (0.9 + 0.1 * u * (1.0 + u / (uw * uw)) / (1.0 + u)) / m;
    }
    FragColor = vec4(mix(light * 12.92, 1.055 * pow(light, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, light)), t.a);
}
)GLSL";

static GLuint yuv_build_program(const char* fragment);     // (with the full screen triangle's vertex shader)

void draw_sdr(GLuint tex) {
    static const GLuint program = [] {
        GLuint p = yuv_build_program(SDR_FS);
        glFlush();      // other contexts use it too
        return p;
    }();
    if (!program) return;
    GLint oprogram = 0, ovao = 0, oactive = 0, otex = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oprogram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &ovao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oactive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &otex);
    const GLboolean oblend = glIsEnabled(GL_BLEND), oscissor = glIsEnabled(GL_SCISSOR_TEST),
                    odepth = glIsEnabled(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glUseProgram(program);
    glUniform1f(glGetUniformLocation(program, "peak"), 1000.0f / HdrPresent::reference_nits());
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, otex);
    glActiveTexture(oactive);
    glBindVertexArray(ovao);
    glUseProgram(oprogram);
    glDeleteVertexArrays(1, &vao);
    if (oblend) glEnable(GL_BLEND);
    if (oscissor) glEnable(GL_SCISSOR_TEST);
    if (odepth) glEnable(GL_DEPTH_TEST);
}

const SdrCopy *to_sdr(GLuint tex) {
#ifdef USE_GLES
    return nullptr;
#else
    if (!mainprogram->hdroutput || tex == 0 || tex == (GLuint)-1) return nullptr;
    GLint format = 0, w = 0, h = 0;
    glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
    if (format != GL_RGBA16F) return nullptr;
    glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_WIDTH, &w);
    glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_HEIGHT, &h);

    static std::map<std::tuple<SDL_GLContext, int, int>, SdrCopy> copies;   // main thread only
    SdrCopy &copy = copies[std::make_tuple(SDL_GL_GetCurrentContext(), w, h)];
    GLint odraw = 0, oread = 0, oviewport[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &odraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oread);
    glGetIntegerv(GL_VIEWPORT, oviewport);
    if (!copy.tex) {
        glCreateTextures(GL_TEXTURE_2D, 1, &copy.tex);
        glTextureStorage2D(copy.tex, 1, GL_RGBA8, w, h);
        glTextureParameteri(copy.tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(copy.tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glCreateFramebuffers(1, &copy.fbo);
        glNamedFramebufferTexture(copy.fbo, GL_COLOR_ATTACHMENT0, copy.tex, 0);
        mainprogram->texintfmap[copy.tex] = GL_RGBA8;
        mainprogram->texsizemap[copy.tex] = {w, h};
    }
    glBindFramebuffer(GL_FRAMEBUFFER, copy.fbo);
    glViewport(0, 0, w, h);
    draw_sdr(tex);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, odraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, oread);
    glViewport(oviewport[0], oviewport[1], oviewport[2], oviewport[3]);
    return &copy;
#endif
}


// The settings that decide texture and window formats are needed before the first of those is made, which is
// long before the preferences are loaded.
void Program::read_processing_prefs() {
#ifdef USE_GLES
    return;
#else
    extern GLenum computegen_outformat;     // ComputeGen.cpp
#ifdef WINDOWS
    std::ifstream rfile(this->docpath + "preferences.prefs");
#else
    std::ifstream rfile(std::string(getenv("HOME")) + "/.ewocvj2/preferences.prefs");
#endif
    std::string istring;
    while (safegetline(rfile, istring)) {
        bool *dest = nullptr;
        if (istring == "16-bit processing (experimental)") dest = &this->deepcolorpref;
        else if (istring == "10-bit output (experimental)") dest = &this->output10pref;
        else if (istring == "HDR output (experimental)") dest = &this->hdroutputpref;
        if (dest && safegetline(rfile, istring)) *dest = (istring == "1");
    }
#ifdef WINDOWS
    this->hdroutput = this->hdroutputpref;
#endif
    // HDR needs values above white: float textures, which also covers 16-bit processing.  Its outputs don't go
    // through the OpenGL window, so no 10-bit one is asked for.
    this->deepcolor = this->deepcolorpref || this->hdroutput;
    this->output10 = this->deepcolorpref && this->output10pref && !this->hdroutput;
    if (this->hdroutput) this->texformat = GL_RGBA16F;
    else if (this->deepcolor) this->texformat = GL_RGBA16;
    computegen_outformat = (GLenum)this->texformat;
#endif
}

void Program::attach_main_hdr() {
    if (!this->hdroutput) return;
    this->mainhdr = HdrPresent::attach(this->mainwindow, SDL_GetDisplayForWindow(this->mainwindow));
    if (!this->mainhdr) return;
    this->mainhdr->make_screen(SDL_GL_GetCurrentContext());
    if (this->mainhdr->begin()) glDrawBuffer(GL_COLOR_ATTACHMENT0);
}

void Program::swap_main_window() {
    if (!this->mainhdr || this->mainhdr->failed()) {
        SDL_GL_SwapWindow(this->mainwindow);
        return;
    }
    this->mainhdr->present();
    // the canvas of the next frame (the window may have changed size); if HDR fails, back to the window
    if (!this->mainhdr->begin()) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

void Program::place_output_window(SDL_Window *win, const SDL_Rect &display) {
    // a maximized or fullscreen window does not move to another display: back to a plain one first
    SDL_SetWindowFullscreen(win, false);
    SDL_RestoreWindow(win);
    SDL_SetWindowPosition(win, display.x, display.y);
    SDL_ShowWindow(win);   // (a window taken from the pool was hidden when it was put there)
    SDL_SetWindowSize(win, display.w, display.h);
    SDL_SetWindowFullscreen(win, true);
    SDL_SyncWindow(win);
    printf("Output window: wanted the display at %d,%d (%dx%d), it is on the one with number %d\n", display.x,
           display.y, display.w, display.h, EWOC_DisplayIDToIndex(SDL_GetDisplayForWindow(win)));
}

SDL_Window* Program::create_output_window(const std::function<SDL_Window*()> &make) {
    if (!this->output10) return make();
    auto depth = [](int colour, int alpha) {
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, colour);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, colour);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, colour);
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, alpha);
    };
    depth(10, 2);
    SDL_Window *win = make();
    if (win) {
        // try a context on it: not every driver shares with one of another pixel format
        SDL_Window *oldwin = SDL_GL_GetCurrentWindow();
        SDL_GLContext oldctx = SDL_GL_GetCurrentContext();
        SDL_GLContext test = SDL_GL_CreateContext(win);
        if (test) {
            int bits = 0;
            SDL_GL_MakeCurrent(win, test);
            SDL_GL_GetAttribute(SDL_GL_RED_SIZE, &bits);
            printf("Output window: %d bits per channel\n", bits);
            SDL_GL_MakeCurrent(oldwin, oldctx);
            SDL_GL_DestroyContext(test);
        }
        else {
            SDL_DestroyWindow(win);
            win = nullptr;
        }
    }
    depth(8, 8);
    if (!win) {
        printf("No 10-bit output window (%s), using 8-bit\n", SDL_GetError());
        win = make();
    }
    return win;
}

PIInvisible::PIInvisible() {
    // Set all preferences items that appear under the Program tab

    this->name = "Invisible";
    PrefItem *pii;
    int pos = 0;

    pii = new PrefItem(this, pos, "Server IP", PREF_STRING, (void*)&mainprogram->serverip);
    pii->namebox->tooltiptitle = "IP address of the server ";
    pii->namebox->tooltip = "This is the address of the seat that has server status when transmitting bin information"
                            " to other seats. ";
    pii->valuebox->tooltiptitle = "Set IP address of the server ";
    pii->valuebox->tooltip = "Leftclick starts keyboard entry of the server IP address. ";
    pii->str = "0.0.0.0";
    mainprogram->serverip = pii->str;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Audio input device", PREF_STRING, (void*)&mainprogram->audevice);
    pii->str = "";
    this->items.push_back(pii);
    pos++;

    // the Link latency slider (next to the Link status box) is saved here; milliseconds
    pii = new PrefItem(this, pos, "Link latency offset (ms)", PREF_NUMBER, (void*)&mainprogram->linkoffset);
    pii->value = 0;
    mainprogram->linkoffset = pii->value;
    this->items.push_back(pii);
    pos++;

    // the same slider when it shows the MIDI clock status instead
    pii = new PrefItem(this, pos, "MIDI clock latency offset (ms)", PREF_NUMBER, (void*)&mainprogram->midiclockoffset);
    pii->value = 0;
    mainprogram->midiclockoffset = pii->value;
    this->items.push_back(pii);
    pos++;

    // the timecode source, frame rate and offset that are chosen in the timecode table view
    pii = new PrefItem(this, pos, "Timecode source", PREF_NUMBER, (void*)&mainprogram->tcsource);
    pii->value = 0;
    mainprogram->tcsource = pii->value;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode frame rate", PREF_NUMBER, (void*)&mainprogram->tcfpsidx);
    pii->value = 2;
    mainprogram->tcfpsidx = pii->value;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode offset (ms)", PREF_NUMBER, (void*)&mainprogram->tcoffset);
    pii->value = 0;
    mainprogram->tcoffset = pii->value;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode layer chase", PREF_NUMBER, (void*)&mainprogram->tcchase);
    pii->value = 0;
    mainprogram->tcchase = pii->value;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode pre-roll (ms)", PREF_NUMBER, (void*)&mainprogram->tcpreroll);
    pii->value = 500;
    mainprogram->tcpreroll = pii->value;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode freewheel (ms)", PREF_NUMBER, (void*)&mainprogram->tcfreewheel);
    pii->value = 0;
    mainprogram->tcfreewheel = pii->value;
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode output", PREF_NUMBER, (void*)&mainprogram->tcoutmode);
    pii->value = 0;
    mainprogram->tcoutmode = pii->value;
    this->items.push_back(pii);
    pos++;

    // the audio input for LTC: empty = the beat detection's device (one shared stream)
    pii = new PrefItem(this, pos, "Timecode LTC input device", PREF_STRING, (void*)&mainprogram->ltcdevice);
    pii->str = "";
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode LTC channel", PREF_NUMBER, (void*)&mainprogram->tcltcchan);
    pii->value = 0;
    mainprogram->tcltcchan = pii->value;
    this->items.push_back(pii);
    pos++;

    // the MIDI port that MTC is taken from, and the Art-Net sender (empty = any)
    pii = new PrefItem(this, pos, "Timecode MTC input port", PREF_STRING, (void*)&mainprogram->mtcinport);
    pii->str = "";
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode Art-Net sender", PREF_STRING, (void*)&mainprogram->artnetsender);
    pii->str = "";
    this->items.push_back(pii);
    pos++;

    // the outputs of timecode out, chosen in the list that opens when MTC / LTC is selected as output
    pii = new PrefItem(this, pos, "Timecode MTC output port", PREF_STRING, (void*)&mainprogram->mtcoutport);
    pii->str = "";
    this->items.push_back(pii);
    pos++;

    pii = new PrefItem(this, pos, "Timecode LTC output device", PREF_STRING, (void*)&mainprogram->ltcoutdevice);
    pii->str = "";
    this->items.push_back(pii);
    pos++;
}

PIProg::PIProg() {
    // Set all preferences items that appear under the Program tab

    this->name = "Program";
    PrefItem *pdi;
    int pos = 0;

    pdi = new PrefItem(this, pos, "Undo", PREF_ONOFF, (void*)&mainprogram->undoon);
    pdi->onoff = 1;
    pdi->namebox->tooltiptitle = "Undo system ";
    pdi->namebox->tooltip = "Turns the undo system on or off. ";
    pdi->valuebox->tooltiptitle = "Undo system toggle ";
    pdi->valuebox->tooltip = "Leftclick to turn on/off the undo system.  The undo system can cause slight delays in the video output: good idea to turn it off when performing. ";
    mainprogram->undoon = pdi->onoff;
    this->items.push_back(pdi);
    pos++;

    pdi = new PrefItem(this, pos, "Autosave", PREF_ONOFF, (void*)&mainprogram->autosave);
    pdi->onoff = 1;
    pdi->namebox->tooltiptitle = "Autosave ";
    pdi->namebox->tooltip = "Saves project states at specified intervals in specified directory. ";
    pdi->valuebox->tooltiptitle = "Autosave toggle ";
    pdi->valuebox->tooltip = "Leftclick to turn on/off autosave functionality. ";
    mainprogram->autosave = pdi->onoff;
    this->items.push_back(pdi);
    pos++;

    pdi = new PrefItem(this, pos, "Autosave interval (minutes)", PREF_NUMBER, (void*)&mainprogram->asminutes);
    pdi->value = 5;
    pdi->namebox->tooltiptitle = "Autosave interval ";
    pdi->namebox->tooltip = "Sets the time interval between successive autosaves. ";
    pdi->valuebox->tooltiptitle = "Set autosave interval ";
    pdi->valuebox->tooltip = "Leftclicking the value allows typing the autosave interval as number of minutes. ";
    mainprogram->asminutes = pdi->value;
    this->items.push_back(pdi);
    pos++;

    pdi = new PrefItem(this, pos, "Loopstation: always same 8 MIDI controls", PREF_ONOFF, (void*)&mainprogram->sameeight);
    pdi->onoff = false;
    pdi->namebox->tooltiptitle = "Loopstation: always same 8 MIDI controls ";
    pdi->namebox->tooltip = "If the program always uses the same 8 MIDI controls even if the list has been scrolled. ";
    pdi->valuebox->tooltiptitle = "Loopstation: always same 8 MIDI controls: toggle ";
    pdi->valuebox->tooltip = "Leftclick to turn on/off if the program always uses the same 8 MIDI controls even if the list has been scrolled. ";
    mainprogram->sameeight = pdi->onoff;
    this->items.push_back(pdi);
    pos++;

    pdi = new PrefItem(this, pos, "Beat detection minimum bpm", PREF_NUMBER, (void*)&mainprogram->minbpm);
    pdi->value = 90;
    pdi->namebox->tooltiptitle = "Beat detection minimum bpm ";
    pdi->namebox->tooltip = "This value sets the minimum bpm for beat detection. The maximum bpm will be two times bigger. ";
    pdi->valuebox->tooltiptitle = "Set minimum beat detection bpm ";
    pdi->valuebox->tooltip = "Leftclicking the value allows typing the minimum bpm detected by the beatmatching algorithm. Rightclicking pops up a menu where the beatswitching interval can be chosen. ";
    mainprogram->minbpm = pdi->value;
    this->items.push_back(pdi);
    pos++;

    pdi = new PrefItem(this, pos, "Ableton Link", PREF_ONOFF, (void*)&mainprogram->linkenabled);
    pdi->onoff = 0;
    pdi->namebox->tooltiptitle = "Ableton Link ";
    pdi->namebox->tooltip = "Syncs the tempo and the beat with other Link enabled programs and devices on the network. When on, beat switching and loop beatmatching follow the Link beat instead of the beat detected from the audio input. ";
    pdi->valuebox->tooltiptitle = "Ableton Link toggle ";
    pdi->valuebox->tooltip = "Leftclick to turn Ableton Link on(green) or off(black).  Takes effect when the preferences are saved. ";
    mainprogram->linkenabled = pdi->onoff;
    this->items.push_back(pdi);
    pos++;

    pdi = new PrefItem(this, pos, "Link: send detected tempo", PREF_ONOFF, (void*)&mainprogram->linksendtempo);
    pdi->onoff = 0;
    pdi->namebox->tooltiptitle = "Link: send detected tempo ";
    pdi->namebox->tooltip = "When Ableton Link is on, proposes the tempo detected from the audio input to the other Link participants (when it changes by more than 1 bpm). ";
    pdi->valuebox->tooltiptitle = "Link: send detected tempo toggle ";
    pdi->valuebox->tooltip = "Leftclick to turn sending the detected tempo to the Link session on(green) or off(black). ";
    mainprogram->linksendtempo = pdi->onoff;
    this->items.push_back(pdi);
    pos++;
}

void Program::create_stylemenu() {
    std::vector<std::string> styleModels;
    styleModels.push_back("NONE");
    for (auto name : mainprogram->aistylenames) {
        styleModels.push_back(name);
    }
    mainprogram->make_menu("stylemenu", mainprogram->stylemenu, styleModels);
}

std::string Program::plugin_save_name(const std::vector<std::string> &display, const std::vector<std::string> &names, int idx) {
    if (idx < 0 || idx >= (int)names.size()) return "";
    if (idx < (int)display.size()) return display[idx];
    return names[idx];
}

void Program::set_mixnode_aistyle(MixNode *mnode, int style) {
    if (mnode->aieffect) {
        delete mnode->aieffect;
        mnode->aieffect = nullptr;
    }
    mnode->aistylnr = style;
    if (style >= 0) mnode->aieffect = new AIStyleEffect(style);
}

int Program::plugin_find(const std::vector<std::string> &display, const std::vector<std::string> &names, const std::string &name) {
    auto it = std::find(display.begin(), display.end(), name);
    if (it != display.end() && (it - display.begin()) < (int)names.size()) return (int)(it - display.begin());
    return (int)(std::find(names.begin(), names.end(), name) - names.begin());
}

// Gives the later ones of equal names in a menu list a number: "EMBOSS", "EMBOSS 2", "EMBOSS 3".  A number is skipped
// when that name exists in the list already.  The "submenu ..." entries of a menu are no names and are left alone.
// Only the displayed names are changed, the plugin name lists (which are used to find plugins in saved files) are not.
static void number_duplicate_names(std::vector<std::string> &names) {
    std::unordered_set<std::string> used(names.begin(), names.end());
    std::unordered_set<std::string> seen;
    for (std::string &name : names) {
        if (name.rfind("submenu", 0) == 0) continue;
        if (seen.insert(name).second) continue;
        int nr = 2;
        std::string candidate;
        do {
            candidate = name + " " + std::to_string(nr++);
        } while (used.count(candidate));
        used.insert(candidate);
        seen.insert(candidate);
        name = candidate;
    }
}

void Program::create_effmenu() {
	this->abeffects.clear();
	std::vector<std::string> effects;
    effects.push_back("BLUR");
    effects.push_back("BRIGHTNESS");
    effects.push_back("CHROMAROTATE");
    effects.push_back("CONTRAST");
    effects.push_back("DOT");
    effects.push_back("GLOW");
    effects.push_back("RADIALBLUR");
    effects.push_back("SATURATION");
    effects.push_back("SCALE");
    effects.push_back("SWIRL");
    effects.push_back("OLDFILM");
    effects.push_back("RIPPLE");
    effects.push_back("FISHEYE");
    effects.push_back("TRESHOLD");
    effects.push_back("STROBE");
    effects.push_back("POSTERIZE");
    effects.push_back("PIXELATE");
    effects.push_back("CROSSHATCH");
    effects.push_back("INVERT");
    effects.push_back("ROTATE");
    effects.push_back("EMBOSS");
    effects.push_back("ASCII");
    effects.push_back("SOLARIZE");
    effects.push_back("VARDOT");
    effects.push_back("CRT");
    effects.push_back("EDGEDETECT");
    effects.push_back("KALEIDOSCOPE");
    effects.push_back("HALFTONE");
    effects.push_back("CARTOON");
    effects.push_back("CUTOFF");
    effects.push_back("GLITCH");
    effects.push_back("COLORIZE");
    effects.push_back("NOISE");
    effects.push_back("GAMMA");
    effects.push_back("THERMAL");
    effects.push_back("BOKEH");
    effects.push_back("SHARPEN");
    effects.push_back("DITHER");
    effects.push_back("FLIP");
    effects.push_back("MIRROR");
    effects.push_back("BOXBLUR");
    effects.push_back("CHROMASTRETCH");
    effects.push_back("UPSCALING");
    // The menu is the built-in effects sorted by name, followed by the FFGL and ISF effects sorted by name.  Every entry
    // carries the code it stands for (EFFECT_TYPE, 1000 + FFGL index or 2000 + ISF index) so that equal names, which
    // are numbered below, can not get mixed up.  Equal names keep the order built-in, FFGL, ISF.
    auto byname = [](const std::pair<std::string, int> &a, const std::pair<std::string, int> &b) {
        return a.first < b.first;
    };
    std::vector<std::pair<std::string, int>> builtin;
    for (int j = 0; j < effects.size(); j++) {
        builtin.push_back({effects[j], j});
    }
    std::stable_sort(builtin.begin(), builtin.end(), byname);
    std::vector<std::pair<std::string, int>> plugins;
    for (int j = 0; j < this->ffgleffectnames.size(); j++) {
        plugins.push_back({this->ffgleffectnames[j], 1000 + j});
    }
    for (int j = 0; j < this->isfeffectnames.size(); j++) {
        plugins.push_back({this->isfeffectnames[j], 2000 + j});
    }
    std::stable_sort(plugins.begin(), plugins.end(), byname);
    std::vector<std::string> meffects;
    for (auto &entry : builtin) {
        meffects.push_back(entry.first);
        this->abeffects.push_back(entry.second);
    }
    for (auto &entry : plugins) {
        meffects.push_back(entry.first);
        this->abeffects.push_back(entry.second);
    }
    number_duplicate_names(meffects);
    // the menu names per effect, which are also the names saved in projects and used in OSC addresses
    this->builtineffectdisplay = effects;
    this->ffgleffectdisplay = this->ffgleffectnames;
    this->isfeffectdisplay = this->isfeffectnames;
    for (int i = 0; i < meffects.size(); i++) {
        int code = this->abeffects[i];
        if (code >= 2000) this->isfeffectdisplay[code - 2000] = meffects[i];
        else if (code >= 1000) this->ffgleffectdisplay[code - 1000] = meffects[i];
        else this->builtineffectdisplay[code] = meffects[i];
    }
    this->make_menu("effectmenu", this->effectmenu, meffects);

	std::vector<std::string> options;
	options.push_back("submenu effectmenu");
	options.push_back("EFFECT");
	options.push_back("submenu stylemenu");
	options.push_back("AI STYLE");
	this->make_menu("globeffectmenu", this->globeffectmenu, options);

	options.clear();
	options.push_back("LAYER");
	options.push_back("VIDEO/IMAGE");
	this->make_menu("layerdragmenu", this->layerdragmenu, options);
}

void Program::define_menus() {
    this->create_effmenu();
    this->create_stylemenu();

    std::vector<std::string> mixengines;
    mixengines.push_back("submenu mixmodemenu");
    mixengines.push_back("Choose mixmode...");
    mixengines.push_back("submenu wipemenu");
    mixengines.push_back("Choose wipe...");
    this->make_menu("mixenginemenu", this->mixenginemenu, mixengines);

    std::vector<std::string> mixmodes;
    mixmodes.push_back("MIX");
    mixmodes.push_back("ALPHA OVER");
    mixmodes.push_back("MULTIPLY");
    mixmodes.push_back("SCREEN");
    mixmodes.push_back("OVERLAY");
    mixmodes.push_back("HARD LIGHT");
    mixmodes.push_back("SOFT LIGHT");
    mixmodes.push_back("DIVIDE");
    mixmodes.push_back("ADD");
    mixmodes.push_back("SUBTRACT");
    mixmodes.push_back("DIFFERENCE");
    mixmodes.push_back("DODGE");
    mixmodes.push_back("COLOR BURN");
    mixmodes.push_back("LINEAR BURN");
    mixmodes.push_back("VIVID LIGHT");
    mixmodes.push_back("LINEAR LIGHT");
    mixmodes.push_back("DARKEN ONLY");
    mixmodes.push_back("LIGHTEN ONLY");
    mixmodes.push_back("COLORKEY");
    mixmodes.push_back("CHROMAKEY");
    mixmodes.push_back("LUMAKEY");
    mixmodes.push_back("DISPLACEMENT");
    for (auto name : this->ffglmixernames) {
        mixmodes.push_back(name);
    }
    for (int nr : this->isfmixmodemixernrs) {
        mixmodes.push_back(this->isfmixernames[nr]);
    }
    // menu entry k is: k < 22 built-in mix mode (BLEND_TYPE k + 1), then the FFGL mixers, then the ISF mixers
    number_duplicate_names(mixmodes);
    this->mixmodenames = mixmodes;
    // the menu names of the plugin mixers, as saved in projects
    this->ffglmixerdisplay = this->ffglmixernames;
    for (int i = 0; i < this->ffglmixernames.size(); i++) {
        this->ffglmixerdisplay[i] = mixmodes[22 + i];
    }
    this->isfmixerdisplay = this->isfmixernames;
    for (int p = 0; p < this->isfmixmodemixernrs.size(); p++) {
        this->isfmixerdisplay[this->isfmixmodemixernrs[p]] = mixmodes[22 + this->ffglmixernames.size() + p];
    }
    this->make_menu("mixmodemenu", this->mixmodemenu, mixmodes);

    std::vector<std::string> parammodes1;
    parammodes1.push_back("MIDI Learn");
    parammodes1.push_back("Reset to default");
    parammodes1.push_back("Curve automation");
    this->make_menu("parammenu1", this->parammenu1, parammodes1);

    std::vector<std::string> parammodes2;
    parammodes2.push_back("MIDI Learn");
    parammodes2.push_back("Remove automation");
    parammodes2.push_back("Curve automation");
    parammodes2.push_back("Reset to default");
    this->make_menu("parammenu2", this->parammenu2, parammodes2);

    std::vector<std::string> parammodes1b;
    parammodes1b.push_back("MIDI Learn");
    parammodes1b.push_back("Reset to default");
    parammodes1b.push_back("Toggle lock");
    this->make_menu("parammenu1b", this->parammenu1b, parammodes1b);

    std::vector<std::string> parammodes2b;
    parammodes2b.push_back("MIDI Learn");
    parammodes2b.push_back("Remove automation");
    parammodes2b.push_back("Reset to default");
    parammodes2b.push_back("Toggle lock");
    this->make_menu("parammenu2b", this->parammenu2b, parammodes2b);

    std::vector<std::string> parammodes3;
    parammodes3.push_back("MIDI Learn");
    this->make_menu("parammenu3", this->parammenu3, parammodes3);

    std::vector<std::string> parammodes4;
    parammodes4.push_back("MIDI Learn");
    parammodes4.push_back("Remove automation");
    this->make_menu("parammenu4", this->parammenu4, parammodes4);

    std::vector<std::string> parammodes5;
    parammodes5.push_back("MIDI Learn");
    parammodes5.push_back("Toggle lock");
    this->make_menu("parammenu5", this->parammenu5, parammodes5);

    std::vector<std::string> parammodes6;
    parammodes6.push_back("MIDI Learn");
    parammodes6.push_back("Remove automation");
    parammodes6.push_back("Toggle lock");
    this->make_menu("parammenu6", this->parammenu6, parammodes6);

    std::vector<std::string> mixtargets;
    this->make_menu("monitormenu", this->monitormenu, mixtargets);

    std::vector<std::string> bintargets;
    this->make_menu("bintargetmenu", this->bintargetmenu, bintargets);

    std::vector<std::string> livesources;
    this->make_menu("livemenu", this->livemenu, livesources);

	std::vector<std::string> loopops;
	loopops.push_back("Set loop start to current frame");
	loopops.push_back("Set loop end to current frame");
	loopops.push_back("Copy duration");
	loopops.push_back("Paste duration (speed)");
	loopops.push_back("Paste duration (loop length)");
	loopops.push_back("submenu beatmenu");
	loopops.push_back("Beatmatch loop");
	loopops.push_back("MIDI Learn");
	this->make_menu("loopmenu", this->loopmenu, loopops);
	this->loopmenu->width = 0.2f;

	std::vector<std::string> genmidiops;
	genmidiops.push_back("Preset deck A");
	genmidiops.push_back("Preset deck B");
	genmidiops.push_back("Preset deck C");
	genmidiops.push_back("Preset deck D");
	genmidiops.push_back("Off");
	this->make_menu("genmidimenu", this->genmidimenu, genmidiops);

	std::vector<std::string> segloopops;
	segloopops.push_back("Set loop start to current frame");
	segloopops.push_back("Set loop end to current frame");
	this->make_menu("segloopmenu", this->segloopmenu, segloopops);
	this->segloopmenu->width = 0.2f;

	std::vector<std::string> aspectops;
    aspectops.push_back("Same as output");
    aspectops.push_back("Original inside");
    aspectops.push_back("Original outside");
    this->make_menu("aspectmenu", this->aspectmenu, aspectops);

    std::vector<std::string> layops1;
    layops1.push_back("submenu livemenu");
    layops1.push_back("Connect live");
	this->laymenuoptions.push_back(CONNECT_LIVE);
    layops1.push_back("Open media into layer stack");
	this->laymenuoptions.push_back(OPEN_STACK);
    layops1.push_back("Open media into queue");
	this->laymenuoptions.push_back(OPEN_QUEUE);
    layops1.push_back("Insert media before");
	this->laymenuoptions.push_back(INSERT_BEFORE);
	layops1.push_back("submenu sourcemenu");
	layops1.push_back("Use source plugin");
	this->laymenuoptions.push_back(SOURCE_PLUGIN);
	layops1.push_back("submenu ndisourcemenu");
	layops1.push_back("Select NDI source");
	this->laymenuoptions.push_back(NDI_SOURCE);
	layops1.push_back("Toggle NDI output");
	this->laymenuoptions.push_back(NDI_OUTPUT);
    layops1.push_back("submenu aspectmenu");
	layops1.push_back("Aspect ratio");
	this->laymenuoptions.push_back(ASPECT_RATIO);
	layops1.push_back("Trim video");
		this->laymenuoptions.push_back(TRIM_VIDEO);
		layops1.push_back("Duplicate layer");
	this->laymenuoptions.push_back(DUP_LAYER);
	layops1.push_back("Clone layer");
	this->laymenuoptions.push_back(CLONE_LAYER);
	layops1.push_back("Save layer");
	this->laymenuoptions.push_back(SAVE_LAYER);
    layops1.push_back("New deck");
	this->laymenuoptions.push_back(NEW_DECK);
    layops1.push_back("Open deck");
	this->laymenuoptions.push_back(OPEN_DECK);
    layops1.push_back("Save deck");
	this->laymenuoptions.push_back(SAVE_DECK);
    layops1.push_back("New mix");
	this->laymenuoptions.push_back(NEW_MIX);
    layops1.push_back("Open mix");
	this->laymenuoptions.push_back(OPEN_MIX);
    layops1.push_back("Save mix");
	this->laymenuoptions.push_back(SAVE_MIX);
    layops1.push_back("View fullscreen");
 	this->laymenuoptions.push_back(FULL_SCREEN);
    layops1.push_back("submenu mixtargetmenu");
    layops1.push_back("Show on display");
 	this->laymenuoptions.push_back(SHOW_DISPLAY);
    layops1.push_back("Record and replace");
 	this->laymenuoptions.push_back(REC_REP);
    layops1.push_back("Mapping");
 	this->laymenuoptions.push_back(MAPPING);
    layops1.push_back("HAP encode on-the-fly");
 	this->laymenuoptions.push_back(HAP_ENCODE);
    this->make_menu("laymenu1", this->laymenu1, layops1);

    std::vector<std::string> layops2;
    layops2.push_back("submenu livemenu");
    layops2.push_back("Connect live");
 	this->laymenu2options.push_back(CONNECT_LIVE);
    layops2.push_back("Open media into layer stack");
 	this->laymenu2options.push_back(OPEN_STACK);
    layops2.push_back("Open media into queue");
 	this->laymenu2options.push_back(OPEN_QUEUE);
	layops2.push_back("submenu sourcemenu");
	layops2.push_back("Use source plugin");
	this->laymenu2options.push_back(SOURCE_PLUGIN);
	layops2.push_back("submenu ndisourcemenu");
	layops2.push_back("Select NDI source");
	this->laymenu2options.push_back(NDI_SOURCE);
	layops2.push_back("Toggle NDI output");
	this->laymenu2options.push_back(NDI_OUTPUT);
	layops2.push_back("submenu aspectmenu");
	layops2.push_back("Aspect ratio");
	this->laymenu2options.push_back(ASPECT_RATIO);
	layops2.push_back("Trim video");
		this->laymenu2options.push_back(TRIM_VIDEO);
		layops2.push_back("Save layer");
 	this->laymenu2options.push_back(SAVE_LAYER);
    layops2.push_back("New deck");
 	this->laymenu2options.push_back(NEW_DECK);
    layops2.push_back("Open deck");
 	this->laymenu2options.push_back(OPEN_DECK);
    layops2.push_back("Save deck");
 	this->laymenu2options.push_back(SAVE_DECK);
    layops2.push_back("New mix");
 	this->laymenu2options.push_back(NEW_MIX);
    layops2.push_back("Open mix");
 	this->laymenu2options.push_back(OPEN_MIX);
    layops2.push_back("Save mix");
 	this->laymenu2options.push_back(SAVE_MIX);
    layops2.push_back("View fullscreen");
 	this->laymenu2options.push_back(FULL_SCREEN);
    layops2.push_back("submenu mixtargetmenu");
    layops2.push_back("Show on display");
 	this->laymenu2options.push_back(SHOW_DISPLAY);
    layops2.push_back("Record and replace");
 	this->laymenu2options.push_back(REC_REP);
    layops2.push_back("Mapping");
 	this->laymenu2options.push_back(MAPPING);
	this->make_menu("laymenu2", this->laymenu2, layops2);

    std::vector<std::string> loadops;
    loadops.push_back("submenu livemenu");
    loadops.push_back("Connect live");
 	this->newlayoptions.push_back(CONNECT_LIVE);
    loadops.push_back("Open media in stack");
 	this->newlayoptions.push_back(OPEN_STACK);
	loadops.push_back("submenu sourcemenu");
	loadops.push_back("Use source plugin");
	this->newlayoptions.push_back(SOURCE_PLUGIN);
	loadops.push_back("submenu ndisourcemenu");
	loadops.push_back("Select NDI source");
	this->newlayoptions.push_back(NDI_SOURCE);
	loadops.push_back("New deck");
 	this->newlayoptions.push_back(NEW_DECK);
    loadops.push_back("Open deck");
 	this->newlayoptions.push_back(OPEN_DECK);
    loadops.push_back("Save deck");
 	this->newlayoptions.push_back(SAVE_DECK);
    loadops.push_back("New mix");
 	this->newlayoptions.push_back(NEW_MIX);
    loadops.push_back("Open mix");
 	this->newlayoptions.push_back(OPEN_MIX);
    loadops.push_back("Save mix");
 	this->newlayoptions.push_back(SAVE_MIX);
    this->make_menu("newlaymenu", this->newlaymenu, loadops);

    // The source plugin menu: FFGL and ISF sources sorted by their (upper case) name.  Every entry carries its code
    // (1000 + FFGL index, 2000 + ISF index) so that equal names, which are numbered, can not get mixed up.  Equal
    // names keep the order FFGL, ISF.
    std::vector<std::pair<std::string, int>> srcentries;
    for (int j = 0; j < this->ffglsourcenames.size(); j++) {
        std::string name = this->ffglsourcenames[j];
        std::transform(name.begin(), name.end(), name.begin(), ::toupper);
        srcentries.push_back({name, 1000 + j});
    }
    for (int j = 0; j < this->isfsourcenames.size(); j++) {
        std::string name = this->isfsourcenames[j];
        std::transform(name.begin(), name.end(), name.begin(), ::toupper);
        srcentries.push_back({name, 2000 + j});
    }
    // compute-shader generators (code 3000 + index into compsourcenames)
    for (int j = 0; j < this->compsourcenames.size(); j++) {
        std::string name = this->compsourcenames[j];
        std::transform(name.begin(), name.end(), name.begin(), ::toupper);
        srcentries.push_back({name, 3000 + j});
    }
    std::stable_sort(srcentries.begin(), srcentries.end(), [](const std::pair<std::string, int> &a, const std::pair<std::string, int> &b) {
        return a.first < b.first;
    });
    std::vector<std::string> sourceops;
    this->absources.clear();
    for (auto &entry : srcentries) {
        sourceops.push_back(entry.first);
        this->absources.push_back(entry.second);
    }
    if (srcentries.empty()) {
        sourceops.push_back("No plugins installed");
    }
    std::vector<std::string> plainsourceops = sourceops;
    number_duplicate_names(sourceops);
    // the names saved in projects: the plain plugin name, unless the entry had to be numbered
    this->ffglsourcedisplay = this->ffglsourcenames;
    this->isfsourcedisplay = this->isfsourcenames;
    this->compsourcedisplay = this->compsourcenames;
    for (int i = 0; i < this->absources.size(); i++) {
        if (sourceops[i] == plainsourceops[i]) continue;
        int code = this->absources[i];
        if (code >= 3000) this->compsourcedisplay[code - 3000] = sourceops[i];
        else if (code >= 2000) this->isfsourcedisplay[code - 2000] = sourceops[i];
        else this->ffglsourcedisplay[code - 1000] = sourceops[i];
    }
    this->make_menu("sourcemenu", this->sourcemenu, sourceops);

    std::vector<std::string> clipops;
    clipops.push_back("Open media");
    clipops.push_back("Delete clip");
    this->make_menu("clipmenu", this->clipmenu, clipops);

    std::vector<std::string> wipes;
    wipes.push_back("CROSSFADE");
    wipes.push_back("submenu dir1menu");
    wipes.push_back("CLASSIC");
    wipes.push_back("submenu dir1menu");
    wipes.push_back("PUSH/PULL");
    wipes.push_back("submenu dir1menu");
    wipes.push_back("SQUASHED");
    wipes.push_back("submenu dir2menu");
    wipes.push_back("ELLIPSE");
    wipes.push_back("submenu dir2menu");
    wipes.push_back("RECTANGLE");
    wipes.push_back("submenu dir2menu");
    wipes.push_back("ZOOMED RECTANGLE");
    wipes.push_back("submenu dir4menu");
    wipes.push_back("CLOCK");
    wipes.push_back("submenu dir2menu");
    wipes.push_back("DOUBLE CLOCK");
    wipes.push_back("submenu dir3menu");
    wipes.push_back("BARS");
    wipes.push_back("submenu dir3menu");
    wipes.push_back("PATTERN");
    wipes.push_back("submenu dir2menu");
    wipes.push_back("DOT");
    wipes.push_back("submenu dir2menu");
    wipes.push_back("REPEL");

    // default wipes + ISF mixers with a PROGRESS first parameter (ISF wipes have no direction submenu)
    std::vector<std::string> mixwipes = wipes;
    this->mixwipebase = 0;
    for (auto &w : wipes) {
        if (w.find("submenu") == std::string::npos) this->mixwipebase++;
    }
    for (int nr : this->isfwipemixernrs) {
        mixwipes.push_back(this->isfmixernames[nr]);
    }
    number_duplicate_names(mixwipes);
    // the (numbered) names of the ISF wipes, in the order of isfwipemixernrs
    this->wipeisfnames.assign(mixwipes.begin() + wipes.size(), mixwipes.end());
    if (this->isfmixerdisplay.size() != this->isfmixernames.size()) this->isfmixerdisplay = this->isfmixernames;
    for (int i = 0; i < this->isfwipemixernrs.size() && i < this->wipeisfnames.size(); i++) {
        this->isfmixerdisplay[this->isfwipemixernrs[i]] = this->wipeisfnames[i];
    }
    this->make_menu("wipemenu", this->wipemenu, mixwipes);       // layers and main mix

    // wipe name -> wipe number as stored in Mixer::wipe (the wipe menu entry number minus the CROSSFADE entry, so
    // CROSSFADE is -1)
    int count = 0;
    for (int i = 0; i < wipes.size(); i++) {
        if (wipes[i].find("submenu") == std::string::npos) {
            this->wipesmap[wipes[i]] = count - 1;
            count++;
        }
    }

    std::vector<std::string> direction1;
    direction1.push_back("Left->Right");
    direction1.push_back("Right->Left");
    direction1.push_back("Up->Down");
    direction1.push_back("Down->Up");
    this->make_menu("dir1menu", this->dir1menu, direction1);

    std::vector<std::string> direction2;
    direction2.push_back("In->Out");
    direction2.push_back("Out->In");
    this->make_menu("dir2menu", this->dir2menu, direction2);

    std::vector<std::string> direction3;
    direction3.push_back("Left->Right");
    direction3.push_back("Right->Left");
    direction3.push_back("LeftRight/InOut");
    direction3.push_back("Up->Down");
    direction3.push_back("Down->Up");
    direction3.push_back("UpDown/InOut");
    this->make_menu("dir3menu", this->dir3menu, direction3);

    std::vector<std::string> direction4;
    direction4.push_back("Up/Right->LeftUp");
    direction4.push_back("Up/Left->Right");
    direction4.push_back("Right/Down->Up");
    direction4.push_back("Right/Up->Down");
    direction4.push_back("Down/Left->Right");
    direction4.push_back("Down/Right->Left");
    direction4.push_back("Left/Up->Down");
    direction4.push_back("Left/Down->Up");
    this->make_menu("dir4menu", this->dir4menu, direction4);

    // layer transition menu: NONE + all wipes (same entries and direction submenus as the wipemenu)
    {
        std::vector<std::string> tw;
        tw.push_back("NONE");
        this->transwipenames.clear();
        this->transdirnames.clear();
        for (auto &w : mixwipes) {
            tw.push_back(w);
            if (w.find("submenu") == std::string::npos) {
                this->transwipenames.push_back(w);
                this->transdirnames.push_back(std::vector<std::string>());
            } else if (this->transdirnames.size()) {
                std::string dn = w.substr(8);
                if (dn == "dir1menu") this->transdirnames.back() = direction1;
                else if (dn == "dir2menu") this->transdirnames.back() = direction2;
                else if (dn == "dir3menu") this->transdirnames.back() = direction3;
                else if (dn == "dir4menu") this->transdirnames.back() = direction4;
            }
        }
        this->make_menu("transmenu", this->transmenu, tw);
    }

    std::vector<std::string> binel;
    this->make_menu("binelmenu", this->binelmenu, binel);

    std::vector<std::string> bin;
    bin.push_back("New bin");
    bin.push_back("Open bin");
    bin.push_back("Save current bin");
    bin.push_back("Delete current bin");
    bin.push_back("Rename current bin");
    this->make_menu("binmenu", this->binmenu, bin);

    std::vector<std::string> bin2;
    bin2.push_back("New bin");
    bin2.push_back("Open bin");
    bin2.push_back("Save bin");
    bin2.push_back("Rename bin");
    this->make_menu("bin2menu", this->bin2menu, bin2);

    std::vector<std::string> binsel;
    binsel.push_back("Delete elements");
    binsel.push_back("Move elements");
    this->make_menu("binselmenu", this->binselmenu, binsel);

    std::vector<std::string> generic;
    generic.push_back("New project");
    generic.push_back("Open project");
    generic.push_back("Save project");
    generic.push_back("Save project as");
    generic.push_back("Recover autosave");
    generic.push_back("Clean slate");
    generic.push_back("Preferences");
    generic.push_back("Configure general MIDI");
    generic.push_back("submenu auinmenu");
    generic.push_back("Beatmatch device");
    generic.push_back("Install AI modules");
    generic.push_back("Quit");
    this->make_menu("mainmenu", this->mainmenu, generic);

	std::vector<std::string> shelf1;
	shelf1.push_back("Open media");
	shelf1.push_back("New shelf");
	shelf1.push_back("Open shelf");
	shelf1.push_back("Save shelf");
	shelf1.push_back("Insert deck A");
	shelf1.push_back("Insert deck B");
	shelf1.push_back("Insert full mix");
	shelf1.push_back("Insert in bin");
	shelf1.push_back("Rename element");
	shelf1.push_back("Erase element");
	shelf1.push_back("submenu beatmenu");
	shelf1.push_back("Quantize launch");
	this->make_menu("shelfmenu", this->shelfmenu, shelf1);

	std::vector<std::string> bank;
	bank.push_back("Bank 1");
	bank.push_back("Bank 2");
	bank.push_back("Bank 3");
	bank.push_back("Bank 4");
	this->make_menu("bankmenu", this->bankmenu, bank);

    std::vector<std::string> laylist1;
    this->make_menu("laylistmenu1", this->laylistmenu1, laylist1);

    std::vector<std::string> laylist2;
    this->make_menu("laylistmenu2", this->laylistmenu2, laylist2);

    std::vector<std::string> filenew;
    filenew.push_back("Project");
    filenew.push_back("Mix");
    filenew.push_back("Deck A");
    filenew.push_back("Deck B");
    filenew.push_back("submenu laylistmenu1");
    filenew.push_back("Layer in deck A before");
    filenew.push_back("submenu laylistmenu2");
    filenew.push_back("Layer in deck B before");
    this->make_menu("filenewmenu", this->filenewmenu, filenew);

    std::vector<std::string> fileopen;
    fileopen.push_back("Project");
    fileopen.push_back("Mix");
    fileopen.push_back("Deck A");
    fileopen.push_back("Deck B");
    fileopen.push_back("submenu laylistmenu1");
    fileopen.push_back("Files into layers in deck A");
    fileopen.push_back("submenu laylistmenu2");
    fileopen.push_back("Files into layers in deck B");
    fileopen.push_back("submenu laylistmenu1");
    fileopen.push_back("Files into queue in deck A");
    fileopen.push_back("submenu laylistmenu2");
    fileopen.push_back("Files into queue in deck B");
    this->make_menu("fileopenmenu", this->fileopenmenu, fileopen);

    std::vector<std::string> filesave;
    filesave.push_back("Project");
    filesave.push_back("Mix");
    filesave.push_back("Deck A");
    filesave.push_back("Deck B");
    filesave.push_back("submenu laylistmenu3");
    filesave.push_back("Layer in deck A");
    filesave.push_back("submenu laylistmenu4");
    filesave.push_back("Layer in deck B");
    this->make_menu("filesavemenu", this->filesavemenu, filesave);

	std::vector<std::string> file;
	file.push_back("submenu filenewmenu");
	file.push_back("New");
	file.push_back("submenu fileopenmenu");
	file.push_back("Open");
	file.push_back("submenu filesavemenu");
	file.push_back("Save as");
	file.push_back("Save project");
	file.push_back("Quit");
	this->make_menu("filemenu", this->filemenu, file);

	std::vector<std::string> edit;
    edit.push_back("Preferences");
    edit.push_back("Configure general MIDI");
    edit.push_back("submenu auinmenu");
    edit.push_back("Beatmatch device");
    edit.push_back("Install AI modules");
    this->make_menu("editmenu", this->editmenu, edit);

    std::vector<std::string> help;
    help.push_back("Documentation");
    help.push_back("Bug report");
    this->make_menu("helpmenu", this->helpmenu, help);

    std::vector<std::string> lpst;
    lpst.push_back("Clear loopstation line");
    lpst.push_back("Copy loop duration");
    lpst.push_back("Paste loop duration by changing speed");
    lpst.push_back("Paste loop duration by changing loop length");
    lpst.push_back("submenu beatmenu");
    lpst.push_back("Beatmatch (1 bar = 4 beats)");
    lpst.push_back("MIDI Learn");
    this->make_menu("lpstmenu", this->lpstmenu, lpst);

    std::vector<std::string> beat;
    beat.push_back("off");
    beat.push_back("every half beat");
    beat.push_back("every beat");
    beat.push_back("every half bar");
    beat.push_back("every bar");
    beat.push_back("every two bars");
    beat.push_back("every four bars");
    this->make_menu("beatmenu", this->beatmenu, beat);

    // Create upscale menu with available Real-ESRGAN models
    std::vector<std::string> upscaleModels;

    // Scan for model files directly without initializing upscaler
    std::string modelsPath = mainprogram->programData + "/EWOCvj2/models/upscale/";

    if (std::filesystem::exists(modelsPath)) {
        try {
            // Look for .param/.bin file pairs
            std::vector<std::string> modelNames;
            for (const auto& entry : std::filesystem::directory_iterator(modelsPath)) {
                if (entry.is_regular_file() && entry.path().extension() == ".param") {
                    std::filesystem::path paramPath = entry.path();
                    std::filesystem::path binPath = paramPath;
                    binPath.replace_extension(".bin");

                    // Check if corresponding .bin file exists
                    if (std::filesystem::exists(binPath)) {
                        std::string modelName = paramPath.stem().string();
                        modelNames.push_back(modelName);
                    }
                }
            }

            // Add to menu
            for (const auto& name : modelNames) {
                upscaleModels.push_back(name);
            }

            if (!modelNames.empty()) {
                std::cerr << "[Menu] Found " << modelNames.size() << " upscaling models" << std::endl;
            } else {
                std::cerr << "[Menu] No upscaling models found in " << modelsPath << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "[Menu] Error scanning upscale models: " << e.what() << std::endl;
        }
    } else {
        std::cerr << "[Menu] Upscale models directory does not exist: " << modelsPath << std::endl;
    }

    this->make_menu("upscalemenu", this->upscalemenu, upscaleModels);

    std::vector<std::string> vidupops;
    std::string installDir = mainprogram->programData + "/EWOCvj2/models/upscale";
    if (VideoUpscalingInstaller::isEDVRInstalled(installDir)) {
        vidupops.push_back("FAST CLEANUP");
        vidupops.push_back("FAST X2");
        vidupops.push_back("FAST X3");
        vidupops.push_back("FAST X4");
        vidupops.push_back("BALANCED CLEANUP");
        vidupops.push_back("BALANCED X2");
        vidupops.push_back("BALANCED X3");
        vidupops.push_back("BALANCED X4");
    }
    if (VideoUpscalingInstaller::isFlashVSRInstalled(installDir)) {
        vidupops.push_back("ULTRA CLEANUP");
        vidupops.push_back("ULTRA X2");
        vidupops.push_back("ULTRA X3");
        vidupops.push_back("ULTRA X4");
    }
    this->make_menu("vidupscalemenu", this->vidupscalemenu, vidupops);

    //make menu item names text bitmaps
    for (int i = 0; i < this->menulist.size(); i++) {
        for (int j = 0; j < this->menulist[i]->entries.size(); j++) {
            render_text(this->menulist[i]->entries[j], nullptr, white, 2.0f, 2.0f, 0.00045f, 0.00075f, 0, 0, 0);
        }
    }
}


void Program::write_recentprojectlist() {
    std::ofstream wfile;
#ifdef WINDOWS
    std::string dir2 = this->docpath;
#else
#ifdef MACOS
    // ~/.ewocvj2/ is the Linux convention and is never created on macOS
    // (see the identical fix in the project-save path) — programData/EWOCvj2
    // (~/Library/Application Support/EWOCvj2) is guaranteed to already exist.
    std::string dir2 = this->programData + "/EWOCvj2/";
#elif defined(POSIX)
    std::string homedir(getenv("HOME"));
    std::string dir2 = homedir + "/.ewocvj2/";
#endif
#endif
    wfile.open(dir2 + "recentprojectslist");
    if (!wfile.fail()) {
        wfile << "EWOCvj RECENTPROJECTS V0.1\n";
        while (this->recentprojectpaths.size() > 10) {
            this->recentprojectpaths.pop_back();
        }
        for (int i = 0; i < this->recentprojectpaths.size(); i++) {
            wfile << this->recentprojectpaths[i];
            wfile << "\n";
        }
        wfile << "ENDOFFILE\n";
        wfile.close();
    }
}


#if 0
// LEGACY bin sharing network code, replaced by the framed implementation below (can be deleted)
void Program::socket_server(struct sockaddr_in serv_addr, int opt) {
    this->serverip = this->localip;

    // Start broadcasting our presence as a server
    if (!this->discoveryRunning) {
        this->start_discovery();
    }

    int new_socket;

    // Create server socket
    if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        std::cout << "ERROR: Socket creation failed in socket_server()" << std::endl;
#ifdef WINDOWS
        std::cout << "WSA error: " << WSAGetLastError() << std::endl;
#endif
        return;
    }
    std::cout << "DEBUG: Created server socket: " << this->sock << std::endl;

    // serv_addr is already properly initialized by caller with sin_family, sin_port, and sin_addr
    // No need to call inet_pton() here - it would only partially reinitialize the structure

    int addrlen = sizeof(serv_addr);

    int ret = setsockopt(this->sock, SOL_SOCKET, SO_REUSEADDR,
                         (const char *) &opt, sizeof(opt));
#ifdef POSIX
    // Also set SO_REUSEPORT on POSIX systems to allow quick rebind
    setsockopt(this->sock, SOL_SOCKET, SO_REUSEPORT, (const char *) &opt, sizeof(opt));
#endif

    // Forcefully attaching socket to the port
    if (bind(this->sock, (struct sockaddr *) &serv_addr,
               addrlen) < 0)
    {
        //print the error message
        perror("bind failed. Error");
#ifdef WINDOWS
        int bind_error = WSAGetLastError();
        std::cout << "ERROR: Failed to bind socket in socket_server(), WSA error: " << bind_error << std::endl;
        if (bind_error == WSAEADDRINUSE) {
            std::cout << "ERROR: Port 8000 is already in use. Another instance may be running." << std::endl;
        }
#endif
#ifdef POSIX
        std::cout << "ERROR: Failed to bind socket in socket_server(), errno: " << errno << " (" << strerror(errno) << ")" << std::endl;
#endif
        return;  // Can't continue without binding
    } else {
        std::cout << "DEBUG: Successfully bound socket to port 8000" << std::endl;
    }

    // Try to set up UPnP port forwarding (upnpMapper created during startup)
    {
        std::lock_guard<std::mutex> lock(this->upnpMutex);
        if (this->upnpMapper) {
            std::cout << "=== Attempting UPnP Port Forwarding ===" << std::endl;

            if (this->upnpMapper->discoverGateway()) {
                // Gateway found, try to add port mapping
                bool upnp_success = this->upnpMapper->addPortMapping(
                    8000,  // External port
                    8000,  // Internal port
                    "TCP",  // Protocol
                    "EWOCvj2 Media Bin Sharing",  // Description
                    0  // Lease duration (0 = permanent)
                );

                if (upnp_success) {
                    // Get and display external IP — try UPnP first, fall back to HTTP-fetched IP
                    std::string external_ip = this->upnpMapper->getExternalIP();
                    if (external_ip.empty() && !this->publicip.empty()) {
                        external_ip = this->publicip;
                    }
                    if (!external_ip.empty()) {
                        std::cout << "=== UPnP SUCCESS ===" << std::endl;
                        std::cout << "External clients can connect to: " << external_ip << ":8000" << std::endl;
                        std::cout << "===================" << std::endl;
                    }
                } else {
                    std::cout << "UPnP: Port mapping failed - " << this->upnpMapper->getLastError() << std::endl;
                    std::cout << "Manual port forwarding may be required for external connections" << std::endl;
                }
            } else {
                std::cout << "UPnP: No gateway found or UPnP disabled on router" << std::endl;
                std::cout << "Manual port forwarding required for external connections" << std::endl;
            }
            std::cout << "========================================" << std::endl;
        } else {
            std::cout << "UPnP: Port mapper not initialized" << std::endl;
        }
    }

    while (1) {
        ret = listen(this->sock, 3);
        if (!this->server) return;
        if (ret < 0) {
            //printf("listen errno %d\n", errno);
            continue;
        }
        new_socket = accept(this->sock, (struct sockaddr *) &serv_addr,
                            (socklen_t *) &addrlen);
#ifdef POSIX
        int flags = fcntl(new_socket, F_GETFL);
        fcntl(new_socket, F_SETFL, flags | O_NONBLOCK);
#endif
#ifdef WINDOWS
        u_long flags = 1;
        ioctlsocket(new_socket, FIONBIO, &flags);  // Fixed: was this->sock, should be new_socket
#endif

        // check self-connection
        sockaddr_in addr_client;
        socklen_t len;
        getsockname(new_socket, (struct sockaddr *)&addr_client, &len);
        if(addr_client.sin_port == serv_addr.sin_port &&
           addr_client.sin_addr.s_addr == serv_addr.sin_addr.s_addr) {
            //self connection
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mainprogram->clientmutex);
            mainprogram->connsockets.push_back(new_socket);
        }

        // send number of clients for choosing unique osc address
        std::string clientCount;
        {
            std::lock_guard<std::mutex> lock(mainprogram->clientmutex);
            clientCount = std::to_string(mainprogram->connsockets.size());
        }
        std::cout << "DEBUG: Server sending client count: " << clientCount << std::endl;
        send(new_socket, clientCount.c_str(), clientCount.length(), 0);
        //get new socket name
        char *name = (char*)malloc(1024);
        char buf[1037];
        std::cout << "DEBUG: Server waiting for client name..." << std::endl;
        name = bl_recv(new_socket, name, 1024, 0);
        if (name == nullptr) {
            std::cout << "DEBUG: Client disconnected during handshake" << std::endl;
            free(name);
#ifdef POSIX
            close(new_socket);
#endif
#ifdef WINDOWS
            closesocket(new_socket);
#endif
            continue;
        }
        std::cout << "DEBUG: Server received client name: '" << std::string(name) << "'" << std::endl;

        // Check if this client name already exists and add new connection (protected by mutex)
        std::string clientName(name);
        SOCKET oldSocket = -1;
        {
            std::lock_guard<std::mutex> lock(mainprogram->clientmutex);
            auto existingClient = mainprogram->connmap.find(clientName);
            if (existingClient != mainprogram->connmap.end()) {
                std::cout << "DEBUG: Client '" << clientName << "' already connected, removing old connection" << std::endl;

                // Remove the old connection
                oldSocket = existingClient->second;
                auto oldSocketIt = std::find(mainprogram->connsockets.begin(), mainprogram->connsockets.end(), oldSocket);
                if (oldSocketIt != mainprogram->connsockets.end()) {
                    int oldPos = oldSocketIt - mainprogram->connsockets.begin();
                    mainprogram->connsockets.erase(oldSocketIt);
                    if (oldPos < mainprogram->connsocknames.size()) {
                        mainprogram->connsocknames.erase(mainprogram->connsocknames.begin() + oldPos);
                    }
                }
            }

            mainprogram->connsocknames.push_back(name);
            mainprogram->connmap[clientName] = new_socket;
        }

        // Close old socket outside mutex to avoid blocking
        if (oldSocket != (SOCKET)-1) {
#ifdef POSIX
            close(oldSocket);
#endif
#ifdef WINDOWS
            closesocket(oldSocket);
#endif
        }
        //send server name to client
        std::cout << "DEBUG: Server sending seat name: " << mainprogram->seatname << std::endl;
        send(new_socket, mainprogram->seatname.c_str(), mainprogram->seatname.size(), 0);
        //send new socket name to all other client sockets
        char *walk2 = buf;
        auto put_in_buffer = [](const char* str, char* walk) {
            for (int i = 0; i < strlen(str); i++) {
                *walk++ = str[i];
            }
            char nll[2] = "\0";
            *walk++ = *nll;
            return walk;
        };
        walk2 = put_in_buffer("NEW_SIBLING", walk2);
        walk2 = put_in_buffer(name, walk2);
        for (auto sock : mainprogram->connsockets) {
            if (sock != new_socket) send(sock, buf, 1037, 0);
        }

        free(name);
        // start thread for receiving BIN_SENT messages from every client
        std::thread sockservrecv(&Program::socket_server_receive, mainprogram, new_socket);
        sockservrecv.detach();
    }
}

void Program::socket_client(struct sockaddr_in serv_addr, int opt) {
    char *buf = (char*)malloc(1024);
    if (!buf) {
        printf("\nMemory allocation error \n");
        return;
    }

    while (1) {
        std::unique_lock<std::mutex> lock(this->clientmutex);
        this->startclient.wait(lock, [&] {return !this->server; });
        lock.unlock();

        // Create socket for connection
        if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
            printf("\nSocket creation error in socket_client\n");
            this->connfailed = true;
            free(buf);
            return;
        }

        std::cout << "DEBUG: socket_client attempting connection to " << this->serverip << ":8000" << std::endl;
        std::cout << "DEBUG: Created socket descriptor: " << this->sock << std::endl;

        // Update serv_addr with the current server IP (might have changed via discovery)
        if (inet_pton(AF_INET, this->serverip.c_str(), &serv_addr.sin_addr) <= 0) {
            printf("\nInvalid server address/ Address not supported \n");
            std::cout << "DEBUG: inet_pton failed for IP: " << this->serverip << std::endl;
            this->connfailed = true;
            free(buf);
            return;
        }
        std::cout << "DEBUG: Server address successfully set to " << this->serverip << std::endl;

#ifdef POSIX
        int flags = fcntl(this->sock, F_GETFL);
        fcntl(this->sock, F_SETFL, flags | O_NONBLOCK);
#endif
#ifdef WINDOWS
        u_long flags = 1;
        ioctlsocket(this->sock, FIONBIO, &flags);
#endif

        int ret = connect(this->sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr));

        // Handle non-blocking connection properly
        if (ret < 0) {
#ifdef POSIX
            int error = errno;
            if (error == EINPROGRESS || error == EWOULDBLOCK) {
                std::cout << "DEBUG: Connection in progress, waiting with select..." << std::endl;
                // Connection in progress, use select to wait for completion
                fd_set writefds;
                struct timeval timeout;
                FD_ZERO(&writefds);
                FD_SET(this->sock, &writefds);
                timeout.tv_sec = 5;  // 5 second timeout
                timeout.tv_usec = 0;

                int select_result = select(this->sock + 1, NULL, &writefds, NULL, &timeout);
                if (select_result > 0) {
                    // Check if connection succeeded
                    int so_error;
                    socklen_t len = sizeof(so_error);
                    getsockopt(this->sock, SOL_SOCKET, SO_ERROR, &so_error, &len);
                    if (so_error == 0) {
                        std::cout << "DEBUG: Non-blocking connection completed successfully" << std::endl;
                        ret = 0; // Connection successful
                    } else {
                        std::cout << "DEBUG: Connection failed after select, so_error: " << so_error << std::endl;
                        ret = -1; // Connection failed
                    }
                } else if (select_result == 0) {
                    std::cout << "DEBUG: Connection timed out after 5 seconds" << std::endl;
                    ret = -1; // Timeout
                } else {
                    std::cout << "DEBUG: Select failed: " << strerror(errno) << std::endl;
                    ret = -1; // Select error
                }
            } else {
                std::cout << "DEBUG: Connection failed immediately: " << strerror(error) << std::endl;
            }
#endif
#ifdef WINDOWS
            int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) {
                std::cout << "DEBUG: Connection in progress (Windows), waiting with select..." << std::endl;
                // Connection in progress, use select to wait for completion
                fd_set writefds;
                struct timeval timeout;
                FD_ZERO(&writefds);
                FD_SET(this->sock, &writefds);
                timeout.tv_sec = 5;  // 5 second timeout
                timeout.tv_usec = 0;

                int select_result = select(0, NULL, &writefds, NULL, &timeout);
                if (select_result > 0) {
                    // Check if connection succeeded
                    int so_error;
                    int len = sizeof(so_error);
                    getsockopt(this->sock, SOL_SOCKET, SO_ERROR, (char*)&so_error, &len);
                    if (so_error == 0) {
                        std::cout << "DEBUG: Non-blocking connection completed successfully (Windows)" << std::endl;
                        ret = 0; // Connection successful
                    } else {
                        std::cout << "DEBUG: Connection failed after select (Windows), so_error: " << so_error << std::endl;
                        ret = -1; // Connection failed
                    }
                } else if (select_result == 0) {
                    std::cout << "DEBUG: Select timed out after 5 seconds (Windows)" << std::endl;
                    ret = -1; // Timeout
                } else {
                    int select_error = WSAGetLastError();
                    std::cout << "DEBUG: Select failed (Windows), error: " << select_error << std::endl;
                    ret = -1; // Select error
                }
            } else {
                std::cout << "DEBUG: Connection failed immediately (Windows): " << error << std::endl;
            }
#endif
        } else {
            std::cout << "DEBUG: Connection completed immediately" << std::endl;
        }

        if (ret >= 0) {
            // Set socket back to blocking mode for stable communication
#ifdef POSIX
            int flags = fcntl(this->sock, F_GETFL);
            fcntl(this->sock, F_SETFL, flags & ~O_NONBLOCK);
#endif
#ifdef WINDOWS
            u_long flags = 0;
            ioctlsocket(this->sock, FIONBIO, &flags);
#endif

            // server found and connected successfully!
            std::cout << "DEBUG: Connection established, waiting for server response..." << std::endl;
            char* recv_result = bl_recv(this->sock, buf, 1023, 0);  // Leave space for null terminator
            if (recv_result == nullptr) {
                std::cout << "DEBUG: Failed to receive initial response" << std::endl;
                free(buf);
                return;
            }
            buf = recv_result;

            std::cout << "DEBUG: Received from server: '" << std::string(buf) << "'" << std::endl;
            if (strcmp(buf, "LOOP") == 0) {
                std::cout << "DEBUG: Loop detected, disconnecting" << std::endl;
                free(buf);
                return;
            }
            std::cout << "DEBUG: Sending seatname: " << this->seatname << std::endl;
            send(this->sock, this->seatname.c_str(), this->seatname.size(), 0);
            // receive server name
            recv_result = bl_recv(this->sock, buf, 1023, 0);  // Leave space for null terminator
            if (recv_result == nullptr) {
                std::cout << "DEBUG: Failed to receive server name" << std::endl;
                free(buf);
                return;
            }
            buf = recv_result;
            std::cout << "DEBUG: Received server name: '" << std::string(buf) << "'" << std::endl;
            {
                std::lock_guard<std::mutex> lock(this->clientmutex);
                this->connsocknames.push_back(buf);
            }
            this->connected = 1;
            this->prefs->save();
            std::cout << "DEBUG: Connection successful!" << std::endl;
            break;
        }
        else {
            // Connection failed - retry after delay
#ifdef POSIX
            std::cout << "DEBUG: Connection failed, errno: " << errno << " (" << strerror(errno) << ")" << std::endl;
#endif
#ifdef WINDOWS
            std::cout << "DEBUG: Connection failed, WSA error: " << WSAGetLastError() << std::endl;
#endif
            std::cout << "DEBUG: Retrying connection to " << this->serverip << ":8000 in 2 seconds..." << std::endl;

            this->connfailed = true;
#ifdef POSIX
            sleep(2);
#endif
#ifdef WINDOWS
            Sleep(2000);
#endif
            // Reset connection state and try again instead of returning
            this->connfailed = false;

            // Close and recreate socket for next attempt
#ifdef POSIX
            close(this->sock);
#endif
#ifdef WINDOWS
            closesocket(this->sock);
#endif
            if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
                printf("\n Socket creation error \n");
                this->connfailed = true;
                free(buf);
                return;
            }
        }
    }
    free(buf);

    char *buf2 = (char *) calloc(NETWORK_BUFFER_SIZE, 1);
    if (buf2 == nullptr) {
        printf("\n Memory allocation error \n");
        return;
    }

    // wait for messages
    while (1) {
        char* recv_result = bl_recv(this->sock, buf2, NETWORK_RECV_SIZE, 0);  // Leave space for null terminator
        if (recv_result == nullptr) {
            std::cout << "DEBUG: Server disconnected or recv error - initiating failover" << std::endl;
            free(buf2);
            this->connected = 0;

            // Close current socket
#ifdef POSIX
            close(this->sock);
#endif
#ifdef WINDOWS
            closesocket(this->sock);
#endif

            // Clear connection names
            this->connsocknames.clear();

            // FAILOVER LOGIC: Try to reconnect or promote to server
            bool reconnected = false;
            const int MAX_RECONNECT_ATTEMPTS = 5;

            for (int attempt = 0; attempt < MAX_RECONNECT_ATTEMPTS && !reconnected; attempt++) {
                std::cout << "DEBUG: Failover attempt " << (attempt + 1) << "/" << MAX_RECONNECT_ATTEMPTS << std::endl;

                // Try 1: Reconnect to the same server
                std::cout << "DEBUG: Trying to reconnect to original server " << this->serverip << std::endl;
                if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
                    std::cout << "DEBUG: Socket creation failed" << std::endl;
                    sleep(2);
                    continue;
                }

                struct sockaddr_in reconnect_addr = serv_addr;
                reconnect_addr.sin_addr.s_addr = inet_addr(this->serverip.c_str());

                // Set non-blocking for connect with timeout
                #ifdef POSIX
                fcntl(this->sock, F_SETFL, O_NONBLOCK);
                #endif
                #ifdef WINDOWS
                u_long mode = 1;
                ioctlsocket(this->sock, FIONBIO, &mode);
                #endif

                int ret = connect(this->sock, (struct sockaddr *)&reconnect_addr, sizeof(reconnect_addr));

                // Use select to wait for connection with 5 second timeout
                fd_set write_fds;
                FD_ZERO(&write_fds);
                FD_SET(this->sock, &write_fds);
                struct timeval timeout;
                timeout.tv_sec = 5;
                timeout.tv_usec = 0;

                ret = select(this->sock + 1, NULL, &write_fds, NULL, &timeout);

                if (ret > 0) {
                    // Connection succeeded, set back to blocking
                    #ifdef POSIX
                    fcntl(this->sock, F_SETFL, fcntl(this->sock, F_GETFL) & ~O_NONBLOCK);
                    #endif
                    #ifdef WINDOWS
                    mode = 0;
                    ioctlsocket(this->sock, FIONBIO, &mode);
                    #endif

                    // Complete handshake
                    char handshake_buf[1024];
                    char* handshake_result = bl_recv(this->sock, handshake_buf, 1023, 0);
                    if (handshake_result) {
                        send(this->sock, this->seatname.c_str(), this->seatname.length(), 0);
                        handshake_result = bl_recv(this->sock, handshake_buf, 1023, 0);
                        if (handshake_result) {
                            {
                                std::lock_guard<std::mutex> lock(this->clientmutex);
                                this->connsocknames.push_back(handshake_buf);
                            }
                            this->connected = 1;
                            reconnected = true;
                            std::cout << "DEBUG: Successfully reconnected to original server" << std::endl;
                            break;
                        }
                    }
                }

                #ifdef POSIX
                close(this->sock);
                #endif
                #ifdef WINDOWS
                closesocket(this->sock);
                #endif

                // Try 2: Check discoveredSeats for alternative servers
                {
                    std::lock_guard<std::mutex> lock(this->discoveryMutex);
                    auto now = std::chrono::steady_clock::now();

                    for (const auto& seat : this->discoveredSeats) {
                        // Skip if this is the failed server or if discovery is stale (>15 seconds)
                        auto age = std::chrono::duration_cast<std::chrono::seconds>(now - seat.lastSeen).count();
                        if (seat.ip == this->serverip || age > 15) continue;

                        std::cout << "DEBUG: Trying alternative server: " << seat.name << " at " << seat.ip << std::endl;

                        if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) continue;

                        reconnect_addr.sin_addr.s_addr = inet_addr(seat.ip.c_str());

                        // Set non-blocking
                        #ifdef POSIX
                        fcntl(this->sock, F_SETFL, O_NONBLOCK);
                        #endif
                        #ifdef WINDOWS
                        u_long mode = 1;
                        ioctlsocket(this->sock, FIONBIO, &mode);
                        #endif

                        ret = connect(this->sock, (struct sockaddr *)&reconnect_addr, sizeof(reconnect_addr));

                        FD_ZERO(&write_fds);
                        FD_SET(this->sock, &write_fds);
                        timeout.tv_sec = 5;
                        timeout.tv_usec = 0;

                        ret = select(this->sock + 1, NULL, &write_fds, NULL, &timeout);

                        if (ret > 0) {
                            // Set back to blocking
                            #ifdef POSIX
                            fcntl(this->sock, F_SETFL, fcntl(this->sock, F_GETFL) & ~O_NONBLOCK);
                            #endif
                            #ifdef WINDOWS
                            mode = 0;
                            ioctlsocket(this->sock, FIONBIO, &mode);
                            #endif

                            // Complete handshake
                            char handshake_buf[1024];
                            char* handshake_result = bl_recv(this->sock, handshake_buf, 1023, 0);
                            if (handshake_result) {
                                send(this->sock, this->seatname.c_str(), this->seatname.length(), 0);
                                handshake_result = bl_recv(this->sock, handshake_buf, 1023, 0);
                                if (handshake_result) {
                                    {
                                        std::lock_guard<std::mutex> lock(this->clientmutex);
                                        this->connsocknames.push_back(handshake_buf);
                                    }
                                    this->connected = 1;
                                    this->serverip = seat.ip;
                                    reconnected = true;
                                    std::cout << "DEBUG: Successfully connected to alternative server: " << seat.name << std::endl;
                                    break;
                                }
                            }
                        }

                        #ifdef POSIX
                        close(this->sock);
                        #endif
                        #ifdef WINDOWS
                        closesocket(this->sock);
                        #endif
                    }
                }

                if (reconnected) break;

                // Wait before next attempt
                std::cout << "DEBUG: Waiting 3 seconds before next attempt" << std::endl;
                sleep(3);
            }

            if (!reconnected) {
                // All reconnection attempts failed - initiate server election
                std::cout << "DEBUG: All reconnection attempts failed - starting server election" << std::endl;

                // SERVER ELECTION PROTOCOL:
                // 1. Wait based on priority (lower seatname = higher priority = shorter wait)
                // 2. Check if another server appeared during wait
                // 3. If no server found, promote to server

                // Calculate election timeout based on seatname (deterministic but with variance)
                std::hash<std::string> hasher;
                size_t name_hash = hasher(this->seatname);
                int base_timeout = 2 + (name_hash % 5);  // 2-6 seconds based on name

                std::cout << "DEBUG: Election timeout = " << base_timeout << " seconds (based on seatname: " << this->seatname << ")" << std::endl;

                // Wait for election timeout
                for (int i = 0; i < base_timeout; i++) {
                    sleep(1);

                    // Check if a server appeared during election
                    {
                        std::lock_guard<std::mutex> lock(this->discoveryMutex);
                        auto now = std::chrono::steady_clock::now();

                        for (const auto& seat : this->discoveredSeats) {
                            auto age = std::chrono::duration_cast<std::chrono::seconds>(now - seat.lastSeen).count();
                            if (age <= 5) {  // Fresh server discovery
                                std::cout << "DEBUG: Server appeared during election: " << seat.name << " at " << seat.ip << std::endl;

                                // Try to connect to this new server
                                if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) continue;

                                struct sockaddr_in new_server_addr = serv_addr;
                                new_server_addr.sin_addr.s_addr = inet_addr(seat.ip.c_str());

                                // Set non-blocking
                                #ifdef POSIX
                                fcntl(this->sock, F_SETFL, O_NONBLOCK);
                                #endif
                                #ifdef WINDOWS
                                u_long mode = 1;
                                ioctlsocket(this->sock, FIONBIO, &mode);
                                #endif

                                int ret = connect(this->sock, (struct sockaddr *)&new_server_addr, sizeof(new_server_addr));

                                fd_set write_fds;
                                FD_ZERO(&write_fds);
                                FD_SET(this->sock, &write_fds);
                                struct timeval timeout;
                                timeout.tv_sec = 3;
                                timeout.tv_usec = 0;

                                ret = select(this->sock + 1, NULL, &write_fds, NULL, &timeout);

                                if (ret > 0) {
                                    // Set back to blocking
                                    #ifdef POSIX
                                    fcntl(this->sock, F_SETFL, fcntl(this->sock, F_GETFL) & ~O_NONBLOCK);
                                    #endif
                                    #ifdef WINDOWS
                                    mode = 0;
                                    ioctlsocket(this->sock, FIONBIO, &mode);
                                    #endif

                                    // Complete handshake
                                    char handshake_buf[1024];
                                    char* handshake_result = bl_recv(this->sock, handshake_buf, 1023, 0);
                                    if (handshake_result) {
                                        send(this->sock, this->seatname.c_str(), this->seatname.length(), 0);
                                        handshake_result = bl_recv(this->sock, handshake_buf, 1023, 0);
                                        if (handshake_result) {
                                            {
                                                std::lock_guard<std::mutex> lock(this->clientmutex);
                                                this->connsocknames.push_back(handshake_buf);
                                            }
                                            this->connected = 1;
                                            this->serverip = seat.ip;
                                            reconnected = true;
                                            std::cout << "DEBUG: Connected to server elected during wait period" << std::endl;
                                            buf2 = (char*)calloc(NETWORK_BUFFER_SIZE, 1);
                                            break;  // Exit election, continue as client
                                        }
                                    }
                                }

                                #ifdef POSIX
                                close(this->sock);
                                #endif
                                #ifdef WINDOWS
                                closesocket(this->sock);
                                #endif
                            }
                        }
                    }

                    if (reconnected) break;
                }

                if (reconnected) {
                    // Successfully connected during election period
                    continue;  // Continue as client
                }

                // Election timeout complete, no server found - promote to server
                std::cout << "DEBUG: Election timeout complete, promoting to server" << std::endl;
                this->server = true;
                this->connected = 0;

                // Create new socket for server
                if ((this->sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
                    printf("\n Socket creation error\n");
                    return;
                }

                return;  // Exit client thread, server will be started in main loop
            }

            // Successfully reconnected - allocate new buffer and continue
            buf2 = (char*)calloc(NETWORK_BUFFER_SIZE, 1);
            continue;
        }
        buf2 = recv_result;

        // Process ALL messages in the buffer (there may be multiple small messages)
        char* process_ptr = buf2;
        char* buf_end = buf2 + this->last_recv_bytes;

        std::cout << "DEBUG: Starting inner loop, received " << this->last_recv_bytes << " bytes" << std::endl;

        while (process_ptr < buf_end) {
            size_t buf_len = strnlen(process_ptr, buf_end - process_ptr);
            if (buf_len == 0) {
                std::cout << "DEBUG: Inner loop exit - no more messages (buf_len=0)" << std::endl;
                break;  // No more complete messages
            }

            std::string str(process_ptr, buf_len);
            std::cout << "DEBUG: Processing message type: " << str << " at offset " << (process_ptr - buf2)
                      << " (process_ptr=" << (void*)process_ptr << " buf2=" << (void*)buf2 << ")" << std::endl;
            if (str == "BIN_SENT") {
                char* ptr = process_ptr + buf_len + 1;
                if (ptr >= buf_end) break;  // Incomplete message

                int msglen;
                try {
                    msglen = std::stoi(ptr);
                    binsmain->messagelengths.push_back(msglen);
                } catch (const std::exception& e) {
                    std::cout << "DEBUG: Invalid message length in BIN_SENT" << std::endl;
                    break;
                }

                ptr += strnlen(ptr, buf_end - ptr) + 1;
                if (ptr >= buf_end) break;

                // Payload starts at ptr and is msglen bytes
                // First field in payload is seatname
                size_t sockname_len = strnlen(ptr, std::min((size_t)(buf_end - ptr), (size_t)msglen));
                binsmain->messagesocknames.push_back(std::string(ptr, sockname_len));

                // Make a copy of the ENTIRE payload (msglen bytes, starting from ptr)
                // Check if we have the full payload in buffer
                int available = buf_end - ptr;
                if (available >= msglen) {
                    // Full payload in buffer
                    char* msg_copy = (char*)malloc(msglen);
                    if (msg_copy) {
                        memcpy(msg_copy, ptr, msglen);
                        binsmain->messages.push_back(msg_copy);
                    }
                    // Advance to next message
                    process_ptr = ptr + msglen;
                    std::cout << "DEBUG: BIN_SENT advanced process_ptr to offset " << (process_ptr - buf2)
                              << ", buf_end at offset " << (buf_end - buf2)
                              << ", bytes left: " << (buf_end - process_ptr) << std::endl;
                } else {
                    // Incomplete payload - shouldn't happen for BIN_SENT but handle it
                    std::cout << "DEBUG: BIN_SENT incomplete payload, expected " << msglen << " got " << available << std::endl;
                    break;
                }

            } else if (str == "TEX_SENT") {
                char* ptr = process_ptr + buf_len + 1;
                if (ptr >= buf_end) {
                    std::cout << "DEBUG: TEX_SENT break - msglen field incomplete" << std::endl;
                    break;
                }

                int msglen;
                size_t msglen_field_len;
                try {
                    msglen_field_len = strnlen(ptr, buf_end - ptr);
                    msglen = std::stoi(ptr);
                    std::cout << "DEBUG: TEX_SENT msglen=" << msglen << " msglen_field_len=" << msglen_field_len << std::endl;
                } catch (const std::exception& e) {
                    std::cout << "DEBUG: Invalid message length in TEX_SENT" << std::endl;
                    break;
                }

                ptr += msglen_field_len + 1;
                if (ptr >= buf_end) {
                    std::cout << "DEBUG: TEX_SENT break - sockname field incomplete" << std::endl;
                    break;
                }

                size_t sockname_len = strnlen(ptr, buf_end - ptr);
                std::string sockname(ptr, sockname_len);
                std::cout << "DEBUG: TEX_SENT sockname='" << sockname << "'" << std::endl;
                ptr += sockname_len + 1;
                if (ptr >= buf_end) {
                    std::cout << "DEBUG: TEX_SENT break - payload start incomplete" << std::endl;
                    break;
                }

                // msglen includes the msglen field itself
                // Calculate actual payload size (subtract the msglen field length)
                int actual_payload_size = msglen - (msglen_field_len + 1);

                if (actual_payload_size > 0 && actual_payload_size < 50*1024*1024) {
                    // Read the payload - it should be in the buffer
                    int already_in_buffer = buf_end - ptr;
                    char* payload_buf = nullptr;

                    std::cout << "DEBUG: TEX_SENT msglen=" << msglen << " actual_payload_size=" << actual_payload_size << " already_in_buffer=" << already_in_buffer << std::endl;

                    if (already_in_buffer >= actual_payload_size) {
                        // Entire payload is in buffer
                        payload_buf = ptr;
                        std::cout << "DEBUG: TEX_SENT entire payload in buffer" << std::endl;
                    } else {
                        // Need to read more data - allocate and read the full payload
                        payload_buf = (char*)malloc(actual_payload_size);
                        if (!payload_buf) break;

                        if (already_in_buffer > 0) {
                            memcpy(payload_buf, ptr, already_in_buffer);
                        }

                        int remaining = actual_payload_size - already_in_buffer;
                        char* recv_ptr = payload_buf + already_in_buffer;
                        while (remaining > 0) {
                            int received = recv(this->sock, recv_ptr, remaining, 0);
                            if (received <= 0) {
                                free(payload_buf);
                                payload_buf = nullptr;
                                break;
                            }
                            recv_ptr += received;
                            remaining -= received;
                        }

                        if (!payload_buf) break;
                    }

                    // Parse payload: binname, position, filesize
                    char* parse_ptr = payload_buf;
                    char* payload_end = payload_buf + actual_payload_size;

                    // Skip binname
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Skip idstr
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Skip position
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Get filesize
                    int filesize = 0;
                    try {
                        filesize = std::stoi(parse_ptr);
                    } catch (...) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Now we know the actual texture size
                    if (filesize == 0) {
                        // No texture data - just store the payload
                        // Calculate actual payload size (msglen includes msglen field itself)
                        int actual_payload_size = msglen - (msglen_field_len + 1);
                        char* payload_copy = (char*)malloc(actual_payload_size);
                        if (payload_copy) {
                            memcpy(payload_copy, payload_buf, actual_payload_size);
                            binsmain->texmessagelengths.push_back(actual_payload_size);
                            binsmain->texmessagesocknames.push_back(sockname);
                            binsmain->texmessages.push_back(payload_copy);
                            std::cout << "DEBUG: TEX_SENT stored empty texture message (payload_size=" << actual_payload_size << ")" << std::endl;
                        }

                        // Advance process_ptr
                        if (payload_buf == ptr) {
                            // Payload was in buffer
                            process_ptr = ptr + actual_payload_size;
                            std::cout << "DEBUG: TEX_SENT advanced process_ptr by " << actual_payload_size << " bytes, " << (buf_end - process_ptr) << " bytes left" << std::endl;
                        } else {
                            // We read beyond buffer
                            free(payload_buf);
                            process_ptr = buf_end;
                            std::cout << "DEBUG: TEX_SENT read beyond buffer, exiting inner loop" << std::endl;
                        }
                    } else {
                        // Has texture data - store the complete payload
                        char* payload_copy = (char*)malloc(actual_payload_size);
                        if (payload_copy) {
                            memcpy(payload_copy, payload_buf, actual_payload_size);
                            binsmain->texmessagelengths.push_back(actual_payload_size);
                            binsmain->texmessagesocknames.push_back(sockname);
                            binsmain->texmessages.push_back(payload_copy);
                            std::cout << "DEBUG: TEX_SENT stored texture message with data (payload_size=" << actual_payload_size << " filesize=" << filesize << ")" << std::endl;
                        }

                        // Advance process_ptr
                        if (payload_buf == ptr) {
                            // Payload was in buffer
                            process_ptr = ptr + actual_payload_size;
                            std::cout << "DEBUG: TEX_SENT advanced process_ptr by " << actual_payload_size << " bytes, " << (buf_end - process_ptr) << " bytes left" << std::endl;
                        } else {
                            // We read beyond buffer
                            free(payload_buf);
                            process_ptr = buf_end;
                            std::cout << "DEBUG: TEX_SENT read beyond buffer, exiting inner loop" << std::endl;
                        }
                    }
                } else {
                    // Invalid msglen
                    break;
                }

            } else if (str == "FILE_SENT") {
                char* ptr = process_ptr + buf_len + 1;
                if (ptr >= buf_end) {
                    std::cout << "DEBUG: FILE_SENT break - msglen field incomplete" << std::endl;
                    break;
                }

                int msglen;
                size_t msglen_field_len;
                try {
                    msglen_field_len = strnlen(ptr, buf_end - ptr);
                    msglen = std::stoi(ptr);
                    std::cout << "DEBUG: FILE_SENT msglen=" << msglen << " msglen_field_len=" << msglen_field_len << std::endl;
                } catch (const std::exception& e) {
                    std::cout << "DEBUG: Invalid message length in FILE_SENT" << std::endl;
                    break;
                }

                ptr += msglen_field_len + 1;
                if (ptr >= buf_end) {
                    std::cout << "DEBUG: FILE_SENT break - sockname field incomplete" << std::endl;
                    break;
                }

                size_t sockname_len = strnlen(ptr, buf_end - ptr);
                std::string sockname(ptr, sockname_len);
                std::cout << "DEBUG: FILE_SENT sockname='" << sockname << "'" << std::endl;
                ptr += sockname_len + 1;
                if (ptr >= buf_end) {
                    std::cout << "DEBUG: FILE_SENT break - payload start incomplete" << std::endl;
                    break;
                }

                // msglen includes the msglen field itself
                // Calculate actual payload size (subtract the msglen field length)
                int actual_payload_size = msglen - (msglen_field_len + 1);

                if (actual_payload_size > 0 && actual_payload_size < 50*1024*1024) {
                    // Read the payload - it should be in the buffer
                    int already_in_buffer = buf_end - ptr;
                    char* payload_buf = nullptr;

                    std::cout << "DEBUG: FILE_SENT msglen=" << msglen << " actual_payload_size=" << actual_payload_size << " already_in_buffer=" << already_in_buffer << std::endl;

                    if (already_in_buffer >= actual_payload_size) {
                        // Entire payload is in buffer
                        payload_buf = ptr;
                        std::cout << "DEBUG: FILE_SENT entire payload in buffer" << std::endl;
                    } else {
                        // Need to read more data - allocate and read the full payload
                        payload_buf = (char*)malloc(actual_payload_size);
                        if (!payload_buf) break;

                        if (already_in_buffer > 0) {
                            memcpy(payload_buf, ptr, already_in_buffer);
                        }

                        int remaining = actual_payload_size - already_in_buffer;
                        char* recv_ptr = payload_buf + already_in_buffer;
                        while (remaining > 0) {
                            int received = recv(this->sock, recv_ptr, remaining, 0);
                            if (received <= 0) {
                                free(payload_buf);
                                payload_buf = nullptr;
                                break;
                            }
                            recv_ptr += received;
                            remaining -= received;
                        }

                        if (!payload_buf) break;
                    }

                    // Parse payload: binname, position, suffix, filesize
                    char* parse_ptr = payload_buf;
                    char* payload_end = payload_buf + actual_payload_size;

                    // Skip binname
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Skip idstr
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Skip position
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Skip suffix (this is the extra field compared to TEX_SENT!)
                    parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1;
                    if (parse_ptr >= payload_end) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Get filesize
                    int filesize = 0;
                    try {
                        filesize = std::stoi(parse_ptr);
                    } catch (...) {
                        if (payload_buf != ptr) free(payload_buf);
                        break;
                    }

                    // Now we know the actual file size
                    if (filesize == 0) {
                        // No file data - just store the payload
                        int actual_payload_size = msglen - (msglen_field_len + 1);
                        char* payload_copy = (char*)malloc(actual_payload_size);
                        if (payload_copy) {
                            memcpy(payload_copy, payload_buf, actual_payload_size);
                            binsmain->filemessagelengths.push_back(actual_payload_size);
                            binsmain->filemessagesocknames.push_back(sockname);
                            binsmain->filemessages.push_back(payload_copy);
                            std::cout << "DEBUG: FILE_SENT stored empty file message (payload_size=" << actual_payload_size << ")" << std::endl;
                        }

                        // Advance process_ptr
                        if (payload_buf == ptr) {
                            // Payload was in buffer
                            process_ptr = ptr + actual_payload_size;
                            std::cout << "DEBUG: FILE_SENT advanced process_ptr by " << actual_payload_size << " bytes, " << (buf_end - process_ptr) << " bytes left" << std::endl;
                        } else {
                            // We read beyond buffer
                            free(payload_buf);
                            process_ptr = buf_end;
                            std::cout << "DEBUG: FILE_SENT read beyond buffer, exiting inner loop" << std::endl;
                        }
                    } else {
                        // Has file data - store the complete payload
                        char* payload_copy = (char*)malloc(actual_payload_size);
                        if (payload_copy) {
                            memcpy(payload_copy, payload_buf, actual_payload_size);
                            binsmain->filemessagelengths.push_back(actual_payload_size);
                            binsmain->filemessagesocknames.push_back(sockname);
                            binsmain->filemessages.push_back(payload_copy);
                            std::cout << "DEBUG: FILE_SENT stored file message with data (payload_size=" << actual_payload_size << " filesize=" << filesize << ")" << std::endl;
                        }

                        // Advance process_ptr
                        if (payload_buf == ptr) {
                            // Payload was in buffer
                            process_ptr = ptr + actual_payload_size;
                            std::cout << "DEBUG: FILE_SENT advanced process_ptr by " << actual_payload_size << " bytes, " << (buf_end - process_ptr) << " bytes left" << std::endl;
                        } else {
                            // We read beyond buffer
                            free(payload_buf);
                            process_ptr = buf_end;
                            std::cout << "DEBUG: FILE_SENT read beyond buffer, exiting inner loop" << std::endl;
                        }
                    }
                } else {
                    // Invalid msglen
                    break;
                }

            } else if (str == "NEW_SIBLING") {
                char* ptr = process_ptr + buf_len + 1;
                if (ptr < buf_end) {
                    size_t name_len = strnlen(ptr, buf_end - ptr);
                    std::string sibling_name(ptr, name_len);
                    std::lock_guard<std::mutex> lock(this->clientmutex);
                    this->connsocknames.push_back(sibling_name);
                    process_ptr = ptr + name_len + 1;
                } else {
                    break;
                }

            } else if (str == "SERVER_QUITS") {
                // disconnect
                std::lock_guard<std::mutex> lock(this->clientmutex);
                this->connected = 0;
                free(buf2);
                return;

            } else if (str == "CHANGE_NAME") {
                char* ptr = process_ptr + buf_len + 1;
                if (ptr < buf_end) {
                    size_t name_len = strnlen(ptr, buf_end - ptr);
                    std::string new_name(ptr, name_len);
                    std::lock_guard<std::mutex> lock(this->clientmutex);

                    int pos = std::find(this->connsockets.begin(), this->connsockets.end(), this->sock) - this->connsockets.begin();
                    if (pos >= 0 && pos < static_cast<int>(this->connsocknames.size())) {
                        this->connsocknames[pos] = new_name;
                    }
                    process_ptr = ptr + name_len + 1;
                } else {
                    break;
                }
            } else {
                // Unknown message type, skip to end
                break;
            }
        }  // End inner while loop for processing messages from buffer
    }  // End outer while loop for receiving
}

void Program::socket_server_receive(SOCKET sock) {
    // wait for messages
    char *buf = (char *) calloc(NETWORK_BUFFER_SIZE, 1);  // Use calloc for zero-initialization
    if (buf == nullptr) {
        printf("\n Memory allocation error \n");
        return;
    }

    while (1) {
        char* recv_result = bl_recv(sock, buf, NETWORK_RECV_SIZE, 0);  // Leave space for null terminator

        if (!this->server) {
            free(buf);
            return;
        }

        // Check for disconnection
        if (recv_result == nullptr) {
            std::cout << "DEBUG: Client disconnected from socket " << sock << std::endl;

            // Use proper synchronization for socket management
            std::lock_guard<std::mutex> lock(this->clientmutex);
            
            // Find and remove this socket from connsockets and connsocknames
            auto it = std::find(this->connsockets.begin(), this->connsockets.end(), sock);
            std::string disconnected_client_name;

            if (it != this->connsockets.end()) {
                int pos = it - this->connsockets.begin();
                if (pos >= 0 && pos < static_cast<int>(this->connsocknames.size())) {
                    disconnected_client_name = this->connsocknames[pos];
                    std::cout << "DEBUG: Removing client '" << disconnected_client_name << "' from position " << pos << std::endl;
                }

                // Remove from both vectors
                this->connsockets.erase(it);
                if (pos >= 0 && pos < static_cast<int>(this->connsocknames.size())) {
                    this->connsocknames.erase(this->connsocknames.begin() + pos);
                }

                // Remove from connmap
                for (auto map_it = this->connmap.begin(); map_it != this->connmap.end(); ++map_it) {
                    if (map_it->second == sock) {
                        this->connmap.erase(map_it);
                        break;
                    }
                }
            }

            // Clean up subscriptions involving this client
            if (!disconnected_client_name.empty()) {
                std::lock_guard<std::mutex> sub_lock(this->subscriptionMutex);

                // Remove this client from all subscription lists (as subscriber)
                for (auto& [key, subscribers] : this->subscriptionMap) {
                    subscribers.erase(disconnected_client_name);
                }

                // Remove all subscriptions where this client was the owner
                for (auto it = this->subscriptionMap.begin(); it != this->subscriptionMap.end(); ) {
                    if (it->first.first == disconnected_client_name) {
                        std::cout << "DEBUG: Removing subscriptions for disconnected owner: " << disconnected_client_name << "/" << it->first.second << std::endl;
                        it = this->subscriptionMap.erase(it);
                    } else {
                        ++it;
                    }
                }

                // Remove this client from all bins' sendtonames lists
                {
                    std::lock_guard<std::recursive_mutex> bins_lock(binsmain->binsmutex);
                    for (auto bin : binsmain->bins) {
                        auto sendto_it = std::find(bin->sendtonames.begin(), bin->sendtonames.end(), disconnected_client_name);
                        if (sendto_it != bin->sendtonames.end()) {
                            std::cout << "DEBUG: Removing '" << disconnected_client_name << "' from bin '" << bin->name << "' sendtonames" << std::endl;
                            bin->sendtonames.erase(sendto_it);

                            // Count valid recipients (excluding ourselves)
                            int valid_recipients = 0;
                            for (const auto& recipient : bin->sendtonames) {
                                if (recipient != mainprogram->seatname) {
                                    valid_recipients++;
                                }
                            }

                            // If no valid recipients left, set shared to false
                            if (valid_recipients == 0) {
                                std::cout << "DEBUG: Bin '" << bin->name << "' has no more valid recipients, setting shared=false" << std::endl;
                                bin->shared = false;
                            }
                        }
                    }
                }
            }

            // Close the socket
#ifdef POSIX
            close(sock);
#endif
#ifdef WINDOWS
            closesocket(sock);
#endif
            free(buf);
            return;
        }

        // Process ALL messages in the buffer
        char* process_ptr = buf;
        char* buf_end = buf + this->last_recv_bytes;

        while (process_ptr < buf_end) {
            size_t buf_len = strnlen(process_ptr, buf_end - process_ptr);
            if (buf_len == 0) break;

            std::string str(process_ptr, buf_len);
            if (str == "BIN_SENT") {
                char* msg_start = process_ptr;
                char* ptr = process_ptr + buf_len + 1;
                if (ptr >= buf_end) break;

                // Get message length field
                size_t msglen_field_len = strnlen(ptr, buf_end - ptr);
                int msglen;
                try {
                    msglen = std::stoi(ptr);
                    binsmain->messagelengths.push_back(msglen);
                } catch (const std::exception& e) {
                    std::cout << "DEBUG: Invalid message length in server BIN_SENT" << std::endl;
                    break;
                }
                ptr += msglen_field_len + 1;
                if (ptr >= buf_end) break;

                // Payload starts at ptr and is msglen bytes
                // First field in payload is seatname
                size_t sockname_len = strnlen(ptr, std::min((size_t)(buf_end - ptr), (size_t)msglen));
                binsmain->messagesocknames.push_back(std::string(ptr, sockname_len));

                // Make a copy of the ENTIRE payload (msglen bytes, starting from ptr)
                // Check if we have the full payload in buffer
                int available = buf_end - ptr;
                if (available >= msglen) {
                    // Full payload in buffer
                    char* msg_copy = (char*)malloc(msglen);
                    if (msg_copy) {
                        memcpy(msg_copy, ptr, msglen);
                        binsmain->messages.push_back(msg_copy);
                    }

                    // Create raw copy for forwarding
                    size_t total_msg_size = ptr - msg_start + msglen;
                    char* raw_copy = (char*)malloc(total_msg_size);
                    if (raw_copy) {
                        memcpy(raw_copy, msg_start, total_msg_size);
                        binsmain->rawmessages.push_back(raw_copy);
                    }

                    // Advance to next message
                    process_ptr = ptr + msglen;
                    std::cout << "DEBUG: Server BIN_SENT advanced process_ptr to offset " << (process_ptr - buf)
                              << ", buf_end at offset " << (buf_end - buf)
                              << ", bytes left: " << (buf_end - process_ptr) << std::endl;
                } else {
                    // Incomplete payload - shouldn't happen for BIN_SENT but handle it
                    std::cout << "DEBUG: Server BIN_SENT incomplete payload, expected " << msglen << " got " << available << std::endl;
                    break;
                }
        }
        else if (str == "TEX_SENT") {
            char* msg_start = process_ptr;
            char* ptr = process_ptr + buf_len + 1;
            if (ptr >= buf_end) {
                std::cout << "DEBUG: TEX_SENT break - msglen field incomplete" << std::endl;
                break;
            }

            int msglen;
            size_t msglen_field_len;
            try {
                msglen_field_len = strnlen(ptr, buf_end - ptr);
                msglen = std::stoi(ptr);
                std::cout << "DEBUG: TEX_SENT msglen=" << msglen << " msglen_field_len=" << msglen_field_len << std::endl;
            } catch (const std::exception& e) {
                std::cout << "DEBUG: Invalid message length in TEX_SENT" << std::endl;
                break;
            }
            ptr += msglen_field_len + 1;
            if (ptr >= buf_end) {
                std::cout << "DEBUG: TEX_SENT break - sockname field incomplete" << std::endl;
                break;
            }

            size_t sockname_len = strnlen(ptr, buf_end - ptr);
            std::string sockname(ptr, sockname_len);
            std::cout << "DEBUG: TEX_SENT sockname='" << sockname << "'" << std::endl;
            ptr += sockname_len + 1;
            if (ptr >= buf_end) {
                std::cout << "DEBUG: TEX_SENT break - payload start incomplete" << std::endl;
                break;
            }

            // msglen includes the msglen field itself
            // Calculate actual payload size (subtract the msglen field length)
            int actual_payload_size = msglen - (msglen_field_len + 1);

            if (actual_payload_size > 0 && actual_payload_size < 50*1024*1024) {
                int already_in_buffer = buf_end - ptr;
                char* payload_buf = nullptr;

                std::cout << "DEBUG: TEX_SENT msglen=" << msglen << " actual_payload_size=" << actual_payload_size << " already_in_buffer=" << already_in_buffer << std::endl;

                if (already_in_buffer >= actual_payload_size) {
                    payload_buf = ptr;
                    std::cout << "DEBUG: TEX_SENT entire payload in buffer" << std::endl;
                } else {
                    std::cout << "DEBUG: TEX_SENT need to read " << (actual_payload_size - already_in_buffer) << " more bytes from socket" << std::endl;
                    payload_buf = (char*)malloc(actual_payload_size);
                    if (!payload_buf) {
                        std::cout << "DEBUG: TEX_SENT malloc failed for " << actual_payload_size << " bytes" << std::endl;
                        break;
                    }

                    if (already_in_buffer > 0) {
                        memcpy(payload_buf, ptr, already_in_buffer);
                    }

                    int remaining = actual_payload_size - already_in_buffer;
                    char* recv_ptr = payload_buf + already_in_buffer;
                    while (remaining > 0) {
                        int received = recv(sock, recv_ptr, remaining, 0);
                        std::cout << "DEBUG: TEX_SENT recv returned " << received << " (remaining=" << remaining << ")" << std::endl;
                        if (received < 0) {
#ifdef WINDOWS
                            int err = WSAGetLastError();
                            if (err == WSAEWOULDBLOCK) {
                                std::cout << "DEBUG: TEX_SENT socket would block, retrying..." << std::endl;
                                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                continue;
                            }
#else
                            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                                std::cout << "DEBUG: TEX_SENT socket would block, retrying..." << std::endl;
                                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                continue;
                            }
#endif
                            std::cout << "DEBUG: TEX_SENT recv failed (received=" << received << ")" << std::endl;
                            free(payload_buf);
                            payload_buf = nullptr;
                            break;
                        } else if (received == 0) {
                            std::cout << "DEBUG: TEX_SENT connection closed (received=0)" << std::endl;
                            free(payload_buf);
                            payload_buf = nullptr;
                            break;
                        }
                        recv_ptr += received;
                        remaining -= received;
                    }

                    if (!payload_buf) {
                        std::cout << "DEBUG: TEX_SENT breaking due to recv failure" << std::endl;
                        break;
                    }
                    std::cout << "DEBUG: TEX_SENT successfully read complete payload from socket" << std::endl;
                }

                // Parse payload to get filesize
                char* parse_ptr = payload_buf;
                char* payload_end = payload_buf + actual_payload_size;

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip binname
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip idstr
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip position
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                int filesize = 0;
                try {
                    filesize = std::stoi(parse_ptr);
                } catch (...) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                // Store the message
                char* payload_copy = (char*)malloc(actual_payload_size);
                if (payload_copy) {
                    memcpy(payload_copy, payload_buf, actual_payload_size);
                    binsmain->texmessagelengths.push_back(actual_payload_size);
                    binsmain->texmessagesocknames.push_back(sockname);
                    binsmain->texmessages.push_back(payload_copy);
                    std::cout << "DEBUG: TEX_SENT stored texture message (payload_size=" << actual_payload_size << " filesize=" << filesize << ")" << std::endl;
                }

                // Create raw message for forwarding
                size_t header_size = ptr - msg_start;
                size_t total_msg_size = header_size + actual_payload_size;
                char* raw_copy = (char*)malloc(total_msg_size);
                if (raw_copy) {
                    memcpy(raw_copy, msg_start, header_size);
                    memcpy(raw_copy + header_size, payload_buf, actual_payload_size);
                    binsmain->rawtexmessages.push_back(raw_copy);
                    binsmain->rawtexmessagelengths.push_back(total_msg_size);
                }

                // Advance process_ptr
                if (payload_buf == ptr) {
                    process_ptr = ptr + actual_payload_size;
                    std::cout << "DEBUG: TEX_SENT advanced process_ptr by " << actual_payload_size << " bytes, " << (buf_end - process_ptr) << " bytes left" << std::endl;
                } else {
                    free(payload_buf);
                    process_ptr = buf_end;
                    std::cout << "DEBUG: TEX_SENT read beyond buffer, exiting inner loop" << std::endl;
                }
            } else {
                break;
            }
        }
        else if (str == "FILE_SENT") {
            char* msg_start = process_ptr;
            char* ptr = process_ptr + buf_len + 1;
            if (ptr >= buf_end) {
                std::cout << "DEBUG: FILE_SENT break - msglen field incomplete" << std::endl;
                break;
            }

            int msglen;
            size_t msglen_field_len;
            try {
                msglen_field_len = strnlen(ptr, buf_end - ptr);
                msglen = std::stoi(ptr);
                std::cout << "DEBUG: FILE_SENT msglen=" << msglen << " msglen_field_len=" << msglen_field_len << std::endl;
            } catch (const std::exception& e) {
                std::cout << "DEBUG: Invalid message length in FILE_SENT" << std::endl;
                break;
            }
            ptr += msglen_field_len + 1;
            if (ptr >= buf_end) {
                std::cout << "DEBUG: FILE_SENT break - sockname field incomplete" << std::endl;
                break;
            }

            size_t sockname_len = strnlen(ptr, buf_end - ptr);
            std::string sockname(ptr, sockname_len);
            std::cout << "DEBUG: FILE_SENT sockname='" << sockname << "'" << std::endl;
            ptr += sockname_len + 1;
            if (ptr >= buf_end) {
                std::cout << "DEBUG: FILE_SENT break - payload start incomplete" << std::endl;
                break;
            }

            // msglen includes the msglen field itself
            // Calculate actual payload size (subtract the msglen field length)
            int actual_payload_size = msglen - (msglen_field_len + 1);

            if (actual_payload_size > 0 && actual_payload_size < 50*1024*1024) {
                int already_in_buffer = buf_end - ptr;
                char* payload_buf = nullptr;

                std::cout << "DEBUG: FILE_SENT msglen=" << msglen << " actual_payload_size=" << actual_payload_size << " already_in_buffer=" << already_in_buffer << std::endl;

                if (already_in_buffer >= actual_payload_size) {
                    payload_buf = ptr;
                    std::cout << "DEBUG: FILE_SENT entire payload in buffer" << std::endl;
                } else {
                    std::cout << "DEBUG: FILE_SENT need to read " << (actual_payload_size - already_in_buffer) << " more bytes from socket" << std::endl;
                    payload_buf = (char*)malloc(actual_payload_size);
                    if (!payload_buf) {
                        std::cout << "DEBUG: FILE_SENT malloc failed for " << actual_payload_size << " bytes" << std::endl;
                        break;
                    }

                    if (already_in_buffer > 0) {
                        memcpy(payload_buf, ptr, already_in_buffer);
                    }

                    int remaining = actual_payload_size - already_in_buffer;
                    char* recv_ptr = payload_buf + already_in_buffer;
                    while (remaining > 0) {
                        int received = recv(sock, recv_ptr, remaining, 0);
                        std::cout << "DEBUG: FILE_SENT recv returned " << received << " (remaining=" << remaining << ")" << std::endl;
                        if (received < 0) {
#ifdef WINDOWS
                            int err = WSAGetLastError();
                            if (err == WSAEWOULDBLOCK) {
                                std::cout << "DEBUG: FILE_SENT socket would block, retrying..." << std::endl;
                                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                continue;
                            }
#else
                            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                                std::cout << "DEBUG: FILE_SENT socket would block, retrying..." << std::endl;
                                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                continue;
                            }
#endif
                            std::cout << "DEBUG: FILE_SENT recv failed (received=" << received << ")" << std::endl;
                            free(payload_buf);
                            payload_buf = nullptr;
                            break;
                        } else if (received == 0) {
                            std::cout << "DEBUG: FILE_SENT connection closed (received=0)" << std::endl;
                            free(payload_buf);
                            payload_buf = nullptr;
                            break;
                        }
                        recv_ptr += received;
                        remaining -= received;
                    }

                    if (!payload_buf) {
                        std::cout << "DEBUG: FILE_SENT breaking due to recv failure" << std::endl;
                        break;
                    }
                    std::cout << "DEBUG: FILE_SENT successfully read complete payload from socket" << std::endl;
                }

                // Parse payload to get filesize
                char* parse_ptr = payload_buf;
                char* payload_end = payload_buf + actual_payload_size;

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip binname
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip idstr
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip position
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                parse_ptr += strnlen(parse_ptr, payload_end - parse_ptr) + 1; // Skip suffix (extra field!)
                if (parse_ptr >= payload_end) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                int filesize = 0;
                try {
                    filesize = std::stoi(parse_ptr);
                } catch (...) {
                    if (payload_buf != ptr) free(payload_buf);
                    break;
                }

                // Store the message
                char* payload_copy = (char*)malloc(actual_payload_size);
                if (payload_copy) {
                    memcpy(payload_copy, payload_buf, actual_payload_size);
                    binsmain->filemessagelengths.push_back(actual_payload_size);
                    binsmain->filemessagesocknames.push_back(sockname);
                    binsmain->filemessages.push_back(payload_copy);
                    std::cout << "DEBUG: FILE_SENT stored file message (payload_size=" << actual_payload_size << " filesize=" << filesize << ")" << std::endl;
                }

                // Create raw message for forwarding
                size_t header_size = ptr - msg_start;
                size_t total_msg_size = header_size + actual_payload_size;
                char* raw_copy = (char*)malloc(total_msg_size);
                if (raw_copy) {
                    memcpy(raw_copy, msg_start, header_size);
                    memcpy(raw_copy + header_size, payload_buf, actual_payload_size);
                    binsmain->rawfilemessages.push_back(raw_copy);
                    binsmain->rawfilemessagelengths.push_back(total_msg_size);
                }

                // Advance process_ptr
                if (payload_buf == ptr) {
                    process_ptr = ptr + actual_payload_size;
                    std::cout << "DEBUG: FILE_SENT advanced process_ptr by " << actual_payload_size << " bytes, " << (buf_end - process_ptr) << " bytes left" << std::endl;
                } else {
                    free(payload_buf);
                    process_ptr = buf_end;
                    std::cout << "DEBUG: FILE_SENT read beyond buffer, exiting inner loop" << std::endl;
                }
            } else {
                break;
            }
        }
        else if (str == "CHANGE_NAME") {
            char* ptr = process_ptr + buf_len + 1;
            if (ptr >= buf_end) break;

            int pos = std::find(this->connsockets.begin(), this->connsockets.end(), sock) - this->connsockets.begin();
            if (pos < this->connsocknames.size()) {
                size_t name_len = strnlen(ptr, buf_end - ptr);
                this->connsocknames[pos] = std::string(ptr, name_len);
                process_ptr = ptr + name_len + 1;
            } else {
                break;
            }
        }
        else if (str == "SUBSCRIBE") {
            // Handle subscription request: SUBSCRIBE\0{owner_seatname}\0{bin_name}\0{subscriber_name}\0
            char* ptr = process_ptr + buf_len + 1;
            if (ptr >= buf_end) break;

            // Parse owner_seatname
            size_t owner_len = strnlen(ptr, buf_end - ptr);
            if (ptr + owner_len + 1 >= buf_end) break;
            std::string owner_seatname(ptr, owner_len);
            ptr += owner_len + 1;

            // Parse bin_name
            size_t bin_len = strnlen(ptr, buf_end - ptr);
            if (ptr + bin_len + 1 >= buf_end) break;
            std::string idstr(ptr, bin_len);
            ptr += bin_len + 1;

            // Parse subscriber_name
            size_t sub_len = strnlen(ptr, buf_end - ptr);
            std::string subscriber_name(ptr, sub_len);
            ptr += sub_len + 1;

            // Register subscription
            {
                std::lock_guard<std::mutex> lock(this->subscriptionMutex);
                auto key = std::make_pair(owner_seatname, idstr);
                this->subscriptionMap[key].insert(subscriber_name);
                std::cout << "DEBUG: Registered subscription: " << owner_seatname << "/" << idstr << " -> " << subscriber_name << std::endl;
            }

            process_ptr = ptr;
        } else {
            // Unknown message
            break;
        }
        }  // End inner while loop processing messages from buffer
    }  // End outer while loop

    free(buf);
}

#endif  // legacy network code

//*************

// NETWORK / BIN SHARING PROTOCOL

// Every message is   TYPE \0 LENGTH \0 PAYLOAD   with LENGTH the decimal byte count of PAYLOAD.
//  BIN_SENT    seat\0 sharename\0 id\0 texcount\0 filecount\0 (name\0 path\0) x 144
//  TEX_SENT    seat\0 sharename\0 id\0 pos\0 size\0 <size bytes jpeg>
//  FILE_SENT   seat\0 sharename\0 id\0 pos\0 suffix\0 size\0 <size bytes .layer/.deck/.mix>
//  SUBSCRIBE   owner\0 id\0 subscriber\0                 (client -> server)
//  CHANGE_NAME newname\0                                 (client -> server)
//  RENAMED     oldname\0 newname\0                       (server -> clients)
//  NEW_SIBLING name\0 / DEL_SIBLING name\0               (server -> clients)
//  SERVER_QUITS                                          (server -> clients)
// The handshake before the framing starts consists of NUL terminated strings:
//  server -> client: connection count, client -> server: seatname, client -> server: handshake password,
//  server -> client: server seatname, server -> client: the seatname the client got (the server closes on a wrong password)

//*************

static const SOCKET NET_BADSOCK = (SOCKET)-1;

static void net_sleep_ms(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

static void net_set_blocking(SOCKET s, bool blocking) {
#ifdef WINDOWS
    u_long mode = blocking ? 0 : 1;
    ioctlsocket(s, FIONBIO, &mode);
#endif
#ifdef POSIX
    int fl = fcntl(s, F_GETFL);
    fcntl(s, F_SETFL, blocking ? (fl & ~O_NONBLOCK) : (fl | O_NONBLOCK));
#endif
}

static void net_shutdown_only(SOCKET s) {
#ifdef WINDOWS
    shutdown(s, SD_BOTH);
#endif
#ifdef POSIX
    shutdown(s, SHUT_RDWR);
#endif
}

static std::string net_clean_name(const std::string &in) {
    // seat names end up in maps and menus: no control characters, limited length
    std::string out;
    for (unsigned char c : in) {
        if (c < 32 || c == 127) continue;
        out.push_back((char)c);
        if (out.size() >= 64) break;
    }
    return out;
}

static void net_rename_in_bins(const std::string &o, const std::string &n) {
    std::lock_guard<std::recursive_mutex> lock(binsmain->binsmutex);
    for (Bin *bin : binsmain->bins) {
        if (bin->owner == o) bin->owner = n;
        for (auto &s : bin->sendtonames) {
            if (s == o) s = n;
        }
    }
}

std::string Program::net_frame(const std::string &type, const std::string &payload) {
    std::string f;
    f.reserve(type.size() + payload.size() + 24);
    f.append(type);
    f.push_back('\0');
    f.append(std::to_string(payload.size()));
    f.push_back('\0');
    f.append(payload);
    return f;
}

int Program::bl_send(SOCKET sock, const char *buf, size_t sz, int flags) {
    // sends everything (the socket is blocking), returns the number of bytes sent
    if (!buf || sz == 0) return 0;
    size_t totalSent = 0;
    while (totalSent < sz) {
        size_t chunk = std::min<size_t>(sz - totalSent, 1 << 20);
#ifdef POSIX
        ssize_t n = send(sock, buf + totalSent, chunk, flags | MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
#endif
#ifdef WINDOWS
        int n = send(sock, buf + totalSent, (int)chunk, flags);
        if (n < 0 && WSAGetLastError() == WSAEINTR) continue;
#endif
        if (n <= 0) {
            std::cout << "DEBUG: bl_send error after sending " << totalSent << " of " << sz << " bytes" << std::endl;
            return (int)totalSent;
        }
        totalSent += (size_t)n;
    }
    return (int)totalSent;
}

int Program::net_recv_some(SOCKET sock, char *buf, size_t sz) {
    // blocking receive of whatever is available, retried on interruption; <= 0 means disconnected
    while (1) {
#ifdef WINDOWS
        int n = recv(sock, buf, (int)sz, 0);
        if (n < 0 && WSAGetLastError() == WSAEINTR) continue;
#endif
#ifdef POSIX
        ssize_t n = recv(sock, buf, sz, 0);
        if (n < 0 && errno == EINTR) continue;
#endif
        return (int)n;
    }
}

bool Program::net_recv_cstring(SOCKET sock, std::string &out, size_t maxlen) {
    // handshake strings are read byte by byte so that nothing beyond them is consumed
    out.clear();
    char c;
    while (out.size() <= maxlen) {
        int n = this->net_recv_some(sock, &c, 1);
        if (n <= 0) return false;
        if (c == '\0') return true;
        out.push_back(c);
    }
    return false;
}

void Program::net_set_timeouts(SOCKET sock, int recvms, int sendms) {
#ifdef WINDOWS
    DWORD r = (DWORD)recvms, s = (DWORD)sendms;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&r, sizeof(r));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&s, sizeof(s));
#endif
#ifdef POSIX
    struct timeval r, s;
    r.tv_sec = recvms / 1000;
    r.tv_usec = (recvms % 1000) * 1000;
    s.tv_sec = sendms / 1000;
    s.tv_usec = (sendms % 1000) * 1000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &r, sizeof(r));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &s, sizeof(s));
#endif
}

void Program::net_close_socket(SOCKET sock) {
    if (sock == NET_BADSOCK) return;
#ifdef WINDOWS
    ::shutdown(sock, SD_BOTH);  // Program has a member called shutdown
    closesocket(sock);
#endif
#ifdef POSIX
    ::shutdown(sock, SHUT_RDWR);
    close(sock);
#endif
}

void Program::net_send_async(SOCKET sock, std::string frame) {
    // all sending after the handshake goes through one sender thread: frames of different threads can't interleave
    // on a socket and a slow peer never blocks the main thread
    if (sock == NET_BADSOCK || frame.empty()) return;
    std::lock_guard<std::mutex> lock(this->netsendmutex);
    this->netsendq.emplace_back(sock, std::move(frame));
    if (!this->netsendstarted) {
        this->netsendstarted = true;
        std::thread([this]() {
            while (1) {
                std::pair<SOCKET, std::string> item;
                {
                    std::unique_lock<std::mutex> lk(this->netsendmutex);
                    this->netsendcv.wait(lk, [this] { return !this->netsendq.empty(); });
                    item = std::move(this->netsendq.front());
                    this->netsendq.pop_front();
                }
                this->bl_send(item.first, item.second.data(), item.second.size(), 0);
            }
        }).detach();
    }
    this->netsendcv.notify_one();
}

std::vector<SOCKET> Program::net_sockets_for(const std::vector<std::string> &names) {
    std::vector<SOCKET> socks;
    std::lock_guard<std::mutex> lock(this->clientmutex);
    for (auto &name : names) {
        auto it = this->connmap.find(name);
        if (it != this->connmap.end()) socks.push_back(it->second);
    }
    return socks;
}

std::string Program::net_peer_name(SOCKET sock) {
    std::lock_guard<std::mutex> lock(this->clientmutex);
    for (auto &kv : this->connmap) {
        if (kv.second == sock) return kv.first;
    }
    return "";
}

void Program::net_broadcast(const std::string &frame, SOCKET except) {
    std::vector<SOCKET> socks;
    {
        std::lock_guard<std::mutex> lock(this->clientmutex);
        for (auto &kv : this->connmap) {
            if (kv.second != except) socks.push_back(kv.second);
        }
    }
    for (SOCKET s : socks) this->net_send_async(s, frame);
}

void Program::net_forget_peer(const std::string &name) {
    // a seat is gone: stop sharing bins with it
    std::lock_guard<std::recursive_mutex> lock(binsmain->binsmutex);
    for (Bin *bin : binsmain->bins) {
        auto it = std::find(bin->sendtonames.begin(), bin->sendtonames.end(), name);
        if (it == bin->sendtonames.end()) continue;
        bin->sendtonames.erase(it);
        int valid = 0;
        for (auto &r : bin->sendtonames) {
            if (r != this->seatname) valid++;
        }
        if (valid == 0) {
            bin->shared = false;
            bin->prevnames.clear();
            bin->prevpaths.clear();
            bin->prevtexes.clear();
            bin->prevfiles.clear();
            bin->pending_textures = 0;
            bin->pending_files = 0;
        }
    }
}

void Program::net_rename_peer(SOCKET sock, const std::string &oldname, const std::string &newname) {
    {
        std::lock_guard<std::mutex> lock(this->clientmutex);
        if (this->connmap.count(newname) || newname == this->seatname) return;  // name taken
        auto it = this->connmap.find(oldname);
        if (it == this->connmap.end() || it->second != sock) return;
        this->connmap.erase(it);
        this->connmap[newname] = sock;
        for (auto &n : this->connsocknames) {
            if (n == oldname) n = newname;
        }
    }
    {
        std::lock_guard<std::mutex> lock(this->subscriptionMutex);
        std::map<std::pair<std::string, std::string>, std::unordered_set<std::string>> renamed;
        for (auto &kv : this->subscriptionMap) {
            std::pair<std::string, std::string> key = kv.first;
            if (key.first == oldname) key.first = newname;
            std::unordered_set<std::string> subs;
            for (auto &s : kv.second) subs.insert(s == oldname ? newname : s);
            renamed[key] = subs;
        }
        this->subscriptionMap = renamed;
    }
    net_rename_in_bins(oldname, newname);
    // everybody including the renamed seat itself (it must know its name on the network)
    this->net_broadcast(Program::net_frame("RENAMED", oldname + '\0' + newname + '\0'));
}

void Program::net_dispatch(const std::string &type, std::string &&payload, bool asServer, SOCKET sock,
                           const std::string &peername, int &result) {
    size_t pos = 0;
    auto field = [&](std::string &out) -> bool {
        if (pos >= payload.size()) return false;
        size_t e = payload.find('\0', pos);
        if (e == std::string::npos) return false;
        out.assign(payload, pos, e - pos);
        pos = e + 1;
        return true;
    };

    if (type == "BIN_SENT" || type == "TEX_SENT" || type == "FILE_SENT") {
        if (asServer) {
            // the owner field must be the seat this connection belongs to
            if (peername.empty() || payload.size() <= peername.size() ||
                payload.compare(0, peername.size(), peername) != 0 || payload[peername.size()] != '\0') {
                std::cout << "DEBUG: dropping " << type << " with wrong owner field from '" << peername << "'" << std::endl;
                return;
            }
        }
        BinsMain::NetMsg m;
        m.kind = (type == "BIN_SENT") ? 0 : (type == "TEX_SENT") ? 1 : 2;
        m.payload = std::move(payload);
        m.sockname = peername;
        binsmain->queue_net_message(std::move(m));
        return;
    }

    if (asServer) {
        if (type == "SUBSCRIBE") {
            std::string owner, id, subscriber;
            if (!field(owner) || !field(id) || !field(subscriber)) return;
            if (owner != peername || id.empty() || id.size() > 64) return;  // only the owner subscribes others
            subscriber = net_clean_name(subscriber);
            if (subscriber.empty()) return;
            std::lock_guard<std::mutex> lock(this->subscriptionMutex);
            this->subscriptionMap[std::make_pair(owner, id)].insert(subscriber);
            std::cout << "DEBUG: Registered subscription: " << owner << "/" << id << " -> " << subscriber << std::endl;
        }
        else if (type == "CHANGE_NAME") {
            std::string newname;
            if (!field(newname)) return;
            newname = net_clean_name(newname);
            if (newname.empty() || newname == peername) return;
            this->net_rename_peer(sock, peername, newname);
        }
        return;
    }

    // client side messages from the server
    if (type == "NEW_SIBLING") {
        std::string name;
        if (!field(name)) return;
        std::lock_guard<std::mutex> lock(this->clientmutex);
        if (std::find(this->connsocknames.begin(), this->connsocknames.end(), name) == this->connsocknames.end()) {
            this->connsocknames.push_back(name);
        }
    }
    else if (type == "DEL_SIBLING") {
        std::string name;
        if (!field(name)) return;
        {
            std::lock_guard<std::mutex> lock(this->clientmutex);
            auto it = std::find(this->connsocknames.begin(), this->connsocknames.end(), name);
            if (it != this->connsocknames.end()) this->connsocknames.erase(it);
        }
        this->net_forget_peer(name);
    }
    else if (type == "RENAMED") {
        std::string oldname, newname;
        if (!field(oldname) || !field(newname)) return;
        {
            std::lock_guard<std::mutex> lock(this->clientmutex);
            for (auto &n : this->connsocknames) {
                if (n == oldname) n = newname;
            }
            if (this->netname == oldname) this->netname = newname;
        }
        net_rename_in_bins(oldname, newname);
    }
    else if (type == "SERVER_QUITS") {
        result = 2;
    }
}

int Program::net_parse_frames(std::string &acc, bool asServer, SOCKET sock) {
    // handles all complete messages at the start of acc, leaves an incomplete message in acc for the next receive
    // returns 0 = ok, 1 = corrupt stream, 2 = server quits
    std::string peername;
    bool havepeer = false;
    int result = 0;
    size_t off = 0;
    while (off < acc.size() && result == 0) {
        const char *p = acc.data() + off;
        size_t avail = acc.size() - off;

        const char *tend = (const char *)memchr(p, 0, std::min<size_t>(avail, 32));
        if (!tend) {
            if (avail >= 32) result = 1;  // no valid type name
            break;
        }
        std::string type(p, tend - p);
        const char *l = tend + 1;
        size_t lavail = avail - (size_t)(l - p);
        const char *lend = (const char *)memchr(l, 0, std::min<size_t>(lavail, 16));
        if (!lend) {
            if (lavail >= 16) result = 1;
            break;
        }
        size_t len = 0;
        bool digits = (lend > l);
        for (const char *c = l; c < lend; c++) {
            if (*c < '0' || *c > '9') {
                digits = false;
                break;
            }
            len = len * 10 + (size_t)(*c - '0');
        }
        if (!digits || len > NET_MAX_FRAME) {
            result = 1;
            break;
        }
        const char *payload = lend + 1;
        size_t hdr = (size_t)(payload - p);
        if (avail < hdr + len) break;  // payload not complete yet

        if (asServer && !havepeer) {
            peername = this->net_peer_name(sock);
            havepeer = true;
        }
        int r = 0;
        this->net_dispatch(type, std::string(payload, len), asServer, sock, peername, r);
        if (r != 0) result = r;
        off += hdr + len;
    }
    acc.erase(0, off);
    return result;
}

//*************

// SERVER

//*************

void Program::net_server_drop(SOCKET sock) {
    // a connection of the server ended
    std::string name;
    bool owned = false;
    std::vector<SOCKET> others;
    {
        std::lock_guard<std::mutex> lock(this->clientmutex);
        if (this->netsuperseded.count(sock)) {
            // replaced by a newer connection of the same seat: only close it
            this->netsuperseded.erase(sock);
            this->net_close_socket(sock);
            return;
        }
        for (auto it = this->connmap.begin(); it != this->connmap.end(); ++it) {
            if (it->second == sock) {
                name = it->first;
                owned = true;
                this->connmap.erase(it);
                break;
            }
        }
        if (owned) {
            auto sit = std::find(this->connsockets.begin(), this->connsockets.end(), sock);
            if (sit != this->connsockets.end()) this->connsockets.erase(sit);
            auto nit = std::find(this->connsocknames.begin(), this->connsocknames.end(), name);
            if (nit != this->connsocknames.end()) this->connsocknames.erase(nit);
            for (auto &kv : this->connmap) others.push_back(kv.second);
        }
    }
    this->net_close_socket(sock);
    if (!owned) return;
    std::cout << "DEBUG: Client '" << name << "' disconnected" << std::endl;

    std::string frame = Program::net_frame("DEL_SIBLING", name + '\0');
    for (SOCKET s : others) this->net_send_async(s, frame);

    {
        std::lock_guard<std::mutex> lock(this->subscriptionMutex);
        for (auto &kv : this->subscriptionMap) kv.second.erase(name);
        for (auto it = this->subscriptionMap.begin(); it != this->subscriptionMap.end();) {
            if (it->first.first == name) it = this->subscriptionMap.erase(it);
            else ++it;
        }
    }
    this->net_forget_peer(name);
}

void Program::socket_server(struct sockaddr_in serv_addr, int opt) {
    this->serverip = this->localip;

    // Start broadcasting our presence as a server
    if (!this->discoveryRunning) {
        this->start_discovery();
    }

    SOCKET listensock = socket(AF_INET, SOCK_STREAM, 0);
    if (listensock == NET_BADSOCK) {
        std::cout << "ERROR: Socket creation failed in socket_server()" << std::endl;
#ifdef WINDOWS
        std::cout << "WSA error: " << WSAGetLastError() << std::endl;
#endif
        return;
    }
    this->sock = listensock;
    std::cout << "DEBUG: Created server socket: " << listensock << std::endl;

    setsockopt(listensock, SOL_SOCKET, SO_REUSEADDR, (const char *) &opt, sizeof(opt));
#ifdef POSIX
    // Also set SO_REUSEPORT on POSIX systems to allow quick rebind
    setsockopt(listensock, SOL_SOCKET, SO_REUSEPORT, (const char *) &opt, sizeof(opt));
#endif

    if (bind(listensock, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) < 0) {
        perror("bind failed. Error");
#ifdef WINDOWS
        int bind_error = WSAGetLastError();
        std::cout << "ERROR: Failed to bind socket in socket_server(), WSA error: " << bind_error << std::endl;
        if (bind_error == WSAEADDRINUSE) {
            std::cout << "ERROR: Port 8000 is already in use. Another instance may be running." << std::endl;
        }
#endif
#ifdef POSIX
        std::cout << "ERROR: Failed to bind socket in socket_server(), errno: " << errno << " (" << strerror(errno) << ")" << std::endl;
#endif
        this->net_close_socket(listensock);
        if (this->sock == listensock) this->sock = NET_BADSOCK;
        return;  // Can't continue without binding
    }
    std::cout << "DEBUG: Successfully bound socket to port 8000" << std::endl;

    // Try to set up UPnP port forwarding (upnpMapper created during startup)
    {
        std::lock_guard<std::mutex> lock(this->upnpMutex);
        if (this->upnpMapper) {
            std::cout << "=== Attempting UPnP Port Forwarding ===" << std::endl;
            if (this->upnpMapper->discoverGateway()) {
                bool upnp_success = this->upnpMapper->addPortMapping(
                    8000,  // External port
                    8000,  // Internal port
                    "TCP",  // Protocol
                    "EWOCvj2 Media Bin Sharing",  // Description
                    0  // Lease duration (0 = permanent)
                );
                if (upnp_success) {
                    // Get and display external IP — try UPnP first, fall back to HTTP-fetched IP
                    std::string external_ip = this->upnpMapper->getExternalIP();
                    if (external_ip.empty() && !this->publicip.empty()) {
                        external_ip = this->publicip;
                    }
                    if (!external_ip.empty()) {
                        std::cout << "=== UPnP SUCCESS ===" << std::endl;
                        std::cout << "External clients can connect to: " << external_ip << ":8000" << std::endl;
                        std::cout << "===================" << std::endl;
                    }
                } else {
                    std::cout << "UPnP: Port mapping failed - " << this->upnpMapper->getLastError() << std::endl;
                    std::cout << "Manual port forwarding may be required for external connections" << std::endl;
                }
            } else {
                std::cout << "UPnP: No gateway found or UPnP disabled on router" << std::endl;
                std::cout << "Manual port forwarding required for external connections" << std::endl;
            }
            std::cout << "========================================" << std::endl;
        } else {
            std::cout << "UPnP: Port mapper not initialized" << std::endl;
        }
    }

    if (listen(listensock, 16) < 0) {
        std::cout << "ERROR: listen failed in socket_server()" << std::endl;
        this->net_close_socket(listensock);
        if (this->sock == listensock) this->sock = NET_BADSOCK;
        return;
    }

    while (this->server) {
        struct sockaddr_in caddr;
        memset(&caddr, 0, sizeof(caddr));
        socklen_t clen = sizeof(caddr);
        SOCKET new_socket = accept(listensock, (struct sockaddr *) &caddr, &clen);
        if (!this->server) {
            if (new_socket != NET_BADSOCK) this->net_close_socket(new_socket);
            break;
        }
        if (new_socket == NET_BADSOCK) {
            net_sleep_ms(50);
            continue;
        }
        net_set_blocking(new_socket, true);

        // check self-connection (the connection's both ends are the same socket address)
        struct sockaddr_in local_addr, peer_addr;
        socklen_t llen = sizeof(local_addr), plen = sizeof(peer_addr);
        memset(&local_addr, 0, sizeof(local_addr));
        memset(&peer_addr, 0, sizeof(peer_addr));
        getsockname(new_socket, (struct sockaddr *) &local_addr, &llen);
        getpeername(new_socket, (struct sockaddr *) &peer_addr, &plen);
        if (local_addr.sin_port == peer_addr.sin_port && local_addr.sin_addr.s_addr == peer_addr.sin_addr.s_addr) {
            this->net_close_socket(new_socket);
            continue;
        }

        // the handshake and receiving happen in the thread of the connection, so a stalled client can't block accepting
        std::thread sockservrecv(&Program::socket_server_receive, mainprogram, new_socket);
        sockservrecv.detach();
    }

    this->net_close_socket(listensock);
    if (this->sock == listensock) this->sock = NET_BADSOCK;
}

void Program::socket_server_receive(SOCKET sock) {
    // handshake
    std::string clientName;
    std::string reservedName;
    {
        size_t count;
        {
            std::lock_guard<std::mutex> lock(this->clientmutex);
            count = this->connmap.size() + 1;
        }
        this->net_set_timeouts(sock, 5000, 15000);
        std::string out = std::to_string(count);
        out.push_back('\0');
        bool ok = (this->bl_send(sock, out.data(), out.size(), 0) == (int)out.size());
        if (ok) ok = this->net_recv_cstring(sock, clientName, 128);
        if (ok) {
            // the client's handshake password has to be the same as ours
            std::string clientPass;
            ok = this->net_recv_cstring(sock, clientPass, 128);
            if (ok && clientPass != this->netpassword) {
                std::cout << "DEBUG: Client refused: wrong handshake password" << std::endl;
                ok = false;
            }
        }
        if (ok) {
            clientName = net_clean_name(clientName);
            ok = !clientName.empty();
        }
        if (ok) {
            // every seat needs a unique name: a client that asks for the name of the server or of another
            // connected seat (like the default "SEAT") gets a numbered one
            std::string assigned = clientName;
            {
                std::lock_guard<std::mutex> lock(this->clientmutex);
                int nr = 1;
                while (assigned == this->seatname || this->connmap.count(assigned) || this->netreserved.count(assigned)) {
                    assigned = clientName + "_" + std::to_string(++nr);
                }
                this->netreserved.insert(assigned);
            }
            reservedName = assigned;
            // reply: our name and the name the client got
            out = this->seatname;
            out.push_back('\0');
            out += assigned;
            out.push_back('\0');
            ok = (this->bl_send(sock, out.data(), out.size(), 0) == (int)out.size());
        }
        if (!ok) {
            std::cout << "DEBUG: Client handshake failed" << std::endl;
            if (!reservedName.empty()) {
                std::lock_guard<std::mutex> lock(this->clientmutex);
                this->netreserved.erase(reservedName);
            }
            this->net_close_socket(sock);
            return;
        }
        clientName = reservedName;
        this->net_set_timeouts(sock, 0, 15000);  // no receive timeout from now on, but a stalled peer can't block sending forever
    }

    // register the connection
    SOCKET oldSocket = NET_BADSOCK;
    std::vector<std::string> existing;
    std::vector<SOCKET> others;
    bool full = false;
    {
        std::lock_guard<std::mutex> lock(this->clientmutex);
        this->netreserved.erase(clientName);
        auto ex = this->connmap.find(clientName);
        if (ex == this->connmap.end() && this->connmap.size() >= 64) {
            full = true;
        } else {
            if (ex != this->connmap.end()) {
                // the same seat connects again: the old connection is superseded
                oldSocket = ex->second;
                auto sit = std::find(this->connsockets.begin(), this->connsockets.end(), oldSocket);
                if (sit != this->connsockets.end()) this->connsockets.erase(sit);
                auto nit = std::find(this->connsocknames.begin(), this->connsocknames.end(), clientName);
                if (nit != this->connsocknames.end()) this->connsocknames.erase(nit);
                this->netsuperseded.insert(oldSocket);
            }
            this->connsockets.push_back(sock);
            this->connsocknames.push_back(clientName);
            this->connmap[clientName] = sock;
            for (auto &kv : this->connmap) {
                if (kv.first != clientName) {
                    existing.push_back(kv.first);
                    others.push_back(kv.second);
                }
            }
        }
    }
    if (full) {
        std::cout << "DEBUG: Too many clients, refusing '" << clientName << "'" << std::endl;
        this->net_close_socket(sock);
        return;
    }
    if (oldSocket != NET_BADSOCK) {
        net_shutdown_only(oldSocket);  // its thread closes it
    } else {
        // tell the other clients about the new one
        std::string frame = Program::net_frame("NEW_SIBLING", clientName + '\0');
        for (SOCKET s : others) this->net_send_async(s, frame);
    }
    // tell the new client about the others
    for (auto &n : existing) {
        this->net_send_async(sock, Program::net_frame("NEW_SIBLING", n + '\0'));
    }
    std::cout << "DEBUG: Client '" << clientName << "' connected" << std::endl;

    // wait for messages
    std::string acc;
    std::vector<char> buf(256 * 1024);
    while (this->server) {
        int n = this->net_recv_some(sock, buf.data(), buf.size());
        if (n <= 0) break;
        acc.append(buf.data(), (size_t)n);
        if (this->net_parse_frames(acc, true, sock) != 0) break;
    }
    this->net_server_drop(sock);
}

//*************

// CLIENT

//*************

bool Program::net_connect_handshake(const std::string &ip, int timeoutsec) {
    // connects to a server and does the handshake, makes it the current connection
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == NET_BADSOCK) return false;

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8000);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) <= 0) {
        std::cout << "DEBUG: inet_pton failed for IP: " << ip << std::endl;
        this->net_close_socket(s);
        return false;
    }
    std::cout << "DEBUG: connecting to " << ip << ":8000" << std::endl;

    net_set_blocking(s, false);
    bool ok = false;
    int ret = connect(s, (struct sockaddr *) &addr, sizeof(addr));
    if (ret == 0) {
        ok = true;
    } else {
        bool inprogress;
#ifdef WINDOWS
        inprogress = (WSAGetLastError() == WSAEWOULDBLOCK);
#endif
#ifdef POSIX
        inprogress = (errno == EINPROGRESS || errno == EWOULDBLOCK);
#endif
        if (inprogress) {
            fd_set wf, ef;
            FD_ZERO(&wf);
            FD_ZERO(&ef);
            FD_SET(s, &wf);
            FD_SET(s, &ef);
            struct timeval tv;
            tv.tv_sec = timeoutsec;
            tv.tv_usec = 0;
            int sr = select((int) s + 1, NULL, &wf, &ef, &tv);
            if (sr > 0 && FD_ISSET(s, &wf)) {
                int soerr = 0;
                socklen_t slen = sizeof(soerr);
                getsockopt(s, SOL_SOCKET, SO_ERROR, (char *) &soerr, &slen);
                ok = (soerr == 0);
            }
        }
    }
    if (!ok) {
        std::cout << "DEBUG: connection to " << ip << " failed" << std::endl;
        this->net_close_socket(s);
        return false;
    }
    net_set_blocking(s, true);
    this->net_set_timeouts(s, 5000, 15000);

    // handshake: count (or LOOP), our name, the server name
    std::string countstr, servername;
    bool hs = this->net_recv_cstring(s, countstr, 64) && countstr != "LOOP";
    if (hs) {
        std::string out = this->seatname;
        out.push_back('\0');
        out += this->netpassword;  // the server only accepts us when this is the same as its password
        out.push_back('\0');
        hs = (this->bl_send(s, out.data(), out.size(), 0) == (int) out.size());
    }
    std::string assignedname;
    if (hs) hs = this->net_recv_cstring(s, servername, 128);
    if (hs) hs = this->net_recv_cstring(s, assignedname, 128) && !assignedname.empty();
    if (!hs) {
        std::cout << "DEBUG: handshake with " << ip << " failed (a wrong handshake password also ends up here)" << std::endl;
        this->net_close_socket(s);
        return false;
    }
    this->net_set_timeouts(s, 0, 15000);

    {
        std::lock_guard<std::mutex> lock(this->clientmutex);
        SOCKET old = this->clientsock;
        this->clientsock = s;
        this->sock = s;
        this->connsocknames.clear();
        this->connsocknames.push_back(servername);
        this->netname = assignedname;  // the name this seat has on the network (differs from seatname if that was taken)
        if (old != NET_BADSOCK && old != s) net_shutdown_only(old);  // wakes the thread that still reads the old connection
    }
    if (assignedname != this->seatname) {
        // the server gave us another name: that becomes our seat name (shown in the preferences, saved with them)
        std::cout << "DEBUG: seat name '" << this->seatname << "' was taken, now using '" << assignedname << "'" << std::endl;
        this->seatname = assignedname;
        this->oldseatname = assignedname;
    }
    this->connected = 1;
    std::cout << "DEBUG: Connection successful to server '" << servername << "'" << std::endl;
    return true;
}

bool Program::net_client_failover(int mygen) {
    // the server connection is lost: reconnect, find another server, or become the server ourselves
    // returns true when connected again
    std::cout << "DEBUG: Server disconnected or recv error - initiating failover" << std::endl;
    this->connected = 0;
    {
        std::lock_guard<std::mutex> lock(this->clientmutex);
        this->connsocknames.clear();
    }

    const int MAX_RECONNECT_ATTEMPTS = 5;
    for (int attempt = 0; attempt < MAX_RECONNECT_ATTEMPTS; attempt++) {
        if (this->server || mygen != this->clientgen) return false;
        std::cout << "DEBUG: Failover attempt " << (attempt + 1) << "/" << MAX_RECONNECT_ATTEMPTS << std::endl;

        // Try 1: reconnect to the same server
        if (this->net_connect_handshake(this->serverip, 5)) return true;

        // Try 2: alternative servers from discovery
        std::vector<Program::DiscoveredSeat> seats;
        {
            std::lock_guard<std::mutex> lock(this->discoveryMutex);
            seats = this->discoveredSeats;
        }
        auto now = std::chrono::steady_clock::now();
        for (const auto &seat : seats) {
            auto age = std::chrono::duration_cast<std::chrono::seconds>(now - seat.lastSeen).count();
            if (seat.ip == this->serverip || age > 15) continue;
            std::cout << "DEBUG: Trying alternative server: " << seat.name << " at " << seat.ip << std::endl;
            if (this->net_connect_handshake(seat.ip, 5)) {
                this->serverip = seat.ip;
                return true;
            }
        }
        net_sleep_ms(3000);
    }

    // all reconnection attempts failed - server election: lower wait = higher priority (deterministic from the seat
    // name), meanwhile check if another server appeared
    std::hash<std::string> hasher;
    int base_timeout = 2 + (int) (hasher(this->seatname) % 5);  // 2-6 seconds
    std::cout << "DEBUG: starting server election, timeout = " << base_timeout << " seconds" << std::endl;
    for (int i = 0; i < base_timeout; i++) {
        net_sleep_ms(1000);
        if (this->server || mygen != this->clientgen) return false;
        std::vector<Program::DiscoveredSeat> seats;
        {
            std::lock_guard<std::mutex> lock(this->discoveryMutex);
            seats = this->discoveredSeats;
        }
        auto now = std::chrono::steady_clock::now();
        for (const auto &seat : seats) {
            auto age = std::chrono::duration_cast<std::chrono::seconds>(now - seat.lastSeen).count();
            if (age > 5) continue;
            if (this->net_connect_handshake(seat.ip, 3)) {
                this->serverip = seat.ip;
                std::cout << "DEBUG: Connected to server elected during wait period" << std::endl;
                return true;
            }
        }
    }

    std::cout << "DEBUG: Election timeout complete, promoting to server" << std::endl;
    this->server = true;  // the main loop starts the server thread
    this->connected = 0;
    return false;
}

void Program::socket_client(struct sockaddr_in serv_addr, int opt) {
    {
        std::unique_lock<std::mutex> lock(this->clientmutex);
        this->startclient.wait(lock, [&] { return !this->server; });
    }
    int mygen = ++this->clientgen;  // supersedes an older client thread

    // initial connection, retried until it works
    while (!this->server && mygen == this->clientgen) {
        if (this->net_connect_handshake(this->serverip, 5)) break;
        this->connfailed = true;
        std::cout << "DEBUG: Retrying connection to " << this->serverip << ":8000 in 2 seconds..." << std::endl;
        net_sleep_ms(2000);
        this->connfailed = false;
    }
    if (this->server || mygen != this->clientgen || this->connected == 0) return;
    this->prefs->save();

    SOCKET mysock = this->clientsock;
    std::string acc;
    std::vector<char> buf(256 * 1024);
    while (1) {
        bool lost = false;
        int n = this->net_recv_some(mysock, buf.data(), buf.size());
        if (mygen != this->clientgen) {
            // a newer client thread took over
            this->net_close_socket(mysock);
            return;
        }
        if (n <= 0) {
            lost = true;
        } else {
            acc.append(buf.data(), (size_t) n);
            int r = this->net_parse_frames(acc, false, mysock);
            if (r == 2) {
                // the server quits
                this->connected = 0;
                {
                    std::lock_guard<std::mutex> lock(this->clientmutex);
                    if (this->clientsock == mysock) this->clientsock = NET_BADSOCK;
                    if (this->sock == mysock) this->sock = NET_BADSOCK;
                    this->connsocknames.clear();
                }
                this->net_close_socket(mysock);
                return;
            }
            if (r == 1) lost = true;
        }
        if (lost) {
            {
                std::lock_guard<std::mutex> lock(this->clientmutex);
                if (this->clientsock == mysock) this->clientsock = NET_BADSOCK;
                if (this->sock == mysock) this->sock = NET_BADSOCK;
            }
            this->net_close_socket(mysock);
            acc.clear();
            if (!this->net_client_failover(mygen)) return;  // promoted to server, or superseded
            mysock = this->clientsock;
        }
    }
}

void Program::start_discovery() {
    if (this->discoveryRunning) return;
    
    this->discoveryRunning = true;
    this->discoveryStartTime = std::chrono::steady_clock::now();
    
    std::thread discoveryThread(&Program::discovery_listen, this);
    discoveryThread.detach();
}

void Program::stop_discovery() {
    this->discoveryRunning = false;
    
    if (this->discoverySocket >= 0) {
#ifdef POSIX
        close(this->discoverySocket);
#endif
#ifdef WINDOWS
        closesocket(this->discoverySocket);
#endif
        this->discoverySocket = -1;
    }
}

void Program::discovery_broadcast() {
    int broadcastSocket;
    struct sockaddr_in broadcastAddr;
    const int broadcastEnable = 1;
    const int discoveryPort = 9001;
    
    broadcastSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (broadcastSocket < 0) {
        std::cout << "ERROR: Failed to create broadcast socket: " << strerror(errno) << std::endl;
        return;
    }
    // Set socket options for broadcasting
    int reuseEnable = 1;
    if (setsockopt(broadcastSocket, SOL_SOCKET, SO_BROADCAST, (const char*)&broadcastEnable, sizeof(broadcastEnable)) < 0) {
        std::cout << "ERROR: Failed to set SO_BROADCAST: " << strerror(errno) << std::endl;
#ifdef POSIX
        close(broadcastSocket);
#endif
#ifdef WINDOWS
        closesocket(broadcastSocket);
#endif
        return;
    }
    if (setsockopt(broadcastSocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuseEnable, sizeof(reuseEnable)) < 0) {
        std::cout << "ERROR: Failed to set SO_REUSEADDR on broadcast socket: " << strerror(errno) << std::endl;
    }
    
    memset(&broadcastAddr, 0, sizeof(broadcastAddr));
    broadcastAddr.sin_family = AF_INET;
    std::string broadcast_target = "255.255.255.255"; // Always use global broadcast
    broadcastAddr.sin_addr.s_addr = inet_addr(broadcast_target.c_str());
    broadcastAddr.sin_port = htons(discoveryPort);
    
    while (this->discoveryRunning && this->server) {
        std::string announcement = "EWOCVJ_SEAT:" + this->seatname + ":" + this->localip + ":8000";
        
        int bytesSent = sendto(broadcastSocket, announcement.c_str(), announcement.length(), 0, 
               (struct sockaddr*)&broadcastAddr, sizeof(broadcastAddr));
        if (bytesSent < 0) {
            std::cout << "ERROR: Failed to send broadcast: " << strerror(errno) << std::endl;
        }
        
#ifdef POSIX
        sleep(3);
#endif
#ifdef WINDOWS
        Sleep(3000);
#endif
    }
    
#ifdef POSIX
    close(broadcastSocket);
#endif
#ifdef WINDOWS
    closesocket(broadcastSocket);
#endif
}

void Program::discovery_listen() {
    struct sockaddr_in listenAddr, clientAddr;
    socklen_t clientLen = sizeof(clientAddr);
    char buffer[1024];
    const int discoveryPort = 9001;
    
    this->discoverySocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (this->discoverySocket < 0) {
        std::cout << "ERROR: Failed to create discovery listen socket: " << strerror(errno) << std::endl;
        return;
    }
    
    // Set socket options for proper broadcast reception
    int broadcastEnable = 1;
    int reuseEnable = 1;
#ifdef POSIX
    if (setsockopt(this->discoverySocket, SOL_SOCKET, SO_BROADCAST, &broadcastEnable, sizeof(broadcastEnable)) < 0) {
        std::cout << "ERROR: Failed to set SO_BROADCAST on listen socket: " << strerror(errno) << std::endl;
    }
    if (setsockopt(this->discoverySocket, SOL_SOCKET, SO_REUSEADDR, &reuseEnable, sizeof(reuseEnable)) < 0) {
        std::cout << "ERROR: Failed to set SO_REUSEADDR on listen socket: " << strerror(errno) << std::endl;
    }
#endif
#ifdef WINDOWS
    if (setsockopt(this->discoverySocket, SOL_SOCKET, SO_BROADCAST, (const char*)&broadcastEnable, sizeof(broadcastEnable)) < 0) {
        std::cout << "ERROR: Failed to set SO_BROADCAST on listen socket" << std::endl;
    }
    if (setsockopt(this->discoverySocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuseEnable, sizeof(reuseEnable)) < 0) {
        std::cout << "ERROR: Failed to set SO_REUSEADDR on listen socket" << std::endl;
    }
#endif
    
    memset(&listenAddr, 0, sizeof(listenAddr));
    listenAddr.sin_family = AF_INET;
    listenAddr.sin_addr.s_addr = INADDR_ANY;
    listenAddr.sin_port = htons(discoveryPort);
    
    if (bind(this->discoverySocket, (struct sockaddr*)&listenAddr, sizeof(listenAddr)) < 0) {
        std::cout << "ERROR: Failed to bind discovery listen socket to port " << discoveryPort << ": " << strerror(errno) << std::endl;
#ifdef POSIX
        close(this->discoverySocket);
#endif
#ifdef WINDOWS
        closesocket(this->discoverySocket);
#endif
        this->discoverySocket = -1;
        return;
    }
    
#ifdef POSIX
    int flags = fcntl(this->discoverySocket, F_GETFL);
    fcntl(this->discoverySocket, F_SETFL, flags | O_NONBLOCK);
#endif
#ifdef WINDOWS
    u_long flags = 1;
    ioctlsocket(this->discoverySocket, FIONBIO, &flags);
#endif
    
    int loopCounter = 0;
    while (this->discoveryRunning) {
        int bytesReceived = recvfrom(this->discoverySocket, buffer, sizeof(buffer)-1, 0, 
                                   (struct sockaddr*)&clientAddr, &clientLen);
        
        loopCounter++;
        
        if (bytesReceived > 0) {
            buffer[bytesReceived] = '\0';
            std::string message(buffer);
            
            if (message.substr(0, 12) == "EWOCVJ_SEAT:") {
                size_t firstColon = message.find(':', 12);
                size_t secondColon = message.find(':', firstColon + 1);
                
                if (firstColon != std::string::npos && secondColon != std::string::npos) {
                    std::string seatName = message.substr(12, firstColon - 12);
                    std::string seatIP = message.substr(firstColon + 1, secondColon - firstColon - 1);
                    
                    if (seatIP != this->localip) {
                        std::lock_guard<std::mutex> lock(this->discoveryMutex);

                        bool found = false;
                        for (auto& seat : this->discoveredSeats) {
                            if (seat.ip == seatIP) {
                                seat.name = seatName;
                                seat.lastSeen = std::chrono::steady_clock::now();
                                found = true;
                                break;
                            }
                        }

                        if (!found) {
                            DiscoveredSeat newSeat;
                            newSeat.ip = seatIP;
                            newSeat.name = seatName;
                            newSeat.lastSeen = std::chrono::steady_clock::now();
                            this->discoveredSeats.push_back(newSeat);
                        }
                    }
                }
            }
        } else if (bytesReceived < 0) {
            // Non-blocking socket, EAGAIN/EWOULDBLOCK is expected
#ifdef POSIX
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                std::cout << "ERROR: recvfrom error: " << strerror(errno) << std::endl;
            }
#endif
#ifdef WINDOWS
            int error = WSAGetLastError();
            if (error != WSAEWOULDBLOCK) {
                std::cout << "ERROR: recvfrom error: " << error << std::endl;
            }
#endif
        }

        {
            std::lock_guard<std::mutex> lock(this->discoveryMutex);
            auto now = std::chrono::steady_clock::now();
            this->discoveredSeats.erase(
                std::remove_if(this->discoveredSeats.begin(), this->discoveredSeats.end(),
                    [now](const DiscoveredSeat& seat) {
                        return std::chrono::duration_cast<std::chrono::seconds>(now - seat.lastSeen).count() > 10;
                    }),
                this->discoveredSeats.end()
            );
        }
        
#ifdef POSIX
        usleep(100000); // 100ms
#endif
#ifdef WINDOWS
        Sleep(100);
#endif
    }
}

void Program::fetch_public_ip() {
    // Fetch public IP using api.ipify.org
    this->publicip = this->localip;  // Default to local IP

    try {
        SOCKET ipSock = socket(AF_INET, SOCK_STREAM, 0);
        if (ipSock < 0) {
            std::cout << "DEBUG: Failed to create socket for public IP fetch" << std::endl;
            return;
        }

        struct sockaddr_in server_addr;
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(80);

        // Resolve api.ipify.org
        struct hostent *server = gethostbyname("api.ipify.org");
        if (server == NULL) {
            std::cout << "DEBUG: Failed to resolve api.ipify.org" << std::endl;
#ifdef POSIX
            close(ipSock);
#endif
#ifdef WINDOWS
            closesocket(ipSock);
#endif
            return;
        }

        memcpy(&server_addr.sin_addr.s_addr, server->h_addr, server->h_length);

        if (connect(ipSock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
            std::cout << "DEBUG: Failed to connect to api.ipify.org" << std::endl;
#ifdef POSIX
            close(ipSock);
#endif
#ifdef WINDOWS
            closesocket(ipSock);
#endif
            return;
        }

        // Send HTTP GET request
        const char* request = "GET / HTTP/1.1\r\nHost: api.ipify.org\r\nConnection: close\r\n\r\n";
        send(ipSock, request, strlen(request), 0);

        // Read response
        char buffer[1024] = {0};
        int total_received = 0;
        int bytes_received;

        while ((bytes_received = recv(ipSock, buffer + total_received, sizeof(buffer) - total_received - 1, 0)) > 0) {
            total_received += bytes_received;
            if (total_received >= sizeof(buffer) - 1) break;
        }

#ifdef POSIX
        close(ipSock);
#endif
#ifdef WINDOWS
        closesocket(ipSock);
#endif

        if (total_received > 0) {
            buffer[total_received] = '\0';
            // Find the IP in the response (after the headers)
            char* body = strstr(buffer, "\r\n\r\n");
            if (body) {
                body += 4;  // Skip the "\r\n\r\n"
                // Trim whitespace
                while (*body == ' ' || *body == '\n' || *body == '\r') body++;
                char* end = body;
                while (*end && *end != '\r' && *end != '\n' && *end != ' ') end++;
                *end = '\0';

                this->publicip = std::string(body);
                std::cout << "DEBUG: Fetched public IP: " << this->publicip << std::endl;
            }
        }
    } catch (...) {
        std::cout << "DEBUG: Exception while fetching public IP" << std::endl;
    }
}

#if 0
char* Program::bl_recv(int sock, char *buf, size_t sz, int flags) {
    if (!buf || sz == 0) return nullptr;

    int bytesReceived = 0;
#ifdef POSIX
    int flags2 = fcntl(sock, F_GETFL);
    fcntl(sock, F_SETFL, flags2 & ~O_NONBLOCK);
    bytesReceived = recv(sock, buf, sz, flags);
    fcntl(sock, F_SETFL, flags2);
#endif
#ifdef WINDOWS
    // Set to blocking mode for reliable recv
    u_long blocking_mode = 0;
    ioctlsocket(sock, FIONBIO, &blocking_mode);
    bytesReceived = recv(sock, buf, sz, flags);
    // Keep socket in blocking mode (don't set back to non-blocking)
    // This is important because socket_client() expects blocking mode
#endif

    // Check for disconnection or error
    if (bytesReceived <= 0) {
        return nullptr;
    }

    // Store the bytes received count for the caller (hack: use a member variable)
    this->last_recv_bytes = bytesReceived;

    // Safely null-terminate the received data within buffer bounds
    if (static_cast<size_t>(bytesReceived) < sz) {
        buf[bytesReceived] = '\0';
    } else {
        // If buffer is full, terminate at the last position
        buf[sz - 1] = '\0';
    }

    return buf;
}

int Program::bl_send(int sock, const char *buf, size_t sz, int flags) {
    if (!buf || sz == 0) return 0;

    size_t totalSent = 0;
    const char* ptr = buf;

    while (totalSent < sz) {
        int bytesSent = 0;

#ifdef POSIX
        // Set to blocking mode for reliable send
        int flags2 = fcntl(sock, F_GETFL);
        fcntl(sock, F_SETFL, flags2 & ~O_NONBLOCK);
        bytesSent = send(sock, ptr, sz - totalSent, flags | MSG_NOSIGNAL);
        fcntl(sock, F_SETFL, flags2);
#endif
#ifdef WINDOWS
        // Set to blocking mode for reliable send
        u_long blocking_mode = 0;
        ioctlsocket(sock, FIONBIO, &blocking_mode);
        bytesSent = send(sock, ptr, sz - totalSent, flags);
        // Keep socket in blocking mode (don't set back to non-blocking)
#endif

        if (bytesSent <= 0) {
            // Error or connection closed
#ifdef POSIX
            if (errno == EINTR) {
                // Interrupted by signal, retry
                continue;
            }
#endif
#ifdef WINDOWS
            int error = WSAGetLastError();
            if (error == WSAEINTR) {
                // Interrupted, retry
                continue;
            }
#endif
            // Actual error - return bytes sent so far
            std::cout << "DEBUG: bl_send error after sending " << totalSent << " of " << sz << " bytes" << std::endl;
            return totalSent;
        }

        totalSent += bytesSent;
        ptr += bytesSent;
    }

    return totalSent;
}
#endif



//*************

// SHELVES

//*************


void Shelf::save(const std::string path, bool undo, bool startsolo) {
    mainprogram->startsolo = startsolo;
    std::vector<std::string> filestoadd;
    std::ofstream wfile;
    wfile.open(path);
    wfile << "EWOCvj SHELFFILE V0.1\n";

    wfile << "ELEMS\n";
    for (int j = 0; j < 16; j++) {
        ShelfElement* elem = this->elements[j];
        wfile << "PATH\n";
        wfile << elem->path;
        wfile << "\n";
        wfile << "NAME\n";
        wfile << elem->name;
        wfile << "\n";
        wfile << "RELPATH\n";
        if (elem->path != "") {
            wfile << safe_relative(elem->path, mainprogram->contentpath);
        }
        else {
            wfile << elem->path;
        }
        wfile << "\n";
        if (elem->path == "") continue;
        wfile << "TYPE\n";
        wfile << std::to_string(elem->type);
        wfile << "\n";
        wfile << "JPEGPATH\n";
        wfile << elem->jpegpath;
        wfile << "\n";
        if (!undo) {
            if (is_layerfile_type(elem->type) || elem->type == ELEM_DECK || elem->type == ELEM_MIX) {
                filestoadd.push_back(elem->path);
            }
            filestoadd.push_back(elem->jpegpath);
        }
        if (elem->path != "" && elem->type != ELEM_NDI && elem->type != ELEM_LIVE) {
            wfile << "FILESIZE\n";
            wfile << std::to_string(std::filesystem::file_size(elem->path));
            wfile << "\n";
        }
        wfile << "LAUNCHTYPE\n";
        wfile << std::to_string(elem->launchtype);
        wfile << "\n";
        if (elem->quantbeats > 0.0f) {
            // optional (absent in older files)
            wfile << "QUANTBEATS\n";
            wfile << std::to_string(elem->quantbeats);
            wfile << "\n";
        }
        if (elem->thumbframe > 0.0f) {
            // optional (absent in older files)
            wfile << "THUMBFRAME\n";
            wfile << std::to_string(elem->thumbframe);
            wfile << "\n";
        }
    }
    wfile << "ENDOFELEMS\n";
	wfile << "ENDOFFILE\n";
    wfile.close();

    if (!undo) {
        std::vector<std::vector<std::string>> filestoadd2;
        filestoadd2.push_back(filestoadd);
        std::string tpath = mainprogram->temppath + "tempconcatshelf" + "_" + std::to_string(mainprogram->concatsuffix++);

        std::thread concat;
        if (!startsolo) {
            int concat_count;
            {
                std::lock_guard<std::mutex> lock(mainprogram->concatlock);
                concat_count = mainprogram->concatting++;
            }
            concat = std::thread(&Program::concat_files, mainprogram, tpath, path, filestoadd2, concat_count, startsolo);
        }
        else {
            concat = std::thread(&Program::concat_files, mainprogram, tpath, path, filestoadd2, 0, startsolo);
        }
        concat.detach();
    }
}


void Shelf::open_files_shelf() {
    auto next_elem = []()
    {
        mainprogram->shelffileselem++;
        mainprogram->shelffilescount++;
        if (mainprogram->shelffilescount == mainprogram->paths.size() || mainprogram->shelffileselem == 16) {
            mainprogram->openfilesshelf = false;
            mainprogram->paths.clear();
            mainprogram->multistage = 0;
        }
    };

    // order elements
    bool cont = mainprogram->order_paths(true);
    if (!cont) return;

    std::string str;
    if (mainprogram->paths.size()) {
        // set element values
        ShelfElement *elem = this->elements[mainprogram->shelffileselem];
        str = mainprogram->paths[mainprogram->shelffilescount];
        // determine file type
        std::string istring = mainprogram->get_typestring(str);

        if (istring.find("EWOCvj LAYERFILE") != std::string::npos) {
            elem->type = ELEM_LAYER;
        } else if (istring.find("EWOCvj DECKFILE") != std::string::npos) {
            //elem->jpegpath = "";
            elem->type = ELEM_DECK;
        } else if (istring.find("EWOCvj MIXFILE") != std::string::npos) {
            //elem->jpegpath = "";
            elem->type = ELEM_MIX;
        } else if (isimage(str)) {
            elem->type = ELEM_IMAGE;
        } else if (isvideo(str)) {
            elem->type = ELEM_FILE;
        } else {
            next_elem();
            return;
        }

        elem->path = str;
        elem->name = remove_extension(basename(str));
        elem->kill_clayers();
        elem->jpegpath = find_unused_filename(elem->name, mainprogram->temppath, ".jpg");
        // texes are inserted after phase 2 of order_paths
        save_thumb(elem->jpegpath, mainprogram->pathtexes[mainprogram->shelffilescount]);
        glDeleteTextures(1, &elem->tex);
        elem->tex = mainprogram->pathtexes[mainprogram->shelffilescount];
    }

    // next element, clean up when at end
    next_elem();
    mainprogram->currfilesdir = dirname(str);
}

void Shelf::open_jpegpaths_shelf() {
    // load a few of the pending element thumbnails per call, not to slow down the output stream
    if (mainprogram->shelfjpegpaths[this]) {
        int loaded = 0;
        while (this->elemcount < 16 && loaded < 2) {
            ShelfElement *elem = this->elements[this->elemcount++];
            if (elem->thumbpending) {
                elem->thumbpending = false;
                if (elem->jpegpath != "") {
                    open_thumb(elem->jpegpath, elem->tex);
                    loaded++;
                }
            }
        }
        if (this->elemcount >= 16) {
            mainprogram->shelfjpegpaths[this] = false;
        }
    }
}


bool Shelf::insert_deck(std::string path, bool deck, int pos) {
    ShelfElement* elem = this->elements[pos];
    elem->path = path;
    elem->name = remove_extension(basename(path));
    elem->type = ELEM_DECK;
    GLuint butex = -1;
    if (mainprogram->prevmodus) {
        butex = elem->tex;
        elem->tex = copy_tex(mainprogram->nodesmain->mixnodes[0][deck]->mixtex);
    }
    else {
        butex = elem->tex;
        elem->tex = copy_tex(mainprogram->nodesmain->mixnodes[1][deck]->mixtex);
    }
    if (butex != -1) glDeleteTextures(1, &butex);
    std::string jpegpath = path + ".jpeg";
    save_thumb(jpegpath, elem->tex);
    elem->jpegpath = jpegpath;
    return 1;
}

bool Shelf::insert_mix(const std::string path, int pos) {
    ShelfElement* elem = this->elements[pos];
    elem->path = path;
    elem->name = remove_extension(basename(path));
    elem->type = ELEM_MIX;
    GLuint butex = -1;
    if (mainprogram->prevmodus) {
        butex = elem->tex;
        elem->tex = copy_tex(mainprogram->nodesmain->mixnodes[0][2]->mixtex);
    }
    else {
        butex = elem->tex;
        elem->tex = copy_tex(mainprogram->nodesmain->mixnodes[1][2]->mixtex);
    }
    if (butex != -1) glDeleteTextures(1, &butex);
    std::string jpegpath = path + ".jpeg";
    save_thumb(jpegpath, elem->tex);
    elem->jpegpath = jpegpath;
    return 1;
}

bool Shelf::open(const std::string path, bool undo) {
    std::string result;
    std::ifstream rfile;
    bool concat = false;
    if (!undo) {
        result = mainprogram->deconcat_files(path);
        concat = (result != "");
        if (concat) rfile.open(result);
        else rfile.open(path);
    }
    else {
        rfile.open(path);
    }

    this->erase();
    int filecount = 0;
    std::string istring;
    safegetline(rfile, istring);
    while (safegetline(rfile, istring)) {
        if (istring == "ENDOFFILE") {
            break;
        }
        if (istring == "ELEMS") {
            int count = 0;
            ShelfElement *elem = nullptr;
            while (safegetline(rfile, istring)) {
                if (istring == "ENDOFELEMS") break;
                if (istring == "PATH") {
                    safegetline(rfile, istring);
                    elem = this->elements[count];
                    elem->path = istring;
                    elem->quantbeats = 0.0f; elem->thumbframe = 0.0f;  // (QUANTBEATS follows when set)
                    count++;
                }
                if (istring == "NAME") {
                    safegetline(rfile, istring);
                    elem->name = istring;
                }
                if (istring == "RELPATH") {
                    safegetline(rfile, istring);
                    if ((elem->path == "" || !exists_cached(elem->path)) && istring != "") {
                        std::filesystem::current_path(mainprogram->contentpath);
                        elem->path = pathtoplatform(std::filesystem::absolute(istring).generic_string());
                    }
                    if (elem->path == "") {
                        continue;
                    }
                }
                if (istring == "TYPE") {
                    safegetline(rfile, istring);
                    elem->type = (ELEM_TYPE) std::stoi(istring);
                    std::string suf = "";
                    if (elem->type == ELEM_LAYER) suf = ".layer";
                    else if (elem->type == ELEM_NDI || elem->type == ELEM_LIVE) {
                        // (older shelf files kept just the source name as path: no layer file went with those)
                        if (elem->path.size() > 6 && elem->path.compare(elem->path.size() - 6, 6, ".layer") == 0) suf = ".layer";
                    }
                    if (elem->type == ELEM_DECK) suf = ".deck";
                    if (elem->type == ELEM_MIX) {
                        suf = ".mix";
                    }
                    bool found = false;
                    if (elem->path != "" && !exists_cached(elem->path) && (elem->type == ELEM_FILE || elem->type == ELEM_IMAGE)) {
                        auto teststr = test_driveletters(elem->path);
                        if (teststr == "") {
                            mainmix->retargeting = true;
                            mainmix->newshelfpaths.push_back(elem->path);
                            mainmix->newpathshelfelems.push_back(elem);
                            elem->path = "";
                        }
                        else {
                            elem->path = teststr;
                            found = true;
                        }
                    }
                    else {
                        found = true;
                    }
                    if (found && suf != "") {
                        if (concat) {
                            //elem->path = find_unused_filename(elem->name, mainprogram->temppath, suf);
                            //rename(result + "_" + std::to_string(filecount) + ".file", elem->path);
                            filecount++;
                        }
                    }
                    safegetline(rfile, istring);
                    elem->jpegpath = result + "_" + std::to_string(filecount) + ".file";
                    if (!undo) {
                        glDeleteTextures(1, &elem->tex);
                        glGenTextures(1, &elem->tex);
                        glBindTexture(GL_TEXTURE_2D, elem->tex);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
                        // thumbnail is loaded lazily, a few per frame (open_jpegpaths_shelf)
                        elem->thumbpending = true;
                        mainprogram->shelfjpegpaths[this] = true;
                        mainprogram->openjpegpathsshelf = true;
                        this->elemcount = 0;
                    }
                    filecount++;
                }
                if (undo) {
                    if (istring == "JPEGPATH") {
                        safegetline(rfile, istring);
                        elem->jpegpath = istring;
                        glDeleteTextures(1, &elem->tex);
                        glGenTextures(1, &elem->tex);
                        glBindTexture(GL_TEXTURE_2D, elem->tex);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
                        elem->thumbpending = (elem->path != "");
                        mainprogram->shelfjpegpaths[this] = true;
                        mainprogram->openjpegpathsshelf = true;
                        this->elemcount = 0;
                    }
                }
                if (istring == "FILESIZE") {
                    safegetline(rfile, istring);
                    elem->filesize = std::stoll(istring);
                }
                if (istring == "LAUNCHTYPE") {
                    safegetline(rfile, istring);
                    elem->launchtype = std::stoi(istring);
                }
                if (istring == "QUANTBEATS") {
                    safegetline(rfile, istring);
                    elem->quantbeats = std::stof(istring);
                }
                if (istring == "THUMBFRAME") {
                    safegetline(rfile, istring);
                    elem->thumbframe = std::stof(istring);
                }
            }
        }
    }

    rfile.close();

    return 1;
}

void Shelf::erase() {
    for (ShelfElement* elem : this->elements) {
        elem->name = "";
        elem->path = "";
        elem->type = ELEM_FILE;
        elem->quantbeats = 0.0f; elem->thumbframe = 0.0f;
        elem->thumbpending = false;
        blacken(elem->tex);
        blacken(elem->oldtex);
        elem->kill_clayers();
    }
}

// ---- shelf element cache -----------------------------------------------------------------------
// A deck / mix element's file never changes while it is in the shelf, so everything about triggering it that
// can be prepared is prepared in the background as soon as the element is there: project open, bin block
// load, drops, OSC / timecode / MIDI triggers on banks that are not on screen.  See ShelfCache (program.h).

ShelfCache::~ShelfCache() {
    // the thumbnails read_layers() copied to .jpeg are referenced by clips and stay (as they always did)
    std::error_code ec;
    for (int i = 0; i < this->nthumbs && this->base != ""; i++) {
        std::filesystem::remove(this->base + "_" + std::to_string(i) + ".file", ec);
    }
}

static bool file_stamp(const std::string &path, long long &size, long long &mtime) {
    std::error_code ec;
    auto sz = std::filesystem::file_size(path, ec);
    if (ec) return false;
    auto ft = std::filesystem::last_write_time(path, ec);
    if (ec) return false;
    size = (long long)sz;
    mtime = (long long)ft.time_since_epoch().count();
    return true;
}

std::shared_ptr<ShelfCache> ShelfElement::get_cache() {
    if (!this->cache) return nullptr;
    long long size, mtime;
    if (this->cache->path != this->path || !file_stamp(this->path, size, mtime) ||
        size != this->cache->size || mtime != this->cache->mtime) {
        this->cache.reset();    // (shelf_cache_service() builds a new one)
        return nullptr;
    }
    return this->cache;
}

// worker thread: no GL, no access to anything but the file
static std::shared_ptr<ShelfCache> build_shelf_cache(const std::string &path) {
    auto c = std::make_shared<ShelfCache>();
    c->path = path;
    if (!file_stamp(path, c->size, c->mtime)) return nullptr;

    std::string result = mainprogram->deconcat_files(path);
    std::string src = (result != "") ? result : path;
    {
        std::ifstream f(src);   // text mode on purpose: the same line ending translation as the old direct read
        if (!f.is_open()) return nullptr;
        std::stringstream ss;
        ss << f.rdbuf();
        c->text = ss.str();
    }
    std::error_code ec;
    if (result != "") {
        c->base = result;
        std::filesystem::remove(result, ec);    // the text is in memory now; the _N.file thumbnails stay
        int n = 0;
        while (std::filesystem::exists(result + "_" + std::to_string(n) + ".file", ec)) n++;
        c->nthumbs = n;
    }

    // warm up the media files the deck / mix refers to (probe results, the OS file cache), and list the video
    // layers whose frame is worth caching (file, the frame it loads at, size).  Layer fields are written in the
    // order TYPE, FRAME, FILENAME, ..., WIDTH, HEIGHT (Mixer::write_layer); clips (CLIPS .. ENDOFCLIPS) are skipped.
    try {
        std::istringstream is(c->text);
        std::string line;
        std::unordered_set<std::string> done;
        auto warm = [&](const std::string &file) {
            if (file != "" && !done.count(file) && std::filesystem::exists(file, ec) && !isimage(file)) {
                done.insert(file);
                media_prewarm(file);
            }
        };
        bool inclips = false;
        int curtype = -1, curframe = 0, curw = 0;
        std::string curfile;
        while (safegetline(is, line)) {
            if (inclips) {
                if (line == "ENDOFCLIPS") inclips = false;
                else if (line == "FILENAME" && safegetline(is, line)) warm(line);
                continue;
            }
            if (line == "CLIPS") {
                inclips = true;
            }
            else if (line == "TYPE") {
                if (!safegetline(is, line)) break;
                curtype = std::stoi(line);
                curfile = "";
            }
            else if (line == "FRAME") {
                if (!safegetline(is, line)) break;
                curframe = (int)std::stof(line);
            }
            else if (line == "FILENAME") {
                if (!safegetline(is, line)) break;
                curfile = line;
                warm(curfile);
            }
            else if (line == "WIDTH") {
                if (!safegetline(is, line)) break;
                curw = std::stoi(line);
            }
            else if (line == "HEIGHT") {
                if (!safegetline(is, line)) break;
                int curh = std::stoi(line);
                if (curfile != "" && (curtype == ELEM_FILE || curtype == ELEM_LAYER) && curw > 0 && curh > 0 &&
                    std::filesystem::exists(curfile, ec) && !isimage(curfile)) {
                    FFEntry e;
                    e.file = curfile;
                    e.frame = curframe;
                    e.w = curw;
                    e.h = curh;
                    c->entries.push_back(e);
                }
                curfile = "";
            }
        }
    } catch (...) {
        // an unparsable file just gets no frame cache
    }
    return c;
}

// ---- first frame cache ---------------------------------------------------------------------------
// The frame a layer of a shelf deck / mix starts at is decoded in advance (with a dummy layer, the same machinery
// that makes thumbnails: the real decoder, so rotation, HDR etc. are right) and kept in CPU memory.  When the element
// is triggered, the new layers show that frame at once instead of nothing until their decoder has opened the file.
//
// Memory rules: no new frame is captured when less than FF_MINFREE of physical memory is free (tested before every
// capture), and the frames together never exceed FF_CAP.  At the cap, elements of the current banks take room from
// elements of the other banks: when the current bank changes, the frames of the deselected bank give way to those of
// the newly selected one.

namespace {
    const long long FF_CAP = 4LL * 1024 * 1024 * 1024;
    const unsigned long long FF_MINFREE = 4ULL * 1024 * 1024 * 1024;
    std::atomic<long long> ffbytes{0};
    std::unordered_map<std::string, std::weak_ptr<FirstFrame>> ffregistry;  // frames shared between elements

    struct FFCapture {
        Layer *lay = nullptr;
        std::string file;
        int frame = 0;
        std::string key;
        std::atomic<bool> done{false};
        std::shared_ptr<FirstFrame> result;
        std::chrono::steady_clock::time_point start;
    };
    std::shared_ptr<FFCapture> ffcur;               // the one capture in flight
    std::shared_ptr<ShelfCache> ffcurcache;         // the cache it is for
}

FirstFrame::~FirstFrame() {
    ffbytes -= (long long)this->acct;
}

static unsigned long long ff_free_ram() {
#ifdef WINDOWS
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) return (unsigned long long)ms.ullAvailPhys;
    return ~0ULL;
#elif defined(MACOS)
    vm_statistics64_data_t vm;
    mach_msg_type_number_t cnt = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &cnt) == KERN_SUCCESS) {
        return ((unsigned long long)vm.free_count + (unsigned long long)vm.inactive_count) * (unsigned long long)vm_page_size;
    }
    return ~0ULL;
#else
    std::ifstream f("/proc/meminfo");
    std::string key;
    unsigned long long kb;
    std::string unit;
    while (f >> key >> kb >> unit) {
        if (key == "MemAvailable:") return kb * 1024ULL;
    }
    return ~0ULL;
#endif
}

// runs on its own thread; the Layer was made on the main thread (like order_paths() does for thumbnails)
static void ff_capture_thread(std::shared_ptr<FFCapture> cap) {
    Layer *lay = cap->lay;
    try {
        lay->dummy = 1;
        lay->transfered = true;
        lay->open_video(0, cap->file, true, true);
        {
            std::unique_lock<std::mutex> olock(lay->endopenlock);
            if (!lay->endopenvar.wait_for(olock, std::chrono::seconds(30), [&] { return lay->opened; })) {
                cap->done = true;
                return;
            }
            lay->opened = false;
        }
        if (lay->filename == "" || lay->numf <= 0) {
            cap->done = true;
            return;
        }
        int f = cap->frame;
        if (f >= lay->numf) f = lay->numf - 1;
        if (f < 0) f = 0;
        lay->frame = (float)f;
        lay->prevframe = -1.0f;
        lay->initialized = true;
        lay->keyframe = false;
        {
            std::lock_guard<std::mutex> lk(lay->startlock);
            lay->ready = true;
        }
        lay->startdecode.notify_all();
        {
            std::unique_lock<std::mutex> lock(lay->enddecodelock);
            if (!lay->enddecodevar.wait_for(lock, std::chrono::seconds(30), [&] { return lay->processed; })) {
                cap->done = true;
                return;
            }
            lay->processed = false;
        }
        std::lock_guard<std::mutex> lk(lay->decresult_mutex);
        const int w = lay->decresult->width;
        const int h = lay->decresult->height;
        const size_t size = lay->decresult->size;
        const bool hap = (lay->vidformat == AV_CODEC_ID_HAP);
        const int comp = lay->decresult->compression;
        bool ok = (lay->decresult->data != nullptr && size > 0 && w > 0 && h > 0);
        if (ok && hap) ok = (comp == 187 || comp == 171 || comp == 190 || comp == 174);
        if (ok && !hap) ok = (size >= (size_t)w * (size_t)h * 4);
        if (ok) {
            auto ff = std::make_shared<FirstFrame>();
            ff->w = w;
            ff->h = h;
            ff->hap = hap;
            ff->compression = comp;
            const size_t nbytes = hap ? size : (size_t)w * (size_t)h * 4;
            ff->data.assign((unsigned char*)lay->decresult->data, (unsigned char*)lay->decresult->data + nbytes);
            ff->acct = ff->data.size();
            ffbytes += (long long)ff->acct;
            cap->result = ff;
        }
    } catch (...) {
    }
    cap->done = true;
}

// put a cached frame on a freshly loaded layer's texture (main thread, GL)
static void ff_place(Layer *lay, const FirstFrame &ff) {
    if (ff.w <= 0 || ff.h <= 0 || ff.data.empty()) return;
    GLint intf = GL_RGBA8;
    if (ff.hap) {
        if (ff.compression == 187 || ff.compression == 171) intf = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
        else if (ff.compression == 190 || ff.compression == 174) intf = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        else return;
    }
    // the texture the layer has now goes back to the pool, as Layer::initialize() does
    if (lay->texture != (GLuint)-1) {
        mainprogram->add_to_texpool(lay->texture);
        lay->texture = -1;
    }
    GLuint tex = mainprogram->grab_from_texpool(ff.w, ff.h, intf);
    if (tex == (GLuint)-1) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
        if (ff.hap) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
            glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        }
        glTexStorage2D(GL_TEXTURE_2D, 1, intf, ff.w, ff.h);
        mainprogram->texintfmap[tex] = intf;
        mainprogram->texsizemap[tex] = {ff.w, ff.h};
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (ff.hap) {
        glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ff.w, ff.h, intf, (GLsizei)ff.data.size(), ff.data.data());
    }
    else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ff.w, ff.h, GL_RGBA, GL_UNSIGNED_BYTE, ff.data.data());
    }
    lay->texture = tex;
    lay->placeholdertex = true;
}

void shelf_apply_firstframes(ShelfCache *cache, Layer *lay) {
    if (!cache || !lay || cache->frames.empty() || !mainprogram->shelffirstframes) return;
    if (lay->filename != "" && (lay->type == ELEM_FILE || lay->type == ELEM_LAYER) && !lay->isclone &&
        lay->clonesetnr == -1) {
        auto it = cache->frames.find(lay->filename + "|" + std::to_string((int)lay->frame));
        if (it != cache->frames.end() && it->second) ff_place(lay, *it->second);
    }
    for (Layer *mask : lay->masks) shelf_apply_firstframes(cache, mask);
    for (int m = 0; m < 2; m++) {
        for (Effect *eff : lay->effects[m]) {
            for (Layer *mask : eff->masks) shelf_apply_firstframes(cache, mask);
        }
    }
}

// A layer that belongs to a Continue (launchtype 1) shelf element is being overwritten by another launch.  It stops
// where it is (only Catch up layers keep running) and the element resumes at exactly this frame when it is triggered
// again, so that frame is cached now.  Layers that are not overwritten need nothing: they play on.
void shelf_note_overwritten(Layer *lay) {
    if (!mainprogram->shelffirstframes || !lay || !lay->tagged || lay->filename == "") return;
    if (lay->type != ELEM_FILE && lay->type != ELEM_LAYER) return;
    for (int m = 0; m < 2; m++) {
        for (int b = 0; b < 4; b++) {
            for (ShelfElement *elem : mainprogram->shelves[m][b]->elements) {
                if (elem->launchtype != 1 || !elem->cache) continue;
                bool found = false;
                std::unordered_set<uint64_t> live;     // the layers the element has stored now
                for (auto &st : elem->stack_states) {
                    for (Layer *c : st.second.clayers) {
                        if (c == lay) found = true;
                    }
                    for (uint64_t id : st.second.layIds) live.insert(id);
                }
                if (!found) continue;

                ShelfCache *c = elem->cache.get();
                FFEntry e;
                e.file = lay->filename;
                e.frame = (int)lay->frame;
                {
                    std::lock_guard<std::mutex> lk(lay->decresult_mutex);
                    e.w = lay->decresult->width;
                    e.h = lay->decresult->height;
                }
                if (e.w <= 0 || e.h <= 0) {
                    e.w = lay->iw;
                    e.h = lay->ih;
                }
                if (e.w <= 0 || e.h <= 0) return;

                // earlier resume frames of layers the element does not hold any more are of no use
                for (auto it = c->resume.begin(); it != c->resume.end();) {
                    if (!live.count(it->first)) it = c->resume.erase(it);
                    else ++it;
                }
                c->resume[lay->layerId] = e;
                // frames no entry points at any more are let go
                std::unordered_set<std::string> keep;
                for (const FFEntry &x : c->entries) keep.insert(x.key());
                for (auto &r : c->resume) keep.insert(r.second.key());
                for (auto it = c->frames.begin(); it != c->frames.end();) {
                    if (!keep.count(it->first)) it = c->frames.erase(it);
                    else ++it;
                }
                c->ffdone = false;
                c->ffcapped = false;
                return;
            }
        }
    }
}

// the frames of elements in banks that are not on screen give way to the current banks
static void ff_evict_for(long long need) {
    for (int m = 0; m < 2; m++) {
        for (int b = 0; b < 4; b++) {
            if (b == mainmix->currbank[m]) continue;
            for (ShelfElement *elem : mainprogram->shelves[m][b]->elements) {
                ShelfCache *c = elem->cache.get();
                if (!c || c->frames.empty()) continue;
                c->frames.clear();
                c->ffdone = false;
                c->ffcapped = true;     // does not grab the room back before the next bank change
                if (ffbytes + need <= FF_CAP) return;
            }
        }
    }
}

static void shelf_ff_service() {
    // main thread, once per frame
    static int lastbank[2] = {-1, -1};
    static int ramwait = 0;
    static bool wasenabled = true;
    if (!mainprogram->shelffirstframes) {
        // master switch off: let go of every cached frame (a capture in flight finishes below and is dropped)
        if (wasenabled) {
            wasenabled = false;
            for (int m = 0; m < 2; m++) {
                for (int b = 0; b < 4; b++) {
                    for (ShelfElement *elem : mainprogram->shelves[m][b]->elements) {
                        if (!elem->cache) continue;
                        elem->cache->frames.clear();
                        elem->cache->fffailed.clear();
                        elem->cache->ffdone = false;
                        elem->cache->ffcapped = false;
                    }
                }
            }
            ffregistry.clear();
        }
        if (ffcur) {
            if (!ffcur->done) return;
            Layer *lay = ffcur->lay;
            lay->filename = "";
            lay->close();
            auto &el = mainprogram->errlays;
            el.erase(std::remove(el.begin(), el.end(), lay), el.end());
            ffcur.reset();
            ffcurcache.reset();
        }
        return;
    }
    wasenabled = true;
    bool changed = false;
    for (int m = 0; m < 2; m++) {
        if (lastbank[m] != mainmix->currbank[m]) {
            lastbank[m] = mainmix->currbank[m];
            changed = true;
        }
    }
    if (changed) {
        // the new current bank may take room from the others now: everything that was held back tries again
        for (int m = 0; m < 2; m++) {
            for (int b = 0; b < 4; b++) {
                for (ShelfElement *elem : mainprogram->shelves[m][b]->elements) {
                    if (elem->cache) elem->cache->ffcapped = false;
                }
            }
        }
    }

    if (ffcur) {
        const bool timedout = (std::chrono::steady_clock::now() - ffcur->start) > std::chrono::seconds(90);
        if (!ffcur->done && !timedout) return;      // one capture at a time
        if (ffcur->done) {
            Layer *lay = ffcur->lay;
            lay->filename = "";     // (not to put its texture in the pool)
            lay->close();
            auto &el = mainprogram->errlays;
            el.erase(std::remove(el.begin(), el.end(), lay), el.end());
        }
        // (a timed out capture leaves its layer to finish by itself)
        if (ffcur->result) {
            ffcurcache->frames[ffcur->key] = ffcur->result;
            ffregistry[ffcur->key] = ffcur->result;
        }
        else {
            ffcurcache->fffailed.insert(ffcur->key);
        }
        ffcur.reset();
        ffcurcache.reset();
    }

    if (ramwait > 0) {
        ramwait--;
        return;
    }

    bool stop = false;
    // tries to start one capture for this element; false when there is nothing (more) to do for it
    auto trycache = [&](ShelfElement *elem, bool current) -> bool {
        std::shared_ptr<ShelfCache> c = elem->cache;
        if (!c || c->path != elem->path || c->ffdone || c->ffcapped) return false;
        // the frames the file starts at, then the resume frames of overwritten Continue layers
        std::vector<FFEntry> todo = c->entries;
        for (auto &r : c->resume) todo.push_back(r.second);
        for (const FFEntry &e : todo) {
            const std::string key = e.key();
            if (c->frames.count(key) || c->fffailed.count(key)) continue;
            auto rit = ffregistry.find(key);
            if (rit != ffregistry.end()) {
                if (auto sp = rit->second.lock()) {
                    c->frames[key] = sp;    // another element has it already
                    continue;
                }
                ffregistry.erase(rit);
            }
            // checked at every single element load
            if (ff_free_ram() < FF_MINFREE) {
                ramwait = 120;
                stop = true;
                return false;
            }
            const long long need = (long long)e.w * (long long)e.h * 4;
            if (ffbytes + need > FF_CAP) {
                if (current) ff_evict_for(need);
                if (ffbytes + need > FF_CAP) {
                    c->ffcapped = true;
                    return false;
                }
            }
            auto cap = std::make_shared<FFCapture>();
            cap->lay = new Layer(true);
            cap->lay->type = ELEM_FILE;
            cap->file = e.file;
            cap->frame = e.frame;
            cap->key = key;
            cap->start = std::chrono::steady_clock::now();
            ffcur = cap;
            ffcurcache = c;
            std::thread(ff_capture_thread, cap).detach();
            return true;
        }
        c->ffdone = true;
        return false;
    };

    for (int pass = 0; pass < 2 && !stop; pass++) {
        for (int m = 0; m < 2 && !stop; m++) {
            for (int b = 0; b < 4 && !stop; b++) {
                const bool current = (b == mainmix->currbank[m]);
                if (current != (pass == 0)) continue;   // the current banks first
                for (ShelfElement *elem : mainprogram->shelves[m][b]->elements) {
                    if (trycache(elem, current)) return;
                    if (stop) return;
                }
            }
        }
    }
}

namespace {
    struct ShelfCacheJob {
        ShelfElement *elem;
        std::string path;
    };
    struct ShelfCacheDone {
        ShelfElement *elem;
        std::string path;
        std::shared_ptr<ShelfCache> cache;
    };
    std::mutex scmutex;
    std::condition_variable sccv;
    std::deque<ShelfCacheJob> scjobs;
    std::vector<ShelfCacheDone> scdone;
    bool scstarted = false;
    std::unordered_map<ShelfElement*, std::string> scfailed;    // main thread only: don't retry a path that failed

    void shelf_cache_worker() {
        while (true) {
            ShelfCacheJob job;
            {
                std::unique_lock<std::mutex> lk(scmutex);
                sccv.wait(lk, [] { return !scjobs.empty(); });
                job = scjobs.front();
                scjobs.pop_front();
            }
            std::shared_ptr<ShelfCache> c;
            try {
                c = build_shelf_cache(job.path);
            } catch (...) {
                c = nullptr;
            }
            std::lock_guard<std::mutex> lk(scmutex);
            scdone.push_back({job.elem, job.path, c});
        }
    }
}

void shelf_cache_service() {
    // main thread, once per frame
    {
        std::vector<ShelfCacheDone> finished;
        {
            std::lock_guard<std::mutex> lk(scmutex);
            finished.swap(scdone);
        }
        for (auto &d : finished) {
            d.elem->cachepending = false;
            if (d.cache) {
                if (d.elem->path == d.path) d.elem->cache = d.cache;    // else: the element changed meanwhile
            }
            else {
                scfailed[d.elem] = d.path;
            }
        }
    }

    auto consider = [](Shelf *shelf) {
        for (ShelfElement *elem : shelf->elements) {
            if (elem->type != ELEM_DECK && elem->type != ELEM_MIX) continue;
            if (elem->path == "" || elem->cachepending) continue;
            if (elem->cache) {
                if (elem->cache->path == elem->path) continue;
                elem->cache.reset();
            }
            auto it = scfailed.find(elem);
            if (it != scfailed.end()) {
                if (it->second == elem->path) continue;
                scfailed.erase(it);
            }
            elem->cachepending = true;
            {
                std::lock_guard<std::mutex> lk(scmutex);
                scjobs.push_back({elem, elem->path});
            }
            sccv.notify_one();
        }
    };

    if (!scstarted) {
        scstarted = true;
        std::thread(shelf_cache_worker).detach();
    }
    // the banks on screen first, the others (they can be triggered by OSC / timecode) after them
    for (int m = 0; m < 2; m++) {
        consider(mainprogram->shelves[m][mainmix->currbank[m]]);
    }
    for (int m = 0; m < 2; m++) {
        for (int b = 0; b < 4; b++) {
            if (b != mainmix->currbank[m]) consider(mainprogram->shelves[m][b]);
        }
    }

    shelf_ff_service();
}
// ------------------------------------------------------------------------------------------------

void nb_progress(Layer *lay)
{
	lay->scratch->value = 0.0f;
	lay->scratchtouch->value = 0.0f;
	lay->progress(!mainprogram->prevmodus, 0);
	lay->cnt_lpst();
	for (auto masklay : lay->masks)
	{
		nb_progress(masklay);
	}
	for (int m = 0; m < 2; m++)
	{
		for (auto eff : lay->effects[m])
		{
			for (auto effmasklay : eff->masks)
			{
				nb_progress(effmasklay);
			}
		}
	}
}

void Shelf::clear_preview() {
    // drag previews are only ever aliases (ShelfElement::previewtex), so clearing never touches a real texture
    for (ShelfElement* e : this->elements) e->previewtex = 0;
    if (this->prevpartner) {
        this->prevpartner->previewtex = 0;
        this->prevpartner = nullptr;
    }
}

void Shelf::end_walk() {
    if (this->walklay) {
        this->walklay->close();
        this->walklay = nullptr;
    }
    if (this->walktex != (GLuint)-1 && this->walktex != 0) {
        glDeleteTextures(1, &this->walktex);
    }
    this->walktex = -1;
    this->walksrc = -1;
    this->walkidx = -1;
}

void Shelf::draw_walk_popup() {
    // the walked content as a popup the size of the texture shown when dragging an element, the pointer at its bottom
    // left (shelf A) or bottom right (shelf B)
    const float bw = 0.3f;
    float px = mainprogram->xscrtovtx(mainprogram->mx) - 1.0f;
    float py = 1.0f - mainprogram->yscrtovtx(mainprogram->my);
    float x1 = this->side ? px - bw : px;
    float y1 = std::min(py, 1.0f - bw);
    auto svec = this->walklay->get_inside_offsets();
    mainprogram->frontbatch = true;
    float x = x1 + bw * svec[0];
    float y = y1 + bw * svec[1];
    float w = bw * (1.0f - 2.0f * svec[0]);
    float h = bw * (1.0f - 2.0f * svec[1]);
    // border and black backing first, then the content inside the border: transparent pixels show black, not the
    // border color
    draw_box(red, black, x, y, w, h, -1);
    draw_box(nullptr, black, x + 0.001f, y + 0.00185f, w - 0.002f, h - 0.0037f, this->walksrc);
    mainprogram->frontbatch = false;
}

void Shelf::walk_thumb(ShelfElement *elem, int idx) {
    // the mousewheel walks through the content of the hovered element, its thumbnail follows (and is saved with the shelf)
    if (elem->type != ELEM_FILE && elem->type != ELEM_IMAGE && !is_layerfile_type(elem->type)) return;
    if (this->walkidx != idx) {
        this->end_walk();
        this->walkidx = idx;
        this->walktype = elem->type;
        this->walklay = open_preview_layer(elem->path, this->walktype, this->walktex);
        if (this->walklay) {
            // continue from the frame the thumbnail shows
            this->walklay->frame = std::min(std::max(elem->thumbframe, 0.0f), std::max(this->walklay->numf - 1.0f, 0.0f));
        }
    }
    if (!this->walklay) return;     // single frame content: nothing to walk through, the wheel is left alone
    GLuint src = step_preview_layer(this->walklay, this->walktype, this->walktex, mainprogram->mousewheel);
    mainprogram->mousewheel = 0.0f;
    elem->thumbframe = this->walklay->frame;
    this->walksrc = src;
    if (src == (GLuint)-1 || src == 0) return;
    auto svec = this->walklay->get_inside_offsets();
    mainprogram->add_to_texpool(elem->tex);
    elem->tex = copy_tex(src, 192, 108, false, (int)(svec[0] * 192.0f), (int)(svec[1] * 108.0f));
    if (elem->jpegpath == "") {
        elem->jpegpath = find_unused_filename(basename(elem->path), mainprogram->temppath, ".jpg");
    }
    save_thumb(elem->jpegpath, elem->tex);
}

void Shelf::handle() {
    // draw shelves and handle shelves
    if (!mainprogram->dragbinel) {
        // nothing is being dragged (anymore): make sure no preview lingers, whatever ended the drag
        this->clear_preview();
        this->prevnum = -1;
    }
    auto relp = [](const std::string& p) {
        return safe_relative(p, mainprogram->project->binsdir);
    };
    int inelem = -1;
    for (int i = 0; i < 16; i++) {
        ShelfElement* elem = this->elements[i];
        GLuint dtex = elem->previewtex ? elem->previewtex : elem->tex;
        // border coloring according to element type
    	float buw = this->buttons[i]->box->vtxcoords->w;
    	this->buttons[i]->box->vtxcoords->w = 0.0075f;
        if (is_layerfile_type(elem->type)) {
            draw_box(orange, orange, this->buttons[i]->box, -1);
        }
        else if (elem->type == ELEM_DECK) {
            draw_box(purple, purple, this->buttons[i]->box, -1);
        }
        else if (elem->type == ELEM_MIX) {
            draw_box(green, green, this->buttons[i]->box, -1);
        }
        else if (elem->type == ELEM_IMAGE) {
            draw_box(yellow, yellow, this->buttons[i]->box, -1);
        }
        else {
            draw_box(grey, grey, this->buttons[i]->box, -1);
        }
    	this->buttons[i]->box->vtxcoords->w = buw;
    	if (is_layerfile_type(elem->type)) {
    		draw_box(nullptr, orange, this->buttons[i]->box->vtxcoords->x1 + 0.0075f, this->buttons[i]->box->vtxcoords->y1, this->buttons[i]->box->vtxcoords->w - 0.0075f, this->buttons[i]->box->vtxcoords->h - 0.0075f, dtex);
    	}
    	else if (elem->type == ELEM_DECK) {
    		draw_box(nullptr, purple, this->buttons[i]->box->vtxcoords->x1 + 0.0075f, this->buttons[i]->box->vtxcoords->y1, this->buttons[i]->box->vtxcoords->w - 0.0075f, this->buttons[i]->box->vtxcoords->h - 0.0075f, dtex);
    	}
    	else if (elem->type == ELEM_MIX) {
    		draw_box(nullptr, green, this->buttons[i]->box->vtxcoords->x1 + 0.0075f, this->buttons[i]->box->vtxcoords->y1, this->buttons[i]->box->vtxcoords->w - 0.0075f, this->buttons[i]->box->vtxcoords->h - 0.0075f, dtex);
    	}
    	else if (elem->type == ELEM_IMAGE) {
    		draw_box(nullptr, white, this->buttons[i]->box->vtxcoords->x1 + 0.0075f, this->buttons[i]->box->vtxcoords->y1, this->buttons[i]->box->vtxcoords->w - 0.0075f, this->buttons[i]->box->vtxcoords->h - 0.0075f, dtex);
    	}
    	else {
    		draw_box(nullptr, grey, this->buttons[i]->box->vtxcoords->x1 + 0.0075f, this->buttons[i]->box->vtxcoords->y1, this->buttons[i]->box->vtxcoords->w - 0.0075f, this->buttons[i]->box->vtxcoords->h - 0.0075f, dtex);
    	}

        // draw small icons for choice of launch play type of this video
	    {
		    BoxRoundness round(mainprogram->paramroundness * 2.0f);
        	if (elem->launchtype == 0) {
        		draw_box(nullptr, yellow, elem->sbox, -1);
        	}
        	else {
        		draw_box(white, black, elem->sbox, -1);
        	}
        	if (elem->launchtype == 1) {
        		draw_box(nullptr, red, elem->pbox, -1);
        	}
        	else {
        		draw_box(white, black, elem->pbox, -1);
        	}
        	if (elem->launchtype == 2) {
        		draw_box(nullptr, darkblue, elem->cbox, -1);
        	}
        	else {
        		draw_box(white, black, elem->cbox, -1);
        	}
	    }
        bool cond = elem->button->box->in(); // trigger before launchtype boxes, to get the right tooltips
        if (elem->sbox->in()) {
            if (mainprogram->leftmouse) {
                // video restarts at each trigger
                elem->launchtype = 0;
            }
        }
        if (elem->pbox->in()) {
            if (mainprogram->leftmouse) {
                // video pauses when gone, continues when triggered again
                elem->launchtype = 1;
            }
        }
        if (elem->cbox->in()) {
            if (mainprogram->leftmouse) {
                // video keeps on running in background (at least, its frame numbers are counted!)
                elem->launchtype = 2;
            }
        }

        // set prevtime to now for elements with launchtype 0; advance nblayers for launchtype 2
        for (auto& [skey, sstate] : elem->stack_states) {
            for (int j = 0; j < sstate.clayers.size(); j++) {
                //sstate.clayers[j]->prevtime = std::chrono::high_resolution_clock::now();
            }
            for (int j = 0; j < sstate.nblayers.size(); j++) {
                //sstate.nblayers[j]->vidopen = false;
                //sstate.nblayers[j]->layers = &sstate.nblayers;
            	nb_progress(sstate.nblayers[j]);
            }
        }

        if (cond) {
            // mouse over this element
            if (elem->name == "") {
                elem->name = remove_extension(basename(elem->path));
            }
            // the name stands in the bank row: shelf A right of the Bank 4 button, up to the TIMECODE button;
            // shelf B right of the MAPPING button, up to the Bank 1 button.  It is cut off at the end of that space
            float namex, namemaxw;
            if (this->side == 0) {
                namex = -1.0f + 4 * 0.08f + 0.01f;
                namemaxw = mainprogram->timecodebut->box->vtxcoords->x1 - 0.01f - namex;
            } else {
                namex = mainprogram->projmapbut->box->vtxcoords->x1 + mainprogram->projmapbut->box->vtxcoords->w + 0.01f;
                namemaxw = (-1.0f + 1.68f) - 0.01f - namex;
            }
            std::string shownname = elem->name;
            {
                // measure offscreen (the texture of that measuring is deleted again if the name is cut)
                std::vector<float> wvec = render_text(elem->name, white, 3.0f, 3.0f, 0.00045f, 0.00075f);
                if (textwvec_total(wvec) > namemaxw) {
                    mainprogram->delete_text(elem->name);
                    float total = 0.0f;
                    size_t nchars = 0;
                    while (nchars < wvec.size() && total + wvec[nchars] <= namemaxw) {
                        total += wvec[nchars];
                        nchars++;
                    }
                    // cut after nchars characters (UTF-8 aware)
                    size_t bytepos = 0;
                    for (size_t c = 0; c < nchars && bytepos < shownname.size(); c++) {
                        bytepos++;
                        while (bytepos < shownname.size() && (((unsigned char) shownname[bytepos]) & 0xC0) == 0x80) bytepos++;
                    }
                    shownname = shownname.substr(0, bytepos);
                }
            }
            render_text(shownname, white, namex, -1.0f + 4.0f * (0.1f * (glob->w / glob->h) / (1920.0f / 1080.0f)) + 0.01f, 0.00045f, 0.00075f);
            if (elem->quantbeats > 0.0f) {
                // the quantize launch setting, in white over the bottom of the thumbnail
                Boxx *tb = this->buttons[i]->box;
                render_text(Program::beats_label(elem->quantbeats), white, tb->vtxcoords->x1 + 0.0125f, tb->vtxcoords->y1 + 0.007f, 0.0004f, 0.00065f);
            }
            if (mainprogram->dropfiles.size() && !mainprogram->openfilesshelf) {
                // SDL drag'n'drop (dropfiles is emptied every frame, so this takes each drop exactly once; skipped
                // while a previous drop is still being loaded, so its paths aren't mixed with the new ones)
                {
                    std::lock_guard<std::mutex> lock(mainprogram->pathmutex);
                    mainprogram->path = mainprogram->dropfiles[0];
                    mainprogram->paths.clear();     // no leftovers of an earlier, unfinished open
                    for (char *df : mainprogram->dropfiles) {
                        mainprogram->paths.push_back(df);
                    }
                    mainprogram->pathto = "OPENFILESSHELF";
                    mainprogram->counting = 0;
                }
                mainmix->mouseshelf = this;
                mainmix->mouseshelfelem = i;
            }
            inelem = i;
            if (mainprogram->mousewheel && !mainprogram->dragbinel && elem->path != "") {
                this->walk_thumb(elem, i);
            }
            if (this->walkidx == i && this->walklay && this->walksrc != (GLuint)-1 && this->walksrc != 0 && !mainprogram->dragbinel) {
                // popup of the walked content, for as long as this element stays hovered
                this->draw_walk_popup();
            }
            if (mainprogram->doubleleftmouse && elem->path != "") {
                // doubleclick loads elem in currlay layer slots (nothing to load from an empty slot)
                mainprogram->shelfdragelem = elem;
                mainprogram->shelfdragnum = i;
                mainprogram->doubleleftmouse = false;
                mainprogram->doublemiddlemouse = false;
                mainprogram->leftmouse = false;
                mainprogram->leftmousedown = false;
                mainprogram->middlemouse = false;
                mainprogram->middlemousedown = false;
                mainprogram->dragbinel = new BinElement;
                mainprogram->dragbinel->path = elem->path;
                mainprogram->dragbinel->name = elem->name;
                mainprogram->dragbinel->relpath = relp(elem->path);
                mainprogram->dragbinel->type = elem->type;
                mainprogram->dragbinel->launchtype = elem->launchtype;
                mainprogram->dragbinel->tex = elem->tex;
                mainprogram->shelf_triggering(elem, mainmix->currlay[!mainprogram->prevmodus]->deck);
                mainprogram->lpstelem = elem;
                enddrag();
            }
            else if (mainprogram->leftmouse) {
                mainprogram->recundo = false;
            }
            if (mainprogram->rightmouse) {
                if (mainprogram->dragbinel) {
                    if (mainprogram->shelfdragelem) {
                        // rightclick while dragging a shelf element: cancel the drag, everything stays as it was
                        this->clear_preview();
                        this->prevnum = -1;
                        mainprogram->shelfdragelem = nullptr;
                        enddrag();
                    }
                }
            }
            this->newnum = i;
            mainprogram->inshelf = this->side;
            if (mainprogram->dragbinel && mainprogram->layerdragmenu->state != 2) {
                // Preview of a drop: show the dragged texture in this element, and (when dragging a shelf element)
                // this element's texture in the element being dragged.  Only non-owning aliases are used, the real
                // textures of the elements are never swapped/copied until the drop actually happens.
                // Reasserted every frame, so another shelf clearing its own previews can't wipe this one.
                if (i != this->prevnum) this->clear_preview();
                elem->previewtex = mainprogram->dragbinel->tex;
                if (mainprogram->shelfdragelem && mainprogram->shelfdragelem != elem) {
                    mainprogram->shelfdragelem->previewtex = elem->tex;
                    this->prevpartner = mainprogram->shelfdragelem;
                }
                this->prevnum = i;
            }
            if (mainprogram->leftmousedown) {
                if (!elem->sbox->in() && !elem->pbox->in() && !elem->cbox->in()) {
                    if (!mainprogram->dragbinel) {
                        // user starts dragging this element
                        if (elem->path != "") {
                            mainprogram->shelfmx = mainprogram->mx;
                            mainprogram->shelfmy = mainprogram->my;
                            mainprogram->shelfdragelem = elem;
                            mainprogram->shelfdragnum = i;
                            mainprogram->leftmousedown = false;
                            mainprogram->dragbinel = new BinElement;
                            mainprogram->dragbinel->path = elem->path;
                            mainprogram->dragbinel->name = elem->name;
                            mainprogram->dragbinel->relpath = relp(elem->path);
                            mainprogram->dragbinel->type = elem->type;
                            mainprogram->dragbinel->launchtype = elem->launchtype;
                            mainprogram->dragbinel->tex = elem->tex;
                        }
                    }
                }
            }
            else if (mainprogram->lmover) {
                // user drops file/layer/deck/mix in this element
                // (shelfmx/shelfmy are only set when a drag starts in a shelf, so only compare them then)
                if (!mainprogram->shelfdragelem || mainprogram->mx != mainprogram->shelfmx || mainprogram->my != mainprogram->shelfmy) {
                    if (mainprogram->dragbinel) {
                        if (elem != mainprogram->shelfdragelem) {
                            this->clear_preview();
                            std::string newpath;
                            std::string extstr = "";
                            if (is_layerfile_type(mainprogram->dragbinel->type)) {
                                extstr = ".layer";
                            } else if (mainprogram->dragbinel->type == ELEM_DECK) {
                                extstr = ".deck";
                            } else if (mainprogram->dragbinel->type == ELEM_MIX) {
                                extstr = ".mix";
                            }
                            if (extstr != "" && !mainprogram->shelfdragelem) {
                                // (a move between shelf elements just swaps the paths, no new file wanted)
                                std::string base = basename(mainprogram->dragbinel->path);
                                newpath = find_unused_filename("shelf_" + base,
                                                               mainprogram->project->shelfdir + this->basepath + "/",
                                                               extstr);
                                copy_file(mainprogram->dragbinel->path, newpath);
                                mainprogram->dragbinel->path = newpath;
                                mainprogram->dragbinel->relpath = relp(newpath);
                            }
                            if (mainprogram->shelfdragelem) {
                                std::swap(elem->path, mainprogram->shelfdragelem->path);
                                std::swap(elem->name, mainprogram->shelfdragelem->name);
                                std::swap(elem->jpegpath, mainprogram->shelfdragelem->jpegpath);
                                std::swap(elem->type, mainprogram->shelfdragelem->type);
                                std::swap(elem->launchtype, mainprogram->shelfdragelem->launchtype);
                                std::swap(elem->quantbeats, mainprogram->shelfdragelem->quantbeats);
                                std::swap(elem->thumbframe, mainprogram->shelfdragelem->thumbframe);
                            } else
                            {
	                            if (!mainmix->moving)
	                            {
		                            elem->path = mainprogram->dragbinel->path;
	                            	elem->name = mainprogram->dragbinel->name;
	                            	elem->type = mainprogram->dragbinel->type;
	                            	elem->launchtype = mainprogram->dragbinel->launchtype;
	                            	elem->quantbeats = 0.0f; elem->thumbframe = 0.0f;
	                            	elem->stack_states.clear();
	                            }
                            	else if (mainprogram->dragbinel->type == ELEM_NDI || mainprogram->dragbinel->type == ELEM_LIVE)
                            	{
                            		elem->path = mainprogram->dragbinel->path;
                            		elem->name = mainprogram->dragbinel->name;
                            		if (mainprogram->dragbinel->name == "") {
                            			elem->name = remove_extension(basename(elem->path));
                            		}
                            		elem->type = mainprogram->dragbinel->type;
                            		elem->launchtype = mainprogram->dragbinel->launchtype;
                            		elem->quantbeats = 0.0f; elem->thumbframe = 0.0f;
                            		mainprogram->add_to_texpool(elem->tex);
                            		elem->tex = copy_tex(mainprogram->dragbinel->tex);
                            		// (a layer file like any other: it has a thumbnail file to be saved with the shelf)
                            		elem->jpegpath = find_unused_filename(basename(elem->path), mainprogram->temppath, ".jpg");
                            		save_thumb(elem->jpegpath, elem->tex);
                            		elem->stack_states.clear();
                            		elem->kill_clayers();
                            		this->prevnum = -1;

                            		mainprogram->lmover = false;
                            		if (mainprogram->draglay) mainprogram->draglay->vidmoving = false;
                            		mainmix->moving = nullptr;
                            		enddrag();

                            		return;
                            	}
                            	else
                            	{
                            		// The menu (see Program::handle_layerdragmenu code in start.cpp) expects tex = preview
                            		// of the dropped thing, oldtex = the original, so it can restore it on cancel.
                            		if (elem->oldtex != (GLuint)-1) mainprogram->add_to_texpool(elem->oldtex);
                            		elem->oldtex = elem->tex;
                            		elem->tex = copy_tex(mainprogram->dragbinel->tex);
                            		this->prevnum = -1;
                            		mainprogram->layerdragmenu->state = 2;
                            		mainprogram->layerdragmenu->menux = mainprogram->mx;
                            		mainprogram->layerdragmenu->menuy = mainprogram->my;
                            		mainprogram->layerdragshelfelem = elem;
                            		mainprogram->layerdragshelf = this;
                            		mainprogram->lmover = false;
                            		return;
                            	}
                            }
                            if (mainprogram->shelfdragelem) {
                                // the two elements simply exchange their (owned) textures
                                std::swap(elem->tex, mainprogram->shelfdragelem->tex);
                            }
                            else {
                                mainprogram->add_to_texpool(elem->tex);
                                elem->tex = copy_tex(mainprogram->dragbinel->tex);
                            }
                            elem->jpegpath = find_unused_filename(basename(elem->path), mainprogram->temppath, ".jpg");
                            save_thumb(elem->jpegpath, elem->tex);
                            this->prevnum = -1;
                            elem->kill_clayers();
                            if (mainprogram->shelfdragelem) mainprogram->shelfdragelem->kill_clayers();
                            mainprogram->shelfdragelem = nullptr;
                            mainprogram->rightmouse = true;
                            binsmain->handle(0);
                            enddrag();
                            mainprogram->rightmouse = false;

                            return;
                        }
                        else enddrag();
                    }
                }
            }
            if (mainprogram->menuactivation) {
                mainprogram->shelfmenu->state = 2;
                mainmix->mouseshelf = this;
                mainmix->mouseshelfelem = i;
                mainprogram->menuactivation = false;
            }
        }
    }

    if (this->walkidx != -1 && (inelem != this->walkidx || mainprogram->dragbinel)) {
        // the mouse left the element that was being walked
        this->end_walk();
    }
	if (inelem > -1 && mainprogram->dragbinel) {
        mainprogram->dragout[this->side] = false;
        mainprogram->dragout[!this->side] = true;
    }
    if (inelem == -1) {
        // mouse not over this shelf: remove its drag preview.  Not tied to dragout[], which the other shelf
        // may already have set this frame (that used to leave the preview behind).
        if (this->prevnum != -1 || this->prevpartner) {
            this->clear_preview();
            this->prevnum = -1;
        }
        if (!mainprogram->dragout[this->side] && mainprogram->dragbinel && mainprogram->layerdragmenu->state != 2) {
            mainprogram->dragout[this->side] = true;
        }
    }
}


// ---------------------------------------------------------------------------------------------
// GPU colour conversion: the decoder's YUV planes are uploaded as they are and one shader pass
// writes the RGBA picture into the layer's texture.  It does the whole job sws_scale + the CPU
// HDR table + rotate_rgba do for the other consumers of a decoded frame.
// ---------------------------------------------------------------------------------------------
static std::atomic<bool> yuv_shader_failed{false};

static const char* YUV_VS = R"GLSL(
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

static const char* YUV_FS = R"GLSL(
uniform sampler2D tY;
uniform sampler2D tU;
uniform sampler2D tV;
uniform sampler2D tA;
uniform vec2 outSize;
uniform int rot;            // degrees clockwise
uniform bool wide;          // 9..16 bit: low byte in r, high byte in g
uniform bool semi;          // NV12 / P010: tU holds U and V interleaved
uniform bool hasAlpha;
uniform vec2 cScale;        // luma texture coordinate -> chroma texture coordinate
uniform vec2 cOffset;
uniform vec3 codeOffset;    // Y, U, V zero levels and ranges, in code values
uniform vec3 codeRange;
uniform float alphaMax;
uniform vec4 coeff;         // Cr->R, Cb->G, Cr->G, Cb->B
uniform int hdr;            // 0 = SDR, 1 = PQ, 2 = HLG
uniform bool wideGamut;     // HDR in BT.2020 primaries
uniform float peak;         // HDR: peak brightness, 1.0 = 203 nits
uniform bool hdrOut;        // float target: keep what is brighter than white
uniform float hdrScale;     // ... 203 nits / the nits of 1.0 there (HdrPresent::reference_nits)
out vec4 FragColor;

// linear light (1.0 = SDR white) -> the sRGB curve, continued above 1.0 (HdrPresent decodes it)
vec3 extended(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

float code(sampler2D s, vec2 tc) {
    vec2 t = texture(s, tc).rg;
    return wide ? dot(t, vec2(255.0, 65280.0)) : t.r * 255.0;
}

// HDR -> SDR, the same curves as tonemap_hdr() in mixer.cpp
// signal -> linear light, 1.0 = SDR reference white (203 nits)
float toLinear(float v) {
    float nits;
    if (hdr == 1) {
        float p = pow(v, 1.0 / 78.84375);
        float den = 18.8515625 - 18.6875 * p;
        nits = 10000.0 * pow(den > 0.0 ? max(p - 0.8359375, 0.0) / den : 0.0, 1.0 / 0.1593017578125);
    } else {
        float e = (v <= 0.5) ? (v * v) / 3.0 : (exp((v - 0.55991073) / 0.17883277) + 0.28466892) / 12.0;
        nits = 1000.0 * pow(e, 1.2);
    }
    return nits / 203.0;
}

// highlight roll off (the brightest channel, hue kept) and display gamma
vec3 display(vec3 x) {
    float m = max(x.r, max(x.g, x.b));
    if (m > 0.75) {
        float white = max(peak, 1.0);
        float u = (min(m, white) - 0.75) / 0.25;
        float uw = (white - 0.75) / 0.25;
        x *= (0.75 + 0.25 * u * (1.0 + u / (uw * uw)) / (1.0 + u)) / m;
    }
    return pow(clamp(x, 0.0, 1.0), vec3(1.0 / 2.2));
}

void main() {
    // row 0 of the planes and of the target are both the top of the picture: no flipping
    vec2 d = gl_FragCoord.xy / outSize;
    vec2 tc = d;
    if (rot == 90) tc = vec2(d.y, 1.0 - d.x);
    else if (rot == 180) tc = 1.0 - d;
    else if (rot == 270) tc = vec2(1.0 - d.y, d.x);
    vec2 ctc = tc * cScale + cOffset;

    vec2 uv;
    if (semi) {
        vec4 t = texture(tU, ctc);
        uv = wide ? vec2(dot(t.rg, vec2(255.0, 65280.0)), dot(t.ba, vec2(255.0, 65280.0)))
                  : t.rg * 255.0;
    } else {
        uv = vec2(code(tU, ctc), code(tV, ctc));
    }
    vec3 yuv = (vec3(code(tY, tc), uv) - codeOffset) / codeRange;
    vec3 rgb = vec3(yuv.x + coeff.x * yuv.z,
                    yuv.x + coeff.y * yuv.y + coeff.z * yuv.z,
                    yuv.x + coeff.w * yuv.y);
    rgb = clamp(rgb, 0.0, 1.0);
    if (hdr != 0) {
        vec3 light = vec3(toLinear(rgb.r), toLinear(rgb.g), toLinear(rgb.b));
        // BT.2020 -> BT.709 primaries (BT.2087), in linear light; colours outside 709 are clipped
        if (wideGamut) light = max(mat3( 1.660491, -0.124550, -0.018151,
                                        -0.587641,  1.132900, -0.100579,
                                        -0.072850, -0.008349,  1.118730) * light, 0.0);
        rgb = hdrOut ? extended(light * hdrScale) : display(light);
    }
    FragColor = vec4(rgb, hasAlpha ? clamp(code(tA, tc) / alphaMax, 0.0, 1.0) : 1.0);
}
)GLSL";

// 4:2:0 with interleaved chroma, what hardware decoders deliver.  P010 / P016 keep their value in
// the high bits, so they read as 16 bit.
static bool yuv_semi_planar(int format) {
    return format == AV_PIX_FMT_NV12 || format == AV_PIX_FMT_P010LE || format == AV_PIX_FMT_P016LE;
}

bool yuv_gpu_supported(const AVFrame *frame) {
    // planar little-endian YUV(A), 8 to 16 bit: what the H.264 / HEVC / VP9 / AV1 / MPEG-2 /
    // ProRes / DNxHD / MJPEG decoders deliver
    if (yuv_shader_failed || !frame || !frame->data[0]) return false;
    if (yuv_semi_planar(frame->format)) {
        const int bytes = frame->format == AV_PIX_FMT_NV12 ? 1 : 2;
        // the upload needs whole pixels: a chroma pair is two samples
        return frame->data[1] && frame->linesize[0] > 0 && frame->linesize[1] > 0 &&
               frame->linesize[0] % bytes == 0 && frame->linesize[1] % (2 * bytes) == 0;
    }
    const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get((AVPixelFormat)frame->format);
    if (!desc || !(desc->flags & AV_PIX_FMT_FLAG_PLANAR)) return false;
    if (desc->flags & (AV_PIX_FMT_FLAG_RGB | AV_PIX_FMT_FLAG_BE | AV_PIX_FMT_FLAG_HWACCEL)) return false;
    if (desc->nb_components < 3 || desc->log2_chroma_w > 1 || desc->log2_chroma_h > 1) return false;
    int depth = desc->comp[0].depth;
    if (depth < 8 || depth > 16) return false;
    int bytes = depth > 8 ? 2 : 1;
    for (int i = 0; i < desc->nb_components; i++) {
        const AVComponentDescriptor &c = desc->comp[i];
        if (c.plane != i || c.step != bytes || c.shift != 0 || c.depth != depth) return false;
        // the upload needs rows that are a whole number of pixels, top row first
        if (!frame->data[i] || frame->linesize[i] <= 0 || frame->linesize[i] % bytes) return false;
    }
    return true;
}

// DXV: the unpacked block-compressed textures are sampled by the GPU and written out as RGBA
static const char* DXV_FS = R"GLSL(
uniform sampler2D tY;       // colour (DXT), or luma (+ alpha)
uniform sampler2D tU;       // Co / Cg
uniform vec2 outSize;
uniform vec2 codedSize;     // textures are aligned to blocks, the picture is their top left part
uniform int kind;           // DxvFrame::Kind
uniform bool hdrMap;        // Hap HDR made from HDR video
uniform bool wideGamut;     // ... in BT.2020 primaries
uniform float peak;         // ... peak brightness, 1.0 = 203 nits
uniform bool hdrOut;        // float target: keep what is brighter than white
uniform float hdrScale;     // ... 203 nits / the nits of 1.0 there
out vec4 FragColor;

// linear light (1.0 = SDR white) -> the sRGB curve, continued above 1.0
vec3 extended(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main() {
    // row 0 of the textures and of the target are both the top of the picture
    vec2 tc = gl_FragCoord.xy / codedSize;
    vec4 t = texture(tY, tc);
    if (kind == 0) {
        FragColor = vec4(t.rgb, 1.0);
    } else if (kind == 1) {
        // stored premultiplied, layers expect straight alpha
        FragColor = vec4(t.a > 0.0 ? min(t.rgb / t.a, 1.0) : t.rgb, t.a);
    } else if (kind == 4 || kind == 5) {
        // Hap Q: scaled YCoCg, with Co/Cg in r/g, the scale in b and Y in a
        float scale = t.b * (255.0 / 8.0) + 1.0;
        vec2 c = (t.rg - 128.0 / 255.0) / scale;
        vec3 rgb = vec3(t.a + c.x - c.y, t.a + c.y, t.a - c.x - c.y);
        FragColor = vec4(clamp(rgb, 0.0, 1.0), kind == 5 ? texture(tU, tc).r : 1.0);
    } else if (kind == 6) {
        FragColor = vec4(t.rrr, 1.0);       // alpha-only clips show as grey
    } else if (kind == 7) {
        FragColor = t;
    } else if (kind >= 8 && hdrMap) {
        // 1.0 = 203 nits: the same highlight roll off as HDR video gets (YUV_FS)
        vec3 x = max(t.rgb, 0.0);
        if (wideGamut) x = max(mat3( 1.660491, -0.124550, -0.018151,
                                    -0.587641,  1.132900, -0.100579,
                                    -0.072850, -0.008349,  1.118730) * x, 0.0);
        if (hdrOut) {
            FragColor = vec4(extended(x * hdrScale), 1.0);
            return;
        }
        float m = max(x.r, max(x.g, x.b));
        if (m > 0.75) {
            float white = max(peak, 1.0);
            float u = (min(m, white) - 0.75) / 0.25;
            float uw = (white - 0.75) / 0.25;
            x *= (0.75 + 0.25 * u * (1.0 + u / (uw * uw)) / (1.0 + u)) / m;
        }
        FragColor = vec4(pow(clamp(x, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
    } else if (kind >= 8) {
        // Hap HDR from elsewhere holds linear light: the sRGB curve, clipped to SDR unless the target is float
        vec3 c = max(t.rgb, 0.0);
        if (!hdrOut) c = min(c, 1.0);
        FragColor = vec4(extended(c), 1.0);
    } else {
        vec2 cocg = texture(tU, tc).rg - 128.0 / 255.0;
        vec3 rgb = vec3(t.r + cocg.x - cocg.y, t.r + cocg.y, t.r - cocg.x - cocg.y);
        FragColor = vec4(clamp(rgb, 0.0, 1.0), kind == 3 ? t.g : 1.0);
    }
}
)GLSL";

#ifndef GL_COMPRESSED_RED_RGTC1
#define GL_COMPRESSED_RED_RGTC1 0x8DBB
#define GL_COMPRESSED_RG_RGTC2 0x8DBD
#endif
#ifndef GL_COMPRESSED_RGBA_BPTC_UNORM
#define GL_COMPRESSED_RGBA_BPTC_UNORM 0x8E8C
#define GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT 0x8E8E
#define GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT 0x8E8F
#endif

static std::atomic<bool> dxv_shader_failed{false};
static std::atomic<bool> dxv_no_rgtc{false};      // GLES without the extension: no high quality DXV

bool dxv_gpu_supported(const DxvFrame &frame) {
    if (dxv_shader_failed) return false;
    return !(dxv_no_rgtc && (frame.kind == DxvFrame::YCG6 || frame.kind == DxvFrame::YG10));
}

// like yuv_upload_plane(), for a block-compressed texture
static void dxv_upload_plane(int unit, int w, int h, GLenum format, const uint8_t *data, size_t size) {
    static std::map<std::tuple<int, int, int, GLenum>, GLuint> planes;
    glActiveTexture(GL_TEXTURE0 + unit);
    GLuint &tex = planes[std::make_tuple(unit, w, h, format)];
    if (!tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, (GLsizei)size, data);
    } else {
        glBindTexture(GL_TEXTURE_2D, tex);
        glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, format, (GLsizei)size, data);
    }
}

static GLuint yuv_build_program(const char* fragment) {
#ifdef USE_GLES
    const char* header = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
#else
    const char* header = "#version 430 core\n";
#endif
    auto compile = [header](GLenum type, const char* source) -> GLuint {
        GLuint shader = glCreateShader(type);
        const char* sources[] = { header, source };
        glShaderSource(shader, 2, sources, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048] = "";
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            printf("YUV conversion shader compile log %s\n", log);
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    };
    GLuint vs = compile(GL_VERTEX_SHADER, YUV_VS);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment);
    GLuint program = 0;
    if (vs && fs) {
        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048] = "";
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            printf("YUV conversion shader linker log %s\n", log);
            glDeleteProgram(program);
            program = 0;
        }
    }
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    return program;
}

// Upload one plane into a texture shared by all layers with the same plane size: the conversion
// uses it right away, so nothing has to be kept per layer.  Binds it on texture unit `unit`.
// `channels` is the number of bytes per texel: 1, 2 or 4.
static void yuv_upload_plane(int unit, int w, int h, int channels, const uint8_t *data, int linesize) {
    static std::map<std::tuple<int, int, int, int>, GLuint> planes;
    glActiveTexture(GL_TEXTURE0 + unit);
    GLuint &tex = planes[std::make_tuple(unit, w, h, channels)];
    GLenum format = channels == 1 ? GL_RED : (channels == 2 ? GL_RG : GL_RGBA);
    GLint internal = channels == 1 ? GL_R8 : (channels == 2 ? GL_RG8 : GL_RGBA8);
    if (!tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, GL_UNSIGNED_BYTE, nullptr);
    } else {
        glBindTexture(GL_TEXTURE_2D, tex);
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, linesize / channels);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, format, GL_UNSIGNED_BYTE, data);
}

bool yuv_to_texture(Layer *lay, GLuint tex) {
    // a reference of our own: the decode thread can publish the next picture while we upload
    static AVFrame *frame = av_frame_alloc();
    int ow, oh, rotation;
    std::shared_ptr<DxvFrame> dxv;
    {
        std::lock_guard<std::mutex> lock(lay->decresult_mutex);
        if (!lay->decresult->yuv) return false;
        dxv = lay->decresult->dxv;
        if (!dxv) {
            if (!lay->decresult->yuvframe || !lay->decresult->yuvframe->data[0]) return true;
            av_frame_unref(frame);
            if (av_frame_ref(frame, lay->decresult->yuvframe) < 0) return true;
        }
        ow = lay->decresult->width;
        oh = lay->decresult->height;
        rotation = lay->decresult->rotation;
    }

    static GLuint program = 0;      // shared between GL contexts, unlike VAOs and FBOs
    static GLuint dxvprogram = 0;
    static struct {
        GLint outSize, codedSize, kind, hdrMap, wideGamut, peak, hdrOut, hdrScale;
    } dxvloc;
    static struct {
        GLint outSize, rot, wide, semi, hasAlpha, cScale, cOffset, codeOffset, codeRange, alphaMax, coeff, hdr,
              wideGamut, peak, hdrOut, hdrScale;
    } loc;
    const float hdrScale = 203.0f / HdrPresent::reference_nits();

    // only a float texture can hold values above white: thumbnails and the like stay tone mapped
    GLint hdrOut = 0;
#ifndef USE_GLES
    if (mainprogram->hdroutput) {
        GLint format = 0;
        glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        hdrOut = format == GL_RGBA16F;
    }
#endif

    // remember everything that is changed below
    GLint oprogram, ovao, odraw, oread, oactive, ounpack, orowlen, oalign, oskippix, oskiprows, oviewport[4], otex[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &oprogram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &ovao);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &odraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oread);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oactive);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &ounpack);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &orowlen);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &oalign);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &oskippix);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &oskiprows);
    glGetIntegerv(GL_VIEWPORT, oviewport);
    for (int i = 0; i < 4; i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &otex[i]);
    }
    GLboolean oblend = glIsEnabled(GL_BLEND);
    GLboolean oscissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean odepth = glIsEnabled(GL_DEPTH_TEST);

    auto restore = [&]() {
        if (oblend) glEnable(GL_BLEND);
        if (oscissor) glEnable(GL_SCISSOR_TEST);
        if (odepth) glEnable(GL_DEPTH_TEST);
        for (int i = 0; i < 4; i++) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, otex[i]);
        }
        glActiveTexture(oactive);
        glBindVertexArray(ovao);
        glUseProgram(oprogram);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, odraw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, oread);
        glViewport(oviewport[0], oviewport[1], oviewport[2], oviewport[3]);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, ounpack);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, orowlen);
        glPixelStorei(GL_UNPACK_ALIGNMENT, oalign);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, oskippix);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, oskiprows);
    };

    if (dxv) {
        const DxvFrame &f = *dxv;
        const bool hq = (f.kind == DxvFrame::YCG6 || f.kind == DxvFrame::YG10);
#ifdef USE_GLES
        const char *extensions = (const char*)glGetString(GL_EXTENSIONS);
        const bool needs_rgtc = hq || f.kind == DxvFrame::HAPQA || f.kind == DxvFrame::HAPA;
        const bool needs_bptc = f.kind >= DxvFrame::BC7;
        if (needs_rgtc && (!extensions || !strstr(extensions, "texture_compression_rgtc"))) {
            // high quality DXV: from the next frame on FFmpeg decodes it
            if (hq) dxv_no_rgtc = true;
            restore();
            return true;
        }
        if (needs_bptc && (!extensions || !strstr(extensions, "texture_compression_bptc"))) {
            restore();
            return true;
        }
#endif
        if (!dxvprogram) {
            dxvprogram = yuv_build_program(DXV_FS);
            if (!dxvprogram) {
                dxv_shader_failed = true;
                restore();
                return true;
            }
            dxvloc.outSize = glGetUniformLocation(dxvprogram, "outSize");
            dxvloc.codedSize = glGetUniformLocation(dxvprogram, "codedSize");
            dxvloc.kind = glGetUniformLocation(dxvprogram, "kind");
            dxvloc.hdrMap = glGetUniformLocation(dxvprogram, "hdrMap");
            dxvloc.wideGamut = glGetUniformLocation(dxvprogram, "wideGamut");
            dxvloc.peak = glGetUniformLocation(dxvprogram, "peak");
            dxvloc.hdrOut = glGetUniformLocation(dxvprogram, "hdrOut");
            dxvloc.hdrScale = glGetUniformLocation(dxvprogram, "hdrScale");
            glUseProgram(dxvprogram);
            glUniform1i(glGetUniformLocation(dxvprogram, "tY"), 0);
            glUniform1i(glGetUniformLocation(dxvprogram, "tU"), 1);
        }

        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        GLenum format = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
        if (f.kind == DxvFrame::DXT5) format = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        else if (f.kind == DxvFrame::YCG6) format = GL_COMPRESSED_RED_RGTC1;
        else if (f.kind == DxvFrame::YG10) format = GL_COMPRESSED_RG_RGTC2;
        else if (f.kind == DxvFrame::HAPQ || f.kind == DxvFrame::HAPQA) format = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        else if (f.kind == DxvFrame::HAPA) format = GL_COMPRESSED_RED_RGTC1;
        else if (f.kind == DxvFrame::BC7) format = GL_COMPRESSED_RGBA_BPTC_UNORM;
        else if (f.kind == DxvFrame::BC6U) format = GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT;
        else if (f.kind == DxvFrame::BC6S) format = GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT;
        dxv_upload_plane(0, f.codedWidth, f.codedHeight, format, f.tex.data(), f.texSize);
        if (f.kind == DxvFrame::HAPQA) {
            dxv_upload_plane(1, f.codedWidth, f.codedHeight, GL_COMPRESSED_RED_RGTC1, f.ctex.data(), f.ctexSize);
        }
        if (hq)dxv_upload_plane(1, f.codedWidth / 2, f.codedHeight / 2, GL_COMPRESSED_RG_RGTC2, f.ctex.data(), f.ctexSize);

        GLuint dvao, dfbo;
        glGenVertexArrays(1, &dvao);
        glGenFramebuffers(1, &dfbo);
        glBindFramebuffer(GL_FRAMEBUFFER, dfbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glViewport(0, 0, ow, oh);
        glDisable(GL_BLEND);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glUseProgram(dxvprogram);
        glUniform2f(dxvloc.outSize, (float)ow, (float)oh);
        glUniform2f(dxvloc.codedSize, (float)f.codedWidth, (float)f.codedHeight);
        glUniform1i(dxvloc.kind, (int)f.kind);
        glUniform1i(dxvloc.hdrMap, f.hdrMap);
        glUniform1i(dxvloc.wideGamut, f.wideGamut);
        glUniform1f(dxvloc.peak, f.peak / 203.0f);
        glUniform1i(dxvloc.hdrOut, hdrOut);
        glUniform1f(dxvloc.hdrScale, hdrScale);
        glBindVertexArray(dvao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        restore();
        glDeleteFramebuffers(1, &dfbo);
        glDeleteVertexArrays(1, &dvao);
        return true;
    }

    if (!program) {
        program = yuv_build_program(YUV_FS);
        if (!program) {
            // from the next frame on the decoder goes back to sws_scale
            yuv_shader_failed = true;
            restore();
            return true;
        }
        loc.outSize = glGetUniformLocation(program, "outSize");
        loc.rot = glGetUniformLocation(program, "rot");
        loc.wide = glGetUniformLocation(program, "wide");
        loc.semi = glGetUniformLocation(program, "semi");
        loc.hasAlpha = glGetUniformLocation(program, "hasAlpha");
        loc.cScale = glGetUniformLocation(program, "cScale");
        loc.cOffset = glGetUniformLocation(program, "cOffset");
        loc.codeOffset = glGetUniformLocation(program, "codeOffset");
        loc.codeRange = glGetUniformLocation(program, "codeRange");
        loc.alphaMax = glGetUniformLocation(program, "alphaMax");
        loc.coeff = glGetUniformLocation(program, "coeff");
        loc.hdr = glGetUniformLocation(program, "hdr");
        loc.wideGamut = glGetUniformLocation(program, "wideGamut");
        loc.peak = glGetUniformLocation(program, "peak");
        loc.hdrOut = glGetUniformLocation(program, "hdrOut");
        loc.hdrScale = glGetUniformLocation(program, "hdrScale");
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "tY"), 0);
        glUniform1i(glGetUniformLocation(program, "tU"), 1);
        glUniform1i(glGetUniformLocation(program, "tV"), 2);
        glUniform1i(glGetUniformLocation(program, "tA"), 3);
    }

    const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get((AVPixelFormat)frame->format);
    const bool semi = yuv_semi_planar(frame->format);
    // bits the sample values span: more than the depth where they sit in the high bits
    const int depth = desc->comp[0].depth + desc->comp[0].shift;
    const bool wide = depth > 8;
    const bool alpha = desc->nb_components > 3;
    const int w = frame->width, h = frame->height;
    const int cw = AV_CEIL_RSHIFT(w, desc->log2_chroma_w);
    const int ch = AV_CEIL_RSHIFT(h, desc->log2_chroma_h);

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    const int bytes = wide ? 2 : 1;
    yuv_upload_plane(0, w, h, bytes, frame->data[0], frame->linesize[0]);
    if (semi) {
        yuv_upload_plane(1, cw, ch, 2 * bytes, frame->data[1], frame->linesize[1]);
    } else {
        yuv_upload_plane(1, cw, ch, bytes, frame->data[1], frame->linesize[1]);
        yuv_upload_plane(2, cw, ch, bytes, frame->data[2], frame->linesize[2]);
    }
    if (alpha) yuv_upload_plane(3, w, h, bytes, frame->data[3], frame->linesize[3]);

    // chroma siting: where the chroma samples sit between the luma samples
    float offx = 0.0f, offy = 0.0f;
    const AVChromaLocation cl = frame->chroma_location;
    if (desc->log2_chroma_w && cl != AVCHROMA_LOC_CENTER && cl != AVCHROMA_LOC_TOP && cl != AVCHROMA_LOC_BOTTOM) {
        offx = 0.25f / cw;      // left-sited, the usual case
    }
    if (desc->log2_chroma_h) {
        if (cl == AVCHROMA_LOC_TOPLEFT || cl == AVCHROMA_LOC_TOP) offy = 0.25f / ch;
        else if (cl == AVCHROMA_LOC_BOTTOMLEFT || cl == AVCHROMA_LOC_BOTTOM) offy = -0.25f / ch;
    }

    // matrix and range (decode_video_packet() stored the resolved values in the frame)
    float kr = 0.299f, kb = 0.114f;     // BT.601
    switch (frame->colorspace) {
        case AVCOL_SPC_BT709: kr = 0.2126f; kb = 0.0722f; break;
        case AVCOL_SPC_BT2020_NCL: kr = 0.2627f; kb = 0.0593f; break;
        case AVCOL_SPC_FCC: kr = 0.30f; kb = 0.11f; break;
        case AVCOL_SPC_SMPTE240M: kr = 0.212f; kb = 0.087f; break;
        default: break;
    }
    const float kg = 1.0f - kr - kb;
    const float step = (float)(1 << (depth - 8));
    const float maxcode = (float)(((1 << desc->comp[0].depth) - 1) << desc->comp[0].shift);
    const bool full = (frame->color_range == AVCOL_RANGE_JPEG);
    const float yoff = full ? 0.0f : 16.0f * step;
    const float coff = 128.0f * step;
    const float yrange = full ? maxcode : 219.0f * step;
    const float crange = full ? maxcode : 224.0f * step;
    int hdr = 0;
    if (frame->color_trc == AVCOL_TRC_SMPTE2084) hdr = 1;
    else if (frame->color_trc == AVCOL_TRC_ARIB_STD_B67) hdr = 2;

    GLuint vao, fbo;
    glGenVertexArrays(1, &vao);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glViewport(0, 0, ow, oh);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(program);
    glUniform2f(loc.outSize, (float)ow, (float)oh);
    glUniform1i(loc.rot, rotation);
    glUniform1i(loc.wide, wide);
    glUniform1i(loc.semi, semi);
    glUniform1i(loc.hasAlpha, alpha);
    glUniform2f(loc.cScale, (float)w / (float)(cw << desc->log2_chroma_w),
                (float)h / (float)(ch << desc->log2_chroma_h));
    glUniform2f(loc.cOffset, offx, offy);
    glUniform3f(loc.codeOffset, yoff, coff, coff);
    glUniform3f(loc.codeRange, yrange, crange, crange);
    glUniform1f(loc.alphaMax, maxcode);
    glUniform4f(loc.coeff, 2.0f * (1.0f - kr), -2.0f * kb * (1.0f - kb) / kg,
                -2.0f * kr * (1.0f - kr) / kg, 2.0f * (1.0f - kb));
    glUniform1i(loc.hdr, hdr);
    glUniform1f(loc.peak, lay->hdrpeak / 203.0f);
    glUniform1i(loc.hdrOut, hdrOut);
    glUniform1f(loc.hdrScale, hdrScale);
    // HDR that doesn't name its primaries is BT.2020
    glUniform1i(loc.wideGamut, frame->color_primaries == AVCOL_PRI_BT2020 ||
                               frame->color_primaries == AVCOL_PRI_UNSPECIFIED);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    av_frame_unref(frame);
    restore();
    glDeleteFramebuffers(1, &fbo);
    glDeleteVertexArrays(1, &vao);
    return true;
}

GLuint copy_tex(GLuint tex) {
    return copy_tex(tex, mainprogram->ow[0], mainprogram->oh[0], 0, 0, 0);
}

GLuint copy_tex(GLuint tex, bool yflip) {
    return copy_tex(tex, mainprogram->ow[0], mainprogram->oh[0], yflip, 0, 0);
}

GLuint copy_tex(GLuint tex, int tw, int th) {
    return copy_tex(tex, tw, th, 0, 0, 0);
}

GLuint copy_tex(GLuint tex, int tw, int th, bool yflip, int sx, int sy) {
    GLuint smalltex = 0;
    GLuint rettex = mainprogram->grab_from_texpool(tw, th, mainprogram->texformat);
    if (rettex != -1) {
        smalltex = rettex;
    }
    else {
        glGenTextures(1, &smalltex);
        glBindTexture(GL_TEXTURE_2D, smalltex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexStorage2D(GL_TEXTURE_2D, 1, mainprogram->texformat, tw, th);
        mainprogram->texintfmap[smalltex] = mainprogram->texformat;
        mainprogram->texsizemap[smalltex] = {tw, th};
    }
    GLuint dfbo;
    glGenFramebuffers(1, &dfbo);
    glBindFramebuffer(GL_FRAMEBUFFER, dfbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, smalltex, 0);
    glDrawBuffer_FBO();
    if (sx != 0 || sy != 0) {
        // smalltex may be a recycled texpool texture carrying stale content
        // from a prior, differently-sized draw. The letterbox inset below
        // only writes the [sx,tw-sx] x [sy,th-sy] sub-rect, so without this
        // clear the untouched margins would keep showing that old content.
        glViewport(0, 0, tw, th);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glViewport(sx, sy, tw - sx * 2.0f, th - sy * 2.0f);
    glBindTexture(GL_TEXTURE_2D, tex);
    mainprogram->directmode = true;
    glDisable(GL_BLEND);
    // interm/mixmode/usemask are persistent shader-program uniforms, not
    // per-draw-call state - whatever the mix/effect pipeline last set them
    // to earlier this same frame (onestepfrom() leaves them non-zero after
    // every effect/blend render) is still in effect here. Left alone, the
    // shader takes one of those branches instead of plainly sampling tex,
    // reading from sampler units this call never binds - producing mostly
    // black output with stray uninitialized noise, exactly what a thumbnail
    // captured via copy_tex() (e.g. save_thumb()) showed. This call only
    // ever wants a plain "sample tex and write it out" copy, regardless of
    // what was rendered right before it, so force the neutral state here.
    mainprogram->uniformCache->setInt("interm", 0);
    mainprogram->uniformCache->setInt("mixmode", 0);
    mainprogram->uniformCache->setBool("usemask", false);
    if (yflip) {
        draw_box(nullptr, black, -1.0f, -1.0f, 2.0f, 2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, false);
    }
    else {
        draw_box(nullptr, black, -1.0f, -1.0f + 2.0f, 2.0f, -2.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, tex, glob->w, glob->h, false);
    }
    glEnable(GL_BLEND);
    mainprogram->directmode = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer_Back();
    glViewport(0, 0, glob->w, glob->h);
    glDeleteFramebuffers(1, &dfbo);
    return smalltex;
}

void save_thumb(std::string path, GLuint tex) {
    int wi = 192;
    int he = 108;
    // GL_RGB is not a guaranteed-supported glReadPixels format under OpenGL
    // ES/ANGLE (only GL_RGBA, plus whatever GL_IMPLEMENTATION_COLOR_READ_
    // FORMAT/TYPE advertises, is required) - every other glReadPixels call
    // site in this codebase already uses GL_RGBA or GL_BGRA_COMPAT for this
    // reason. Requesting GL_RGB here silently failed (GL_INVALID_OPERATION,
    // no write performed), leaving buf as uninitialized heap memory - pure
    // noise once JPEG-compressed. Read RGBA instead; TurboJPEG's TJPF_RGBA
    // format below just ignores the 4th byte per pixel when encoding.
    unsigned char *buf = new unsigned char[wi * he * 4];

    GLuint tex2 = copy_tex(tex, 192, 108);
    const SdrCopy *sdr = to_sdr(tex2);      // HDR: tone mapped for the JPEG
    GLuint texfrbuf, endfrbuf;
    glGenFramebuffers(1, &texfrbuf);
    glBindFramebuffer(GL_FRAMEBUFFER, texfrbuf);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sdr ? sdr->tex : tex2, 0);
    GLuint smalltex;
    glGenTextures(1, &smalltex);
    glBindTexture(GL_TEXTURE_2D, smalltex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER_COMPAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, wi, he);
    glGenFramebuffers(1, &endfrbuf);
    glBindFramebuffer(GL_FRAMEBUFFER, endfrbuf);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, smalltex, 0);
#ifdef USE_GLES
    // tex2 was created by copy_tex(tex, wi, he) so its dimensions are already known
    int sw = wi, sh = he;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, texfrbuf);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, endfrbuf);
    glBlitFramebuffer(0, 0, sw, sh, 0, 0, wi, he, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, endfrbuf);
#else
    int sw, sh;
    glBindTexture(GL_TEXTURE_2D, tex2);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &sw);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &sh);
    glBlitNamedFramebuffer(texfrbuf, endfrbuf, 0, 0, sw, sh, 0, 0, wi, he, GL_COLOR_BUFFER_BIT, GL_LINEAR);
#endif
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, wi, he, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    glDeleteTextures(1, &smalltex);
    glDeleteTextures(1, &tex2);
    glDeleteFramebuffers(1, &texfrbuf);
    glDeleteFramebuffers(1, &endfrbuf);

    const int JPEG_QUALITY = 75;
    const int COLOR_COMPONENTS = 3;
    long unsigned int _jpegSize = 0;
    unsigned char* _compressedImage = NULL; //!< Memory is allocated by tjCompress2 if _jpegSize == 0

    tjhandle _jpegCompressor = tjInitCompress();

    tjCompress2(_jpegCompressor, buf, wi, 0, he, TJPF_RGBA,
                &_compressedImage, &_jpegSize, TJSAMP_444, JPEG_QUALITY,
                TJFLAG_FASTDCT);

    tjDestroy(_jpegCompressor);

    std::ofstream outfile(path, std::ios::binary | std::ios::trunc);
    outfile.write(reinterpret_cast<const char *>(_compressedImage), _jpegSize);

    //to free the memory allocated by TurboJPEG (either by tjAlloc(),
    //or by the Compress/Decompress) after you are done working on it:
    tjFree(_compressedImage);
    delete[] buf;
    outfile.close();
}

void open_thumb(std::string path, GLuint tex) {
    const int COLOR_COMPONENTS = 3;

    std::ifstream infile(path, std::ios::binary | std::ios::ate);
    if (!infile.good()) {
        std::cout << "ERROR open_thumb: Failed to open file: " << path << std::endl;
        blacken(tex);
        return;
    }

    std::streamsize sz = infile.tellg();
    if (sz <= 0) {
        std::cout << "ERROR open_thumb: File size <= 0 for: " << path << " (size=" << sz << ")" << std::endl;
        infile.close();
        blacken(tex);
        return;
    }

    unsigned char *buf = new unsigned char[sz];
    infile.seekg(0, std::ios::beg);
    infile.read((char*)buf, sz);

    if (!infile.good()) {
        std::cout << "ERROR open_thumb: Failed to read file: " << path << std::endl;
        delete [] buf;
        infile.close();
        blacken(tex);
        return;
    }

    long unsigned int _jpegSize = sz; //!< _jpegSize from above

    int jpegSubsamp, width, height, dummy;

    tjhandle _jpegDecompressor = tjInitDecompress();
    if (_jpegDecompressor == nullptr) {
        std::cout << "ERROR open_thumb: Failed to init JPEG decompressor for: " << path << std::endl;
        delete [] buf;
        infile.close();
        blacken(tex);
        return;
    }

    int result = tjDecompressHeader3(_jpegDecompressor, buf, _jpegSize, &width, &height, &jpegSubsamp, &dummy);
    if (result != 0 || width <= 0 || height <= 0) {
        std::cout << "ERROR open_thumb: Failed to decompress JPEG header for: " << path
                 << " (result=" << result << ", width=" << width << ", height=" << height << ")" << std::endl;
        tjDestroy(_jpegDecompressor);
        delete [] buf;
        infile.close();
        blacken(tex);
        return;
    }

    unsigned char *uncbuffer = new unsigned char[width*height*COLOR_COMPONENTS]; //!< will contain the decompressed image

    result = tjDecompress2(_jpegDecompressor, buf, _jpegSize, uncbuffer, width, 0/*pitch*/, height, TJPF_RGB, TJFLAG_FASTDCT);

    tjDestroy(_jpegDecompressor);

    if (result == 0) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB_INTERNAL, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, uncbuffer);
    } else {
        std::cout << "ERROR open_thumb: Failed to decompress JPEG data for: " << path << " (tjDecompress2 result=" << result << ")" << std::endl;
        blacken(tex);
    }

    delete [] buf;
    delete [] uncbuffer;
    infile.close();

}


std::uintmax_t getFileSize(const std::string& filename) {
    std::error_code ec;
    auto size = std::filesystem::file_size(filename, ec);
    if (ec) {
        return 0; // Return 0 on error instead of undefined behavior
    }
    return size;
}


std::string Program::deconcat_files(std::string path) {
    std::string outpath;
    std::fstream bfile;
    bfile.open(path, std::ios::in | std::ios::binary);
    int32_t num;
    bfile.read((char *)&num, 4);
    if (num != 20011975) {
        return "";
    }
    bfile.read((char *)&num, 4);
    std::vector<int> sizes;
    //num = _byteswap_ulong(num - 1) + 1;
    for (size_t i = 0; i < num; ++i) {
        uint32_t size;
        if (!bfile.read(reinterpret_cast<char*>(&size), sizeof(size))) {
            return "";
        }
        sizes.push_back(size);
    }

    std::ofstream ofile;
    outpath = find_unused_filename(basename(path), mainprogram->temppath, ".mainfile");
    ofile.open(outpath, std::ios::out | std::ios::binary);

    char *ibuffer = new char[sizes[0]];
    bfile.read(ibuffer, sizes[0]);
    ofile.write(ibuffer, sizes[0]);
    ofile.close();
    delete[] ibuffer;
    for (int i = 0; i < num - 1; i++) {
        std::ofstream ofile;
        ofile.open(outpath + "_" + std::to_string(i) + ".file", std::ios::out | std::ios::binary);
        if (sizes[i + 1] == -1) break;
        char *ibuffer = new char[sizes[i + 1]];
        bfile.read(ibuffer, sizes[i + 1]);
        ofile.write(ibuffer, sizes[i + 1]);
        ofile.close();
        delete[] ibuffer;
    }

    bfile.close();
    return(outpath);
}

void Program::concat_files(std::string ofpath, std::string path, std::vector<std::vector<std::string>> filepaths, int count, bool startsolo) {
    path = pathtoplatform(path);

    if (!startsolo) {
        {
            std::lock_guard<std::mutex> lock(this->concatlock);
            if (mainprogram->concatting >= mainprogram->concatlimit) {
                if (mainprogram->concatlimit != 0) {
                    this->goconcat = true;
                    this->concatvar.notify_all();
                    mainprogram->concatlimit = 0;
                }
            }
        }
        {
            std::unique_lock<std::mutex> lock(this->concatlock);
            if (mainprogram->concatlimit) {
                this->concatvar.wait(lock, [&] { return this->goconcat; });
            }
        }

        while (true) {
            {
                std::lock_guard<std::mutex> lock(this->concatlock);
                if (count <= mainprogram->numconcatted) break;
            }
            Sleep(10);
        }
    }

    std::ofstream ofile;
    ofile.open(ofpath, std::ios::out | std::ios::binary);

    std::vector<std::string> paths;
    paths.push_back(path);
    for (int i = 0; i < filepaths.size(); i++) {
        for (int j = 0; j < filepaths[i].size(); j++) {
            paths.push_back(filepaths[i][j]);
        }
    }

    int recogcode = 20011975;  // for recognizing EWOCvj content files
    ofile.write((const char *)&recogcode, 4);
    int size = paths.size();
    ofile.write((const char *)&size, 4);
    for (int i = 0; i < paths.size(); i++) {
        // save header
        if (paths[i] == "") continue;
        std::fstream fileInput;
        fileInput.open(paths[i], std::ios::in | std::ios::binary);
        auto fileSize = getFileSize(paths[i]);
        //int fileSize = getFileSize(paths[i]);
        ofile.write((const char *)&fileSize, 4);
        fileInput.close();
    }
    for (int i = 0; i < paths.size(); i++) {
        // save body
        if (paths[i] == "") {
            continue;
        }
        int fileSize = getFileSize(paths[i]);
        if (fileSize == -1) {
            continue;
        }
        std::fstream fileInput;
        fileInput.open(paths[i], std::ios::in | std::ios::binary);
        char *inputBuffer = new char[fileSize];
        fileInput.read(inputBuffer, fileSize);
        ofile.write(inputBuffer, fileSize);
        delete[] inputBuffer;
        fileInput.close();
    }
    ofile.close();
    if (exists(ofpath)) {
        while (exists(path)) {
            std::error_code ec;
            mainprogram->remove_ec(path, ec);
        }
        copy_file(ofpath, path);
        safe_remove(ofpath);
    }
    else {
        bool dummy = false;
    }

    if (!startsolo) {
        std::lock_guard<std::mutex> lock(this->concatlock);
        mainprogram->concatting--;
        mainprogram->numconcatted++;
        if (mainprogram->concatting == 0) {
            mainprogram->numconcatted = 0;
        }
    }
    else {
        this->startsolo = false;
    }
}

void Program::remove_ec(std::string filepath, std::error_code& ec) {
    safe_remove(filepath);
}

void Program::remove(std::string filepath) {
    safe_remove_all(filepath);
}

std::string Program::get_typestring(std::string path) {
    std::string istring = "";
    std::ifstream bfile;
    bfile.open(path, std::ios::in | std::ios::binary);
    int32_t num;
    bfile.read((char *)&num, 4);
    if (num != 20011975) {
        return "";
    }
    bfile.read((char *)&num, 4);
    for (int i = 0; i < num; i++) {
        int size;
        bfile.read((char *) &size, 4);
    }
    safegetline(bfile, istring);
    bfile.close();

    return istring;
}


void Program::delete_text(std::string str, int smflag) {
    // destroy a GUIString element from the map render_text() cached it in for this smflag
    // (mirrors render_text()'s own guitextmap/prguitextmap/tmguitextmap choice)
    std::unordered_map<std::string, GUIString*> *map = nullptr;
    if (smflag == 0) map = &this->guitextmap;
    else if (smflag == 1) map = &this->prguitextmap;
    else if (smflag == 2 || smflag == 3) map = &this->tmguitextmap;
    if (!map) return;

    GUIString *gs = (*map)[str];
    if (gs) {
        if (gs->texturevec.size() == 1) {
            map->erase(str);
            delete gs;  // texture is killed in the destructor
        }
    }
}


Menu::~Menu() {
    delete this->box;
}


void Program::register_undo(Param *par, Button *but) {
    if (!mainprogram->undoon || loopstation->foundrec) return;
    if (this->undomapvec.empty()) return;
    int sz = this->undomapvec[this->undopos - 1].size();
    for (int i = 0; i < sz - this->undopbpos; i++) {
        this->undomapvec[this->undopos - 1].pop_back();
    }
    int laydeck = -1;
    int laypos = -1;
    int effcat = -1;
    int effpos = -1;
    int parpos = -1;
    std::string name = "";
    if (par) {
        name = par->name;
        if (par->layer) {
            laydeck = par->layer->comp * 2 + par->layer->deck;
            laypos = par->layer->pos;
            if (par->effect){
                if (!par->layer->effects[0].empty()) {
                    if (std::find(par->layer->effects[0].begin(), par->layer->effects[0].end(), par->effect) !=
                        par->layer->effects[0].end()) {
                        effcat = 0;
                    }
                }
                else if (std::find(par->layer->effects[1].begin(), par->layer->effects[1].end(), par->effect) != par->layer->effects[1].end()) {
                    effcat = 1;
                }
                effpos = par->effect->pos;
                parpos = std::find(par->effect->params.begin(), par->effect->params.end(), par) - par->effect->params.begin();
                if (parpos == par->effect->params.size()) {
                    parpos = -1;
                }
            }
            if (effcat == -1) {
                // ISF/FFGL source params on the layer
                auto it = std::find(par->layer->isfparams.begin(), par->layer->isfparams.end(), par);
                if (it != par->layer->isfparams.end()) {
                    effcat = 2;
                    effpos = std::distance(par->layer->isfparams.begin(), it);
                }
                if (effcat == -1) {
                    auto it2 = std::find(par->layer->ffglparams.begin(), par->layer->ffglparams.end(), par);
                    if (it2 != par->layer->ffglparams.end()) {
                        effcat = 3;
                        effpos = std::distance(par->layer->ffglparams.begin(), it2);
                    }
                }
                // ISF/FFGL mixer params on the layer's blendnode
                if (effcat == -1 && par->layer->blendnode) {
                    auto it3 = std::find(par->layer->blendnode->isfparams.begin(), par->layer->blendnode->isfparams.end(), par);
                    if (it3 != par->layer->blendnode->isfparams.end()) {
                        effcat = 4;
                        effpos = std::distance(par->layer->blendnode->isfparams.begin(), it3);
                    }
                }
                if (effcat == -1 && par->layer->blendnode) {
                    auto it4 = std::find(par->layer->blendnode->ffglparams.begin(), par->layer->blendnode->ffglparams.end(), par);
                    if (it4 != par->layer->blendnode->ffglparams.end()) {
                        effcat = 5;
                        effpos = std::distance(par->layer->blendnode->ffglparams.begin(), it4);
                    }
                }
                // compute generator source params on the layer
                if (effcat == -1) {
                    auto it5 = std::find(par->layer->compparams.begin(), par->layer->compparams.end(), par);
                    if (it5 != par->layer->compparams.end()) {
                        effcat = 6;
                        effpos = std::distance(par->layer->compparams.begin(), it5);
                    }
                }
                // the parameters of the layer's transition wipe
                if (effcat == -1) {
                    auto it6 = std::find(par->layer->transparams.begin(), par->layer->transparams.end(), par);
                    if (it6 != par->layer->transparams.end()) {
                        effcat = 7;
                        effpos = std::distance(par->layer->transparams.begin(), it6);
                    }
                    else if (par == par->layer->transwipex) {
                        effcat = 8;
                        effpos = 0;
                    }
                    else if (par == par->layer->transwipey) {
                        effcat = 8;
                        effpos = 1;
                    }
                }
            }
        }

        uint64_t clipId = (par->layer && par->layer->currclip) ? par->layer->currclip->clipId : 0;
        if (par != (Param*)this->currundoelem) {
            std::tuple tup1 = std::make_tuple(par, nullptr, laydeck, laypos, effcat, effpos, parpos, name, clipId);
            if (par->type == FF_TYPE_TEXT || par->type == FF_TYPE_FILE) {
                std::tuple tup2 = std::make_tuple(tup1, par->oldvaluestr);
                this->undomapvec[this->undopos - 1].push_back(tup2);
            }
            else {
                std::tuple tup2 = std::make_tuple(tup1, par->oldvalue);
                this->undomapvec[this->undopos - 1].push_back(tup2);
            }
            this->currundoelem = (void*)par;
            this->undopbpos++;
        }
        std::tuple tup1 = std::make_tuple(par, nullptr, laydeck, laypos, effcat, effpos, parpos, name, clipId);
        if (par->type == FF_TYPE_TEXT || par->type == FF_TYPE_FILE) {
            std::tuple tup2 = std::make_tuple(tup1, par->valuestr);
            this->undomapvec[this->undopos - 1].push_back(tup2);
        }
        else {
            std::tuple tup2 = std::make_tuple(tup1, par->value);
            this->undomapvec[this->undopos - 1].push_back(tup2);
        }
    }
    else if (but) {
        std::string name2 = but->name[0];
        if (but->layer) {
            laydeck = but->layer->comp * 2 + but->layer->deck;
            laypos = but->layer->pos;
            if (name2 == "onoffbutton") {
                for (Effect *eff : but->layer->effects[0]) {
                    if (but == eff->onoffbutton) {
                        effcat = 0;
                        effpos = eff->pos;
                        break;
                    }
                }
                if (effcat == -1) {
                    for (Effect *eff : but->layer->effects[1]) {
                        if (but == eff->onoffbutton) {
                            effcat = 1;
                            effpos = eff->pos;
                            break;
                        }
                    }
                }
            }
        }
        uint64_t clipId = (but->layer && but->layer->currclip) ? but->layer->currclip->clipId : 0;
        if (but != (Button*)this->currundoelem) {
            std::tuple tup1 = std::make_tuple(nullptr, but, laydeck, laypos, effcat, effpos, parpos, name2, clipId);
            std::tuple tup2 = std::make_tuple(tup1, (float)!but->value);
            this->undomapvec[this->undopos - 1].push_back(tup2);;
            this->currundoelem = (void*)but;
            this->undopbpos++;
        }
        std::tuple tup1 = std::make_tuple(nullptr, but, laydeck, laypos, effcat, effpos, parpos, name2, clipId);
        std::tuple tup2 = std::make_tuple(tup1, (float)but->value);
        this->undomapvec[this->undopos - 1].push_back(tup2);
    }
    this->undopbpos++;
    this->recundo = false;
}

static const char* curveundoname = "curveedit";

static bool is_curve_undo(const std::tuple<Param*, Button*, int, int, int, int, int, std::string, uint64_t>& t) {
    return !std::get<0>(t) && !std::get<1>(t) && std::get<7>(t) == curveundoname;
}

void Program::register_curve_undo(int oldstate, int newstate, uint64_t session) {
    // (same layout as register_undo: the old state starts a run of entries, then every new state follows)
    if (!mainprogram->undoon || loopstation->foundrec) return;
    if (this->undomapvec.empty() || this->undopos < 1) return;
    auto& vec = this->undomapvec[this->undopos - 1];
    while ((int)vec.size() > this->undopbpos) vec.pop_back();
    auto mk = [&](int state) {
        std::tuple tup1 = std::make_tuple((Param*)nullptr, (Button*)nullptr, -1, -1, -1, -1, -1, std::string(curveundoname), session);
        return std::make_tuple(tup1, std::variant<float, std::string>((float)state));
    };
    void* me = (void*)lpcurveeditor();
    if (this->currundoelem != me) {
        vec.push_back(mk(oldstate));
        this->currundoelem = me;
        this->undopbpos++;
    }
    vec.push_back(mk(newstate));
    this->undopbpos++;
    this->recundo = false;
}

void Program::register_curve_open(uint64_t session) {
    // opening the curve editor is an undo step of its own (state -1): undoing back to it cancels the edit.
    // It is followed by state 0, the curve as it was when the editor was opened, so the first edit can be undone.
    if (!mainprogram->undoon || loopstation->foundrec) return;
    if (this->undomapvec.empty() || this->undopos < 1) return;
    auto& vec = this->undomapvec[this->undopos - 1];
    while ((int)vec.size() > this->undopbpos) vec.pop_back();
    std::tuple tup1 = std::make_tuple((Param*)nullptr, (Button*)nullptr, -1, -1, -1, -1, -1, std::string(curveundoname), session);
    vec.push_back(std::make_tuple(tup1, std::variant<float, std::string>(-1.0f)));
    vec.push_back(std::make_tuple(tup1, std::variant<float, std::string>(0.0f)));
    this->currundoelem = (void*)lpcurveeditor();
    this->undopbpos += 2;
    this->recundo = false;
}

static const char* cueundoname = "timecodecues";
static char cueundomarker = 0;

static bool is_cue_undo(const std::tuple<Param*, Button*, int, int, int, int, int, std::string, uint64_t>& t) {
    return !std::get<0>(t) && !std::get<1>(t) && std::get<7>(t) == cueundoname;
}

bool Program::register_cue_undo(int oldstate, int newstate) {
    // (same layout as register_undo: the old state starts a run of entries, then every new state follows)
    if (!mainprogram->undoon || loopstation->foundrec) return false;
    if (this->undomapvec.empty() || this->undopos < 1) return false;
    auto& vec = this->undomapvec[this->undopos - 1];
    while ((int)vec.size() > this->undopbpos) vec.pop_back();
    auto mk = [&](int state) {
        std::tuple tup1 = std::make_tuple((Param*)nullptr, (Button*)nullptr, -1, -1, -1, -1, -1, std::string(cueundoname), (uint64_t)0);
        return std::make_tuple(tup1, std::variant<float, std::string>((float)state));
    };
    void* me = (void*)&cueundomarker;
    if (this->currundoelem != me) {
        vec.push_back(mk(oldstate));
        this->currundoelem = me;
        this->undopbpos++;
    }
    vec.push_back(mk(newstate));
    this->undopbpos++;
    this->recundo = false;
    return true;
}

bool Program::curve_open_next() {
    // true when the next undo step is the one that opened the curve editor
    if (!mainprogram->undoon || loopstation->foundrec) return false;
    if (this->undopos < 1 || this->undopos > (int)this->undomapvec.size()) return false;
    auto& vec = this->undomapvec[this->undopos - 1];
    if (this->undopbpos < 1 || this->undopbpos > (int)vec.size()) return false;
    auto& entry = vec[std::max(0, this->undopbpos - 2)];
    return is_curve_undo(std::get<0>(entry)) && std::get<float>(std::get<1>(entry)) < 0.0f;
}

void Program::purge_curve_undo() {
    // the curve edit is over: its steps leave the undo list, the other steps stay in order
    bool removed = false;
    for (int l = 0; l < (int)this->undomapvec.size(); l++) {
        auto& vec = this->undomapvec[l];
        for (int i = (int)vec.size() - 1; i >= 0; i--) {
            if (!is_curve_undo(std::get<0>(vec[i]))) continue;
            vec.erase(vec.begin() + i);
            if (l == this->undopos - 1) {
                removed = true;
                if (i < this->undopbpos) this->undopbpos--;
            }
        }
    }
    if (removed && this->undopos > 0 && this->undopos <= (int)this->undomapvec.size()) {
        int sz = this->undomapvec[this->undopos - 1].size();
        if (this->undopbpos < 1 && sz > 0) this->undopbpos = 1;
        if (this->undopbpos > sz) this->undopbpos = sz;
    }
    if (this->currundoelem == (void*)lpcurveeditor()) this->currundoelem = nullptr;
}

void Program::undo_redo_parbut(char offset, bool again) {
    if (!mainprogram->undoon || loopstation->foundrec) return;
    if (this->undomapvec.size()) {
        auto tup2 = this->undomapvec[this->undopos - 1][this->undopbpos + offset];
        int laydeck = -1;
        int laypos = -1;
        int effcat = -1;
        int effpos = -1;
        int parpos = -1;
        auto tup1 = std::get<0>(tup2);
        std::string name = std::get<7>(tup1);
        uint64_t clipId = std::get<8>(tup1);
        Param *newpar = std::get<0>(tup1);
        Param *par = newpar;
        std::vector<Layer *> layers;
        if (par) {
            // search corresponding parameter in possibly changed layers
            auto newpartuple = mainprogram->newparam(offset);
            newpar = std::get<0>(newpartuple);
            laydeck = std::get<1>(newpartuple);
            if (laydeck != -1) {
            	layers = mainmix->editedmask[laydeck / 2][laydeck % 2] ? mainmix->editedmask[laydeck / 2][laydeck % 2]->masks : mainmix->layers[laydeck];
            	layers = mainmix->editedmaskeff[laydeck / 2][laydeck % 2] ? mainmix->editedmaskeff[laydeck / 2][laydeck % 2]->masks : layers;
            }
            laypos = std::get<2>(newpartuple);
            effcat = std::get<3>(newpartuple);
            effpos = std::get<4>(newpartuple);
            parpos = std::get<5>(newpartuple);
            std::tuple tup3 = std::make_tuple(newpar, nullptr, laydeck, laypos, effcat, effpos, parpos, name, clipId);
            std::tuple tup4 = std::make_tuple(tup3, std::get<1>(tup2));
            this->undomapvec[this->undopos - 1][this->undopbpos + offset] = tup4;
        }

        Button *newbut = std::get<1>(tup1);
        Button *but = newbut;
        if (but) {
            // search corresponding button in possibly changed layers
            auto newbuttuple = mainprogram->newbutton(offset);
            newbut = std::get<0>(newbuttuple);
            laydeck = std::get<1>(newbuttuple);
            if (laydeck != -1) {
                layers = mainmix->editedmask[laydeck / 2][laydeck % 2] ? mainmix->editedmask[laydeck / 2][laydeck % 2]->masks : mainmix->layers[laydeck];
                layers = mainmix->editedmaskeff[laydeck / 2][laydeck % 2] ? mainmix->editedmaskeff[laydeck / 2][laydeck % 2]->masks : layers;
            }
            laypos = std::get<2>(newbuttuple);
            effcat = std::get<3>(newbuttuple);
            effpos = std::get<4>(newbuttuple);
            std::tuple tup3 = std::make_tuple(nullptr, newbut, laydeck, laypos, effcat, effpos, parpos, name, clipId);
            std::tuple tup4 = std::make_tuple(tup3, std::get<1>(tup2));
            this->undomapvec[this->undopos - 1][this->undopbpos + offset] = tup4;
        }
        // Skip this entry if its clip is currently in the waiting queue (not displayed)
        if (clipId != 0 && laydeck != -1 && laypos != -1 && laypos < (int)layers.size()) {
            Layer *lay = layers[laypos];
            if (lay->currclip && lay->currclip->clipId != clipId) {
                bool inQueue = false;
                for (Clip *c : *lay->clips) {
                    if (c->clipId == clipId) { inQueue = true; break; }
                }
                if (inQueue) {
                    if (!again) mainprogram->undoskipped = true;
                    return;
                }
            	else
            	{
            		mainprogram->undoskipped = false;
            	}
            }
        }
        if (laydeck != -1 && !again) {
            mainmix->change_currlay(mainmix->currlay[!mainprogram->prevmodus], layers[laypos]);
        }
    }

    if (!again) mainprogram->undoskipped = false;
    auto tup5 = this->undomapvec[this->undopos - 1][this->undopbpos + offset];
    auto tup = std::get<0>(tup5);
    auto val = std::get<1>(tup5);
    if (is_curve_undo(tup)) {
        lpcurveeditor()->restore_undo((int)std::get<float>(val));
    }
    else if (is_cue_undo(tup)) {
        timecode_undo_restore((int)std::get<float>(val));
    }
    else if (std::get<0>(tup)) {
        if (std::get<0>(tup)->type == FF_TYPE_TEXT || std::get<0>(tup)->type == FF_TYPE_FILE) {
            std::get<0>(tup)->valuestr = std::get<std::string>(val);
        }
        else {
            std::get<0>(tup)->value = std::get<float>(val);
        }
    }
    else {
        std::get<1>(tup)->value = static_cast<int>(std::get<float>(val));
        std::get<1>(tup)->skiponetoggled = true;
    }
    if (!again) {
        bool cond;
        if (offset == -2) {
            cond = (this->undopbpos + offset > 0);
        } else if (offset == 0) {
            cond = (this->undomapvec[this->undopos - 1].size() > this->undopbpos + 1);
        }
        if (cond) {
            auto tup6 = this->undomapvec[this->undopos - 1][this->undopbpos + offset + offset + 1];
            auto tup7 = std::get<0>(tup6);
            // (the kind of entry: 0 param / button, 1 curve editor, 2 cue list)
            auto kind = [](const std::tuple<Param*, Button*, int, int, int, int, int, std::string, uint64_t>& t) {
                return is_curve_undo(t) ? 1 : (is_cue_undo(t) ? 2 : 0);
            };
            if (std::get<0>(tup) != std::get<0>(tup7) || std::get<1>(tup) != std::get<1>(tup7) ||
                kind(tup) != kind(tup7)) {
                this->undo_redo_parbut(offset + offset + 1, true);
                this->undopbpos += offset + 1;
            }
        }
    }
}

std::tuple<Param*, int, int, int, int, int> Program::newparam(int offset) {
    auto tup2 = this->undomapvec[this->undopos - 1][this->undopbpos + offset];
    int laydeck = -1;
    int laypos = -1;
    int effcat = -1;
    int effpos = -1;
    int parpos = -1;
    auto tup1 = std::get<0>(tup2);
    Param *newpar = std::get<0>(tup1);
    std::string name = std::get<7>(tup1);
// search corresponding parameter in possibly changed layers
    if (std::get<2>(tup1) != -1) {
        laydeck = std::get<2>(tup1);
        std::vector<Layer *> layers;
    	layers = mainmix->editedmask[laydeck / 2][laydeck % 2] ? mainmix->editedmask[laydeck / 2][laydeck % 2]->masks : mainmix->layers[laydeck];
    	layers = mainmix->editedmaskeff[laydeck / 2][laydeck % 2] ? mainmix->editedmaskeff[laydeck / 2][laydeck % 2]->masks : layers;
    	laypos = std::get<3>(tup1);
        Layer * lay = layers[laypos];
        if (std::get<4>(tup1) != -1) {
            effcat = std::get<4>(tup1);
            effpos = std::get<5>(tup1);
            parpos = std::get<6>(tup1);
            if (effcat <= 1) {
                if (parpos == -1) {
                    if (name == "drywet") {
                        newpar = lay->effects[effcat][effpos]->drywet;
                    }
                } else {
                    newpar = lay->effects[effcat][effpos]->params[parpos];
                }
            } else if (effcat == 2) {
                // ISF source params on layer
                if (effpos < (int)lay->isfparams.size()) {
                    newpar = lay->isfparams[effpos];
                }
            } else if (effcat == 3) {
                // FFGL source params on layer
                if (effpos < (int)lay->ffglparams.size()) {
                    newpar = lay->ffglparams[effpos];
                }
            } else if (effcat == 4) {
                // ISF mixer params on blendnode
                if (lay->blendnode && effpos < (int)lay->blendnode->isfparams.size()) {
                    newpar = lay->blendnode->isfparams[effpos];
                }
            } else if (effcat == 5) {
                // FFGL mixer params on blendnode
                if (lay->blendnode && effpos < (int)lay->blendnode->ffglparams.size()) {
                    newpar = lay->blendnode->ffglparams[effpos];
                }
            } else if (effcat == 6) {
                // compute generator source params on layer
                if (effpos < (int)lay->compparams.size()) {
                    newpar = lay->compparams[effpos];
                }
            } else if (effcat == 7) {
                // parameters of the layer's transition wipe
                if (effpos < (int)lay->transparams.size()) {
                    newpar = lay->transparams[effpos];
                }
            } else if (effcat == 8) {
                // position/count of the built-in transition wipe
                newpar = effpos == 1 ? lay->transwipey : lay->transwipex;
            }        } else {
            if (name == "shiftx") {
                newpar = lay->shiftx;
            } else if (name == "shifty") {
                newpar = lay->shifty;
            } else if (name == "scale") {
                newpar = lay->scale;
            } else if (name == "startframe") {
                newpar = lay->startframe;
            } else if (name == "endframe") {
                newpar = lay->endframe;
            } else if (name == "Tolerance") {
                newpar = lay->chtol;
            } else if (name == "Feather") {
                newpar = lay->chfeather;
            } else if (name == "Playback speed") {
                newpar = lay->speed;
            } else if (name == "Opacity") {
                newpar = lay->opacity;
            } else if (name == "Volume") {
                newpar = lay->volume;
            } else if (name == "Time") {
                newpar = lay->transtime;
            }
        }
    }
    auto rettuple = std::make_tuple(newpar, laydeck, laypos, effcat, effpos, parpos);
    return rettuple;
}

std::tuple<Button*, int, int, int, int> Program::newbutton(int offset) {
    auto tup2 = this->undomapvec[this->undopos - 1][this->undopbpos + offset];
    auto tup1 = std::get<0>(tup2);
    Button *newbut = std::get<1>(tup1);
    int laydeck = -1;
    int laypos = -1;
    int effcat = -1;
    int effpos = -1;
    int parpos = -1;
    std::string name = std::get<7>(tup1);
    if (std::get<2>(tup1) != -1) {
        laydeck = std::get<2>(tup1);
        std::vector<Layer*> layers;
    	layers = mainmix->editedmask[laydeck / 2][laydeck % 2] ? mainmix->editedmask[laydeck / 2][laydeck % 2]->masks : mainmix->layers[laydeck];
    	layers = mainmix->editedmaskeff[laydeck / 2][laydeck % 2] ? mainmix->editedmaskeff[laydeck / 2][laydeck % 2]->masks : layers;
    	laypos = std::get<3>(tup1);
        Layer * lay = layers[laypos];
        effcat = std::get<4>(tup1);
        effpos = std::get<5>(tup1);
        if (effcat != -1) {
            if (name == "onoffbutton") {
                newbut = lay->effects[effcat][effpos]->onoffbutton;
            }
        }
        if (name == "mutebut") {
            newbut = lay->mutebut;
        } else if (name == "solobut") {
            newbut = lay->solobut;
        } else if (name == "keepeffbut") {
        	newbut = lay->keepeffbut;
        } else if (name == "keepmaskbut") {
        	newbut = lay->keepmaskbut;
        } else if (name == "queuebut") {
            newbut = lay->queuebut;
        } else if (name == "playbut") {
            newbut = lay->playbut;
        } else if (name == "frameforward") {
            newbut = lay->frameforward;
        } else if (name == "framebackward") {
            newbut = lay->framebackward;
        } else if (name == "revbut") {
            newbut = lay->revbut;
        } else if (name == "bouncebut") {
            newbut = lay->bouncebut;
        } else if (name == "stopbut") {
            newbut = lay->stopbut;
        } else if (name == "lpbut") {
            newbut = lay->lpbut;
        } else if (name == "genmidibut") {
            newbut = lay->genmidibut;
        } else if (name == "chdir") {
            newbut = lay->chdir;
        } else if (name == "chinv") {
            newbut = lay->chinv;
        }
    }
    auto rettuple = std::make_tuple(newbut, laydeck, laypos, effcat, effpos);
    return rettuple;
}

void Program::undo_redo_save() {
    if (!mainprogram->undoon || loopstation->foundrec) return;
    bool found = false;
    for (int i = 0; i < 4; i++) {
        if (mainmix->swapmap[i].size()) {
            found = true;
            break;
        }
    }
    if (this->concatting)
    {
	    found = true;
    }
    bool brk = false;
    for (int i = 0; i < 4; i++) {
        for (Layer *lay : mainmix->layers[i]) {
            if (lay->vidopen) {
                found = true;
                brk = true;
                break;
            }
        }
        if (brk) {
            break;
        }
    }
    if (this->pathto != "") {
        found = true;
    }
    if (this->openfileslayers || this->openfilesqueue || this->openfilesshelf || binsmain->openfilesbin) {
        found = true;
    }
    if (mainprogram->swappingscene) {
        found = true;
    }
    if (!found) {
        if (!this->binsroom && !mainprogram->styleroom && !mainprogram->genroom && !mainprogram->segmentationroom) {
            std::string undopath = find_unused_filename("UNDO_state", this->temppath, ".ewocvj");
            for (int i = 0; i < this->undopaths.size() - this->undopos; i++) {
                this->undopaths.pop_back();
            }
            this->undopaths.push_back(undopath);
            this->project->save(undopath, false, true);

            std::vector<std::tuple<std::tuple<Param*, Button*, int, int, int, int, int, std::string, uint64_t>, std::variant<float, std::string>>> uvec;
            this->undomapvec.push_back(uvec);
            int curvepos = 0;
            if (lpcurveeditor()->active && this->undopos > 0 && this->undopos < (int)this->undomapvec.size()) {
                // the steps of a running curve edit move along to the new list.  Without this they stay behind:
                // opening the editor through a menu makes a snapshot right after the opening steps are registered
                auto& oldvec = this->undomapvec[this->undopos - 1];
                auto& newvec = this->undomapvec[this->undopos];  // the list in use after undopos++
                newvec.clear();
                int oldpbpos = this->undopbpos;
                for (int i = 0, org = 0; i < (int)oldvec.size(); org++) {
                    if (!is_curve_undo(std::get<0>(oldvec[i]))) {
                        i++;
                        continue;
                    }
                    if (org < oldpbpos) curvepos++;
                    newvec.push_back(oldvec[i]);
                    oldvec.erase(oldvec.begin() + i);
                }
            }
            this->undopbpos = curvepos;
            this->undopos++;
            this->recundo = false;
            this->undowaiting = 0;
        }
    }
    if (found && this->undowaiting == 0) {
        this->undowaiting = 1;
    }

    found = false;
    if (binsmain->openfilesbin) found = true;
    if (!found) {
        if (this->binsroom) {
            int bupos = binsmain->currbin->pos;
            Bin *bin = new Bin(-1);
            for (int i = 0; i < 12; i++) {
                for (int j = 0; j < 12; j++) {
                    BinElement *binel = new BinElement;
                    bin->elements.push_back(binel);
                	Boxx *box = binsmain->elemboxes[i * 12 + j];
                	binel->sbox = new Boxx;
                	binel->sbox->vtxcoords->x1 = box->vtxcoords->x1 - 0.0075f;
                	binel->sbox->vtxcoords->y1 = box->vtxcoords->y1 + 0.05f + 0.009f;
                	binel->sbox->vtxcoords->w = 0.0075f;
                	binel->sbox->vtxcoords->h = 0.018f;
                	binel->sbox->upvtxtoscr();
                	binel->sbox->tooltiptitle = "Restart when triggered";
                	binel->sbox->tooltip = "When binel video is put in the mix, either through MIDI or dragging, the video will restart from the beginning. ";
                	binel->pbox = new Boxx;
                	binel->pbox->vtxcoords->x1 = box->vtxcoords->x1 - 0.0075f;
                	binel->pbox->vtxcoords->y1 = box->vtxcoords->y1 + 0.05f - 0.009f;
                	binel->pbox->vtxcoords->w = 0.0075f;
                	binel->pbox->vtxcoords->h = 0.018f;
                	binel->pbox->upvtxtoscr();
                	binel->pbox->tooltiptitle = "Continue when triggered";
                	binel->pbox->tooltip = "When binel video is put in the mix, either through MIDI or dragging, the video will continue from where it was last stopped . ";
                	binel->cbox = new Boxx;
                	binel->cbox->vtxcoords->x1 = box->vtxcoords->x1 - 0.0075f;
                	binel->cbox->vtxcoords->y1 = box->vtxcoords->y1 + 0.05f - 0.027f;
                	binel->cbox->vtxcoords->w = 0.0075f;
                	binel->cbox->vtxcoords->h = 0.018f;
                	binel->cbox->upvtxtoscr();
                	binel->cbox->tooltiptitle = "Catch up when triggered";
                	binel->cbox->tooltip = "When this video is put in the mix, either through MIDI or dragging, the video will continue from where it would have been if it had been virtually continuously playing . ";
                }
            }
            bin->name = binsmain->currbin->name;
            bin->path = binsmain->currbin->path;
            bin->pos = binsmain->currbin->pos;
            bin->shared = binsmain->currbin->shared;
            bin->saved = binsmain->currbin->saved;
            for (int i = 0; i < 144; i++) {
                bin->elements[i]->path = binsmain->currbin->elements[i]->path;
                bin->elements[i]->type = binsmain->currbin->elements[i]->type;
                bin->elements[i]->name = binsmain->currbin->elements[i]->name;
                bin->elements[i]->oldname = binsmain->currbin->elements[i]->oldname;
                bin->elements[i]->oldpath = binsmain->currbin->elements[i]->oldpath;
                bin->elements[i]->relpath = binsmain->currbin->elements[i]->relpath;
                bin->elements[i]->absjpath = binsmain->currbin->elements[i]->absjpath;
                bin->elements[i]->reljpath = binsmain->currbin->elements[i]->reljpath;
                bin->elements[i]->jpegpath = binsmain->currbin->elements[i]->jpegpath;
                bin->elements[i]->autosavejpegsaved = binsmain->currbin->elements[i]->autosavejpegsaved;
                bin->elements[i]->filesize = binsmain->currbin->elements[i]->filesize;
                // Do NOT copy tex/oldtex: undo elements keep their own fresh GL IDs
                // (from BinElement constructor) to avoid shared-ID double-free when
                // clear_undo() deletes undo entries after project open.
                // Thumbnails are reloaded from jpegpath when undo is applied.
                bin->elements[i]->full = binsmain->currbin->elements[i]->full;
                bin->elements[i]->oldfull = binsmain->currbin->elements[i]->oldfull;
                bin->elements[i]->select = binsmain->currbin->elements[i]->select;
                bin->elements[i]->oldselect = binsmain->currbin->elements[i]->oldselect;
                bin->elements[i]->boxselect = binsmain->currbin->elements[i]->boxselect;
                bin->elements[i]->temp = binsmain->currbin->elements[i]->temp;
                bin->elements[i]->full = binsmain->currbin->elements[i]->full;
                bin->elements[i]->launchtype = binsmain->currbin->elements[i]->launchtype;
            }
            std::tuple pair = std::make_tuple(bin, bin->name);
            for (int i = 0; i < binsmain->undobins.size() - binsmain->undopos; i++) {
                binsmain->undobins.pop_back();
            }
            binsmain->undobins.push_back(pair);
            binsmain->undopos++;

            this->recundo = false;
            this->undowaiting = 0;
        }
    }
    if (found && this->undowaiting == 0) {
        this->undowaiting = 1;
    }
}


#ifdef LINUX
bool Program::register_v4l2lbdevices(std::vector<std::string>& entries, GLuint tex) {
    // handle selection of active v4l2loopback devices used to stream video at
    // Returns whether the "Send to v4l2 loopback device" entry was added (only when such a device exists),
    // so a caller keeping a parallel option list adds its option only then.
    std::string res = exec("v4l2-ctl --list-devices 2>/dev/null");
    int pos = res.find("platform:v4l2loopback",0);
    if (pos == std::string::npos) return false;
    int v4lstart = entries.size();
    entries.push_back("submenu loopbackmenu");
    entries.push_back("Send to v4l2 loopback device");
    std::vector<std::string> lbentries;
    while (pos != std::string::npos) {
        int pos2 = res.find("/dev/video", pos);
        int n = std::stoi(res.substr(pos2 + 10, 1));
        int tot = n;
        pos2++;
        while (res.substr(pos2 + 11, 1) != "\n") {
            int n = std::stoi(res.substr(pos2, 1));
            tot *= 10;
            tot += n;
            pos2++;
        }
        std::string device = "/dev/video" + std::to_string(tot);

        bool set = false;
        if (this->v4l2lbtexmap.contains(device)) {
            if (this->v4l2lbtexmap[device] == tex) {
                lbentries.push_back("V " + device);
                set = true;
            }
        }
        if (!set) {
            lbentries.push_back("  " + device);
        }
        pos = res.find("platform:v4l2loopback", pos + 1);
    }
    this->make_menu("loopbackmenu", this->loopbackmenu, lbentries);

    return true;
}

void Program::v4l2_start_device(std::string device, GLuint tex) {
    // open output device
    if (v4l2lbtexmap[device] == tex) {
        v4l2lbtexmap.erase(device);
        close(this->v4l2lboutputmap[device]);
        return;
    } else {
        if (v4l2lbtexmap.contains(device)) {
            close(this->v4l2lboutputmap[device]);
        }
        v4l2lbtexmap[device] = tex;
        v4l2lbnewmap[device] = 0;

        int output = open(device.c_str(), O_RDWR);
        if (output < 0) {
            std::cerr << "ERROR: could not open output device!\n" <<
                      strerror(errno);
            return;
        }
        this->v4l2lboutputmap[device] = output;
        this->set_v4l2format(output, tex);
    }
}

size_t Program::set_v4l2format(int output, GLuint tex) {
    // acquire video format struct from device
    struct v4l2_format vid_format;
    memset(&vid_format, 0, sizeof(vid_format));
    vid_format.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;

    if (ioctl(output, VIDIOC_G_FMT, &vid_format) < 0) {
        std::cerr << "ERROR: unable to get video format!\n" <<
                  strerror(errno);
        return 0;
    }

    int sw1, sh1;
    glBindTexture(GL_TEXTURE_2D, tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &sw1);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &sh1);
    size_t framesize;
    // configure desired video format on device
    framesize = sw1 * sh1 * 4;
    vid_format.fmt.pix.width = sw1;
    vid_format.fmt.pix.height = sh1;
    vid_format.fmt.pix.pixelformat = V4L2_PIX_FMT_BGR32;
    vid_format.fmt.pix.sizeimage = framesize;
    vid_format.fmt.pix.field = V4L2_FIELD_NONE;

    if (ioctl(output, VIDIOC_S_FMT, &vid_format) < 0) {
        std::cerr << "ERROR: unable to set video format!\n" <<
                  strerror(errno);
        return 0;
    }

    return framesize;
}
#endif



void Program::add_to_texpool(GLuint tex) {
        if (tex == (GLuint)-1 || tex == 0) return;
        auto sit = this->texsizemap.find(tex);
        if (sit == this->texsizemap.end()) { glDeleteTextures(1, &tex); return; }
        int sw = sit->second.first;
        int sh = sit->second.second;
        GLint compressedGL = this->texintfmap[tex];
        if (compressedGL == 0) return;
        if (sw == 0) {
            glDeleteTextures(1, &tex);
            return;
        }
#ifndef USE_GLES
        glClearTexImage(tex, 0, GL_BGRA_COMPAT, GL_UNSIGNED_BYTE, black);
#endif
        this->texpool.insert(std::pair<std::tuple<int, int, GLint>, GLuint>(std::tuple<int, int, GLint>(sw, sh, compressedGL), tex));
    }

    GLuint Program::grab_from_texpool(int w, int h, GLint compressed) {
        auto elem = this->texpool.find(std::tuple<int, int, GLint>(w, h, compressed));
        if (elem == this->texpool.end()) {
            return -1;
        }
        GLuint tex = elem->second;
        this->texpool.erase(elem);
        return tex;
    }

    void Program::add_to_pbopool(GLuint pbo, GLubyte *mapptr) {
        GLint bufferSize = 0;
        glBindBuffer(GL_ARRAY_BUFFER, pbo);
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bufferSize);
        this->pbopool.insert(std::pair<int, std::pair<GLuint, GLubyte*>>(bufferSize, std::pair<GLuint, GLubyte*>(pbo, mapptr)));
    }

    std::pair<GLuint, GLubyte*> Program::grab_from_pbopool(int bsize) {
        auto elem = this->pbopool.find(bsize);
        if (elem == this->pbopool.end()) {
            return std::pair<GLuint, GLubyte *>(-1, nullptr);
        }
        auto retelem = elem->second;
        this->pbopool.erase(elem);
        return retelem;
}

void Program::add_to_fbopool(GLuint fbo) {
    this->fbopool.insert(fbo);
}

GLuint Program::grab_from_fbopool() {
    if (this->fbopool.empty()) {
        return -1;
    }
    GLuint fbo = *this->fbopool.begin();
    this->fbopool.erase(fbo);
    return fbo;
}

void Program::add_to_winpool(SDL_Window* win, int sw, int sh) {
    maskmap_hide_pointer(win, false);   // (output windows do not show the pointer; a window in the pool is not one)
    this->winpool.insert(std::pair<std::tuple<int, int>, SDL_Window*>(std::tuple<int, int>(sw, sh), win));
}

SDL_Window* Program::grab_from_winpool(int w, int h) {
    auto elem = this->winpool.find(std::tuple<int, int>(w, h));
    if (elem == this->winpool.end()) {
        return nullptr;
    }
    SDL_Window *win = elem->second;
    this->winpool.erase(elem);
    return win;
}



/////////    AUDIO REACTIVITY

void Program::init_audio(const char* device) {
    // SDL3 replaced SDL_OpenAudioDevice(name, iscapture, desired, &obtained,
    // allow_changes) with a stream-based model: SDL_OpenAudioDeviceStream()
    // opens a device by SDL_AudioDeviceID (not name) and binds an
    // SDL_AudioStream that transparently converts between the device's
    // native format and whatever spec we request here - so unlike SDL2,
    // there's no separate "obtained" spec to negotiate against; the stream
    // always delivers data in exactly the format requested below.
    SDL_AudioSpec desiredSpec;
    SDL_zero(desiredSpec);
    desiredSpec.freq = 44100;
    desiredSpec.format = SDL_AUDIO_F32;
    desiredSpec.channels = 1;

    SDL_AudioDeviceID devid = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
    if (device && device[0] != '\0') {
        int numdev = 0;
        SDL_AudioDeviceID* devices = SDL_GetAudioRecordingDevices(&numdev);
        if (devices) {
            for (int i = 0; i < numdev; i++) {
                const char* name = SDL_GetAudioDeviceName(devices[i]);
                if (name && this->audevice == name) {
                    devid = devices[i];
                    break;
                }
            }
            SDL_free(devices);
        }
    }

    this->auStream = SDL_OpenAudioDeviceStream(devid, &desiredSpec, nullptr, nullptr);

    if (!this->auStream) {
        // (not SDL_Quit(): that shuts down the video subsystem too, taking the windows with it.  The audio input
        // stays uninitialized: no audio beat detection, FFT or audio input for plugins.)
        std::cerr << "Failed to open audio device: " << SDL_GetError() << std::endl;
        return;
    }

    this->audeviceid = SDL_GetAudioStreamDevice(this->auStream);
    SDL_ResumeAudioStreamDevice(this->auStream);

    this->ausamplerate = desiredSpec.freq;
    this->ausamples = 1024;  // Input buffer size (fixed - no longer device-negotiated)
    this->auformat = desiredSpec.format;
    this->auchannels = desiredSpec.channels;
    this->aubuffersize = this->ausamples * SDL_AUDIO_BITSIZE(desiredSpec.format) / 8 * desiredSpec.channels;

    // Debug: print obtained audio spec
    std::cerr << "Audio device opened - freq: " << desiredSpec.freq
              << ", samples: " << this->ausamples
              << ", channels: " << (int)desiredSpec.channels
              << ", format: 0x" << std::hex << desiredSpec.format << std::dec
              << ", bits: " << SDL_AUDIO_BITSIZE(desiredSpec.format)
              << ", buffersize: " << this->aubuffersize << std::endl;

    // Use obtained sample count as FFT size for proper beat detection on any hardware
    this->aufftsize = this->ausamples;
    this->auout = (fftw_complex*) fftw_malloc(sizeof(fftw_complex) * (this->aufftsize / 2 + 1));
    this->auoutsize = sizeof(float) * 2 * (this->aufftsize / 2 + 1);
    this->aubuffer = (float*) malloc(this->aubuffersize);
    this->auin = (double*) fftw_malloc(sizeof(double) * this->aufftsize);
    this->auplan = fftw_plan_dft_r2c_1d(this->aufftsize, this->auin, this->auout, FFTW_ESTIMATE);

    this->auinitialized = true;
}

void Program::process_audio() {
    while (!this->auinitialized) {
        if (this->auquit) {
            this->authreadexited = true;
            return;
        }
        Sleep(10);
        if (this->audioinit) break;
    }

    if (this->audioinit) {
        this->init_audio(this->audevice.c_str());
        this->audioinit = false;
    }

    // init BeatDetektor
    this->beatdet = new BeatDetektor((float)mainprogram->minbpm, (float)mainprogram->minbpm * 2, nullptr);
    this->austarttime = std::chrono::high_resolution_clock::now();
    this->timetotop = mainmix->time;

    float sumavg;
    int cnt = 0;
    double max = 0.0f;
    double top = 0.0f;

    while (true) {
        if (this->auquit) break;

        if (!this->auinitialized) {
            SDL_Delay(10);
            continue;
        }

        if (!this->aubuffer || !this->beatdet) {
            SDL_Delay(100);
            continue;
        }

        int bytesRead = SDL_GetAudioStreamData(this->auStream, this->aubuffer, this->aubuffersize);
        if (bytesRead < 0) bytesRead = 0;

        if (bytesRead > 0) {
            // Calculate bytes per sample based on format
            int bytesPerSample = SDL_AUDIO_BITSIZE(this->auformat) / 8;
            int bytesPerFrame = bytesPerSample * this->auchannels;
            int framesRead = bytesRead / bytesPerFrame;
            int samplesToProcess = std::min(framesRead, this->ausamples);

            // Store normalized audio samples for FFGL audio buffers
            std::vector<float> audioSamples;
            audioSamples.reserve(samplesToProcess);

            // Process audio input - convert from device format to float
            unsigned char* rawBuffer = (unsigned char*)this->aubuffer;

            for (int i = 0; i < samplesToProcess; i++) {
                float sample = 0.0f;

                // Convert based on format, average channels if stereo
                for (int ch = 0; ch < this->auchannels; ch++) {
                    int offset = (i * this->auchannels + ch) * bytesPerSample;
                    float chSample = 0.0f;

                    // Swap from the stream's byte order to native (no-op when they match)
                    switch (this->auformat) {
                        case SDL_AUDIO_S16LE:
                        case SDL_AUDIO_S16BE: {
                            Uint16 u16;
                            memcpy(&u16, rawBuffer + offset, sizeof(u16));
                            u16 = (this->auformat == SDL_AUDIO_S16BE) ? SDL_Swap16BE(u16) : SDL_Swap16LE(u16);
                            chSample = (float)(Sint16)u16 / 32768.0f;
                            break;
                        }
                        case SDL_AUDIO_S32LE:
                        case SDL_AUDIO_S32BE: {
                            Uint32 u32;
                            memcpy(&u32, rawBuffer + offset, sizeof(u32));
                            u32 = (this->auformat == SDL_AUDIO_S32BE) ? SDL_Swap32BE(u32) : SDL_Swap32LE(u32);
                            chSample = (float)(Sint32)u32 / 2147483648.0f;
                            break;
                        }
                        case SDL_AUDIO_F32LE:
                        case SDL_AUDIO_F32BE: {
                            float f32;
                            memcpy(&f32, rawBuffer + offset, sizeof(f32));
                            chSample = (this->auformat == SDL_AUDIO_F32BE) ? SDL_SwapFloatBE(f32) : SDL_SwapFloatLE(f32);
                            break;
                        }
                        default:
                            chSample = 0.0f;
                    }
                    sample += chSample;
                }
                sample /= (float)this->auchannels;  // Average channels

                audioSamples.push_back(sample);
                this->auin[i] = sample;
                max = std::max(std::abs((double)sample), max);
            }

            // LTC timecode in (when that is the timecode source): the same samples, before any beat processing
            // (not when LTC has an input stream of its own)
            if (this->timecode && !this->ltcseparate) this->timecode->on_audio(audioSamples.data(), audioSamples.size(), this->ausamplerate);

            // Zero-pad from actual samples read to FFT size (if needed)
            for (int i = samplesToProcess; i < this->aufftsize; i++) {
                this->auin[i] = 0.0;
            }

            if (mainmix->time - mainprogram->timetotop > 1.0f) {
                mainprogram->timetotop = mainmix->time;
                top = max;
                max = 0.0f;
                cnt = 0;
            }
            cnt++;

            // Perform FFT for beat detection
            fftw_execute(this->auplan);

            // Beat detection processing (original approach)
            this->auoutfloat.clear();

            // FFT output has (fft_size / 2 + 1) complex elements
            int fft_output_elements = this->aufftsize / 2 + 1;
            for (int i = 0; i < fft_output_elements; i++) {
                this->auoutfloat.push_back((float)(this->auout[i][0]));
                this->auoutfloat.push_back((float)(this->auout[i][1]));
            }

            // Time calculation
            auto time = std::chrono::high_resolution_clock::now();
            std::chrono::duration<double> elapsed;
            elapsed = std::chrono::duration_cast<std::chrono::duration<double>>(
                    time - this->austarttime);
            this->autime = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();

            // Beat detection
            this->beatdet->process((float)this->autime / 1000.0f, this->auoutfloat);

            // FFT magnitudes for FFGL/ISF plugins, with logarithmic frequency mapping.
            // this->auout already holds the FFT of exactly these samples (auin), so no second FFT
            // is needed - and fftw_plan_* is not thread-safe, so no plans get created here.
            int fftHalfSize = this->aufftsize / 2;
            std::vector<float> fftMagnitudes(fftHalfSize, 0.0f);

            // Linear magnitudes, normalized so a full-scale sine gives ~1.0 (plugins expect 0..1)
            std::vector<float> linearFFT(fftHalfSize);
            float fftNorm = 2.0f / (float)this->aufftsize;
            for (int i = 0; i < fftHalfSize; i++) {
                float real = (float)this->auout[i][0];
                float imag = (float)this->auout[i][1];
                linearFFT[i] = std::min(sqrtf(real * real + imag * imag) * fftNorm, 1.0f);
            }

            // Map linear frequency bins to a logarithmic distribution (20Hz to nyquist).
            // Each output bin averages all source bins in its frequency band, so low bins don't
            // just repeat one source bin and high source bins aren't skipped.
            float nyquist = this->ausamplerate / 2.0f;
            float minFreq = 20.0f;
            float binsPerHz = (float)fftHalfSize / nyquist;
            for (int i = 0; i < fftHalfSize; i++) {
                float f0 = minFreq * powf(nyquist / minFreq, (float)i / (float)fftHalfSize);
                float f1 = minFreq * powf(nyquist / minFreq, (float)(i + 1) / (float)fftHalfSize);
                int lo = std::min((int)(f0 * binsPerHz), fftHalfSize - 1);
                int hi = std::min(std::max((int)(f1 * binsPerHz), lo + 1), fftHalfSize);

                float sum = 0.0f;
                for (int b = lo; b < hi; b++) {
                    sum += linearFFT[b];
                }
                fftMagnitudes[i] = sum / (float)(hi - lo);
            }

            // Log-spaced spectrum (20Hz - 20kHz) for the curve editor display and FFT automation of Params
            {
                float fnyq = this->ausamplerate / 2.0f;
                float fhz = fnyq / (float)fftHalfSize;  // Hz per source bin
                float fmax = std::min(20000.0f, fnyq);
                for (int i = 0; i < FFT_BINS; i++) {
                    float f0 = 20.0f * powf(1000.0f, (float)i / (float)FFT_BINS);
                    float f1 = 20.0f * powf(1000.0f, (float)(i + 1) / (float)FFT_BINS);
                    float mag = 0.0f;
                    if (f0 < fmax && fhz > 0.0f) {
                        int lo = std::min((int)(f0 / fhz), fftHalfSize - 1);
                        int hi = std::min(std::max((int)(f1 / fhz), lo), fftHalfSize - 1);
                        for (int b = lo; b <= hi; b++) mag = std::max(mag, linearFFT[b]);
                    }
                    this->fftlog[i] = mag;
                }
                fft_steer_params(this->fftlog, FFT_BINS);
            }

            // Beat info for FFGL plugins (120 bpm, phase 0 until a tempo is known)
            BeatInfo bi = this->get_beat_info();
            float bpm = bi.valid ? (float)bi.bpm : 120.0f;
            float barPhase = bi.valid ? (float)bi.barphase : 0.0f;

            // Link: propose the tempo found in the music to the session (only when it moved by more than 1 bpm)
            if (this->linksendtempo && this->linkenabled && this->linkmanager && this->beatdet->winning_bpm > 0.0f) {
                double detected = 60.0 / this->beatdet->winning_bpm;
                if (std::fabs(detected - this->linksentbpm) > 1.0) {
                    this->linkmanager->set_tempo(detected);
                    this->linksentbpm = detected;
                }
            }

            // Create stereo audio data for ISF plugins from mono source
            std::vector<float> stereoAudioForISF;
            stereoAudioForISF.reserve(samplesToProcess * 2); // Double size for stereo

            for (int i = 0; i < samplesToProcess; i++) {
                float auSample = audioSamples[i] * 0.5f + 0.5f;  // Convert -1..1 to 0..1 range
                // Create stereo from mono by duplicating channels
                stereoAudioForISF.push_back(auSample);  // Left channel
                stereoAudioForISF.push_back(auSample);  // Right channel (same as left)
            }

            // Send both FFT and raw audio data to FFGL plugins
            // Hold locks to prevent instances from being deleted
            {
                std::lock_guard<std::mutex> lock(this->ffglplugins_mutex);
                for (size_t i = 0; i < this->ffglplugins.size(); ++i) {
                    auto plug = this->ffglplugins[i];
                    if (!plug) continue;

                    // Collect strong references to instances while holding the lock
                    std::vector<std::shared_ptr<FFGLPluginInstance>> instancesCopy;
                    {
                        std::lock_guard<std::mutex> instanceLock(plug->instancesMutex_);
                        for (auto& elem : plug->instances) {
                            if (auto instance = elem.second.lock()) {
                                instancesCopy.push_back(instance);
                            }
                        }
                    }

                    // Now process instances without holding the lock (safe because we have strong references)
                    for (auto& instance : instancesCopy) {
                        if (instance && instance->isInitialized()) {
                            // Stored only; sent to the plugin on the GL thread in applyStoredAudioData()
                            instance->storeBeatInfo(bpm, barPhase);

                            // Store FFT data for frequency-based plugins
                            instance->storeAudioData(fftMagnitudes.data(), fftMagnitudes.size());

                            // Store raw audio samples for waveform-based plugins
                            instance->storeAudioSamples(audioSamples.data(), audioSamples.size());
                        }
                    }
                }
            }

            // FFT and audio to ISF plugins
            // Hold the lock for the entire duration to prevent instances from being deleted
            {
                std::lock_guard<std::mutex> lock(mainprogram->isfinstances_mutex);
                for (int i = 0; i < mainprogram->isfloader.getShaderCount(); i++) {
                    // Check bounds to prevent access violations
                    if (i >= mainprogram->isfinstances.size()) break;

                    for (auto& instance : mainprogram->isfinstances[i]) {
                        if (!instance) continue;  // Skip null instances

                        auto inputs = instance->getInputInfo();

                        // Check for FFT inputs
                        bool foundFFT = false;
                        for (auto input : inputs) {
                            if (input.type == ISFLoader::INPUT_AUDIO_FFT) {
                                foundFFT = true;
                                break;
                            }
                        }
                        if (foundFFT) {
                            // Store FFT data for audioFFT inputs (thread-safe)
                            instance->storeAudioFFTData(fftMagnitudes.data(), fftMagnitudes.size());
                        }

                        // Check for audio inputs
                        bool foundAudio = false;
                        for (auto input : inputs) {
                            if (input.type == ISFLoader::INPUT_AUDIO) {
                                foundAudio = true;
                                break;
                            }
                        }
                        if (foundAudio) {
                            // Store stereo audio samples for ISF audio inputs (thread-safe)
                            instance->storeAudioSamples(stereoAudioForISF.data(), stereoAudioForISF.size());
                        }
                    }
                }
            }

            // Beat sync of the loopstations and layers.  With Link or MIDI clock in as the beat source that is done
            // by process_link()
            if (!bi.fromlink) {
                this->process_beat_sync(bi, top);
            }
        } else {
            SDL_Delay(10);
        }
    }

    this->authreadexited = true;
}

BeatInfo Program::get_beat_info() {
    // The tempo and beat position everything that is beat synced goes by: the chosen beat source (beatsource, the
    // status box above the loopstation), Ableton Link by default if that is enabled, else MIDI clock in, else the
    // audio beat detection.  MIDI clock without a signal falls back to Link (if on) and then to the audio.
    BeatInfo bi;
    const int src = this->effective_beatsource();

    MidiClockState ms;
    if (src == 1 && this->midiclock->get_state(ms) && ms.bpm > 0.0) {
        bi.valid = true;
        bi.fromlink = true;
        bi.frommidiclock = true;
        bi.sourceid = 1;
        bi.bpm = ms.bpm;
        bi.secsperbeat = 60.0 / ms.bpm;
        const double quantum = 4.0;  // MIDI clock has no bars: a Start message is beat 0 of a 4 beat bar
        if (ms.startcount != this->midistartseen) {
            // the sender restarted its song: the position counts from 0 again, the bar start the user set is gone
            this->midistartseen = ms.startcount;
            this->midibarorigin = 0.0;
        }
        // (without a Start message the bar start is wherever the clock was joined: the user can set it, see the red
        // box next to the MIDI status)
        const double raw = ms.beatpos - this->midibarorigin;
        bi.beatpos = raw + 1024.0 * quantum;  // (same baseline as Link, see below)
        bi.barphase = std::fmod(raw, quantum) / quantum;
        if (bi.barphase < 0.0) bi.barphase += 1.0;
        return bi;
    }

    LinkState ls;
    if (src != 2 && this->linkenabled && this->linkmanager && this->linkmanager->get_state(ls) && ls.bpm > 0.0) {
        bi.valid = true;
        bi.fromlink = true;
        bi.sourceid = 0;
        bi.bpm = ls.bpm;
        bi.secsperbeat = 60.0 / ls.bpm;
        // the Link timeline is continuous but can lie below 0, and the beat sync counts intervals from a baseline
        // above 0: shift by a multiple of 1024 bars, which keeps it aligned for every power of 2 interval
        bi.beatpos = ls.beat + 1024.0 * ls.quantum;
        bi.barphase = ls.phase / ls.quantum;
        bi.peers = ls.peers;
        return bi;
    }

    // BeatDetektor's winning_bpm is seconds per beat (0 until a tempo has been detected), quarter_counter counts
    // 16th notes, and bpm_timer is the time elapsed within the current 16th.
    BeatDetektor *bd = this->beatdet;
    if (bd) {
        bi.beatpos = bd->quarter_counter / 4.0;
        if (bd->winning_bpm > 0.0f) {
            float secsPerBeat = bd->winning_bpm;
            float sixteenths = (float)(bd->quarter_counter % 16) +
                               std::min(bd->bpm_timer / (secsPerBeat / 4.0f), 1.0f);
            // continuous: the position inside the current 16th counts too (the interval counting floors it again)
            bi.beatpos = ((double)bd->quarter_counter + std::min(bd->bpm_timer / (secsPerBeat / 4.0f), 1.0f)) / 4.0;
            bi.valid = true;
            bi.secsperbeat = secsPerBeat;
            bi.bpm = 60.0f / secsPerBeat;
            bi.barphase = fmodf(sixteenths / 16.0f, 1.0f);
            // The detection finds the tempo but not where the bar starts: the user sets that (audiobarorigin, the
            // raw beat position that is the start of a bar), by clicking the red box next to the AUDIO status.
            const double raw = bi.beatpos;
            bi.beatpos = raw - this->audiobarorigin + 1024.0 * 4.0;  // (same baseline as Link, see above)
            double ph = std::fmod(raw - this->audiobarorigin, 4.0);
            if (ph < 0.0) ph += 4.0;
            bi.barphase = ph / 4.0;
        }
    }
    return bi;
}

void Program::process_beat_sync(const BeatInfo &bi, double gate) {
    // Beat sync of the loopstation elements and the layers (queue beat switching, loop beatmatching).
    // Called by the audio thread for audio beat detection, or by process_link() for Ableton Link.
    // gate is the audio peak that has to be above the beat threshold for anything to happen.
    if (!bi.fromlink && !this->beatdet) return;
    if (bi.fromlink) gate = 1.0;  // exact beat, not detected from audio: no peak needed

    const double beatpos = bi.beatpos;
    const float secsperbeat = (float)bi.secsperbeat;
    const float beatoffset = (bi.fromlink || !this->beatdet) ? 0.0f : this->beatdet->bpm_offset;

    // the beat source changed (each has its own timeline), or the Link session timeline jumped (joining another
    // session): start counting the intervals anew
    // (the user also moves the start of the bar to the nearest beat, see the red box next to the AUDIO status: the
    // beatmatched lines then jump to their position for that bar start, see userphase below)
    const bool userreset = this->beatsyncreset;
    const bool jumped = bi.sourceid != this->beatsyncsrc || (bi.fromlink && beatpos < this->aubeatpos - 0.5) ||
                        userreset;
    this->beatsyncreset = false;
    // userreset: the bar start was set to the nearest beat (the baseline 1024 * 4 is that bar start): beatpos is now a
    // little past it (clicked after the beat) or a little before it (clicked before the beat).  What is beat synced
    // jumps to that point of its interval: just past its start, or just before its end (and restarts at the beat)
    const double sincebar = beatpos - 1024.0 * 4.0;
    auto userphase = [&](double interval) {  // 0..1: position inside an interval of interval beats
        if (!userreset || interval <= 0.0) return 0.0;
        double p = std::fmod(sincebar, interval);
        if (p < 0.0) p += interval;
        return p / interval;
    };
    if (jumped) {
        this->aubeatpos = beatpos;
        this->beatsyncsrc = bi.sourceid;
    }

    // Loopstation processing
    for (int m = 0; m < 2; ++m) {
        LoopStation *lpst = (m == 0) ? lp : lpc;
        if (!lpst) continue;

        // Copy elements vector while holding lock to prevent iterator invalidation
        std::vector<LoopStationElement*> elements_copy;
        {
            std::lock_guard<std::mutex> lock(lpst->elements_mutex);
            elements_copy = lpst->elements;
        }

        for (auto elem: elements_copy) {
            if (!elem) continue;  // Skip null elements

            if (elem->beats && elem->speed) {
                // a line that follows the beat position (see LoopStationElement::beat_phase_lock()) needs no restart
                // at the interval start
                const bool locked = elem->beat_locked(bi);
                int counter2 = (int)std::floor(beatpos / elem->beats);
                if (secsperbeat > 0.0f && elem->totaltime > 0.0f) {  // (an empty line can be beatmatched before it is filled)
                    elem->speed->value = elem->totaltime / (1000.0f * secsperbeat) / elem->beats;
                }
                if (gate < mainprogram->beatthres->value) {
                    elem->speed->value = 0.0f;
                }
                else if (!locked && (userreset || counter2 > (int)std::floor(this->aubeatpos / elem->beats))) {
                    elem->speedadaptedtime = beatoffset * 1000.0f +
                                             (float)userphase(elem->beats) * elem->totaltime;
                    if (userreset && elem->totaltime > 0.0f && elem->speedadaptedtime > elem->totaltime) {
                        elem->speedadaptedtime = elem->totaltime;
                    }
                    elem->starttime = std::chrono::high_resolution_clock::now() -
                                      std::chrono::milliseconds((long long) (elem->speedadaptedtime));
                    elem->interimtime = 0;
                    elem->eventpos = 0;
                    elem->atend = false;
                }
            }
        }
    }

    // Layers processing
    if (mainmix) {
        // Copy layers vector while holding lock to prevent iterator invalidation
        std::vector<std::vector<Layer*>> layers_copy;
        {
            std::lock_guard<std::mutex> lock(mainmix->layers_mutex);
            layers_copy = mainmix->layers;
        }

        for (auto lays : layers_copy) {
            for (auto lay : lays) {
                if (!lay) continue;  // Skip null layers

                if (jumped) {
                    lay->beatdet_group = -1;
                    lay->loopbeat_group = -1;
                }

                if (lay->beats > 0.0f && lay->beatdetbut && lay->beatdetbut->value) {
                    int counter2 = (int)std::floor(beatpos / lay->beats);
                    if (lay->beatdet_group < 0) {
                        lay->beatdet_group = counter2;  // baseline: wait for next interval
                    } else if (gate < std::pow(mainprogram->beatthres->value, 4)) {
                        // music peak too low: dont switch clip
                    } else if (counter2 > lay->beatdet_group) {
                        lay->displaynextclip = true;
                        lay->beatdet_group = counter2;
                    }
                } else {
                    lay->beatdet_group = -1;
                }
                if (lay->loopbeats) {
                    // Check mouselayer is valid before dereferencing
                    if (!mainmix->mouselayer) continue;

                    float fac = mainmix->deckspeed[!mainprogram->prevmodus][mainmix->mouselayer->deck]->value;
                    if (lay->speed && lay->startframe && lay->endframe && secsperbeat > 0.0f) {
                        lay->speed->value = sqrt(((lay->endframe->value - lay->startframe->value) * lay->millif) / (1000.0f * secsperbeat) / lay->loopbeats / (fac * fac));
                    }
                    int counter2 = (int)std::floor(beatpos / lay->loopbeats);
                    if (lay->loopbeat_group < 0) {
                        lay->loopbeat_group = counter2;  // baseline: wait for next interval
                    }
                    if (gate < std::pow(mainprogram->beatthres->value, 4)) {
                        // music peak too low: dont switch clip
                        if (lay->speed) lay->speed->value = 0.0f;
                    }
                    else if (userreset || counter2 > lay->loopbeat_group) {
                        lay->loopbeat_group = counter2;
                        if (!bi.fromlink) {
                            // (with Link the playhead follows the beat position, see below)
                            // (ph: past the start of the interval when the user just set the bar start, else 0)
                            const float ph = (float)userphase((double)lay->loopbeats);
                            const float loopf = (lay->startframe && lay->endframe) ?
                                                lay->endframe->value - lay->startframe->value : 0.0f;
                            if (lay->playbut && lay->playbut->value && lay->startframe) {
                                lay->frame = lay->startframe->value + ph * loopf;
                            } else if (lay->revbut && lay->revbut->value && lay->startframe) {
                                lay->frame = lay->startframe->value;
                                if (lay->endframe && ph > 0.0f) lay->frame = lay->endframe->value - ph * loopf;
                            }
                            if (lay->bouncebut && lay->bouncebut->value == 1 && lay->startframe) {
                                lay->frame = lay->startframe->value + ph * loopf;
                            } else if (lay->bouncebut && lay->bouncebut->value == 2 && lay->endframe) {
                                lay->frame = lay->endframe->value - ph * loopf;
                            }
                        }
                    }
                    if (bi.fromlink && lay->startframe && lay->endframe) {
                        // Exact beat: phase locked loop.  The playhead is the position inside the interval of
                        // loopbeats beats, so the loop stays on the beat (and in step with every other Link
                        // participant) through tempo changes, instead of only restarting at each interval.
                        double ph = std::fmod(beatpos, (double)lay->loopbeats) / (double)lay->loopbeats;
                        float sf = lay->startframe->value;
                        float ef = lay->endframe->value;
                        if (lay->playbut && lay->playbut->value) {
                            lay->frame = sf + (float)ph * (ef - sf);
                        } else if (lay->revbut && lay->revbut->value) {
                            lay->frame = ef - (float)ph * (ef - sf);
                        } else if (lay->bouncebut && lay->bouncebut->value == 1) {
                            lay->frame = sf + (float)ph * (ef - sf);
                        } else if (lay->bouncebut && lay->bouncebut->value == 2) {
                            lay->frame = ef - (float)ph * (ef - sf);
                        }
                    }
                    lay->set_clones();
                } else {
                    lay->loopbeat_group = -1;
                }
            }
        }
    }

    this->aubeatpos = beatpos;
}

void Program::push_ffgl_beatinfo(const BeatInfo &bi) {
    // Beat info for FFGL plugins, stored and sent to the plugin on the GL thread in applyStoredAudioData().
    // The audio thread does this too, along with the audio data, but that one only runs while audio comes in.
    float bpm = bi.valid ? (float)bi.bpm : 120.0f;
    float barPhase = bi.valid ? (float)bi.barphase : 0.0f;
    std::lock_guard<std::mutex> lock(this->ffglplugins_mutex);
    for (size_t i = 0; i < this->ffglplugins.size(); ++i) {
        auto plug = this->ffglplugins[i];
        if (!plug) continue;
        std::vector<std::shared_ptr<FFGLPluginInstance>> instancesCopy;
        {
            std::lock_guard<std::mutex> instanceLock(plug->instancesMutex_);
            for (auto& elem : plug->instances) {
                if (auto instance = elem.second.lock()) {
                    instancesCopy.push_back(instance);
                }
            }
        }
        for (auto& instance : instancesCopy) {
            if (instance && instance->isInitialized()) {
                instance->storeBeatInfo(bpm, barPhase);
            }
        }
    }
}

void Program::process_link() {
    // Thread for the beat sync when Ableton Link or MIDI clock is the beat source: unlike the audio thread, it
    // doesn't need an audio input.  Idle while both are off.
    while (!this->auquit) {
        if (!this->external_beat_source()) {
            SDL_Delay(50);
            continue;
        }
        BeatInfo bi = this->get_beat_info();
        if (bi.fromlink) {
            this->process_beat_sync(bi, 1.0);
            this->push_ffgl_beatinfo(bi);
        }
        SDL_Delay(5);
    }
}

int Program::effective_beatsource() {
    const bool linkon = this->linkenabled && this->linkmanager;
    const bool midion = this->midiclockin && this->midiclock;
    const bool audioon = this->auinitialized;  // (false when no audio input device could be opened)
    int s = this->beatsource;
    if (s == 0 && !linkon) s = 1;
    if (s == 1 && !midion) s = 2;
    if (s == 2 && !audioon) {
        // no audio input: the audio beat detection is not an option
        if (linkon) s = 0;
        else if (midion) s = 1;
    }
    return s;
}

bool Program::external_beat_source() {
    return (this->linkenabled && this->linkmanager) || (this->midiclockin && this->midiclock);
}

void midiclock_apply_prefs() {
    // Called when the program starts and when the preferences are saved.  The "Use MIDI clock" item of the
    // Input Devices tab switches both clock in and clock out.
    Program *mp = mainprogram;
    mp->midiclockout = mp->midiclockin;
    mp->latsrc = -1;  // (the latency slider reloads its value, see the Link/MIDI clock status box)
    if (!mp->midiclock && (mp->midiclockin || mp->midiclockout)) {
        mp->midiclock = new MidiClock;  // only made when wanted
    }
    if (!mp->midiclock) return;

    mp->midiclock->set_offset_ms(mp->midiclockoffset);
    // restart the measuring when the source is switched on
    static bool wasin = false;
    if (mp->midiclockin != wasin) mp->midiclock->reset_input();
    wasin = mp->midiclockin;

    if (!mp->midiclockout) {
        if (mp->midiclock->output_active()) mp->midiclock->stop_output();
        mp->midiclockoutopen.clear();
    }
    else if (!mp->midiclock->output_active() || mp->midiclockoutopen != mp->midiclockoutport) {
        // sends what get_beat_info() says, phase locked to its beat position, except for MIDI clock in itself: no thru
        bool ok = mp->midiclock->start_output(mp->midiclockoutport, [](double &bpm, double &beatpos) {
            BeatInfo bi = mainprogram->get_beat_info();
            if (!bi.valid || bi.frommidiclock) return false;
            bpm = bi.bpm;
            beatpos = bi.beatpos;
            return true;
        }, 4.0);
        mp->midiclockoutopen = ok ? mp->midiclockoutport : "";
    }
}

void timecode_apply_prefs() {
    // Called when the program starts and when the preferences are saved.  The source, frame rate and offset are
    // those chosen in the timecode table view (saved in the "Invisible" tab).
    Program *mp = mainprogram;
    if (!mp->timecode) mp->timecode = new TimecodeManager;   // no threads or ports until a source needs them
    const int src = std::min(std::max((int)std::lround(mp->tcsource), 0), (int)TC_INTERNAL);
    mp->tcsource = (float)src;
    double fps = 25.0;
    bool drop = false;
    timecode_fps_from_index((int)std::lround(mp->tcfpsidx), fps, drop);
    mp->timecode->set_fps(fps, drop);
    mp->timecode->set_offset_ms(mp->tcoffset);
    mp->timecode->set_freewheel_ms(mp->tcfreewheel);
    mp->timecode->set_mtc_port(mp->mtcinport);
    mp->timecode->set_artnet_sender(mp->artnetsender);
    mp->timecode->set_source(src);

    // timecode out: MTC goes to the chosen MIDI output port (else the MIDI clock output port), LTC to the chosen audio
    // output device (else the default one); both are chosen in the list that opens when the output is selected
    const int outmode = std::min(std::max((int)std::lround(mp->tcoutmode), 0), (int)TCO_COUNT - 1);
    mp->tcoutmode = (float)outmode;
    mp->timecode->set_output(outmode, mp->mtcoutport.empty() ? mp->midiclockoutport : mp->mtcoutport);
    static SDL_AudioStream *ltcstream = nullptr;
    static std::string ltcoutopen;
    static std::atomic<int> ltcoutrate{48000};
    if (ltcstream && (outmode != TCO_LTC || ltcoutopen != mp->ltcoutdevice)) {
        SDL_DestroyAudioStream(ltcstream);
        ltcstream = nullptr;
    }
    if (outmode == TCO_LTC && !ltcstream) {
        SDL_AudioDeviceID devid = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
        if (!mp->ltcoutdevice.empty()) {
            int numdev = 0;
            SDL_AudioDeviceID *devices = SDL_GetAudioPlaybackDevices(&numdev);
            if (devices) {
                for (int i = 0; i < numdev; i++) {
                    const char *name = SDL_GetAudioDeviceName(devices[i]);
                    if (name && mp->ltcoutdevice == name) { devid = devices[i]; break; }
                }
                SDL_free(devices);
            }
        }
        // the device's own sample rate: no resampling of the generated signal
        SDL_AudioSpec native;
        SDL_zero(native);
        int nframes = 0;
        int rate = 48000;
        if (SDL_GetAudioDeviceFormat(devid, &native, &nframes) && native.freq >= 8000 && native.freq <= 192000) rate = native.freq;
        ltcoutrate = rate;
        SDL_AudioSpec spec;
        SDL_zero(spec);
        spec.freq = rate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 1;
        ltcstream = SDL_OpenAudioDeviceStream(devid, &spec,
            [](void *, SDL_AudioStream *stream, int additional, int) {
                if (additional <= 0 || !mainprogram || !mainprogram->timecode) return;
                const int n = additional / (int)sizeof(float);
                std::vector<float> buf((size_t)n);
                mainprogram->timecode->ltc_generate(buf.data(), (size_t)n, ltcoutrate.load());
                SDL_PutAudioStreamData(stream, buf.data(), n * (int)sizeof(float));
            }, nullptr);
        if (ltcstream) {
            SDL_ResumeAudioStreamDevice(ltcstream);
            ltcoutopen = mp->ltcoutdevice;
        }
        else std::cerr << "Timecode: could not open the audio output for LTC: " << SDL_GetError() << std::endl;
    }

    // LTC in: from the beat detection's input stream when that is the chosen device (or none is chosen), else from a
    // stream of its own, so LTC and the beat detection can listen to different devices
    static SDL_AudioStream *ltcin = nullptr;
    static std::string ltcinname;
    // A channel of its own (left / right) needs the stream of its own too, also on the beat detection's device (that
    // stream is mixed to mono).  The device is then the beat detection's when none is chosen (else the default one).
    const int ltcchan = std::min(std::max((int)std::lround(mp->tcltcchan), 0), 2);
    const bool wantsep = src == TC_LTC && (ltcchan != 0 || (!mp->ltcdevice.empty() && mp->ltcdevice != mp->audevice));
    const std::string ltcname = mp->ltcdevice.empty() ? mp->audevice : mp->ltcdevice;
    if (ltcin && (!wantsep || ltcinname != ltcname)) {
        SDL_DestroyAudioStream(ltcin);     // (also closes the device; waits for the callback to be done)
        ltcin = nullptr;
        ltcinname.clear();
        mp->ltcseparate = false;
    }
    if (wantsep && !ltcin) {
        SDL_AudioDeviceID devid = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
        bool found = ltcname.empty();
        if (!found) {
            int numdev = 0;
            SDL_AudioDeviceID *devices = SDL_GetAudioRecordingDevices(&numdev);
            if (devices) {
                for (int i = 0; i < numdev; i++) {
                    const char *name = SDL_GetAudioDeviceName(devices[i]);
                    if (name && ltcname == name) { devid = devices[i]; found = true; break; }
                }
                SDL_free(devices);
            }
        }
        if (found) {
            SDL_AudioSpec spec;
            SDL_zero(spec);
            // the device's own sample rate: no resampling in the stream (which would smooth the edges), and the best
            // time resolution the hardware has
            static std::atomic<int> ltcinrate{48000};
            SDL_AudioSpec native;
            SDL_zero(native);
            int frames = 0;
            int rate = 48000;
            if (SDL_GetAudioDeviceFormat(devid, &native, &frames) && native.freq >= 8000 && native.freq <= 192000) rate = native.freq;
            ltcinrate = rate;
            spec.freq = rate;
            spec.format = SDL_AUDIO_F32;
            spec.channels = 2;      // (the callback takes the chosen channel; a mono device arrives as two equal ones)
            ltcin = SDL_OpenAudioDeviceStream(devid, &spec,
                [](void *, SDL_AudioStream *stream, int, int) {
                    if (!mainprogram || !mainprogram->timecode) return;
                    static std::vector<float> buf, mono;
                    int avail = SDL_GetAudioStreamAvailable(stream);
                    if (avail <= 0) return;
                    buf.resize((size_t)avail / sizeof(float));
                    const int got = SDL_GetAudioStreamData(stream, buf.data(), (int)(buf.size() * sizeof(float)));
                    if (got <= 0) return;
                    const size_t frames = (size_t)got / (2 * sizeof(float));
                    const int chan = (int)std::lround(mainprogram->tcltcchan);     // 0 mix, 1 left, 2 right
                    mono.resize(frames);
                    for (size_t i = 0; i < frames; i++) {
                        mono[i] = chan == 1 ? buf[i * 2] : (chan == 2 ? buf[i * 2 + 1] : 0.5f * (buf[i * 2] + buf[i * 2 + 1]));
                    }
                    mainprogram->timecode->on_audio(mono.data(), frames, ltcinrate.load());
                }, nullptr);
            if (ltcin) {
                SDL_ResumeAudioStreamDevice(ltcin);
                ltcinname = ltcname;
                mp->ltcseparate = true;
            }
            else std::cerr << "Timecode: could not open the LTC input device: " << SDL_GetError() << std::endl;
        }
        else std::cerr << "Timecode: LTC input device not found: " << ltcname << std::endl;
    }
}

void link_apply_prefs() {
    // Called when the program starts and when the preferences are saved.  The values are those of the
    // "Ableton Link" item of the Program tab; the latency is the slider next to the Link status box (saved
    // as linkoffset).  The quantum is fixed at 4 beats.
    mainprogram->linklatency->value = mainprogram->linkoffset;
    if (mainprogram->linkenabled && !mainprogram->linkmanager) {
        // only made when wanted: creating the Link instance starts its own thread
        LinkManager *lm = new LinkManager;
        lm->set_offset_ms(mainprogram->linkoffset);
        mainprogram->linkmanager = lm;
    }
    if (mainprogram->linkmanager) {
        mainprogram->linkmanager->set_offset_ms(mainprogram->linkoffset);
        mainprogram->linkmanager->enable(mainprogram->linkenabled);
    }
}

void Program::stop_audio_thread() {
    this->auquit = true;
    for (int i = 0; i < 100 && !this->authreadexited; i++) {
        SDL_Delay(10);
    }
}

void Program::create_auinmenu() {
    if (this->mainmenu->state > 1 || this->filemenu->state > 1) {
        if (!this->gotaudioinputs) {
            // create menu with audio input devices
            this->auindevices.clear();
            int count = 0;
            SDL_AudioDeviceID* devices = SDL_GetAudioRecordingDevices(&count);
            std::vector<std::string> menuitems;
            for (int i = 0; i < count; i++) {
                std::string str(SDL_GetAudioDeviceName(devices[i]));
                this->auindevices.push_back(str);
                if (str == this->audevice) {
                    menuitems.push_back("v  " + str);
                }
                else {
                    menuitems.push_back("   " + str);
                }
            }
            if (devices) SDL_free(devices);
            this->make_menu("auinmenu", this->auinmenu, menuitems);
            this->auinmenu->box->upscrtovtx();
            this->gotaudioinputs = true;
        }
    }
    else this->gotaudioinputs = false;
}



void OptimizedRenderer::render(bool enableBlend, int startBatchIndex) {
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    if (enableBlend) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    } else {
        glDisable(GL_BLEND);
    }

    int startBatch = mainprogram->currbatch + ((intptr_t) mainprogram->bdtptr[mainprogram->currbatch] -
                                               (intptr_t) mainprogram->bdtexes[mainprogram->currbatch] > 0) - 1;

    // Collect batch information and calculate totals
    int validBatchCount = 0;
    int totalQuads = 0;
    int totalColorsSize = 0;
    int totalTexIndicesSize = 0;

    // startBatchIndex lets a caller (the frontbatch pass) claim batch slots
    // above whatever the previous render() call in this frame already used,
    // instead of rewinding into slot 0 and relying on numquads to mask out
    // that call's still-resident data. Starting the scan at 0 here would
    // re-collect (and re-draw) that earlier, unrelated batch data too.
    for (int i = startBatchIndex; i <= startBatch; i++) {
        int numquads = (intptr_t) mainprogram->bdtptr[i] - (intptr_t) mainprogram->bdtexes[i];
        if (numquads <= 0) continue;

        BatchInfo& batch = batches[validBatchCount];
        batch.numquads = numquads;
        batch.coordsSize = numquads * 4 * 3 * sizeof(float);
        batch.texCoordsSize = numquads * 4 * 2 * sizeof(float);
        batch.colorsSize = numquads * 4;
        batch.texIndicesSize = numquads;
        batch.batchArrayIndex = i;

        totalQuads += numquads;
        totalColorsSize += batch.colorsSize;
        totalTexIndicesSize += batch.texIndicesSize;

        validBatchCount++;
    }

    if (validBatchCount == 0) return;

    // Combine color and tex-index data into single buffers for TBO upload
    int colorOffset = 0, texIndexOffset = 0;

    for (int b = 0; b < validBatchCount; b++) {
        BatchInfo& batch = batches[b];
        int i = batch.batchArrayIndex;

        memcpy(combinedColors + colorOffset, mainprogram->bdcolors[i], batch.colorsSize);
        colorOffset += batch.numquads * 4;

        memcpy(combinedTexIndices + texIndexOffset, mainprogram->bdtexes[i], batch.texIndicesSize);
        texIndexOffset += batch.numquads;
    }

    // Upload combined data (color + tex index) once for all batches
#ifdef USE_GLES
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bdcoltex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, totalQuads, 1, GL_RGBA, GL_UNSIGNED_BYTE, combinedColors);
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bdtextex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, totalQuads, 1, GL_RED_INTEGER, GL_UNSIGNED_BYTE, combinedTexIndices);
#else
    glBindBuffer(GL_TEXTURE_BUFFER, mainprogram->boxcoltbo);
    glBufferSubData(GL_TEXTURE_BUFFER, 0, totalColorsSize, combinedColors);
    glBindBuffer(GL_TEXTURE_BUFFER, mainprogram->boxtextbo);
    glBufferSubData(GL_TEXTURE_BUFFER, 0, totalTexIndicesSize, combinedTexIndices);
#endif

    // Generate 0-based indices (same pattern reused for every batch)
    for (int q = 0; q < MAX_BATCH_QUADS; q++) {
        int v = q * 4;
        sequentialIndices[q * 6 + 0] = v;
        sequentialIndices[q * 6 + 1] = v + 1;
        sequentialIndices[q * 6 + 2] = v + 2;
        sequentialIndices[q * 6 + 3] = v + 2;
        sequentialIndices[q * 6 + 4] = v + 1;
        sequentialIndices[q * 6 + 5] = v + 3;
    }

    // Draw each batch: upload its VBO data at offset 0, set baseQuad, draw
    int totalPreviousQuads = 0;
    for (int b = 0; b < validBatchCount; b++) {
        BatchInfo& batch = batches[b];
        int i = batch.batchArrayIndex;

        // Upload this batch's vertex and texcoord data at offset 0
        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdvbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, batch.coordsSize, mainprogram->bdcoords[i]);

        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdtcbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, batch.texCoordsSize, mainprogram->bdtexcoords[i]);

        // Per-quad rounded-corner info (half w, half h, roundness, corner bitmask) -> same 4 floats on each of its 4 vertices
        for (int q = 0; q < batch.numquads; q++) {
            const float* src = mainprogram->bdround[i] + q * 4;
            float* dst = roundScratch + q * 16;
            for (int v = 0; v < 4; v++) {
                dst[v * 4 + 0] = src[0];
                dst[v * 4 + 1] = src[1];
                dst[v * 4 + 2] = src[2];
                dst[v * 4 + 3] = src[3];
            }
        }
        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdrdbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, batch.numquads * 4 * 4 * sizeof(float), roundScratch);

        // Upload 0-based indices for this batch's quad count
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, batch.numquads * 6 * sizeof(unsigned short),
                        sequentialIndices);

        // Set baseQuad so shader indexes the correct TBO region
#ifdef USE_GLES
        mainprogram->boxUniformCache->setInt("baseQuad", totalPreviousQuads);
#else
        mainprogram->uniformCache->setInt("baseQuad", totalPreviousQuads);
#endif

        // Bind textures for this batch
        for (int j = 0; j < batch.numquads; j++) {
            if (mainprogram->boxtexes[i][j] != -1) {
                int texIndex = mainprogram->bdtexes[i][j];
                if (texIndex < mainprogram->maxtexes - 2) {
                    glActiveTexture(GL_TEXTURE0 + texIndex);
                    glBindTexture(GL_TEXTURE_2D, mainprogram->boxtexes[i][j]);
                }
            }
        }

        glDrawElements(GL_TRIANGLES, batch.numquads * 6, GL_UNSIGNED_SHORT, (GLvoid*)0);

        totalPreviousQuads += batch.numquads;
    }
}

void OptimizedRenderer::text_render(int startBatchIndex) {
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthFunc(GL_LEQUAL);
#ifdef USE_GLES
    mainprogram->boxUniformCache->setBool("textmode", true);
#else
    mainprogram->uniformCache->setBool("textmode", true);
#endif

    int startBatch = mainprogram->textcurrbatch + ((intptr_t) mainprogram->textbdtptr[mainprogram->textcurrbatch] -
                                               (intptr_t) mainprogram->textbdtexes[mainprogram->textcurrbatch] > 0) - 1;

    // Collect batch information and calculate totals
    int validBatchCount = 0;
    int totalQuads = 0;
    int totalColorsSize = 0;
    int totalTexIndicesSize = 0;

    for (int i = startBatchIndex; i <= startBatch; i++) {
        int numquads = (intptr_t) mainprogram->textbdtptr[i] - (intptr_t) mainprogram->textbdtexes[i];
        if (numquads <= 0) continue;

        BatchInfo& batch = batches[validBatchCount];
        batch.numquads = numquads;
        batch.coordsSize = numquads * 4 * 3 * sizeof(float);
        batch.texCoordsSize = numquads * 4 * 2 * sizeof(float);
        batch.colorsSize = numquads * 4;
        batch.texIndicesSize = numquads;
        batch.batchArrayIndex = i;

        totalQuads += numquads;
        totalColorsSize += batch.colorsSize;
        totalTexIndicesSize += batch.texIndicesSize;

        validBatchCount++;
    }

    if (validBatchCount == 0) {
        // textmode=true above is only valid while this function is actually
        // driving a text draw. Returning here without resetting it left the
        // shader's textmode==1 branch active for whatever draws next: a
        // plain solid-color box (Tex0=255) falls into sampleFromBox()'s
        // `default: return vec4(0.0)` case, so FragColor becomes
        // vec4(correctColor.rgb, 0.0) - right color, alpha forced to 0.
#ifdef USE_GLES
        mainprogram->boxUniformCache->setBool("textmode", false);
#else
        mainprogram->uniformCache->setBool("textmode", false);
#endif
        return;
    }

    // Combine color and tex-index data into single buffers for TBO upload
    int colorOffset = 0, texIndexOffset = 0;

    for (int b = 0; b < validBatchCount; b++) {
        BatchInfo& batch = batches[b];
        int i = batch.batchArrayIndex;

        memcpy(combinedColors + colorOffset, mainprogram->textbdcolors[i], batch.colorsSize);
        colorOffset += batch.numquads * 4;

        memcpy(combinedTexIndices + texIndexOffset, mainprogram->textbdtexes[i], batch.texIndicesSize);
        texIndexOffset += batch.numquads;
    }

    // Upload combined data (color + tex index) once for all batches
#ifdef USE_GLES
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 2);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bdcoltex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, totalQuads, 1, GL_RGBA, GL_UNSIGNED_BYTE, combinedColors);
    glActiveTexture(GL_TEXTURE0 + mainprogram->maxtexes - 1);
    glBindTexture(GL_TEXTURE_2D, mainprogram->bdtextex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, totalQuads, 1, GL_RED_INTEGER, GL_UNSIGNED_BYTE, combinedTexIndices);
#else
    glBindBuffer(GL_TEXTURE_BUFFER, mainprogram->boxcoltbo);
    glBufferSubData(GL_TEXTURE_BUFFER, 0, totalColorsSize, combinedColors);
    glBindBuffer(GL_TEXTURE_BUFFER, mainprogram->boxtextbo);
    glBufferSubData(GL_TEXTURE_BUFFER, 0, totalTexIndicesSize, combinedTexIndices);
#endif

    // Generate 0-based indices (same pattern reused for every batch)
    for (int q = 0; q < MAX_BATCH_QUADS; q++) {
        int v = q * 4;
        sequentialIndices[q * 6 + 0] = v;
        sequentialIndices[q * 6 + 1] = v + 1;
        sequentialIndices[q * 6 + 2] = v + 2;
        sequentialIndices[q * 6 + 3] = v + 2;
        sequentialIndices[q * 6 + 4] = v + 1;
        sequentialIndices[q * 6 + 5] = v + 3;
    }

    // Draw each batch: upload its VBO data at offset 0, set baseQuad, draw
    int totalPreviousQuads = 0;
    for (int b = 0; b < validBatchCount; b++) {
        BatchInfo& batch = batches[b];
        int i = batch.batchArrayIndex;

        // Upload this batch's vertex and texcoord data at offset 0
        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdvbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, batch.coordsSize, mainprogram->textbdcoords[i]);

        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdtcbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, batch.texCoordsSize, mainprogram->textbdtexcoords[i]);

        // text quads are never rounded
        glBindBuffer(GL_ARRAY_BUFFER, mainprogram->bdrdbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, batch.numquads * 4 * 4 * sizeof(float), zeroRound);

        // Upload 0-based indices for this batch's quad count
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, batch.numquads * 6 * sizeof(unsigned short),
                        sequentialIndices);

        // Set baseQuad so shader indexes the correct TBO region
#ifdef USE_GLES
        mainprogram->boxUniformCache->setInt("baseQuad", totalPreviousQuads);
#else
        mainprogram->uniformCache->setInt("baseQuad", totalPreviousQuads);
#endif

        // Bind textures for this batch
        for (int j = 0; j < batch.numquads; j++) {
            if (mainprogram->textboxtexes[i][j] != -1) {
                int texIndex = mainprogram->textbdtexes[i][j];
                if (texIndex < mainprogram->maxtexes - 2) {
                    glActiveTexture(GL_TEXTURE0 + texIndex);
                    glBindTexture(GL_TEXTURE_2D, mainprogram->textboxtexes[i][j]);
                }
            }
        }

        glDrawElements(GL_TRIANGLES, batch.numquads * 6, GL_UNSIGNED_SHORT, (GLvoid*)0);

        totalPreviousQuads += batch.numquads;
    }

#ifdef USE_GLES
    mainprogram->boxUniformCache->setBool("textmode", false);
#else
    mainprogram->uniformCache->setBool("textmode", false);
#endif
}
