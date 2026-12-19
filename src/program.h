#if defined(WIN32) && !defined(__linux__)
#define WINDOWS
#elif defined(__linux__) && !defined(WIN32)
#define POSIX
#define LINUX
#elif defined(__APPLE__)
#define POSIX
#define MACOS
#endif

// BATCH_COUNT: GLES needs 4× more batches (only 13 textures/batch vs ~61 on desktop)
// MAX_BATCH_QUADS: total quads on screen per frame — same regardless of batch split frequency
#ifdef USE_GLES
#define BATCH_COUNT 256
#else
#define BATCH_COUNT 64
#endif
#define MAX_BATCH_QUADS 2048

#include <memory>

// OpenGL ES 3.0 compatibility
#ifdef USE_GLES
#define GL_CLAMP_TO_BORDER_COMPAT GL_CLAMP_TO_BORDER_EXT
#define GL_RGB_INTERNAL  GL_RGB8
#define GL_RGBA_INTERNAL GL_RGBA8
#define GL_BGRA_COMPAT   GL_BGRA_EXT
#define GL_BLEND_SRC_COMPAT GL_BLEND_SRC_RGB
#define GL_BLEND_DST_COMPAT GL_BLEND_DST_RGB
// glDrawBuffer (singular) is not in ES 3.1; use glDrawBuffers or no-op
#define glDrawBuffer_Back()        /* no-op: default FB always draws to GL_BACK in ES */
#define glDrawBuffer_Front()       /* no-op: no front-buffer rendering in ES */
#define glDrawBuffer_FBO()         do { GLenum _gles_att = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &_gles_att); } while(0)
#define glDrawBuffer_Restore(buf)  /* no-op: framebuffer binding sets correct default */
// glClearDepth takes GLclampd (double) - not in ES 3.1; use glClearDepthf
#define glClearDepth(d)            glClearDepthf((GLfloat)(d))
// glBufferStorage is GL 4.4 core; on GLES use EXT_buffer_storage
// (GL_GLEXT_PROTOTYPES must be defined so gl2ext.h declares glBufferStorageEXT)
#define glBufferStorage            glBufferStorageEXT
#ifndef GL_MAP_PERSISTENT_BIT
#define GL_MAP_PERSISTENT_BIT      GL_MAP_PERSISTENT_BIT_EXT
#endif
#ifndef GL_MAP_COHERENT_BIT
#define GL_MAP_COHERENT_BIT        GL_MAP_COHERENT_BIT_EXT
#endif
#ifndef GL_DYNAMIC_STORAGE_BIT
#define GL_DYNAMIC_STORAGE_BIT     GL_DYNAMIC_STORAGE_BIT_EXT
#endif
// GL_TEXTURE_BUFFER is EXT-suffixed in GLES (GL_EXT_texture_buffer)
#ifndef GL_TEXTURE_BUFFER
#define GL_TEXTURE_BUFFER          GL_TEXTURE_BUFFER_EXT
#endif
// glClearTexImage is EXT-suffixed in GLES (GL_EXT_clear_texture)
#define glClearTexImage            glClearTexImageEXT
// GL_STACK_OVERFLOW/UNDERFLOW use KHR suffix in GLES headers
#ifndef GL_STACK_OVERFLOW
#define GL_STACK_OVERFLOW          GL_STACK_OVERFLOW_KHR
#endif
#ifndef GL_STACK_UNDERFLOW
#define GL_STACK_UNDERFLOW         GL_STACK_UNDERFLOW_KHR
#endif
// GL_COMPLETION_STATUS is ARB-suffixed in desktop GL, KHR-suffixed in GLES
#ifndef GL_COMPLETION_STATUS_ARB
#define GL_COMPLETION_STATUS_ARB        GL_COMPLETION_STATUS_KHR
#endif
// glMaxShaderCompilerThreadsARB is KHR-suffixed in GLES
#ifndef glMaxShaderCompilerThreadsARB
#define glMaxShaderCompilerThreadsARB   glMaxShaderCompilerThreadsKHR
#endif
// glewIsSupported is not available in GLES builds
#define isGLExtSupported(name) (false)
#else
#define GL_CLAMP_TO_BORDER_COMPAT GL_CLAMP_TO_BORDER
#define GL_RGB_INTERNAL  GL_RGB
#define GL_RGBA_INTERNAL GL_RGBA
#define GL_BGRA_COMPAT   GL_BGRA
#define GL_BLEND_SRC_COMPAT GL_BLEND_SRC
#define GL_BLEND_DST_COMPAT GL_BLEND_DST
#include "HdrPresent.h"
// (with HDR on, a canvas stands in for the control window's back buffer: nothing to select then)
#define glDrawBuffer_Back()        do { if (!HdrPresent::on_canvas()) glDrawBuffer(GL_BACK_LEFT); } while(0)
#define glDrawBuffer_Front()       glDrawBuffer(GL_FRONT)
#define glDrawBuffer_FBO()         glDrawBuffer(GL_COLOR_ATTACHMENT0)
#define glDrawBuffer_Restore(buf)  glDrawBuffer(buf)
#define isGLExtSupported(name)     (glewIsSupported(name))
#endif

// Network buffer size constants
#define NETWORK_BUFFER_SIZE 148489
#define NETWORK_RECV_SIZE 148488  // Leave space for null terminator
#define NET_MAX_FRAME (256u * 1024u * 1024u)  // biggest accepted network message payload
#define NET_MAX_FILE (50u * 1024u * 1024u)    // biggest shared texture/layer/deck/mix file

#include "boost/bind.hpp"
#include "boost/asio.hpp"
#include "boost/thread/thread.hpp"
#include "boost/date_time/posix_time/posix_time.hpp"

#include <algorithm>
#include <functional>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <atomic>
#include <chrono>
#include <string>
#include <map>
namespace lut { struct Lut; }   // LUT.h
#include <unordered_map>
#include <tuple>
#include <utility>
#include <set>
#include <cstdint>
#ifdef USE_GLES
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#else
#include "GL/gl.h"
#endif
#include "BeatDetektor.h"
#include "LinkManager.h"
#include "MidiClock.h"
#include "TimecodeManager.h"
#include "fftw3.h"

#ifdef WINDOWS
#include <windows.h>
#endif
#include "FFGLHost.h"
#include "NDIManager.h"

#ifdef WINDOWS
#include "direnthwin/dirent.h"
#include "processthreadsapi.h"
#endif
#include <RtMidi.h>
// MacPorts' rtmidi is built with both CoreMIDI and JACK backends compiled
// in; the default (unspecified) API tries every compiled backend in turn,
// so RtMidiIn() attempts a JACK connection first and logs noisy "jack
// server is not running" errors before falling back to CoreMIDI, which is
// the only backend that's actually relevant on macOS. Pin it directly.
#ifdef MACOS
#define EWOC_RTMIDI_API RtMidi::MACOSX_CORE
#else
#define EWOC_RTMIDI_API RtMidi::UNSPECIFIED
#endif
#include <istream>
#include <lo/lo.h>
#include <lo/lo_cpp.h>
#ifdef POSIX
#include "dirent.h"
#include <cstring>
#include <cstdarg>
#endif
#include <cstdint>

// my own headers
#include "box.h"
#include "effect.h"
#include "node.h"
#include "mixer.h"
#include "ProjMap.h"
#include "MaskMap.h"
#include "window.h"
#include "loopstation.h"
#include "bins.h"
#include "retarget.h"
#include "UniformCache.h"
#include "styleroom.h"
#include "videogenroom.h"
#include "segmentationroom.h"

class PrefCat;
class Menu;
class LoopStation;
class Retarget;
class BinsMain;
class Bin;
class BinElement;
class ShelfElement;
class ISFLoader;
class ISFShaderInstance;

#ifdef POSIX
typedef int SOCKET;
#endif

typedef enum
{
	TM_NONE = 0,
	TM_PLAY = 1,
	TM_BACKW = 2,
	TM_BOUNCE = 3,
	TM_FRFORW = 4,
    TM_FRBACKW = 5,
    TM_STOP = 6,
    TM_LOOP = 7,
	TM_SPEED = 8,
	TM_OPACITY = 9,
	TM_FREEZE = 10,
    TM_SCRATCH1 = 11,
    TM_SCRATCH2 = 12,
    TM_SPEEDZERO = 13,
    TM_CROSS = 14,
    TM_BEATTHRES = 15,
} TM_LEARN;

typedef enum
{
	EDIT_NONE = 0,
	EDIT_CANCEL = 1,
	EDIT_BINNAME = 2,
    EDIT_BINELEMNAME = 3,
    EDIT_SHELFELEMNAME = 4,
	EDIT_STRING = 5,
	EDIT_NUMBER = 6,
    EDIT_FLOATPARAM = 7,
	EDIT_TEXTPARAM = 8,
	EDIT_STYLENAME = 9,
    EDIT_PROMPT = 10,
    EDIT_NEGPROMPT = 11,
    EDIT_SEGPROMPT = 12,
    EDIT_MSRDESC = 13,  // "Multiple subject reference" per-image description boxes (VideoGenRoom::msrEditIdx)
    EDIT_TCCELL = 14,   // a cell of the timecode table (TimecodeView.cpp)
} EDIT_TYPE;

typedef enum
{
	GUI_LINE = 0,
	GUI_TRIANGLE = 1,
	GUI_BOX = 2,
} GUI_ELEM_TYPE;

typedef enum
{
	PREF_ONOFF = 0,
	PREF_NUMBER = 1,
    PREF_STRING = 2,
    PREF_PATH = 3,
    PREF_PATHS = 4,
    PREF_MENU = 5,
} PREF_TYPE;

typedef enum
{
	ROOM_MIX = 0,
	ROOM_BINS = 1,
	ROOM_STYLE = 2,
	ROOM_GEN = 3,
	ROOM_SEGMENT = 4,
} ROOMMENU_OPTION;

struct gui_line {
	float linec[4];
	float x1;
	float y1;
	float x2;
	float y2;
};

struct gui_triangle {
	float linec[4];
	float areac[4];
	float x1;
	float y1;
	float xsize;
	float ysize;
	ORIENTATION orient;
	TRIANGLE_TYPE type;
};

struct gui_box {
	float linec[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	float areac[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	float x;
	float y;
	float wi;
	float he;
	int circle;
	GLuint tex;
	bool text = false;
    bool vertical = false;
    bool inverted = false;
    float roundness = 0.0f;  // corner roundness captured at queue time (see Program::boxroundness)
    bool roundverts[4] = {true, true, true, true};  // per-corner state captured at queue time (see Program::roundnessverts)
};


class GUI_Element {
public:
	GUI_ELEM_TYPE type;
	gui_line* line = nullptr;
	gui_triangle* triangle = nullptr;
	gui_box* box = nullptr;
};

struct BatchInfo {
    int numquads;
    int coordsSize;           // numquads * 4 * 3 * sizeof(float)
    int texCoordsSize;        // numquads * 4 * 2 * sizeof(float)
    int colorsSize;           // numquads * 4
    int texIndicesSize;       // numquads
    int batchArrayIndex;      // index in the original arrays
};

class OptimizedRenderer {
private:
    unsigned char* combinedColors;
    unsigned char* combinedTexIndices;
    unsigned short* sequentialIndices;
    float* roundScratch;      // per-vertex (halfw, halfh, roundness, cornermask) expanded from the per-quad batch data
    float* zeroRound;         // all-zero stand-in for text batches (text quads are never rounded)
    GLsizei* counts;
    const GLvoid** indices;
    BatchInfo* batches;

    size_t maxTotalColorsSize;
    size_t maxTotalTexIndicesSize;
    int maxBatches;

public:
    OptimizedRenderer(int maxQuads, int maxBatchCount) {
        maxTotalColorsSize = maxQuads * 4;
        maxTotalTexIndicesSize = maxQuads;
        maxBatches = maxBatchCount;

        combinedColors = (unsigned char*)malloc(maxTotalColorsSize);
        combinedTexIndices = (unsigned char*)malloc(maxTotalTexIndicesSize);
        sequentialIndices = (unsigned short*)malloc(maxQuads * 6 * sizeof(unsigned short));
        roundScratch = (float*)malloc(maxQuads * 4 * 4 * sizeof(float));
        zeroRound = (float*)calloc(maxQuads * 4 * 4, sizeof(float));
        counts = (GLsizei*)malloc(maxBatches * sizeof(GLsizei));
        indices = (const GLvoid**)malloc(maxBatches * sizeof(const GLvoid*));
        batches = (BatchInfo*)malloc(maxBatches * sizeof(BatchInfo));
    }

    ~OptimizedRenderer() {
        free(combinedColors);
        free(combinedTexIndices);
        free(sequentialIndices);
        free(roundScratch);
        free(zeroRound);
        free(counts);
        free(indices);
        free(batches);
    }

    void render(bool enableBlend = false, int startBatchIndex = 0);
    void text_render(int startBatchIndex = 0);
};


class Layer;

class Shelf {
public:
	bool side;
	std::string basepath = "";
	std::vector<ShelfElement*> elements;
	std::vector<Button*> buttons;
	int prevnum = -1;   // element currently showing the drag preview (-1 = none)
	int newnum = -1;
    int elemcount = 0;
	bool ret;
	ShelfElement* prevpartner = nullptr;    // element (maybe in the other shelf) showing the swap preview
    void clear_preview();
    // mousewheel walking through the content (video, multi-frame image, layer file) of the hovered element: the
    // element's thumbnail becomes the frame shown (see open_preview_layer() / step_preview_layer() in bins.cpp)
    Layer *walklay = nullptr;       // preview layer of the element being walked
    int walkidx = -1;               // element being walked (-1 = none); walklay stays null when it has nothing to walk
    int walktype = 0;
    GLuint walktex = -1;            // texture of a walked video's current frame
    GLuint walksrc = -1;            // texture showing the walked content (drawn as a popup by draw_walk_popup())
    void walk_thumb(ShelfElement *elem, int idx);
    void draw_walk_popup();
    void end_walk();
    void handle();
	void erase();
	void save(std::string path, bool undo = false, bool startsolo = true);
	bool open(std::string path, bool undo = false);
	void open_files_shelf();
	bool insert_deck(std::string path, bool deck, int pos);
	bool insert_mix(std::string path, int pos);
    void open_jpegpaths_shelf();
	Shelf(bool side);
};

// Everything that is expensive about triggering a deck / mix shelf element and that can be prepared in advance:
// the element's file never changes while it sits in the shelf.  Built on a worker thread (no GL involved) by
// shelf_cache_service(), used by Mixer::open_deck() / open_mix().
// A decoded video frame kept in CPU memory (RGBA, or the compressed DXT data for HAP): shown by a triggered layer
// until its own decoder has opened the file.  Counted in a global byte total (the 4Gb cap, see shelf_cache_service).
struct FirstFrame {
    int w = 0, h = 0;
    int compression = 0;        // HAP section type byte, as Layer::decresult->compression
    bool hap = false;
    std::vector<unsigned char> data;
    size_t acct = 0;            // bytes counted in the global total
    ~FirstFrame();
};

// a video layer in a deck / mix file whose frame is to be cached
struct FFEntry {
    std::string file;
    int frame = 0;
    int w = 0, h = 0;
    std::string key() const { return file + "|" + std::to_string(frame); }
};

struct ShelfCache {
    std::string path;           // the file this cache was built from
    std::vector<FFEntry> entries;                                       // frames worth caching (video layers)
    // launchtype 1 (Continue): per layer id, the frame the layer stood on when another launch overwrote it; the
    // element resumes there when it is triggered again (see shelf_note_overwritten)
    std::unordered_map<uint64_t, FFEntry> resume;
    std::unordered_map<std::string, std::shared_ptr<FirstFrame>> frames;    // by FFEntry::key(); main thread only
    std::unordered_set<std::string> fffailed;                           // keys that could not be captured
    bool ffdone = false;        // every entry captured / failed
    bool ffcapped = false;      // skipped because of the memory cap (retried when the current bank changes)
    long long size = -1;        // its size and mtime when it was built (a trigger re-checks both with one stat)
    long long mtime = 0;
    std::string text;           // the main section of the file (deconcatted), parsed from memory when triggered
    std::string base;           // base name of the deconcatted thumbnails <base>_N.file (kept on disk until dropped)
    int nthumbs = 0;            // number of thumbnails that were deconcatted
    ~ShelfCache();              // removes the thumbnail files
};

class ShelfElement {
public:
	int pos = -1;
	std::string path;
	std::string jpegpath;
    std::string name;
    std::string oldname;
	ELEM_TYPE type;
	GLuint tex = -1;
	GLuint oldtex = -1;
	GLuint previewtex = 0;  // non-owning: texture shown instead of tex while a drag hovers (never freed, 0 = none)
	Button* button;
    long long filesize = 0;
	Boxx* sbox;
	Boxx* pbox;
	Boxx* cbox;
	int launchtype = 0;
    float thumbframe = 0.0f;  // frame the thumbnail shows after mousewheel walking (Shelf::walk_thumb()); walking continues from there
    float quantbeats = 0.0f;  // "Quantize launch": a launch starts on the next multiple of this many beats (0 = at once)
    bool needframeset = false;
    bool thumbpending = false;  // jpegpath thumbnail still has to be loaded into tex (Shelf::open_jpegpaths_shelf)
    std::shared_ptr<ShelfCache> cache;  // prepared trigger data (deck / mix elements), null until built
    bool cachepending = false;  // queued for / being built by the cache worker
    std::shared_ptr<ShelfCache> get_cache();    // the cache if it is still valid for the file as it is now, else null
    struct StackState {
    	std::vector<uint64_t> layIds;
        std::vector<Layer*> clayers;
        std::vector<Layer*> nblayers;
        std::vector<Layer*> mixlrs[2];
        int   scrollpos[2] = {0, 0};
        bool  done = false;
        struct MaskSnapshot {
            std::vector<Layer*> masks;
            bool masked = false;
        };
        std::unordered_map<Layer*, MaskSnapshot> mask_snapshots;
    };
    std::unordered_map<void*, StackState> stack_states;
    static void*  stack_key(int comp, int deck);
    StackState&   get_state(void* key);
	float crossfade = 0.5f;
    void set_nbclayers(Layer *lay);
    void kill_clayers();
	ShelfElement(bool side, int pos, Button *but);
	~ShelfElement();
};

class Project {
	public:
		std::string path;
		std::string name;
		std::string binsdir;
		std::string recdir;
        std::string shelfdir;
        std::string elementsdir;
        std::string autosavedir;
        std::string bupp;
        std::string bupn;
        std::string bubd;
        std::string busd;
        std::string burd;
        std::string buad;
        std::string bued;
        std::unordered_set<std::string> pathsinbins;
        float ow[2] = {640.0f, 1920.0f};
        float oh[2] = {360.0f, 1080.0f};
		float targetframerate = 60.0f;
		void newp(std::string path);
		bool open(std::string path, bool autosave, bool newp = false, bool undo = false);
        void autosave();
		void save(std::string path, bool autosave = false, bool undo = false, bool nocheck = false);
        void save_as();
        void wait_for_copyover(bool undo, bool flushjpegs = true);
private:
        bool copyingover = false;
        std::mutex copyovermutex;
        std::condition_variable copyovervar;
        bool copiedover = false;
        void copy_over(std::string path, std::string path2, std::string oldprdir);
        void delete_dirs(std::string path);
        void copy_dirs(std::string path, bool rem = true);
        void create_dirs(std::string path);
        bool create_dirs_autosave(std::string path);
};

class Preferences {
	public:
		std::vector<PrefCat*> items;
		int curritem = 1;
		void load();
		void save();
        void init_midi_devices();
		Preferences();
};

class PrefItem {
	public:
		std::string name;
		PREF_TYPE type;
		void *dest;
		bool onoff = false;
		int value;
        std::string str;
        std::string path;
        Menu *menu = nullptr;
		bool renaming = false;
		bool choosing = false;
		bool onfile = true;
        int oldvalue = 0;
        std::string audevice;
		Boxx *namebox = nullptr;
		Boxx *valuebox = nullptr;
        Boxx *iconbox = nullptr;
        Boxx *rembox = nullptr;

		bool connected = true;
		bool hidden = false;    // not shown in the preferences window (still loaded and saved)
		RtMidiIn *midiin = nullptr;
		// MIDI callback context: heap copy of the port name, outlives midiin (see open_midi_port())
		std::string *midictx = nullptr;
		// port name as reported by RtMidi and its occurrence index among equally named ports,
		// used to find the right port number again when opening
		std::string rawportname;
		int rawportdup = 0;

		PrefItem(PrefCat *cat, int pos, std::string name, PREF_TYPE type, void *dest);
		~PrefItem();
};

class PrefCat {
	public:
		std::vector<PrefItem*> items;
		std::string name;
		Boxx *box;
};

class PIDev: public PrefCat {
	public:
		std::vector<std::string> onnames;
		PrefItem *clockitem = nullptr;  // "Use MIDI clock": always first in items, ahead of the devices
		void populate();
		PIDev();
};

class PIInvisible: public PrefCat {
public:
    PIInvisible();
};

class PIProj: public PrefCat {
public:
    PIProj();
};

class PIDirs: public PrefCat {
public:
    PIDirs();
};

class PIInt: public PrefCat {
	public:
		PIInt();
};
		
class PIVid: public PrefCat {
	public:
		PIVid();
};
		
class PIProg: public PrefCat {
	public:
		PIProg();
};

class PIOSC: public PrefCat {
	public:
		PIOSC();
};
		
class MidiElement {
    public:
        int midi0 = -1;
        int midi1 = -1;
        std::string midiport = "";
        void register_midi();
        void unregister_midi();
};

class LayMidi {
	public:
        MidiElement *play;
        MidiElement *genplay;
        MidiElement *backw;
        MidiElement *genbackw;
        MidiElement *pausestop;
        MidiElement *bounce;
        MidiElement *frforw;
        MidiElement *frbackw;
        MidiElement *stop;
        MidiElement *loop;
        MidiElement *scratch1;
        MidiElement *scratch2;
        MidiElement *scratchtouch;
        MidiElement *speed;
        MidiElement *speedzero;
        MidiElement *opacity;
        MidiElement *setcue;
        MidiElement *tocue;
        MidiElement *crossfade;
        MidiElement *beatthres;
        bool scrinvert = false;

        LayMidi();
        ~LayMidi();
};

class GUIString {
	public:
		std::string text;
		std::vector<float> textwvec;
		std::vector<float> texthvec;
		std::vector<std::vector<float>> textwvecvec;
		float sx;
		std::vector<float> sxvec;
		std::vector<GLuint> texturevec;

		~GUIString();
};

class OutputEntry {
	public:
		int screen;
		EWindow *win;
};

class Globals {
	public:
		float w;
		float h;
		// True (un-margined) physical height, i.e. what h would be without
		// MARGIN_TOP_WEBCAM_POINTS (see start.cpp). h is intentionally
		// shrunk so mainwindow's own content/hit-testing stays bottom-anchored
		// under the webcam housing - but the small auxiliary windows
		// (prefwindow/requesterwindow/config_midipresetswindow) are separate,
		// full-size SDL windows that were never shrunk, so their own
		// viewport sizing and Boxx::upvtxtoscr()'s "insmall" branch must use
		// this instead of h.
		float trueH;
		// Ratio between the drawable size (physical pixels, what w/h are)
		// and the window size (logical points) — 1.0 except on HiDPI/Retina
		// displays (typically 2.0), where SDL mouse events report positions
		// in logical points while rendering uses physical pixels.
		float dpiscale = 1.0f;
		// w/h in logical points (w/dpiscale, h/dpiscale) — use these, not
		// w/h, for SDL_CreateWindow()'s size arguments: SDL window creation
		// always takes logical points regardless of HiDPI, never physical
		// pixels. Equal to w/h on platforms where dpiscale is always 1.
		float logicalW;
		float logicalH;
};



extern void rec_frames();


// SDL3 replaced the old 0-based display-index API (SDL_GetDisplayBounds(int
// displayIndex, ...), SDL_GetNumVideoDisplays(), etc.) with opaque
// SDL_DisplayID values from SDL_GetDisplays() - not guaranteed to be a
// contiguous 0..N-1 range. Rather than rewrite the "screen" index arithmetic
// used throughout the multi-monitor output-window code (skip-current-display
// menu logic, OutputEntry::screen, etc.), these translate at the SDL
// boundary so that logic keeps working against plain 0-based indices
// unchanged. Declared with unsigned int/int rather than SDL_DisplayID so
// this header doesn't need SDL3 visible - defined in program.cpp using the
// real SDL3 types (SDL_DisplayID is itself just a Uint32 typedef).
unsigned int EWOC_DisplayIndexToID(int index);
int EWOC_DisplayIDToIndex(unsigned int id);

// Layer chase (timecode): a shelf launch that comes from a timecode cue carries the timecode seconds that the layers
// that it makes follow.  CHASE_NONE: not chased; CHASE_NOW: chased from the timecode at the moment of the launch (a
// beat-quantized launch starts when its beat comes, not at the cue).
const double CHASE_NONE = -1e18;
const double CHASE_NOW = -2e18;

// a shelf launch that waits for its quantize beat, see Program::shelf_triggering() / process_shelf_quantize()
struct PendingShelfLaunch {
    ShelfElement *elem = nullptr;
    int deck = -1;
    Layer *lay = nullptr;
    double chase = CHASE_NONE;  // see CHASE_NOW
    float quant = 0.0f;       // beats
    int group = 0;            // interval number (beat position / quant) at the trigger: it starts when that has moved on
    double startpos = 0.0;    // beat position at the trigger
};

class Program {
	public:
        int jav = 0;
		Project *project;
		std::string projname2 = "";
		float projow[2] = {640.0f, 1920.0f};
		float projoh[2] = {360.0f, 1080.0f};
		float projtargetframerate = 60.0f;
		NodesMain *nodesmain = nullptr;
		GLuint ShaderProgram;
		GLuint boxShaderProgram;
		GLuint EffectShaderPrograms[43];  // One program per effect (fxid 0-42)
		UniformCache* uniformCache = nullptr;
		// the floating window's own copy of the main shader program (and the cache of its uniforms): sharing one program's
		// uniform values between the main window's and that window's thread made the main window flash
		GLuint floatprogram = 0;
		UniformCache* floatcache = nullptr;
		UniformCache* boxUniformCache = nullptr;
        OptimizedRenderer *renderer = nullptr;
		// Per-user root for everything EWOCvj2 stores besides its effects: <programData>/EWOCvj2/{ComfyUI,models,scripts,
		// datasets,preferences.prefs,...}. Windows: %LOCALAPPDATA% (it used to be %ProgramData%, see DataMigration.h),
		// macOS: ~/Library/Application Support, Linux: ~/.local/share. The name is historical.
		std::string programData;
		// Machine-wide folder for the ISF / FFGL / Compute Shaders effect folders: %ProgramData% on Windows
		// (that is where ISF hosts expect shared shaders), the same as programData elsewhere.
		std::string systemData;
		GLuint fbovao;
		GLuint fbotex[4];
		GLuint frbuf[4];
		GLuint bvao;
        GLuint boxvao;
        GLuint binvao;
        GLuint quboxvao;
        GLuint prboxvao;
		GLuint tmboxvao;
        GLuint splboxvao;
		GLuint bvbuf;
        GLuint boxvbuf;
        GLuint binvbuf;
        GLuint quboxvbuf;
        GLuint prboxvbuf;
		GLuint tmboxvbuf;
        GLuint splboxvbuf;
		GLuint btbuf;
        GLuint boxtbuf;
        GLuint bintbuf;
        GLuint quboxtbuf;
        GLuint prboxtbuf;
		GLuint tmboxtbuf;
        GLuint splboxtbuf;
		GLuint texvao;
		GLuint rtvbo;
		GLuint rttbo;
        GLuint bgtex;
        GLuint splashfbo;
        GLuint splashtex;
        GLuint loktex;
		std::vector<OutputEntry*> outputentries;
		bool nomixtargets = true;
		Boxx *scrollboxes[2];
		Boxx *mainbox = nullptr;
		Layer *loadlay = nullptr;
		Layer *prelay = nullptr;
        std::vector<Layer*> dellays;
        std::vector<Effect*> deleffects;
        std::vector<std::pair<Layer*, int>> effectsToDelete;  // Layer and effect position pairs for OOM deletion
        std::vector<Layer*> ndiDisconnectedLayers;           // NDI layers whose source quit, replaced after frame
        SDL_Window *splashwindow = nullptr;
        SDL_Window *mainwindow = nullptr;
        // The window the mouse is over while a floating window exists and SDL says otherwise: pressing a mouse button in
        // a window captures the mouse for it, so during a drag from one window to the other SDL keeps reporting the first
        // one (with coordinates outside it).  Set by the_loop() from the global mouse position.
        SDL_Window *mousewin = nullptr;
        SDL_Window *mouse_focus() { return mousewin ? mousewin : SDL_GetMouseFocus(); }
		std::vector<EWindow*> mixwindows;
		std::vector<Menu*> menulist;
		std::vector<Menu*> actmenulist;
		Menu *globeffectmenu = nullptr;
		Menu *effectmenu = nullptr;
		Menu *mixmodemenu = nullptr;
        Menu *parammenu1 = nullptr;
        Menu* parammenu2 = nullptr;
        Menu *parammenu1b = nullptr;
        Menu* parammenu2b = nullptr;
		Menu* parammenu3 = nullptr;
        Menu* parammenu4 = nullptr;
        Menu* parammenu5 = nullptr;
        Menu* parammenu6 = nullptr;
		Menu* speedmenu = nullptr;
		Menu *loopmenu = nullptr;
		Menu *genmidimenu = nullptr;
		Menu *segloopmenu = nullptr;
		Menu *laymenu1 = nullptr;
        Menu *laymenu2 = nullptr;
        Menu *laymenu3 = nullptr;
        Menu* newlaymenu = nullptr;
        Menu* sourcemenu = nullptr;
        Menu* ndisourcemenu = nullptr;
		Menu* clipmenu = nullptr;
		Menu *aspectmenu = nullptr;
        Menu *monitormenu = nullptr;
        Menu *loopbackmenu = nullptr;
        Menu *mixtargetmenu = nullptr;
        bool layerdragmenufloat = false;   // the drop choice menu (LAYER / VIDEO / IMAGE) was opened by the floating window
		Menu *mixenginemenu = nullptr;
        Menu *livemenu = nullptr;
        Menu *auinmenu = nullptr;
        Menu *outlutdevmenu = nullptr;      // "Set output LUT": the output devices, each with its own LUT submenu
        std::vector<Menu*> outlutmenus;     // the LUT menus of the output devices (outlutmenu1, 2, ...)
		Menu *wipemenu = nullptr;
		Menu *transmenu = nullptr;      // layer transition: NONE + wipes
		std::vector<std::string> transwipenames;                // wipe names (no submenu entries), ISF wipes last
		std::vector<std::vector<std::string>> transdirnames;    // direction names per wipe in transwipenames
		Menu *dirmenu = nullptr;
		Menu *dir1menu = nullptr;
		Menu *dir2menu = nullptr;
		Menu *dir3menu = nullptr;
		Menu *dir4menu = nullptr;
		Menu *bankmenu = nullptr;
		Menu *binelmenu = nullptr;
		Menu *binmenu = nullptr;
		Menu* bin2menu = nullptr;
		Menu* binselmenu = nullptr;
		Menu *mainmenu = nullptr;
		Menu* shelfmenu = nullptr;
		Menu* filemenu = nullptr;
        Menu* filenewmenu = nullptr;
        Menu* fileopenmenu = nullptr;
        Menu* filesavemenu = nullptr;
        Menu* laylistmenu1 = nullptr;
        Menu* laylistmenu2 = nullptr;
        Menu* laylistmenu3 = nullptr;
        Menu* laylistmenu4 = nullptr;
        Menu* editmenu = nullptr;
		Menu* roommenu = nullptr;      // ROOMS (PRIMARY ROOM with a secondary screen)
		Menu* room2menu = nullptr;     // SECONDARY ROOM
        Menu* helpmenu = nullptr;
        Menu* lpstmenu = nullptr;
        Menu* beatmenu = nullptr;
        Menu* sendmenu = nullptr;
		Menu* optionmenu = nullptr;
        Menu* upscalemenu = nullptr;
        Menu* vidupscalemenu = nullptr;
		Menu* stylemenu = nullptr;
		Menu* layerdragmenu = nullptr;
        bool menuactivation = false;
        bool binmenuactivation = false;
		bool menuchosen = false;
        std::vector<int> prevmenuchoices;
        // typing in a menu: only the entries starting with the typed character are shown (see handle_menu)
        int menukey = 0;  // set by the event loop: a typed character (lowercase), -1 for backspace, 0 for nothing
        bool menuopen = false;  // a menu was displayed in the last frame: key presses are for that menu then
        std::set<Menu*> menusseen;  // the menus displayed in this frame
        std::map<Menu*, int> menufilter;  // per displayed menu the character its entries are filtered on
		std::vector<int> menuresults;
		std::vector<LAYMENU_OPTION> laymenuoptions;
		std::vector<LAYMENU_OPTION> laymenu2options;
		std::vector<LAYMENU_OPTION> newlayoptions;
		std::vector<ROOMMENU_OPTION> roommenuoptions;
        bool ineffmenu = false;
        bool inmonitors = false;
        bool intopmenu = false;
        bool exitedtop = false;
        bool pendingexittop = false;
        // last mouse position (window points) and smoothed movement direction inside mainwindow,
        // used to determine through which edge the mouse left mainwindow
        float mainwinmx = 0.0f;
        float mainwinmy = 0.0f;
        float mainwindx = 0.0f;
        float mainwindy = 0.0f;
        bool mouse_exited_mainwindow_top(bool floatwin = false);
        // the same for the floating window (its own position/direction, and the flags of its top bar)
        float floatwinmx = 0.0f, floatwinmy = 0.0f, floatwindx = 0.0f, floatwindy = 0.0f;
        bool floatexitedtop = false;
        bool floatpendingexittop = false;
#define FULLSCREEN_GENPREVIEW 6     // fullscreen value: the generation room's preview (0-3 monitors, 5 a layer)
		int fullscreen = -1;
		// the gen room's preview fullscreen on the display the gen room floats on (instead of fullscreen = FULLSCREEN_GENPREVIEW,
		// which is drawn on the main window): drawn by handle_binwin(), left with a click in that window or ESC
		bool genpreviewfloat = false;
		Layer *fullscreenlay = nullptr;
		bool test = false;
		float z = 0.0f;
		int mx;
		int my;
		int oldmx;
		int oldmy;
        int shelfmx;
        int shelfmy;
        int binmx;
        int binmy;
		int iemy;
        float ow[2] = {640.0f, 1920.0f};
        float oh[2] = {360.0f, 1080.0f};
		float sow = 1920.0f;
		float soh= 1080.0f;
		float oldow = 1920.0f;
		float oldoh = 1080.0f;
		float layw = 0.319f;
		float layh = 0.319f;
		float numw = 0.041f;
		float numh = 0.041f;
		float monh = 0.3f;
		float cwx;
		float cwy;
		float globw;
		float globh;
		float targetframerate;
		bool transforming = false;
		bool leftmousedown = false;
		bool middlemousedown = false;
		bool rightmousedown = false;
		// macOS only: true while a left-click that started as Ctrl+Click is
		// being treated as a right-click (classic single-button-mouse Mac
		// convention). Tracked across the down/up pair rather than
		// re-checking the live modifier state, since the user may release
		// Ctrl before releasing the mouse button.
		bool ctrlClickAsRightClick = false;
		bool leftmouse = false;
		bool orderleftmouse = false;
        bool orderleftmousedown = false;
        bool orderrightmouse = false;
        bool lmover = false;
		bool nodouble = false;
        bool fsmouse = false;
        bool binlmover = false;
        bool doubleleftmouse = false;
        bool doublemiddlemouse = false;
		bool middlemouse = false;
		bool rightmouse = false;
		float mousewheel = false;
		bool uiinput = false;  // any SDL input event this frame (mouse motion only when a button is held)
		bool layboxesvalid = false;  // make_layboxes() result still valid for the Layer::display() loop
		bool del = false;
        bool ctrl = false;
        bool shift = false;
        bool alt = false;
		bool menuondisplay = false;
		bool orderondisplay = false;
		std::vector<GLuint> ordertexes;
		int nextat = 0;
		std::atomic<bool> blocking{false};
		bool eXit = false;
        std::string appimagedir;
		std::string temppath;
		std::string exedir;  // Windows: absolute dir containing the .exe, set once at startup -
		                     // relative "./" shader lookups break later once other code (bins.cpp,
		                     // mixer.cpp, etc.) calls std::filesystem::current_path() to resolve
		                     // project-relative content paths and never restores it.
		std::string docpath;
        std::string fontpath;
        std::string contentpath;
        std::string ffgldir;
        std::string isfdir;
        std::string compdir;      // "Compute Shaders" folder, next to the ISF folder
        std::string usercompdir;  // user-writable variant (Linux/macOS), empty on Windows
        // User-writable effects dirs searched alongside the read-only bundled
        // ones (appimagedir + "/usr/share/..." on Linux, Contents/Resources/ISF
        // on macOS). Empty on Windows, where ffgldir/isfdir are already
        // user-writable (%ProgramData%/ISF is itself the documented Windows ISF
        // convention). Linux has no real cross-app standard location for either,
        // so these point at an EWOCvj2-private ~/.ewocvj2/{FFGL,ISF}. macOS does
        // have one - ~/Library/Graphics/{FreeFrame Plug-Ins,ISF} - the per-user
        // variant of the convention VDMX/Modul8/etc. use (the system-wide
        // /Library/Graphics/... siblings need admin rights, so aren't used).
        std::string userffgldir;
        std::string userisfdir;
		std::string path;
		std::vector<std::string> paths;
		std::mutex pathmutex;  // Protects path, paths, pathto, blocking for file dialog threads
		int counting = 0;
		std::string pathto;
		std::string lastSuccessfulDrive = "";  // Cache for test_driveletters optimization
        Boxx *swapdeckbox = nullptr;
		Button *toscreenA;
        Button *toscreenB;
        Button *toscreenM;
        Button *toscene[2][2][3];
        Button *backtopreA;
        Button *backtopreB;
        Button *backtopreM;
		Button *modusbut;
		Button *layerwarpbut;
		bool layerwarp = false;
		Button *projmapbut;
		bool projmap = false;
		bool mapview = false;   // the Mapping view (MaskMap.cpp): layers / mix monitors on stored beamer masks
        bool prevmodus = true;
        bool bupm = true;
		int overmodusbut = 0;
		float timeovermodusbut = 0.0f;
		int overbank = 0;
		float timeoverbank = 0.0f;
		float overboxx1 = -1.0f;
		BlendNode *bnodeend[2];
		Boxx *outputmonitor;
		Boxx *mainmonitor;
		Boxx *deckmonitor[2];
		Boxx *cwbox;
		bool cwon = false;
		int cwmouse = false;
        bool colorpicking = false;
		bool selectingparcol = false;
		bool parcoltrackon = false;
		bool cwjustactivated = false;
		Button *effcat[2];
		int efflines = 7;
		Boxx *effscrollupA = nullptr;
		Boxx *effscrolldownA = nullptr;
		Boxx *effscrollupB = nullptr;
		Boxx *effscrolldownB = nullptr;
		Boxx* addeffectbox = nullptr;
		Boxx* inserteffectbox = nullptr;
        Boxx* orderscrolldown = nullptr;
        Boxx* orderscrollup = nullptr;
        Boxx* defaultsearchscrolldown = nullptr;
        Boxx* defaultsearchscrollup = nullptr;
        Boxx* searchscrolldown = nullptr;
        Boxx* searchscrollup = nullptr;
        Boxx* aiinstallscrolldown = nullptr;
        Boxx* aiinstallscrollup = nullptr;
		bool startloop = false;
		int displayplugins = 1;
        std::string RNinstallstatus = "";
        std::string REinstallstatus = "";
        std::string EDVRinstallstatus = "";
        std::string FVSRinstallstatus = "";
        std::string HYinstallstatus = "";
        std::string HYFinstallstatus = "";
        std::string FSinstallstatus = "";
        std::string SAMinstallstatus = "";
        std::string LTXBF16installstatus = "";
        std::string LTXNVFP4installstatus = "";
        std::string LTXGGUFinstallstatus = "";
		std::mutex installstatusMutex;
		bool aiinstalling = false;		// an optional AI module install is underway (warned about on quitting)

        // LTX 2 Fast Blackwell (NVFP4) GPU gating - detected once and cached (shells out to
        // nvidia-smi), not re-checked every frame. Reset only when the install screen reopens.
        bool ltxBlackwellChecked = false;
        bool ltxBlackwellDetected = false;
        // any NVIDIA GPU (ReCoNet training needs CUDA) - detected once and cached the same way
        bool nvidiaChecked = false;
        bool nvidiaDetected = false;
        std::string nvidiaGPUName = "";
        std::string ltxBlackwellGPUName = "";

        // HuggingFace token entry for LTX 2 High Quality (gated Lightricks/LTX-2.5 download)
        bool enteringLtxHFToken = false;
        std::string ltxHFToken = "";
        bool firsttime = true;
        bool newproject = false;
        bool newproject2 = false;
		std::vector<std::string> recentprojectpaths;
		bool wiping = false;
		float texth;
		float buth;
        float bdcoords[BATCH_COUNT][32768];
        float bdtexcoords[BATCH_COUNT][32768];
        unsigned char bdcolors[BATCH_COUNT][4096];
        unsigned char bdtexes[BATCH_COUNT][1024];
        float bdround[BATCH_COUNT][4096];  // per quad: half width, half height (NDC), roundness, rounded-corner bitmask
        float textbdcoords[BATCH_COUNT][32768];
        float textbdtexcoords[BATCH_COUNT][32768];
        unsigned char textbdcolors[BATCH_COUNT][4096];
        unsigned char textbdtexes[BATCH_COUNT][1024];
		std::vector<float> bdwi;
		std::vector<float> bdhe;
        float* bdvptr[BATCH_COUNT];
        float* bdtcptr[BATCH_COUNT];
        unsigned char* bdcptr[BATCH_COUNT];
        unsigned char* bdtptr[BATCH_COUNT];
        float* bdrptr[BATCH_COUNT];
        GLuint* bdtnptr[BATCH_COUNT];
        float* textbdvptr[BATCH_COUNT];
        float* textbdtcptr[BATCH_COUNT];
        unsigned char* textbdcptr[BATCH_COUNT];
        unsigned char* textbdtptr[BATCH_COUNT];
        GLuint* textbdtnptr[BATCH_COUNT];
		GLuint bdvao;
		GLuint bdvbo;
		GLuint bdtcbo;
		GLuint bdrdbo;  // per-vertex rounded-corner info, vertex attribute 2
		GLuint bdibo;
		int boxcount;
		GLint maxtexes = 16;
		// Usable element count for shader.fs's "boxSampler[]" array: maxtexes minus
		// however many other fixed sampler uniforms that same fragment shader declares
		// alongside it. GLSL reserves one texture image unit per declared sampler
		// regardless of runtime branching, so this must leave room for those or the
		// shader fails to link ("too many fragment shader texture samplers").
		GLint maxboxtexes = 14;
        int countingtexes[BATCH_COUNT];
        GLuint boxtexes[BATCH_COUNT][1024];
        int textcountingtexes[BATCH_COUNT];
        GLuint textboxtexes[BATCH_COUNT][1024];
		int boxoffset[BATCH_COUNT];
        int currbatch = 0;
        int textcurrbatch = 0;
		short indices[MAX_BATCH_QUADS * 6];
		float boxz = 0.0f;
		bool directmode = false;
		bool frontbatch = false;
		// Corner roundness applied by draw_box()/draw_direct() to every box drawn while it is set:
		// 0 = square, 1 = fully rounded (radius = half the shorter side). Use BoxRoundness to set it scoped.
		float boxroundness = 0.0f;
		// Which corners of the box get rounded, indexed by quad vertex: 0 = top-left, 1 = bottom-left,
		// 2 = top-right, 3 = bottom-right (the order draw_box() writes its vertices in). All true by default.
		bool roundnessverts[4] = {true, true, true, true};
		// Set while a box border is drawn: its rounded edge is cut hard (no alpha anti-aliasing)
		bool roundhardedge = false;
		// Roundness used for Param boxes (outer and inner)
		float paramroundness = 0.5f;
        std::vector<GUI_Element*> guielems;
        std::vector<GUI_Element*> binguielems;
		Boxx* delbox = nullptr;
		Boxx* addbox = nullptr;
        bool repeatdefault = true;
        bool autoplay = true;
        std::chrono::high_resolution_clock::time_point now;
        GLsync syncobj = nullptr;
        AVFormatContext* audio = nullptr;
        AVCodecContext *audio_dec_ctx = nullptr;
        BeatDetektor *beatdet = nullptr;
        std::chrono::high_resolution_clock::time_point austarttime;
        size_t autime = 0;
        double aubeatpos = 0.0;     // beat position at the previous beat sync tick, see process_beat_sync()
        int beatsyncsrc = -1;       // BeatInfo::sourceid of the previous beat sync tick
        LinkManager *linkmanager = nullptr;
        bool linkenabled = false;   // "Ableton Link" preference: the beat comes from Link instead of audio detection
        float linkoffset = 0;       // ms, the latency slider's value as saved in the preferences ("Invisible" tab)
        Param *linklatency = nullptr;  // latency slider next to the Link status box
        bool linksendtempo = false; // propose the tempo detected from the audio input to the Link session
        LoopStationElement *lpstemptyelem = nullptr;  // the empty loopstation line whose beatmatching menu is open, see handle_lpstmenu()
        double linksentbpm = 0.0;
        MidiClock *midiclock = nullptr;
        bool midiclockin = false;       // the beat comes from MIDI clock (24 PPQN) received on midiclockinport, ahead of Link and audio
        std::string midiclockinport;    // name of the MIDI input device that is the clock source (empty: any)
        bool midiclockout = false;      // send MIDI clock (and Start/Stop) following the current beat source to midiclockoutport
        std::string midiclockoutport;   // name of the MIDI output port (empty: the first one)
        std::string midiclockoutopen;   // the output port that is open at the moment
        float midiclockoffset = 0;      // ms the incoming clock's beat position is looked ahead (+) or behind (-)
        TimecodeManager *timecode = nullptr;   // made by timecode_apply_prefs()
        float tcsource = 0;             // TimecodeSource that is chosen in the timecode table view, saved in the "Invisible" prefs tab
        float tcfpsidx = 2;             // index into the frame rates of the timecode table view (see timecode_fps_list()), saved too
        float tcoffset = 0;             // ms the timecode position is moved (+) or delayed (-), saved too
        float tcchase = 0;              // layer chase on: layers that timecode cues launch from the shelf follow the timecode, saved too
        float tcoutmode = 0;            // timecode output: 0 off, 1 MTC (the MIDI clock output port), 2 Art-Net, 3 LTC (default audio output), saved too
        std::string ltcdevice;          // audio input device for LTC ("" or the beat detection's device: that stream is shared), saved too
        std::string mtcoutport;         // MIDI output port for timecode out as MTC ("" the MIDI clock output port), saved too
        std::string ltcoutdevice;       // audio output device for timecode out as LTC ("" the default device), saved too
        std::string mtcinport;         // MIDI input port the MTC is taken from ("" any open port), saved too
        std::string artnetsender;       // IP address the Art-Net timecode is taken from ("" any sender), saved too
        float tcltcchan = 0;           // channel of the LTC input stream: 0 mix, 1 left, 2 right (a channel of its own uses a separate stream), saved too
        bool ltcseparate = false;       // LTC comes from its own input stream (set by timecode_apply_prefs); the beat detection's tap then stays off
        float tcfreewheel = 0;         // ms: an external source that stops sending keeps the clock running this long (a dropout), 0 is off, saved too
        float tcpreroll = 500;          // ms: SHELF cues (video / layer files) load this long before their time and appear at it; 0 is off, saved too
        // timing diagnostics (table view status line): last cue lateness against its scheduled fire time (ms), the largest
        // distance between the frame a chased layer should show and the frame its decoder has (frames)
        float tcdiagcue = 0.0f;
        float tcdiaglag = 0.0f;
        double tcframelead = 0.0;       // half the display frame period (s): cues fire when they are nearer than that, so the nearest frame gets them
        bool tcchasevalid = false;      // set every frame by timecode_update(): chase is on, live modus, and there is a timecode position
        double tcchasesecs = 0.0;       // that position (seconds), what chased layers follow
        double midishelfchase = CHASE_NONE;  // chase of the shelf trigger that midishelfelem waits to carry out (from the OSC trigger)
        int midishelfdeck = -1;         // destination of that trigger: deck (0, 1) and layer number (from 1), -1: the selected layers
        int midishelflay = -1;
        double shelfchasenow = CHASE_NONE;   // chase of the launch that shelf_triggering_chased() is carrying out
        bool timecodeview = false;      // the timecode table is open (live modus only), see TimecodeView.cpp
        bool timecoderesume = false;    // the table was open when another room (or mask retargeting) was entered: it opens again on return
        Button *timecodebut = nullptr;  // opens the timecode table, right above modusbut
        int beatsource = 0;             // the beat source that is chosen: 0 Link, 1 MIDI clock, 2 audio beat detection.
                                        // Stepped through by clicking the status box above the loopstation, saved in the project
        double audiobarorigin = 0.0;    // raw beat position of the audio beat detection that the user set as the start of a bar
        double midibarorigin = 0.0;     // the same for MIDI clock: where the user said a bar starts, forgotten when a Start message comes in
        unsigned midistartseen = 0;     // MidiClockState::startcount at the last get_beat_info()
        bool beatsyncreset = false;    // restart the beat sync's interval counting at the next tick (the bar start was moved
                                       // to the nearest beat: synced things jump to their position for that bar start)
        int effective_beatsource();     // beatsource, or the next one that is available (Link and MIDI clock need to be on)
        int latsrc = -1;                // which offset the latency slider next to the status box shows: 0 Link, 1 MIDI clock, -1 reload
        bool external_beat_source();    // Link or MIDI clock in is enabled: process_link() does the beat sync instead of the audio thread
        float topquality = 0.0f;
        float timetotop = 0.0f;
        float qtime = 0.0f;
        bool inbetween = false;


        GLuint boxcoltbo;
		GLuint boxtextbo;
		GLuint boxbrdtbo;
		GLuint bdcoltex;
		GLuint bdtextex;
		GLuint bdbrdtex;

		std::unordered_map<std::string, int> wipesmap;
        std::vector<int> abeffects;
        std::vector<int> absources;

        SDL_Window* requesterwindow = nullptr;
        SDL_Window* dummywindow = nullptr;

        SDL_Window* config_midipresetswindow = nullptr;
		bool drawnonce = false;
		bool midipresets = false;
		int midipresetsset = 0;
		int configcatmidi = 0;
        bool scratch2phase = 0;
        Boxx* tmcat[4];
        Boxx* tmset[4];
        Boxx* tmscratch1 = nullptr;
        Boxx* tmscratch2 = nullptr;
        Boxx *tmfreeze = nullptr;
        Boxx *tmscrinvert = nullptr;
		Boxx *tmplay = nullptr;
		Boxx *tmbackw = nullptr;
		Boxx *tmfrforw = nullptr;
        Boxx *tmfrbackw = nullptr;
        Boxx *tmstop = nullptr;
        Boxx *tmloop = nullptr;
		Boxx *tmspeed = nullptr;
		Boxx *tmspeedzero = nullptr;
        Boxx *tmopacity = nullptr;
        Boxx *tmcross = nullptr;
        Boxx *tmbeatthres = nullptr;
		TM_LEARN tmlearn = TM_NONE;
		TM_LEARN tmchoice = TM_NONE;
		int waitmidi = 0;
		std::vector<std::string> openports;
		std::vector<PrefItem*> pmon;
		std::chrono::steady_clock::time_point stt;
		std::vector<unsigned char> savedmessage;
		std::string savedmidiport;

		// MIDI message queue: callback pushes here, main thread drains
		struct MidiQueueMessage {
			int midi0;
			int midi1;
			float midi2;
			std::string midiport;
		};
		std::mutex midiQueueMutex;
		std::vector<MidiQueueMessage> midiQueue;
		// CC dead-zone filter: last processed value per (midi0, midi1, port)
		std::map<std::tuple<int,int,std::string>, float> midiCCLastValue;
		int midiCCDeadZone = 1;  // ignore CC changes smaller than this

		// Throttle init_midi_devices: only run once per second
		std::chrono::steady_clock::time_point lastMidiDeviceInit;

		bool queueing = false;
		int filecount = 0;
        bool openerr = false;

		SDL_Window *prefwindow = nullptr;
        bool prefon = false;
        bool prefoff = true;
		bool enteringprefs = false;
        bool filereqon = false;
		Preferences *prefs;
		bool needsclick = false;
		bool insmall = false;
		bool showtooltips = true;
		bool longtooltips = true;
		Boxx *tooltipbox = nullptr;
		float tooltipmilli = 0.0f;
        bool ttreserved = false;
        bool boxhit = false;
        bool autosave = true;
        bool undoon = true;
        bool stashvideos = false;
        bool shelffirstframes = true;   // preference: cache the first frames of shelf decks / mixes (shelf_ff_service)
        // experimental 16-bit processing and 10-bit output.  The *pref members are the settings, the others what
        // this session runs with: fixed at startup, since textures and output windows keep their format
        bool deepcolorpref = false;
        bool output10pref = false;
        bool deepcolor = false;
        bool output10 = false;
        bool hdroutputpref = false;  // "HDR output (experimental)" as saved
        bool hdroutput = false;      // ... as this session runs
        HdrPresent *mainhdr = nullptr;   // HDR presentation of the control window
        void attach_main_hdr();          // once it is shown; needs the main context
        void swap_main_window();         // instead of SDL_GL_SwapWindow(mainwindow)
        GLint texformat = GL_RGBA8;     // of the textures that layers, effects and mixes are rendered into
        void read_processing_prefs();
        // runs make() (which creates an output window), asking for a 10-bit window when that is on
        SDL_Window* create_output_window(const std::function<SDL_Window*()> &make);
        // borderless fullscreen on the display with these bounds, for new windows and ones from the pool
        void place_output_window(SDL_Window *win, const SDL_Rect &display);
		float asminutes = 1;
		int astimestamp = 0;
		float qualfr = 1;
        bool keepmaskpref = false;
        bool keepeffpref = false;
        bool swappingscene = false;
        bool autosaving = false;
        int concatting = 0;
        std::mutex concatlock;
        std::condition_variable concatvar;
        std::mutex ordermutex;
        std::condition_variable ordercv;
        bool goconcat = false;
        int numconcatted = 0;
        int concatlimit = 0;
        int concatsuffix = 0;
        bool startsolo = false;
        bool saveas = false;
        bool inautosave = false;
        bool openautosave = false;
        std::vector<std::string> oldbins;
        bool err = false;

        std::unordered_map <std::string, GUIString*> guitextmap;
        std::unordered_map <std::string, GUIString*> prguitextmap;
        std::unordered_map <std::string, GUIString*> tmguitextmap;
        std::unordered_map <std::string, GUIString*> flguitextmap;
        // Every {string, smflag} render_text() has cached a texture for during the text input
        // session currently being edited (do_text_input()/do_text_input_multiple_lines()) -
        // flushed via delete_text() in end_input() so the cache doesn't grow forever as the
        // user types.
        std::set<std::pair<std::string, int>> inputtexttracker;
        std::unordered_map <std::string, std::string> devvideomap;
        std::vector<std::wstring> livedevices;
        std::vector<std::string> devices;
        std::vector<std::string> auindevices;
        std::vector<std::string> adevices;
        std::string audevice;
        std::atomic<bool> audioinit{false};
        SDL_AudioDeviceID audeviceid = 0;
        SDL_AudioStream* auStream = nullptr;
        float ausamplerate = 0.0f;
        float* aubuffer = nullptr;
        int aubuffersize = 0;
        int ausamples = 0;
        int aufftsize = 0;
        SDL_AudioFormat auformat = SDL_AUDIO_UNKNOWN;
        int auchannels = 0;
        std::vector<float> auoutfloat;
        float fftlog[FFT_BINS] = {0.0f};  // latest spectrum magnitudes (0-1), log-spaced 20Hz - 20kHz
        int auoutsize = 0;
        double* auin = nullptr;
        fftw_complex* auout = nullptr;
        fftw_plan auplan = nullptr;
        std::atomic<bool> auinitialized{false};
        std::atomic<bool> auquit{false};
        std::atomic<bool> authreadexited{false};
        std::vector<std::string> busylist;
		std::vector<Layer*> busylayers;
		std::vector<Layer*> mimiclayers;
        mutable std::recursive_mutex busylayers_mutex;

		bool mixroom = false;
		bool binsroom = false;
        bool styleroom = false;
        bool genroom = false;
        bool segmentationroom = false;
		BinElement *dragbinel = nullptr;
		Clip *dragclip = nullptr;
        bool draggedclip = false;
        Layer *draglay = nullptr;
        int draglaypos = -1;
        int draglaydeck = -1;
		std::string dragpath;
		int dragpos = -1;
		bool drag = false;
        bool draggingrec = false;
		bool inwormgate = false;
		Button* wormgate1 = nullptr;
        Button* wormgate2 = nullptr;
		Button* wormgate3 = nullptr;
        Button* wormgate4 = nullptr;
        Button* wormgate5 = nullptr;
		DIR *opendir = nullptr;
        bool submenuscreated = false;
        bool gotaudioinputs = false;
        // Calibration LUT per output device (display name -> LUT name, see LUT.h); no entry = none.  It is applied to
        // everything shown on that display's output windows (output_video()) and kept in the preferences, not in the project.
        std::map<std::string, std::string> outputluts;
        std::vector<std::string> outlutdevnames;   // display names in the output device menu
        bool gotoutluts = false;
		Boxx *masksback[2];
		float frameinc = 0.0f;

		EDIT_TYPE renaming = EDIT_NONE;
        bool renamingstyle = false;
        bool renamingseat = false;
        bool renamingip = false;
        bool enteringserverip = false;
        Boxx* renamingbox = nullptr;
		std::string choosedir = "";
		std::string inputtext;
		int cursorpos0 = 0;
		// set by a click that starts a multiline text edit: the cursor goes to the clicked position (else the end)
		bool textclickplace = false;
		// a selection is being dragged in a multiline text edit; its button release is reported separately
		// (textdragrelease) so that it doesn't count as a click on whatever is under the pointer
		bool textdragging = false;
		bool textdragrelease = false;
		int cursorpos1 = -1;
		int cursorpos2 = -1;
		int cursortemp1 = -1;
		int cursortemp2 = -1;
		bool cursorreset = true;
		bool arrowup = false;
		bool arrowdown = false;
		float cursorpixels = -1;
		float startpos = 0;
		int startcursor = 0;
		int endcursor = 0;
        bool copytocomp = false;

		int numcores = 0;
		int maxthreads;
		std::atomic<int> encthreads{0};
		bool threadmode = true;
		std::mutex hapmutex;
		std::condition_variable hap;
		bool hapnow = false;

        std::mutex orderglcmutex;
        std::condition_variable orderglccond;
        bool orderglcswitch = false;
        std::vector<std::string> getvideotexpaths;
        std::vector<Layer*> getvideotexlayers;
        std::vector<Layer*> errlays;
        bool gettinglayertex = false;
        Layer *gettinglayertexlay = nullptr;
        std::vector<Layer*> gettinglayertexlayers;
        std::string result;
        int32_t resnum = -1;

        std::string projdir;
        std::string gendir;
		std::string binsdir;
        std::string currprojdir;
        std::string currgendir;
		std::string currbinsdir;
		std::string currshelfdir;
		std::string currrecdir;
		std::string currshelfdirdir;
        std::string currfilesdir;
        std::string currelemsdir;
        std::string ffglfiledir;
		std::string homedir;
		std::string datadir;
		std::string fontdir = "/usr/share/fonts";
		// macOS only: the running .app bundle's Contents/Resources directory
		// (set in Program::Program()), used to locate bundled shaders/images
		// the way LINUX uses appimagedir + "/usr/share/ewocvj2".
		std::string resourcedir;
		bool openshelfdir = false;
		std::string shelfpath;
		int shelfdircount;
		bool openfilesshelf = false;
		int shelffileselem;
		int shelffilescount;
		int shelfdragnum = -1;
		ShelfElement *shelfdragelem = nullptr;
		ShelfElement *layerdragshelfelem = nullptr;
		Shelf *layerdragshelf = nullptr;
		bool shelftexswapped = false;
        bool catchup = false;
        ShelfElement* midishelfelem = nullptr;
        ShelfElement* midiconfigshelfelem = nullptr;
		Shelf *shelves[2][4];
		int inshelf = -1;
		int inclips = -1;
        bool clipsaving = false;
		bool openclipfiles = false;
		int clipfilescount = 0;
		Clip* clipfilesclip = nullptr;
		Layer* clipfileslay = nullptr;
		bool openfileslayers = false;
		bool openfilesqueue = false;
		int pathscount = 0;
        Layer* fileslay = nullptr;
		int fileslaypos = 0;
        bool addedlay = false;
        Layer* prevlayer = nullptr;
        int laypos = -1;
		int multistage = 0;
		Effect* drageff = nullptr;
		int drageffpos = -1;
		bool drageffsense = false;
		std::string dragstr = "";
		int dragpathpos = -1;
		bool dragpathsense = false;
		std::vector<Boxx*> pathboxes;
        std::vector<GLuint> pathtexes;
        std::vector<GLuint> vidtexes;
        std::vector<std::string> pathtstrs;
        int pathscroll = 0;
        int aiinstallscroll = 0;
        int onoffscroll = 0;
        bool prefonoff = false;
		bool indragbox = false;
		Boxx* dragbox = nullptr;
		bool dragmiddle = false;
		bool dragout[2] = { true, true };
        std::string quitting;
        std::string infostr;
        bool infoanswer = false;
        bool shutdown = false;
        bool projnamechanged = false;
        std::string projname;
		bool saveproject = false;
        bool adaptivelprow = false;
        bool steplprow = false;
		bool logotext = true;
		// OSC preferences, see PIOSC and osc_apply_prefs() (the values that count are those of the preference items)
		bool osccontrol = true;
		float oscport = 9000.0f;
		float oscfeedbackport = 9001.0f;
		bool osclocalhost = false;
		std::string oscpassword;
		bool oscsafemode = false;
		bool oscoldhw = false;
        float ordertime = 0.0f;
        bool sameeight = false;
        bool check = false;
        bool lpstmenuon = false;
        bool lpstmultimenu = false;
        // a left click was released (set by the event loop, before anything could use up leftmouse); the loopstation
        // reads it to cancel its multiple selection
        bool leftupevent = false;
        int leftupx = 0, leftupy = 0;  // lpstmenu is open for the multiple line selection (just "MIDI Learn")
        std::vector<char*> dropfiles;
        bool stringcomputing = false;

        ShelfElement *lpstelem = nullptr;

    #ifdef WINDOWS
        SOCKET sock = INVALID_SOCKET;
		std::vector<SOCKET> connsockets;
    #endif
    #ifdef POSIX
        int sock = -1;
		std::vector<int> connsockets;
    #endif
		std::string sockname;
		std::vector<std::string> connsocknames;
        int last_recv_bytes = 0;  // Track bytes received in last bl_recv call
        std::atomic<bool> server{false};
        std::atomic<int> connected{0};
        std::atomic<bool> connfailed{false};
        std::string seatname = "SEAT";
        std::string netpassword;  // handshake password: a seat can only connect to a server with the same one (empty = none)
        std::string oldseatname = "SEAT";
        std::string serverip = "0.0.0.0";
        bool serveripchanged = false;
        std::string localip;
        std::string publicip;  // Public/internet IP for remote connections
        std::string manualserverip;  // Manually entered server IP for clients
        std::string broadcastip;
        struct sockaddr_in serv_addr_server = {};  // Zero-initialized
        struct sockaddr_in serv_addr_client = {};  // Zero-initialized
        class UPnPPortMapper* upnpMapper = nullptr;  // UPnP port forwarding manager
        std::mutex upnpMutex;  // Protects upnpMapper access from multiple threads

        struct DiscoveredSeat {
            std::string ip;
            std::string name;
            std::chrono::steady_clock::time_point lastSeen;
        };
        std::vector<DiscoveredSeat> discoveredSeats;
        std::mutex discoveryMutex;
        std::atomic<bool> discoveryRunning{false};
        std::atomic<bool> discoveryInitialized{false};
        int discoverySocket = -1;
        std::atomic<bool> autoConnectAttempted{false};
        std::atomic<bool> autoServerAttempted{false};
        std::chrono::steady_clock::time_point discoveryStartTime;
        std::thread *clientthread = nullptr;
#ifdef WINDOWS
        std::unordered_map<std::string, SOCKET> connmap;
#endif
#ifdef POSIX
        std::unordered_map<std::string, int> connmap;
        #endif
        std::mutex clientmutex;
        std::condition_variable startclient;

        // Subscription management: tracks which clients want updates for which bins
        // Key: (bin_owner_seatname, bin_name), Value: set of subscriber seatnames
        std::map<std::pair<std::string, std::string>, std::unordered_set<std::string>> subscriptionMap;
        std::mutex subscriptionMutex;

#ifdef LINUX
        std::unordered_map<std::string, GLuint> v4l2lbtexmap;
        std::unordered_map<std::string, size_t> v4l2lbnewmap;
        std::unordered_map<std::string, int> v4l2lboutputmap;
#endif

        std::vector<std::string> *prefsearchdirs;
        int choosing = -1;
        int pathrenaming = -1;

        // UNDO
        bool recundo = false;
        bool undoing = false;
        int undopos = 0;
        int undopbpos = 0;
        bool inbox = false;
        void *currundoelem = nullptr;
        char undowaiting = 0;
        std::unordered_set<Param*> undoparams;
        std::unordered_set<Button*> undobuttons;
        std::vector<std::vector<std::tuple<std::tuple<Param*, Button*, int, int, int, int, int, std::string, uint64_t>, std::variant<float, std::string>>>> undomapvec;
        bool undoskipped = false;
        std::vector<std::string> undopaths;
		bool waitfortempmap = false;
        std::unordered_map<Shelf*, bool> shelfjpegpaths;
        bool openjpegpathsshelf = false;
        bool keepthumbsrc = false;  // read_layers(): copy the deconcatted thumbnails instead of consuming them (shelf cache)
        bool adaptparaming = false;
        int transferclonesetnr = -1;
        Param *beatthres;
        float minbpm = 90;
        ShelfElement *renamingshelfelem = nullptr;

        Boxx *boxshown;
        Boxx *boxbefore;
        Boxx *boxafter;
        Boxx *boxlayer;

        std::multimap<std::tuple<int, int, GLint>, GLuint> texpool;
        std::multimap<int, std::pair<GLuint, GLubyte*>> pbopool;
        std::unordered_set<GLuint> fbopool;
        std::multimap<std::tuple<int, int>, SDL_Window*> winpool;
        std::unordered_map<GLuint, GLint> texintfmap;
        std::unordered_map<GLuint, std::pair<int,int>> texsizemap;


        std::vector<std::string> ffgleffectnames;
        std::vector<std::string> ffglsourcenames;
        std::vector<std::string> ffglmixernames;
        std::vector<std::shared_ptr<FFGLPlugin>> ffglplugins;
        std::vector<std::shared_ptr<FFGLPlugin>> ffgleffectplugins;
        std::vector<std::shared_ptr<FFGLPlugin>> ffglsourceplugins;
        std::vector<std::shared_ptr<FFGLPlugin>> ffglmixerplugins;
        std::mutex ffglplugins_mutex;  // Protects ffglplugins and their instances from concurrent access
        FFGLHost *ffglhost = nullptr;
        std::unordered_set<std::string> missingplugs;
        GLuint redgradienttex;
        GLuint redgradientfbo;
        GLuint greengradienttex;
        GLuint greengradientfbo;
        GLuint bluegradienttex;
        GLuint bluegradientfbo;
        GLuint huegradienttex;
        GLuint huegradientfbo;
        GLuint satgradienttex;
        GLuint satgradientfbo;
        GLuint brightgradienttex;
        GLuint brightgradientfbo;
        GLuint alphagradienttex;
        GLuint alphagradientfbo;

        ISFLoader isfloader;
#ifndef USE_GLES
        ComputeGenLoader compgenloader;   // compute-shader generators, see ComputeGen.h
#endif
        std::vector<std::string> compsourcenames;     // generator names (upper case), index = compute source number
        std::vector<std::string> compsourcedisplay;   // numbered menu names that are saved in projects
        std::vector<std::string> isfeffectnames;
        std::vector<std::string> isfsourcenames;
        std::vector<std::string> isfmixernames;
        std::vector<int> isfwipemixernrs;   // indices into isfmixernames of mixers whose first param is PROGRESS
        std::vector<int> isfmixmodemixernrs;// indices into isfmixernames of all other mixers (listed in mixmodemenu)
        bool is_isfwipemixer(int isfnr) {
            return std::find(isfwipemixernrs.begin(), isfwipemixernrs.end(), isfnr) != isfwipemixernrs.end();
        }
        std::vector<std::string> mixmodenames;  // all names in the mixmodemenu: 23 built-in modes (entry i is BLEND_TYPE i + 1), FFGL mixers, ISF mixers
        std::vector<std::string> wipeisfnames;  // names of the ISF wipes in the wipemenu, in the order of isfwipemixernrs
        // The names the plugins have in the menus, where equal names are numbered ("EMBOSS", "EMBOSS 2").  Same size and
        // order as the plain name lists (ffgleffectnames, isfeffectnames, ffglmixernames, isfmixernames).  These are the
        // names that are saved in projects, see plugin_save_name() and plugin_find().
        std::vector<std::string> ffgleffectdisplay;
        std::vector<std::string> isfeffectdisplay;
        std::vector<std::string> ffglmixerdisplay;
        std::vector<std::string> isfmixerdisplay;
        std::vector<std::string> ffglsourcedisplay;
        std::vector<std::string> isfsourcedisplay;
        // (compsourcedisplay, declared next to compsourcenames, is the same for compute generators)
        std::vector<std::string> builtineffectdisplay;  // menu names of the built-in effects, indexed by EFFECT_TYPE
        // name to save in a project for plugin idx of a name list (the numbered one, when there is one)
        static std::string plugin_save_name(const std::vector<std::string> &display, const std::vector<std::string> &names, int idx);
        // index of the plugin with this saved name: first the numbered names, then the plain ones (projects saved before
        // numbering); names.size() when not found
        static int plugin_find(const std::vector<std::string> &display, const std::vector<std::string> &names, const std::string &name);
        // set the AI style of a monitor (mix node): style is the index in aistylenames, -1 for none; the effect object of
        // the previous style is deleted
        static void set_mixnode_aistyle(MixNode *mnode, int style);
        int mixwipebase = 13;              // number of default wipes in wipemenu (ISF wipes follow)
        std::vector<std::vector<ISFShaderInstance*>> isfinstances;
        std::mutex isfinstances_mutex;  // Protects isfinstances from concurrent access

		std::vector<std::string> aistylenames;  // AI style transfer model names
		std::vector<std::string> aistylepaths;

        NDIManager& ndimanager;
        std::vector<std::string> ndisourcenames;
		std::unordered_set<int> takennumbers;

        bool notyetreconet = true;


    void remove_ec(std::string filepath, std::error_code& ec);
        void remove(std::string filepath);
		int quit_requester();
        void show_info();
		GLuint set_shader();
		bool floatbatching = false;   // (Mac) the floating window's frame queues its boxes and text into batches, like the main window
		GLuint floatbdvao = 0;        // the vertex array of the batch buffers in the floating window's context (VAOs aren't shared)
		GLuint set_box_shader();
		// Generalized version of set_shader() - same per-platform path resolution, #version
		// header injection (GLES 300 es vs desktop 430 core), and compile/link logic, but takes
		// explicit filenames instead of the hardcoded shader.vs/shader.fs, and binds attribute
		// locations 0/"Position" and 1/"Color" (point-cloud shaders have no TexCoord). Used by
		// CameraPathEditor for its point-cloud shader (pointcloud.vs/pointcloud.fs) - not a
		// general-purpose replacement for set_shader(), which is left untouched.
		GLuint set_shader_from_files(const std::string& vsFilename, const std::string& fsFilename);
		void set_shader_defaults();
		int load_shader(char* filename, char** ShaderSource, unsigned long len);
		void set_ow3oh3();
		void handle_changed_owoh();
        bool handle_button(Button *but, bool circlein = false);
        bool handle_button(Button *but, bool circlein, bool automation, bool copycomp = false);
		int handle_menu(Menu* menu);
		int handle_menu(Menu* menu, float xshift, float yshift);
		int handle_menu_body(Menu* menu, float xshift, float yshift);
		// the top menu bar (FILE, CONFIGURE, PRIMARY/SECONDARY ROOM, HELP) in the floating window (not on macOS: the native menu bar)
		bool topmenufloat = false;      // the open top bar menu was opened in the floating window
		struct FloatMenuPick {          // what was chosen there: the main thread carries it out (the thread must not)
			Menu *menu = nullptr;
			int ret = -1;
			std::vector<int> results;
		} floatpick;
		bool floattopbar = false;       // the floating window shows the bar (only touched by its thread)
		bool is_bar_menu(Menu *menu);
		bool float_topbar_input();
		void handle_float_topbar();
		void handle_fullscreen();
		void make_menu(std::string name, Menu *&menu, std::vector<std::string> &entries);
		void create_effmenu();
		void create_stylemenu();
		void get_outname(const char *title, std::string filters, std::string defaultdir);
		void get_inname(const char *title, std::string filters, std::string defaultdir);
		void get_multinname(const char* title, std::string filters, std::string defaultdir);
		std::string currfilesdir_checked();
		void get_dir(const char *title , std::string defaultdir);
#ifdef LINUX
        bool register_v4l2lbdevices(std::vector<std::string>& entries, GLuint tex);
        void v4l2_start_device(std::string device, GLuint tex);
        size_t set_v4l2format(int output, GLuint tex);
#endif
#ifdef WINDOWS
		void win_dialog(const char* title, LPCSTR filters, std::string defaultdir, bool open, bool multi);
#endif
		float xscrtovtx(float scrcoord);
		float yscrtovtx(float scrcoord);
		float xvtxtoscr(float vtxcoord);
		float yvtxtoscr(float vtxcoord);
        GLuint get_tex(Layer *lay);
		bool order_paths(bool dodeckmix);
		void handle_wormgate(int room);
        int handle_scrollboxes(Boxx &upperbox, Boxx &lowerbox, int numlines, int scrollpos, int scrlines);
        int handle_scrollboxes(Boxx &upperbox, Boxx &lowerbox, int numlines, int scrollpos, int scrlines, int mx, int
            my);
        void shelf_triggering(ShelfElement *elem, int deck = -1, Layer *lay = nullptr);
        // shelf_triggering() that makes the layers that it launches (also the ones that wait in the swapmaps) follow the
        // timecode from the chase seconds on, see Layer::chase_step()
        void shelf_triggering_chased(ShelfElement *elem, int deck, Layer *lay, double chase);
        // Clip queue advance that follows the timecode (a CLIP NEXT cue, or a chased layer that has played to its end):
        // the next clip's layer follows the timecode from the start time on.  Done one per frame when no layers are being
        // swapped, because Layer::clip_display_next() does nothing then.
        struct ChaseClipNext {
            Layer *lay;
            double start;
            int tries;
            int skip = 0;       // the queue is turned this far before the advance (a locate that lands several clips on)
            int addm = 1;       // advances this request stands for (Layer::chasem)
        };
        std::vector<ChaseClipNext> chaseclipnext;
        void chase_clipnext_request(Layer *lay, double start, int skip = 0, int addm = 1);
        void process_chase_clipnext();
        // Locate and clip queues: a layer that a SHELF cue launches again after a locate starts with the first clip of its
        // queue.  The record waits for that layer (found by its deck and position, launched from that cue), calculates from
        // the CLIP NEXT cues in between and the lengths of the clips (play once: a clip that ends starts the next) which
        // clip belongs to the new position and when it began, and brings the queue there.
        struct ChaseCatchup {
            int deck;
            int pos;
            double cue;
            double target;
            std::vector<double> nexts;      // times of the CLIP NEXT cues of the layer between the SHELF cue and the target
            Layer *lay = nullptr;
            int tries = 0;
        };
        std::vector<ChaseCatchup> chasecatchups;
        void chase_catchup_add(int deck, int pos, double cue, double target, const std::vector<double> &nexts);
        void chase_catchup_attach(Layer *l, double cue);
        // which clip plays at the target time: j (0: the one it is on, as in the original order of [clip, queue...]), the
        // time it began (tn) and the number of advances since the cue (m); false when a length is unknown
        bool chase_queue_sim(Layer *lay, double cue, const std::vector<double> &nexts, double target, int &j, double &tn, int &m);
        // Pre-rolled deck / mix launches: the global values that a deck or mix file sets (crossfade, deck speeds, wipes,
        // scroll positions) are not applied when the file is loaded but at the cue time.  open_deck() / open_mix() call
        // defer_or_run(); shelf_triggering_chased() collects the calls of one launch while deferring; the_loop's
        // timecode update runs them when the time has come (process_deferred_state).
        bool deferring = false;
        std::vector<std::function<void()>> deferredcur;
        struct DeferredState {
            double due;
            std::vector<std::function<void()>> fns;
            int frames;
        };
        std::vector<DeferredState> deferredstates;
        void defer_or_run(const std::function<void()> &f) {
            if (deferring) deferredcur.push_back(f);
            else f();
        }
        void process_deferred_state(bool all);
        void process_shelf_quantize();      // starts the quantized shelf launches that have reached their beat
        static std::string beats_label(float beats);  // 0.5 -> "1/2 beats", 4 -> "1 bar", 8 -> "2 bars"
        std::vector<PendingShelfLaunch> shelfpending;
        bool shelfquantnow = false;         // shelf_triggering() is carrying out a quantized launch: no more waiting
		int config_midipresets_handle();
		bool config_midipresets_init();
		void preferences();
		bool preferences_handle();
		void layerstack_scrollbar_handle();
		void preview_modus_buttons();
		void pick_color(Layer* lay, Boxx* cbox, std::vector<float> &colvec);
		void tooltips_handle(int win);
		void define_menus();
		void handle_mixenginemenu();
		void handle_globeffectmenu();
		void handle_layerdragmenu();
        void handle_parammenu1();
        void handle_parammenu2();
        void handle_parammenu1b();
        void handle_parammenu2b();
		void handle_parammenu3();
        void handle_parammenu4();
        void handle_parammenu5();
        void handle_parammenu6();
		void handle_loopmenu(int forcek = -1);	// forcek: carry out this menu entry on mainmix->mouselayer, as if chosen (OSC)
		void handle_genmidimenu();
        void handle_monitormenu(int forcek = -1);	// forcek: carry out this monitor menu entry for the monitor in monitormenu->value, as if chosen (OSC)
        void make_mixtargetmenu();
        std::string display_label(int index);   // the display name, with " 1", " 2", ... when several displays share it
        // The screens (see the "Set primary screen" / "Set secondary screen" menus): the primary screen is the display the
        // main window is on while it shows the primary room; the secondary screen (if any) shows the secondary room.  Both
        // are kept as display labels (display_label()) in the preferences.  Displays that are neither the primary nor the
        // secondary screen are the external ones (mix targets/beamers, projection mapping, OSC displays, output LUT).
        std::string primaryscreen;     // "" = the system's primary display
        std::string secondaryscreen;   // "" = none
        int screenroom[2] = {0, 1};    // the room (ROOMMENU_OPTION) of the primary and of the secondary screen; remembered in the prefs
        std::atomic<bool> stoptextinputpending{false};   // end_input() was called by the floating window's thread: the main loop stops the text input
        bool floatrightmouse = false;   // a right click in the floating window, held back from the main window's rooms (see the_loop())
        bool layoutdirty = false;    // the screens/rooms changed: apply_screen_layout() places the windows (main thread)
        bool screenprefsapplied = false;   // the first layout from the preferences was done
        int mainscreen = 0;            // the screen the main window is on: 0 primary, 1 secondary
        Menu *primaryscreenmenu = nullptr;     // "Set primary screen": the displays
        Menu *secondaryscreenmenu = nullptr;   // "Set secondary screen": None and the displays but the primary one
        bool gotscreenmenus = false;
        std::vector<int> secondarymenudisplays;   // the display of each entry of the secondary screen menu (-1 = None)
        bool has_secondary() { return this->secondary_index() >= 0; }
        void set_screen_room(int slot, int room);   // ROOMS menus: sets the room of a screen (swaps when the other screen has it)
        int main_room();               // the room (ROOMMENU_OPTION) the main window shows
        int float_room();              // the room the floating window shows
        int room_on_screen(int slot);  // the room that is on a screen now
        void sync_screen_rooms();      // screenroom[] = what the screens show now
        bool room_available(int room); // the room is installed
        void set_float_room(int room);
        void place_rooms(int r0, int r1);   // the rooms of the primary and the secondary screen
        void open_float_window(int display);   // the floating window (the screen without the main window) on a display
#ifdef MACOS
        void start_float_inline();   // the floating window's frames run on the main thread there (see binwin_frame())
        void run_float_inline();
#endif
        void close_outputs_on_display(int disp);
        void set_dialog_viewport(SDL_Window *win);   // the viewport of a dialog window: all of its pixels
        void place_on_main_display(SDL_Window *win);   // a dialog window in the middle of the main window's display
        void handle_roommenu_slot(int slot);
        void handle_room2menu();
        std::vector<ROOMMENU_OPTION> room2menuoptions;
        void apply_screen_layout();    // moves/opens/closes the windows according to the screens and their rooms
        int screen_menu_entries(int which, std::vector<std::string> &names);   // entries + index of the current choice
        void create_screenmenus();   // the "Set primary/secondary screen" submenus, made when the menu opens
        void handle_screenmenu(int which, int index);   // which: 0 primary, 1 secondary
        int primary_index();           // SDL display index of the primary screen
        int secondary_index();         // SDL display index of the secondary screen, -1 = none
        std::vector<int> external_displays();   // SDL display indices that are neither the primary nor the secondary screen
        int external_display(int menuindex);    // the display index of entry 'menuindex' of such a list (-1 if there is none)
        const lut::Lut *output_lut(int screen);   // the calibration LUT of an output display (main thread), nullptr = none
		void handle_wipemenu();
		void handle_transmenu();
		void handle_laymenu1(int forceopt = -1);	// forceopt: carry out this layer menu entry (LAYMENU_OPTION) on mainmix->mouselayer, as if chosen (OSC)
		void handle_newlaymenu();
		void handle_clipmenu();
		void handle_mainmenu();
		void handle_shelfmenu(int forcek = -1);	// forcek: carry out this shelf menu entry on mainmix->mouseshelf / mouseshelfelem, as if chosen (OSC)
		void handle_filemenu();
        void handle_editmenu();
        void handle_roommenu();
        void handle_helpmenu();

        // Menu actions callable directly, independent of the custom in-app
        // menu's click/hover state machine (menuresults/menuchosen) - used
        // by the native macOS menu bar (see MacMenuBar.mm) so both it and
        // the existing custom-drawn menus trigger identical logic.
        void menuNewProject();
        void menuNewMix();
        void menuNewDeckA();
        void menuNewDeckB();
        void menuOpenProject();
        void menuOpenMix();
        void menuOpenDeckA();
        void menuOpenDeckB();
        void menuSaveProjectAs();
        void menuSaveMix();
        void menuSaveDeckA();
        void menuSaveDeckB();
        void menuSaveProject();
        void menuQuit();
        void menuPreferences();
        void menuConfigureMIDI();
        std::vector<std::string> menuAudioDeviceNames();
        void menuSetBeatmatchDevice(int index);
        bool menuCanSwitchToRoom(ROOMMENU_OPTION room);
        void menuSwitchRoom(ROOMMENU_OPTION room);
        void menuDocumentation();
        void menuBugReport();
        // deck: 0=Deck A, 1=Deck B. Layer-slot submenus (New/Open/Save As >
        // Layer in Deck A/B) - mirrors the per-deck lvec/lvec2 logic in
        // handle_filemenu(). menuLayerCount() is the number of EXISTING
        // layers (used for Save As); New/Open additionally offer one slot
        // past the end (index == menuLayerCount()) meaning "add a new layer".
        int menuLayerCount(int deck);
        void menuNewLayerInDeck(int deck, int slot);
        void menuOpenFilesIntoLayer(int deck, int slot);
        void menuOpenFilesIntoQueue(int deck, int slot);
        void menuSaveLayerAs(int deck, int slot);
        void handle_lpstmenu();
        void handle_beatmenu();
		void handle_optionmenu();
		void handle_sourcemenu();
		void handle_mixmodemenu();
        void write_recentprojectlist();
        void socket_server(struct sockaddr_in serv_addr, int opt);
        void socket_client(struct sockaddr_in serv_addr, int opt);
        void socket_server_receive(SOCKET sock);
        void start_discovery();
        void stop_discovery();
        void discovery_broadcast();
        void discovery_listen();
        void fetch_public_ip();
        void stream_to_v4l2loopbacks();
        void postponed_to_front(std::string title);
        void postponed_to_front_win(std::string title, SDL_Window *win = nullptr);
        void show_aux_window_to_front(std::string title, SDL_Window *win);
        void concat_files(std::string ofpath, std::string path, std::vector<std::vector<std::string>> filepaths, int count, bool startsolo);
        std::string deconcat_files(std::string path);
        void delete_text(std::string str, int smflag = 0);
        void register_undo(Param*, Button*);
        // curve editor edit steps live in the same list: state ids point to snapshots in the editor
        void register_curve_undo(int oldstate, int newstate, uint64_t session);
        void register_curve_open(uint64_t session);
        // timecode cue list: an edit of the list is an undo step like a param change (state numbers are those of
        // TimecodeView.cpp's list snapshots); false if undo is off / not recording
        bool register_cue_undo(int oldstate, int newstate);
        bool curve_open_next();
        void purge_curve_undo();
        void undo_redo_parbut(char offset, bool again = false);
        void undo_redo_save();
        void add_to_texpool(GLuint tex);
        void add_to_pbopool(GLuint pbo, GLubyte* mapptr);
        void add_to_fbopool(GLuint fbo);
        void add_to_winpool(SDL_Window *win, int sw, int sh);
        GLuint grab_from_texpool(int w, int h, GLint compressed);
        std::pair<GLuint, GLubyte*> grab_from_pbopool(int bsize);
        GLuint grab_from_fbopool();
        SDL_Window* grab_from_winpool(int w, int h);
        std::tuple<Param*, int, int, int, int, int> newparam(int offset);
        std::tuple<Button*, int, int, int, int> newbutton(int offset);
        std::string get_typestring(std::string path);
        void process_audio();
        BeatInfo get_beat_info();
        void process_beat_sync(const BeatInfo &bi, double gate);
        void push_ffgl_beatinfo(const BeatInfo &bi);
        void process_link();
        void stop_audio_thread();
        void init_audio(const char* device);
        int bl_send(SOCKET sock, const char *buf, size_t sz, int flags);
        // framed bin sharing network protocol: every message is  TYPE\0 LENGTH\0 PAYLOAD  (see program.cpp)
        static std::string net_frame(const std::string &type, const std::string &payload);
        int net_recv_some(SOCKET sock, char *buf, size_t sz);
        bool net_recv_cstring(SOCKET sock, std::string &out, size_t maxlen = 256);
        void net_set_timeouts(SOCKET sock, int recvms, int sendms);
        void net_close_socket(SOCKET sock);
        void net_send_async(SOCKET sock, std::string frame);
        std::vector<SOCKET> net_sockets_for(const std::vector<std::string> &names);
        std::string net_peer_name(SOCKET sock);
        int net_parse_frames(std::string &acc, bool asServer, SOCKET sock);
        void net_dispatch(const std::string &type, std::string &&payload, bool asServer, SOCKET sock,
                          const std::string &peername, int &result);
        void net_server_drop(SOCKET sock);
        void net_rename_peer(SOCKET sock, const std::string &oldname, const std::string &newname);
        void net_forget_peer(const std::string &name);
        void net_broadcast(const std::string &frame, SOCKET except = (SOCKET)-1);
        bool net_connect_handshake(const std::string &ip, int timeoutsec);
        bool net_client_failover(int mygen);
        std::string netname;  // client: the unique name the server gave this seat
        std::set<std::string> netreserved;  // server: names handed out in a handshake that is not finished yet
        std::string net_seat() { return (this->server || this->netname.empty()) ? this->seatname : this->netname; }  // name used in network messages
        std::atomic<int> clientgen{0};  // generation of the running client thread (a newer one supersedes older ones)
        SOCKET clientsock = (SOCKET)-1;  // socket of the connection to the server (client role only)
        std::set<SOCKET> netsuperseded;  // server side sockets replaced by a newer connection of the same seat
        std::mutex netsendmutex;
        std::deque<std::pair<SOCKET, std::string>> netsendq;
        std::condition_variable netsendcv;
        bool netsendstarted = false;
        int getFreeVRAM();  // Returns free VRAM in MB (NVIDIA/AMD), -1 if unavailable
        Program();

	private:
#ifdef WINDOWS
        LPCSTR mime_to_wildcard(std::string filters);
#endif
#ifdef POSIX
        char const* mime_to_tinyfds(std::string filters);
#endif
        bool do_order_paths();
        void create_auinmenu();
        void create_outlutmenu();
        void handle_outlutmenu(int devindex, int lutindex);
};



extern Globals *glob;
extern Program *mainprogram;
extern Mixer *mainmix;
extern BinsMain *binsmain;
extern StyleRoom *mainstyleroom;
extern VideoGenRoom *mainvideogenroom;
extern SegmentationRoom *mainsegmentationroom;
extern LoopStation *loopstation;
extern LoopStation *lp;
extern LoopStation *lpc;
extern Retarget *retarget;
extern float smw, smh;
extern SDL_GLContext glc;
extern SDL_GLContext orderglc;
extern LayMidi* laymidiA;
extern LayMidi* laymidiB;
extern LayMidi* laymidiC;
extern LayMidi* laymidiD;
extern std::vector<Boxx*> allboxes;
extern bool collectingboxes;
extern std::mutex dellayslock;

extern float yellow[];
extern float white[];
extern float halfwhite[];
extern float black[];
extern float alphablack[];
extern float orange[];
extern float purple[];
extern float yellow[];
extern float lightblue[];
extern float darkblue[];
extern float deepred[];
extern float red[];
extern float lightgrey[];
extern float grey[];
extern float pink[];
extern float green[];
extern float darkgreygreen[];
extern float darkgreen1[];
extern float darkgreen2[];
extern float blue[];
extern float alphawhite[];
extern float alphablue[];
extern float alphagreen[];
extern float darkred1[];
extern float darkred2[];
extern float darkred3[];
extern float darkgrey[];

extern "C" int kdialogPresent();

#ifdef POSIX
extern void Sleep(int milliseconds);
extern void strcat_s(char* dest, const char* input);
#endif

extern bool safegetline(std::istream& is, std::string &t);
// GLES 3.0 compatible texture size query (GLES 3.0 lacks glGetTexLevelParameteriv)
extern void gl_get_tex_size(GLuint tex, int* w, int* h);
extern void midi_callback(double deltatime, std::vector< unsigned char >* message, void* userData);
extern void process_midi_message(int midi0, int midi1, float midi2, std::string midiport);
extern void process_midi_queue();
extern bool open_midi_port(PrefItem *pi);
extern void close_midi_port(PrefItem *pi);
extern std::string canonical_midiport(const std::string &port);
extern void add_midiport_migration(const std::string &legacy, const std::string &current);

extern bool display_mix();

extern bool get_imagetex(Layer *lay, std::string path);
extern bool get_imagetex(Layer *lay, std::string path);
// Opens a URL in the OS default browser on a detached, low-priority thread. Defined in
// program.cpp (which already safely includes windows.h/shellapi.h) so callers elsewhere
// (e.g. videogenroom.cpp) don't need those headers pulled into their own translation unit -
// this codebase's GL/Windows header ordering is fragile enough to avoid that where possible.
extern void open_url_in_browser(const std::string& url);
extern bool get_videotex(Layer *lay, std::string path);
extern bool get_layertex(Layer *lay, std::string path);
extern bool get_deckmixtex(Layer *lay, std::string path);
extern int encode_frame(AVFormatContext *fmtctx, AVFormatContext *srcctx, AVCodecContext *enc_ctx, AVFrame *frame, AVPacket *pkt, FILE *outfile, int framenr);

extern std::vector<Layer*>& choose_layers(bool j);
extern void make_layboxes(bool post_walk = false);
extern void handle_scenes(Scene* scene);
extern void switch_to_scene(int i, Scene* from_scene, Scene* to_scene);

extern void new_file(int decks, bool alive, bool add);
extern void draw_box(float* linec, float* areac, float x, float y, float wi, float he, float dx, float dy, float
scale, float opacity, int circle, GLuint tex, float fw, float fh, bool text, bool vertical, bool inverted);
extern void draw_box(float* linec, float* areac, float x, float y, float wi, float he, float dx, float dy, float scale, float opacity, int circle, GLuint tex, float fw, float fh, bool text);
extern void draw_box(float* linec, float* areac, float x, float y, float wi, float he, GLuint tex, bool text, bool
vertical, bool inverted);
extern void draw_box(float* linec, float* areac, float x, float y, float wi, float he, GLuint tex);
extern void draw_box(float *color, float x, float y, float radius, int circle);
extern void draw_box(float *color, float x, float y, float radius, int circle, float fw, float fh);
extern void draw_box(Boxx *box, GLuint tex);
extern void draw_box(float *linec, float *areac, Boxx *box, GLuint tex);
extern void draw_box(float *linec, float *areac, std::unique_ptr <Boxx> const &box, GLuint tex);
extern void draw_box(Boxx *box, float opacity, GLuint tex);
extern void draw_box(Boxx *box, float dx, float dy, float scale, GLuint tex);
// Scoped corner roundness for every draw_box()/draw_direct() issued while it is alive, e.g.
//   { BoxRoundness r(0.3f); draw_box(box, -1); }
// The optional second form also picks the rounded corners (order: TL, BL, TR, BR).
struct BoxRoundness {
	float old;
	bool oldverts[4];
	explicit BoxRoundness(float r) {
		old = mainprogram->boxroundness;
		for (int i = 0; i < 4; i++) oldverts[i] = mainprogram->roundnessverts[i];
		mainprogram->boxroundness = r;
	}
	BoxRoundness(float r, bool tl, bool bl, bool tr, bool br) : BoxRoundness(r) {
		mainprogram->roundnessverts[0] = tl;
		mainprogram->roundnessverts[1] = bl;
		mainprogram->roundnessverts[2] = tr;
		mainprogram->roundnessverts[3] = br;
	}
	~BoxRoundness() {
		mainprogram->boxroundness = old;
		for (int i = 0; i < 4; i++) mainprogram->roundnessverts[i] = oldverts[i];
	}
};

extern void draw_direct(float* linec, float* areac, float x, float y, float wi, float he, float dx, float dy, float scale, float opacity, int circle, GLuint tex, float smw, float smh, bool vertical, bool inverted, float scaley = 0.0f);

extern void register_triangle_draw(float* linec, float* areac, float x1, float y1, float xsize, float ysize, ORIENTATION orient, TRIANGLE_TYPE type);
extern void register_triangle_draw(float* linec, float* areac, float x1, float y1, float xsize, float ysize, ORIENTATION orient, TRIANGLE_TYPE type, bool directdraw);
extern void draw_triangle(gui_triangle* triangle);
extern void draw_triangle_row(float* areac, float x1, float ystart, float yend, float xsize, float ysize, float ystep, ORIENTATION orient);

extern void register_line_draw(float* linec, float x1, float y1, float x2, float y2);
extern void register_line_draw(float* linec, float x1, float y1, float x2, float y2, bool directdraw);
extern void draw_line(gui_line* line);

extern std::vector<float> render_text(const char* text, float* textc, float x, float y, float sx, float sy, const char* save = "true");
extern std::vector<float> render_text(const char* text, float* textc, float x, float y, float sx, float sy, int smflag);
extern std::vector<float> render_text(const char* text, float* textc, float x, float y, float sx, float sy, int smflag, bool vertical);
extern std::vector<float> render_text(const char* text, float *textc, float x, float y, float sx, float sy, int smflag, bool display, bool vertical);
extern std::vector<float> render_text(const std::string& text, float* textc, float x, float y, float sx, float sy);
extern std::vector<float> render_text(const std::string& text, float* textc, float x, float y, float sx, float sy, int smflag);
extern std::vector<float> render_text(const std::string& text, float* textc, float x, float y, float sx, float sy, int smflag, bool vertical);
extern std::vector<float> render_text(const std::string& text, const char* ctext, float *textc, float x, float y, float sx, float sy, int smflag, bool display, bool vertical, const char* save = "true");
extern float textwvec_total(std::vector<float> textwvec);

extern float xscrtovtx(float scrcoord);
extern float yscrtovtx(float scrcoord);

extern float pdistance(float x, float y, float x1, float y1, float x2, float y2);
extern void enddrag();

extern void open_files_bin();
extern void save_bin(std::string path);
extern void save_thumb(std::string path, GLuint tex);

// HDR output: what has to stay SDR goes through these (highlights rolled off instead of clipped).
struct SdrCopy {
    GLuint tex = 0;     // RGBA8, the size of the source
    GLuint fbo = 0;     // ... with it attached, in the context that asked
};
// a tone mapped copy of a float picture, valid until the next call for this size; nullptr when the texture is
// no float one (HDR off), so that it is used as it is
extern const SdrCopy *to_sdr(GLuint tex);
// draws tex tone mapped into the bound framebuffer, pixel for pixel
extern void draw_sdr(GLuint tex);
extern Layer *open_preview_layer(const std::string &path, int &type, GLuint &videotex, bool allowsingle = false);   // bins.cpp
extern GLuint step_preview_layer(Layer *pl, int type, GLuint &videotex, float wheel);     // bins.cpp
extern void seek_preview_layer(Layer *pl, GLuint &videotex, int frame);     // bins.cpp
extern void open_thumb(std::string path, GLuint tex);
extern void new_state();
// GPU colour conversion of decoded video (replaces sws_scale for the layers on screen)
extern bool yuv_gpu_supported(const AVFrame *frame);    // any thread
extern bool dxv_gpu_supported(const DxvFrame &frame);   // any thread
extern bool yuv_to_texture(Layer *lay, GLuint tex);     // GL thread; false = decresult holds RGBA
extern GLuint copy_tex(GLuint tex);
extern GLuint copy_tex(GLuint tex, bool yflip);
extern GLuint copy_tex(GLuint tex, int tw, int th);
extern GLuint copy_tex(GLuint tex, int tw, int th, bool yflip, int sx = 0, int sy = 0);
extern void blacken(GLuint tex);
extern GLuint set_texes(GLuint tex, GLuint fbo, float ow, float oh);

void open_genmidis(std::string path);
void save_genmidis(std::string path);

void screenshot();

int find_stream_index(int *stream_idx, AVFormatContext *video, enum AVMediaType type);

void set_live_base(Layer *lay, std::string livename);

extern void set_queueing(bool onoff);

extern Effect* new_effect(Layer *lay, EFFECT_TYPE type, int ffglnr, int isfnr, int aistylnr = -1);

extern bool exists(std::string name);
extern void fscache_begin();   // cache media path lookups (exists_cached / test_driveletters) while opening a project
extern void fscache_end();
extern void shelf_cache_service();   // once per frame: queue / collect shelf element caches (current banks first)
extern void shelf_note_overwritten(Layer *lay);   // a layer is being replaced: when it belongs to a Continue shelf element, its frame is cached
extern void shelf_apply_firstframes(ShelfCache *cache, Layer *lay);   // show the cached frames on a just triggered layer (and its masks)
extern void media_prewarm(const std::string &path);   // mixer.cpp: probe a video file ahead of time (thread safe, no GL)
extern bool exists_cached(const std::string &name);
extern std::string dirname(std::string pathname);
extern std::string basename(std::string pathname);
extern std::string remove_extension(std::string filename);
extern bool rename(std::string source, std::string destination);
extern bool copy_file(const std::string& source_path, const std::string& destination_path);
extern bool copy_dir(const std::string& source_path, const std::string& destination_path, bool recursive = true, bool overwrite = true);
extern bool check_permission(std::string directory);
extern std::string remove_version(std::string filename);
extern std::string pathtoplatform(std::string path);
extern void ewoc_av_log_callback(void *avcl, int level, const char *fmt, va_list vl);   // FFmpeg's log without the dropped frame warnings of webcams
extern std::string pathtoposix(std::string path);
// std::filesystem::relative() that never throws (it throws filesystem_error e.g. for a path that can't be
// canonicalised); on error the path itself is returned.  Empty base = relative to the current directory.
extern std::string safe_relative(const std::filesystem::path& path, const std::filesystem::path& base = std::filesystem::path());
extern void safe_remove_all(const std::filesystem::path& path);
extern void safe_remove(const std::filesystem::path& path);
extern std::vector<std::string> getListOfDrives();
extern std::string getdocumentspath();
extern std::string getvideospath();
extern std::string test_driveletters(std::string path);
extern bool isimage(std::string path);
extern bool isvideo(std::string path);
extern bool isdeckfile(std::string path);
extern bool ismixfile(std::string path);
extern bool islayerfile(std::string path);

extern void drag_into_layerstack(std::vector<Layer*>& layers, bool deck);

extern void do_text_input(float x, float y, float sx, float sy, int mx, int my, float width, int smflag, PrefItem* item);
extern void do_text_input(float x, float y, float sx, float sy, int mx, int my, float width, int smflag, PrefItem* item, bool directdraw);
// scroll (optional) keeps the box's scroll position between edits
extern std::vector<std::string> do_text_input_multiple_lines(float x, float y, float sx, float sy, int mx, int my, float width, float lineHeight, int maxLines, int smflag, PrefItem* item, int *scroll = nullptr);
extern std::vector<std::string> do_text_input_multiple_lines(float x, float y, float sx, float sy, int mx, int my, float width, float lineHeight, int maxLines, int smflag, PrefItem* item, bool directdraw, int *scroll = nullptr);
// the lines of a multi-line text box that is not being edited, scrolled with the mousewheel while box is hovered
extern void render_scrolled_lines(const std::vector<std::string> &lines, Boxx *box, int &scroll, int maxLines, float x, float y, float sx, float sy, float lineHeight);
extern void end_input();
// the lines a multiline text edit would wrap text into (for showing a text that isn't being edited)
extern std::vector<std::string> wrap_text_lines(const std::string& text, float x, float y, float sx, float sy, int smflag, float maxWidthPixels);

extern void onestepfrom(bool stage, Node *node, Node *prevnode, GLuint prevfbotex, GLuint prevfbo);

extern void osc_start(int port);
extern void midiclock_apply_prefs();	// start/stop MIDI clock in and out according to mainprogram->midiclockin/out and their ports
extern void timecode_apply_prefs();	// make the TimecodeManager if needed and set its source, frame rate and offset from mainprogram->tcsource/tcfpsidx/tcoffset
extern void link_apply_prefs();	// enable/disable Ableton Link, set its quantum and latency offset according to the Program tab of the preferences
extern void osc_apply_prefs();// start/stop/restart OSC according to the OSC tab of the preferences
extern void osc_stop();
extern void osc_process();
// timecode: cue firing, the table view (TimecodeView.cpp), project save/load of the cue list
extern void timecode_update();
extern bool timecode_field_edit_event(const SDL_Event &e);	// keys of the four-part time editor of the timecode table
extern void timecode_undo_poll();	// registers an undo step when the cue list has been changed
extern void timecode_undo_restore(int state);	// undo / redo of the cue list (called by Program::undo_redo_parbut)
extern bool timecode_isparam(Param *par);	// one of the BIN params of the timecode table (no undo for those)
extern GLuint timecode_calibration_tex();	// latency calibration: the test pattern texture for the outputs, 0 when not calibrating
extern void timecode_import_csv(const std::string &path);	// adds the cues of a CSV file (ours, or a DAW marker list) to the cue list
extern void timecode_export_csv(const std::string &path);	// writes the cue list as CSV
extern void timecode_view_enter();
extern void timecode_view_leave();
extern void timecode_view_ui();
extern void timecode_view_minimonitors(float xs, float ys);
extern void timecode_project_save(std::ostream &o);
extern bool timecode_project_tag(const std::string &tag, std::istream &is);
extern void timecode_project_reset();
extern void osc_inject(const std::string &line, double chase = CHASE_NONE);	// run one OSC message from text (the timecode cue list); main thread only.  chase: the timecode seconds that a shelf trigger in it makes its layers follow

extern void LockBuffer(GLsync& syncObj);
extern void WaitBuffer(GLsync& syncObj);

extern void make_searchbox(bool val);

extern std::string find_unused_filename(std::string basename, std::string path, std::string extension);

extern std::string exec(const char* cmd);

extern void step_through_masks(Layer *lay, bool stage);
extern void iterate_masks(Layer *lay, bool open = true);

extern void set_ndi(Layer *ndilay);

