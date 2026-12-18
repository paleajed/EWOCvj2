#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <list>
#include <istream>
#include <ostream>
#include <unordered_set>
#include <unordered_map>
#include <map>
#include <set>
#include <cstdint>
#include <memory>
#include <vector>
#include <deque>
#include <chrono>

#include <SDL3/SDL.h>
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include "ImageLoader.h"
#include "LayerWarp.h"
#include "DxvUnpack.h"

class ISFShaderInstance;

extern "C" {
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libswscale/swscale.h"
#include "libavutil/avutil.h"
#include "libavutil/pixfmt.h"
};


typedef enum
{
	ELEM_FILE = 0,
	ELEM_LAYER = 1,
	ELEM_IMAGE = 2,
	ELEM_DECK = 3,
	ELEM_MIX = 4,
	ELEM_LIVE = 5,
    ELEM_NDI = 6,
	ELEM_SOURCE = 1000,   // sources start here and count upwards
} ELEM_TYPE;

// NDI and LIVE shelf/bin elements keep their type, but are stored as (and behave like) layer files, so they can carry
// effects, masks and the rest of a layer file
inline bool is_layerfile_type(int t) { return t == ELEM_LAYER || t == ELEM_NDI || t == ELEM_LIVE; }

typedef enum
{
	RATIO_OUTPUT = 0,
	RATIO_ORIGINAL_INSIDE = 1,
	RATIO_ORIGINAL_OUTSIDE = 2,
} RATIO_TYPE;

typedef enum
{
	CONNECT_LIVE = 0,
	OPEN_STACK = 1,
	OPEN_QUEUE = 2,
	INSERT_BEFORE = 3,
	SAVE_LAYER = 4,
	NEW_DECK = 5,
	OPEN_DECK = 6,
	SAVE_DECK = 7,
	NEW_MIX = 8,
	OPEN_MIX = 9,
	SAVE_MIX = 10,
	DELETE_LAYER = 11,
	DUP_LAYER = 12,
	CLONE_LAYER = 13,
	ASPECT_RATIO = 14,
	FULL_SCREEN = 15,
	SHOW_DISPLAY = 16,
	REC_REP = 17,
	SOURCE_PLUGIN = 18,
	NDI_SOURCE = 19,
	NDI_OUTPUT = 20,
	HAP_ENCODE = 21,
	V4L2_LOOPBACK = 22,
	MAPPING = 23,
	TRIM_VIDEO = 24,
} LAYMENU_OPTION;

class Button;
class Shelf;
class ShelfElement;
struct ShelfCache;
class LoopStationElement;
class BinElement;
class MidiElement;
class LoopStation;
class StylePreparationElement;
class BlendNode;
class Layer;
struct LayerTransition;

// One running recording.  The main loop copies every rendered frame into the queue (rec_frames()), with the
// time it was made; a pool of encoder threads compresses them and writes them to the file in capture order.
struct RecordSession {
    struct Frame {
        std::vector<uint8_t> pixels;    // BGRA
        int64_t seq = 0;                // capture order
        int64_t pts = 0;                // capture time since the first frame, in 1/TIMEBASE seconds
    };
    static const int TIMEBASE = 90000;
    static const int MAXQUEUE = 16;     // frames waiting for an encoder; further frames are dropped

    int kind = 0;                       // 0: layer, 1: output
    Layer *lay = nullptr;               // the recorded layer (kind 0)
    int width = 0, height = 0;          // size of the captured frames
    size_t bufsize = 0;                 // includes the room for the encoder's rounded up frame size
    int framedur = 0;                   // nominal frame duration, used for the last frame of the file
    bool hdr = false;                   // HDR output: frames are half float RGBA and are stored as Hap HDR
    float hdrwhite = 203.0f;            // nits of 1.0 in those frames

    // only used by the main thread
    std::chrono::steady_clock::time_point start;
    int64_t captured = 0;
    int64_t lastpts = -1;

    // shared with the encoder threads, guarded by m
    std::mutex m;
    std::condition_variable cv;
    std::deque<Frame> queue;
    std::vector<std::vector<uint8_t>> freebufs;
    int dropped = 0;
    bool stop = false;                  // no more frames will come
    std::atomic<bool> failed{false};    // the file or the encoder could not be opened
};


struct frame_result {
    bool newdata = false;
    int height = 1;
    int width = 1;
    char *data = nullptr;
    int size = 0;
    unsigned char compression = 0;
    int bpp;
    bool hap = false;
    // GPU colour conversion: when yuv is set the picture is in yuvframe (decoder planes, refcounted)
    // instead of data, and yuv_to_texture() converts it.  width/height are the displayed size.
    bool yuv = false;
    int rotation = 0;
    AVFrame *yuvframe = nullptr;
    std::shared_ptr<DxvFrame> dxv;     // set (with yuv) for DXV: unpacked textures instead of yuvframe
};

// everything one MIDI control drives: any number of buttons and params, and at most one general MIDI element
struct registered_midi {
    std::vector<Button*> buts;
    std::vector<Param*> pars;
    MidiElement *midielem = nullptr;
};

class Clip {
	public:
        static uint64_t nextClipId;
        uint64_t clipId = 0;
        std::string path = "";
        std::string relpath = "";
        std::string jpegpath = "";
		ELEM_TYPE type;
		int pos = 0;
		GLuint tex = -1;
        long long filesize = 0;
		int frame = 0.0f;
		Param *startframe = nullptr;
        Param *endframe = nullptr;
		Boxx* box;
		Layer* layer = nullptr;
		Clip();
		~Clip();
		Clip* copy();
		void insert(Layer* lay, std::vector<Clip*>::iterator it);
		bool get_imageframes();
		bool get_videoframes();
		bool get_layerframes();
		void open_clipfiles();
};

// Milliseconds per frame of the video that a queue clip plays (a video file, or the video that a layer file refers to);
// 0 when it cannot be told (live, image).  Probed from the file once, then cached.  Used to calculate how long a clip plays
// (timecode layer chase after a locate).
double clip_frame_ms(Clip *c);

// Exact display-order PTS table of a video stream, filled by a background demux-only scan
// (see frameindex_scan() in mixer.cpp).  Entry k is the PTS of the k-th displayed frame.
// Entries are appended once they are final (no later packet can have a smaller PTS), so the
// prefix that exists while the scan is still running is already usable.
struct FrameIndex {
	std::mutex m;
	std::vector<int64_t> pts;           // ascending, stream timebase units, absolute (includes start offset)
	std::atomic<bool> done{false};      // scan finished, pts is complete
	std::atomic<bool> cancel{false};    // layer reopened/closed: scanner should stop
	std::atomic<bool> applied{false};   // layer has taken over the exact numf/duration
	int64_t nominal_dur = 0;            // mean frame duration in timebase units (valid when done)
};

// "Trim video": saves the loop range of a layer's video as a separate HAP file in a background thread (see
// trim_video_thread() in bins.cpp).  Shared between the layer and the thread so that either may go away first.
struct TrimJob {
	std::atomic<float> progress{0.0f};
	std::atomic<bool> done{false};      // thread finished (successfully or not)
	std::atomic<bool> failed{false};
	std::atomic<bool> cancel{false};    // layer went away: the thread should stop and remove its output
	std::string srcpath;
	std::string destpath;
	int startframe = 0;                 // first and last (inclusive) frame of the loop range in the source
	int endframe = 0;
	int numframes = 0;                  // frames in the trimmed file (valid when done)
	std::vector<int64_t> framepts;      // source stream PTS of the frames of the range, when the frame index was ready
};

class Layer {
	public:
		static uint64_t nextLayerId;
		uint64_t layerId = 0;
		int pos = 0;
		bool deck = 0;
		bool comp = true;
		std::vector<Layer*>* layers;
        std::vector<Clip*>* clips;
		Clip* currclip = nullptr;
        std::string currclippath;
        std::string currclipjpegpath;
        std::string currcliptexpath;
        std::string oldclippath;
        bool compswitched = false;
		ELEM_TYPE type = ELEM_FILE;
        ELEM_TYPE oldtype = ELEM_FILE;
		RATIO_TYPE aspectratio = RATIO_ORIGINAL_INSIDE;
		bool queueing = false;
		int queuescroll = 0;
		bool tempqueue = false;
		Button *mutebut;
        Button* solobut;
        Button* keepeffbut;
        Button* keepmaskbut;
        Button* queuebut;
        Button* beatdetbut;
		bool muting = false;
        bool soloing = false;
        bool keepeffing = false;
        bool keepmasking = false;
        bool beatdetting = false;
		float beats = 1;
		float loopbeats = 0;
        int beatdet_group = -1;
        int loopbeat_group = -1;
        bool displaynextclip = false;
		bool mousequeue = false;
		int numefflines[2] = {0,0};
		int effscroll[2] = {0,0};
		std::vector<Effect*> effects[2];
        bool effcat = 0;
        Boxx* panbox;
        Boxx* closebox;
        Boxx* addbox;

        std::mutex pboimutex;
		std::mutex decresult_mutex;    // Protects decresult pointer and contents
		std::mutex databuf_mutex;      // Per-layer databuf protection
		std::mutex video_dec_ctx_mutex; // Protects video_dec_ctx only
		bool initialized = false;
        bool initdeck = false;
        bool singleswap = false;
        std::atomic<float> frame{0.0f};
        float oldframe = 0.0f;
		std::atomic<int> prevframe{-1};		int numf = 0;
		int64_t video_duration = 0;   // stream timebase units (was int: overflowed for fine timebases)
		double millif = 0.0;
		std::shared_ptr<FrameIndex> frameindex;
		std::mutex frameindex_mutex;
		std::chrono::high_resolution_clock::time_point prevtime;
		bool timeinit = false;
		Boxx *mixbox;
		Boxx *colorbox;
		Param *chtol;
		Param *chfeather;
		Button *chdir;
		Button *chinv;
		bool cwon = false;
        float rgb[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float burgb[4] = {0.0f, 0.0f, 0.0f, 0.0f};
		Param *speed;
		float buspeed = 1.0f;
        float oldspeed = 0.0f;
        float oldfac = 0.0f;
		Param *opacity;
        Param *volume;
        Param *upscale;
        Param *rcassharpness;
        // layer transition: wipe used when new content is loaded into this layer
        Param *transwipe = nullptr;   // option param "Transition" (0 = NONE, else wipe via transtype/transdir)
        Param *transtime = nullptr;   // "Time" slider, 0 - 8 seconds
        bool notrans = false;         // never wipes in (layers of an opened project): swapped in plain
        bool noclonetrans = false;   // loaded without wipe (multi-file load): its cloneset peers are reopened without wipe too
        bool settingclones = false;  // guard while propagating the transition to cloneset peers
        float lasttranstime = -1.0f;  // to detect slider changes (propagated to the whole cloneset)
        int transtype = -1;           // -1 = NONE, else wipe index (0 = CROSSFADE, 1 = CLASSIC ...; BlendNode::wipetype = transtype - 1)
        void set_transition(int kind, int dir);   // choose transition wipe (kind -1 = NONE)
        bool transition_wanted();     // a transition is set and may run for a load into this layer
        int transdir = 0;             // wipe direction
        int transisf = -1;            // isf wipe mixer number, -1 = none
        bool transloaded = false;     // transition settings were read from a layer/deck/mix file
        std::string transname = "NONE";  // shown name of the chosen wipe
        // parameters of an ISF wipe (index 0 is PROGRESS: not shown, driven by the wipe time), edited with the "E" button
        Button *transparsbut = nullptr;       // toggles the display of the transition parameters
        std::vector<Param*> transparams;
        int transparamsisf = -1;              // the isf wipe the transparams were built for
        int transextraused = 0;               // the transextra the effect box positions were last made with
        int transextra = 0;                 // rows the effect stack is temporarily scrolled up to make room for them
        Param *transwipex = nullptr;          // position/count of the built-in wipes that use one (see shown_transparams)
        Param *transwipey = nullptr;
        std::vector<Param*> shown_transparams();   // the parameters the "E" button shows (and OSC controls): no PROGRESS
        void rebuild_transparams();           // (re)create the params for the isf wipe in transisf
        void clear_transparams();
        void sync_transparams(Layer *src);    // take over the wipe parameters (and their values) of another layer
        std::vector<float> snapshot_transparams();   // 4 floats (value, r, g, b) per param
        LayerTransition *trans = nullptr;   // set on the NEW layer (lv[1]) while it transitions in
        Layer *transto = nullptr;           // set on the OLD layer (lv[0]) while a transition to this new layer runs
        bool viatransfer = false;           // this (new) layer was made by transfer()
        Layer *clonesrc = nullptr;          // old clone waiting for its wipe: shows this (old first) layer instead of the cloneset's new first layer
        bool wipefirst = false;             // old first layer of a cloneset waiting for its wipe: keeps decoding on its own
        LayerTransition *active_transition();   // the running transition to a new layer, if any (on lv[0])
        float clip_remaining_secs();            // seconds this layer still plays until its clip ends, -1 if not known
        Layer *source_transition_target();      // a source is loaded into this layer: when a transition is set, the new layer (via transfer()) to apply it to, else nullptr (do it in place)
        void set_live_base_in_place(std::string livename);   // the webcam setup of set_live_base() on this layer itself
		Button *playbut;
		Button *revbut;
        Button *bouncebut;
        Button *stopbut;
		Button *frameforward;
		bool prevffw = false;
		Button *framebackward;
		bool prevfbw = false;
        Button *lpbut;
		bool onhold = false;
		bool holdforswap = false;  // clip queue: old layer is frozen on its last frame until the next clip's layer is swapped in
        bool maskloading = false;  // true while shelf-triggered masks are loading; gates initdeck
        GLuint monholdtex = -1;    // old fbotex held for monitor while masks load
        GLuint monholdfbo = -1;    // old fbo held for pool return when masks finish
        Button *genmidibut;
        Boxx *loopbox;
        Boxx *cliploopbox;
		int playkind = 0;
		Param *startframe = nullptr;
        Param *endframe = nullptr;
        float oldstartframe = 0.0f;
        float oldendframe = 0.0f;
        float scrubframe = 0.0f;  // relative-mode scrub drag's own running position, reasserted
                                   // into the atomic `frame` every tick to hold it against playback
        // timecode layer chase: the layer follows the timecode (set by Program::shelf_triggering_chased(), used by chase_step())
        bool chased = false;
        double chasestart = 0.0;    // timecode seconds of the cue that launched the layer
        double chasebase = 0.0;     // frame of the layer at that moment
        int chasedir = 1;           // 1: forward, -1: backward at that moment
        double chaseu = 0.0;        // frames travelled from the start frame, unfolded (loop and bounce fold it into the clip)
        double chaseprevtc = 0.0;   // the timecode of the previous step
        bool chasesynced = false;   // chaseu and chaseprevtc are valid (false: calculate chaseu from the cue time again)
        int chasewait = 0;          // frames that the swap has waited for the decoder to reach the chased frame
        bool chaseqwait = false;    // the clip has played to its end and the next clip of the queue has been asked for
        bool chasehold = false;     // pre-roll: loaded ahead of its cue, it waits in the swapmap (the old layer stays on screen) until the cue time
        int chaseholdcount = 0;     // frames that it has waited (a hold that the timecode does not end is let go)
        double chasecue = -1.0;     // timecode seconds of the SHELF cue that brought the layer (kept while its queue advances)
        int chasem = 0;             // how many times the queue has advanced since that cue
        double chasefac = 1.0;      // the deck speed factor of the last chase step (for calculating clip lengths)
        bool chasecatchwait = false;    // after a locate: the queue is being brought to the clip that belongs to the position (no advance of its own meanwhile)
        bool chase_step(float fac); // sets the frame from the timecode; false: the layer is not chased now and plays free
        bool scritched = false;
		bool scritchpause = false;
        int scritching = 0;
        int clipscritching = 0;
		int transforming = 0;
        int transmx = 0;
        int transmy = 0;
        int oldmx = 0;
        int oldmy = 0;
        float oldshx = 0.0f;
        float oldshy = 0.0f;
        bool straightx = false;
        bool straighty = false;
        bool adding = false;
        bool closing = false;
		int iw = 1;
		int ih = 1;
		Param *shiftx;
		Param *shifty;
        Param *scale;
		LayerWarpData warp;   // layer warp network (see LayerWarp.h)
		float xss = 0.0f;
		float yss = 0.0f;
		float swidth = 0.0f;
		float sheight = 0.0f;
		float scw = 0.0f;
		float sch = 0.0f;
        Param *scritch;
		float oldscale = 1.0f;
        Param *scratch;
        Param *scratchtouch;
		float olddeckspeed = 1.0f;
		bool vidmoving = false;
		bool live = false;
		Layer *liveinput = nullptr;
		int imagenum = 0;
		std::shared_ptr<LoadedImage> loadedImage;
		bool cliploading = false;
		
		bool dummy = 0;
		bool placeholdertex = false;    // texture holds a cached shelf first frame (shelf_apply_firstframes): initialize() keeps it
		std::mutex startlock;
		std::mutex enddecodelock;
		std::mutex endopenlock;
		std::mutex chunklock;
		std::condition_variable startdecode;
		std::condition_variable enddecodevar;
		std::condition_variable endopenvar;
		std::condition_variable newchunk;
		std::condition_variable protect;
		bool processed = false;
		bool texprocessed = false;
		bool opened = false;
		bool ready = false;
		bool chready = false;
		int closethread = 0;
		bool waiting = true;
		std::atomic<bool> vidopen{false};
		bool copying = false;
		bool firsttime = true;
		bool newframe = false;
		bool newtexdata = false;
		frame_result *decresult = nullptr;
		int changeinit = -1;
		void get_frame();
		std::thread audiot;
		int audiooff = 1;
		void playaudio();
		bool stopaudiothread = false;
		bool audiothreadalive = false;
		bool audioplaying = false;
		bool audiorestart = false;
		bool hap_has_audio = false;
		std::list<char*> snippets;
		std::list<int> pslens;
		GLuint jpegtex;
        GLuint texture = -1;
        GLuint oldtexture = -1;
        GLuint fbotex = -1;
        GLuint fbo = -1;
        GLuint tempfbotex = -1;
        GLuint tempfbo = -1;
        GLuint minitex;
		GLuint texpos = 0;
		GLuint vbuf;
		GLuint tbuf;
		GLuint vao = -1;
		GLuint endtex;
        GLuint frb;
        GLuint pbo[2];
		GLubyte* mapptr[2] = {nullptr, nullptr};
		GLsync syncobj = nullptr;
		int bpp;
		bool nonewpbos = false;

		Boxx *vidbox;
		bool changed = false;
        BlendNode *blendnode = nullptr;
		VideoNode *node = nullptr;
		Node *lasteffnode[2] = {nullptr, nullptr};

        GLuint bufbotex = -1;

        int psde_size = 0;
        bool tagged = false;
        bool transfered = false;

        int clonesetnr = -1;
		int cloneprogresscount = 0;
		bool isclone = false;
		Layer *isduplay = nullptr;

		std::string filename = "";
        // name on the layer monitor, cut to the monitor's width: measured again only when the key changes
        std::string monnamekey;
        std::string monnameshown;
        long long filesize = 0;
		std::string layerfilepath = "";
		AVFormatContext* video = nullptr;
		AVFormatContext* videoseek = nullptr;
		AVFormatContext* audio = nullptr;
		const AVInputFormat *ifmt = nullptr;
		bool skip = false;
		AVFrame *rgbframe = nullptr;
		AVFrame *decframe = nullptr;
		AVFrame *audioframe = nullptr;
		AVPacket *decpkt = nullptr;
		AVPacket *decpktseek = nullptr;
		AVPacket *audiopkt_dedicated = nullptr;
        int64_t first_pts = 0;
		int infront = 0;
		int reset = 0;
		AVPacket audiopkt;
        AVCodecContext *video_dec_ctx = nullptr;
        AVCodecContext *videoseek_dec_ctx = nullptr;
		AVCodecContext *audio_dec_ctx = nullptr;
        AVStream *video_stream = nullptr;
        AVStream *videoseek_stream = nullptr;
		AVStream *audio_stream = nullptr;
		AVStream *audio_dedicated_stream = nullptr;
        int video_stream_idx = -1;
        int videoseek_stream_idx = -1;
		int audio_stream_idx = -1;
		int audio_dedicated_stream_idx = -1;
		struct SwrContext *swr_ctx = nullptr;
		AVFrame *resampled_audioframe = nullptr;
		float last_resample_speed = 1.0f;
		struct SwsContext *sws_ctx = nullptr;
		int sws_src_pix_fmt = -1; // AVPixelFormat sws_ctx was actually built for
		uint8_t *rgbscratch = nullptr; // sws_scale target outside decresult_mutex; see decode_video_packet()
		size_t rgbscratch_size = 0;
		// Media correctness: picture orientation / shape / colour, set up in thread_vidopen() and
		// kept current by decode_video_packet() (see the comments there).
		int rotation = 0;                // degrees clockwise the decoded picture must be turned to be upright (0/90/180/270)
		double sar = 1.0;                // sample (pixel) aspect ratio of the stored picture
		std::atomic<int> dec_w{0};       // size of the stored picture the decode buffers / sws_ctx are built for
		std::atomic<int> dec_h{0};
		uint8_t *rgbrot = nullptr;       // rotated copy of rgbscratch (only when rotation != 0)
		int sws_cs = -1;                 // colorspace / range currently set on sws_ctx (-1 = not yet applied)
		int sws_range = -1;
		std::atomic<float> hdrpeak{1000.0f};   // peak brightness of HDR video in nits, the tone map's white
		int vid_w();                     // displayed picture size: stored size, swapped for 90/270 rotation
		int vid_h();
		float sarfactor();               // horizontal stretch of the displayed picture from the pixel aspect
		std::atomic<bool> gpuconvert{false};   // set by load_frame(): the decoder may hand out YUV planes
		int draincount = 0;                    // empty packets sent since the last real one (end of file)
		std::atomic<bool> ishdr{false};        // PQ / HLG video or Hap HDR, for the overlay labels
		std::atomic<bool> deepsource{false};   // the source has more than 8 bits per channel (or is HDR)
		bool deeptex = false;                  // deepsource when initialize() made the texture
		char *databuf[2] = {nullptr, nullptr};
		bool databufready = false;
        bool databufnum = false;
        size_t databufsize = 0;
		int vidformat = -1;
        int oldvidformat = -1;
        int oldcompression = -1;
		bool oldalive = true;
		std::vector<char*> audio_chunks;
		ALuint sample_rate;
		int channels;
		ALuint sampleformat;
        ALuint alsource = -1;
		int audio_packet_count = 0;
		int64_t last_audio_pts = -1;
		int64_t last_processed_audio_pts = -1;
		BinElement *hapbinel = nullptr;
		bool nopbodel = false;
        bool wiping = false;

		std::unordered_map<EFFECT_TYPE, int> numoftypemap;

        bool keyframe = false;

        bool io_error = false;
        Uint32 last_reopen_tick = 0;

        bool lockzoompan = false;
        bool lockspeed = false;
        bool started = false;
        bool newload = true;
		bool framesloaded = false;
        bool changes = false;
        bool checkre = false;
        bool recended = false;
        bool recstarted = false;
        bool invidbox = false;
		bool dontcloseclips = false;
		bool dontclosemasks = false;
        int dontcloseeffs = 0;
        bool keeplay = false;

        LoopStation *lpst;
        bool isnblayer = false;
        std::set<std::vector<float>> lpstcolors;

		int ffglnr = -1;
		int ffglsourcenr = -1;
        FFInstanceID ffglinstancenr = nullptr;
        FFGLInstanceHandle instance = nullptr;
        std::vector<Param*> ffglparams;
		int isfnr = -1;
        int isfsourcenr = -1;
        int isfpluginnr = -1;
        int isfinstancenr = -1;
        std::vector<Param*> isfparams;
        // compute-shader generator source (see ComputeGen.h); compsourcenr is the index into Program::compsourcenames
        int compsourcenr = -1;
#ifndef USE_GLES
        std::shared_ptr<ComputeGenInstance> compinstance;   // shared with clones
#endif
        std::vector<Param*> compparams;
        int numrows = 0;
        Boxx *sourcebox;

        std::shared_ptr<NDISource> ndisource = nullptr;
        std::shared_ptr<NDIOutput> ndioutput = nullptr;
        NDITexture ndiintex;
        NDITexture ndiouttex;
		Layer *ndiparentlay;
		bool ndiaspected = false;
        GLuint ndi_blit_tex = 0;
        GLuint ndi_blit_fbo = 0;
        int ndi_blit_w = 0;
        int ndi_blit_h = 0;

        int packets_beyond_current = 0;
        std::vector<int> latestptsvec;

		bool ismask = false;
		Button *laymasked = nullptr;
		Boxx *editmaskbox = nullptr;
		bool masked = false;
        std::vector<Layer*> masks;
		int maskscrollpos = 0;
		GLuint masktex = -1;
		Layer *parentlayer = nullptr;
		Effect *parenteffect = nullptr;
		bool yflipped = false;
		Param *deckspeed[2][2];

        BinElement *swaphap = nullptr;

        std::shared_ptr<TrimJob> trimjob;   // "Trim video" in progress, or finished and waiting to be swapped in
        bool can_trim();                    // is "Trim video" possible for this layer now
        void start_trim();                  // start trimming the loop range to a new video file

        void display();
		Effect* add_effect(EFFECT_TYPE type, int pos, bool cat, int ffglnr = -1, int isfnr = -1, int aistylnr = -1);
        Effect* do_add_effect(EFFECT_TYPE type, int pos, bool comp, bool cat, int ffglnr = -1, int isfnr = -1, int aistylnr = -1);
        Effect* replace_effect(EFFECT_TYPE type, int pos, int ffglnr = -1, int isfnr = -1, int aistylnr = -1);
		void delete_effect(int pos, bool connect = true);
		void inhibit();
		std::vector<Effect*>& choose_effects();
		Layer* clone(bool dup);
		void set_clones(int clsnr = -1, bool open = true);
		void set_aspectratio(int lw, int lh);
		std::vector<float> get_inside_offsets(int w = 0, int h = 0);
        void cnt_lpst();
		bool progress(bool comp, bool alive, bool doclips = true);
		void load_frame();
		// forcepos >= 0 (OSC): instead of using the mouse position, act on dlayers[forcepos]; forcemode 0 swaps this
		// layer with it, 1 inserts this layer before it, 2 inserts this layer after it
		bool exchange(std::vector<Layer*>& slayers, std::vector<Layer*>& dlayers, bool deck, int forcepos = -1, int forcemode = 0);
		void open_files_layers();
		void open_files_queue();
		bool thread_vidopen();
		void compute_video_timing();   // numf, video_duration, millif from container data; starts the frame index scan
		void start_frameindex();
		void apply_frameindex();       // once the scan is done: correct numf/video_duration/endframe if it differs
		int64_t frame_to_pts(int framenr);   // absolute stream PTS of display frame framenr
		int pts_to_frame(int64_t pts);       // display frame number of a stream PTS
        Layer* open_video(float frame, std::string filename, int reset, bool dontdeleffs = false, bool clones = false, bool exchange = true);
		Layer* open_image(std::string path, bool init = true, bool dontdeleffs = false, bool clones = false, bool exchange = true);
		bool initialize(int w, int h);
		bool initialize(int w, int h, int compression);
		// keepplaying: (timecode pre-roll) the old layer keeps playing its old clip until the next clip's layer is swapped in
		void clip_display_next(bool startend, bool alive, bool keepplaying = false);
		bool find_new_live_base(int pos);
		void set_live_base(std::string livename);
		void deautomate();
        void set_inlayer(Layer* lay, bool doclips = false);
        void close();
        Layer* transfer(bool clones = true, bool dontdeleffs = false, bool exchange = true, bool image = false);
        void transfer_cloneset_to(Layer *lay);
        void exchange_in_cloneset_by(Layer *lay, bool open = true);
        void become_cloneset_first();  // a new layer with content of its own, put in a cloneset by a shelf trigger, takes over as the first layer
        void set_ffglsource(int sourcenr);
        void set_isfsource(int isfnr);
        void set_compsource(int compnr);
        void drop_effects_unless_kept();    // a source replaces this layer's content in place: remove the effects unless keep effects is on
        void drop_masks_unless_kept();      // same for the masks (keep masks)
        void release_compsource();    // drops the compute generator source, if any
		bool handle_loopbox();
        bool has_transport();   // false for media without multiple frames: speed, transport, loop and scrub boxes are then not shown
        int visefflines();      // number of effect stack lines visible before scrolling (2 more without the transport rows)
        float headshift();      // how far (in vertex units) everything under the transport rows moves up when they are not shown
        // a mask that is a clone of the layer it masks shares that layer's shift and scale (cloneset), but is looked up
        // in the layer's own space: it must not be shifted/scaled itself, or both are applied twice
        bool follows_masked_layer();
        float render_shiftx();  // shift and scale to render with (neutral when follows_masked_layer())
        float render_shifty();
        float render_scale();
        Layer* next();
		Layer* prev();
        Layer();
        ~Layer();
		Layer(bool comp);
		Layer(const Layer& lay);


	private:
		bool get_hap_frame();
		void get_cpu_frame(int framenr, int prevframe, int errcount);
};

// a running (or pending) wipe from the old layer (lv[0]) to a newly loaded layer (lv[1]), held on lv[1]
struct LayerTransition {
    Layer *from = nullptr;          // lv[0]: the layer that is currently in the layer stack
    Layer *to = nullptr;            // lv[1]: the new layer
    BlendNode *bn = nullptr;        // wipe node: in = from, in2 = to; output replaces from's effects[0] output
    bool started = false;
    bool reached = false;           // the wipe has run its time (the node stays, frozen, until the swap)
    bool finished = false;          // end_transition() has handed everything over to lv[1]
    std::chrono::steady_clock::time_point startt;
    float dur = 1.0f;
    int waitcount = 0;              // frames waited for the new layer's first frames
    int type = -1;                  // copy of the settings in use (see Layer::transtype)
    int dir = 0;
    int isf = -1;
    bool sharedeff = false;         // lv[1] shares lv[0]'s effects stacks (keepeffbut)
    bool sharedmask = false;        // lv[1] shares lv[0]'s masks (keepmaskbut)
    bool effsmoved = false;         // effects[0] are on lv[1] now
    bool masksmoved = false;        // masks are on lv[1] now
    bool fromlaymasked = false;     // lv[0]'s laymasked value before its masks moved to lv[1]
    float maxdur = -1.0f;           // upper limit for dur, <0 = none
    bool clampclip = false;         // launched by the clip queue: dur is limited to the remaining time of the outgoing clip
    float wipex = 0.5f;             // position/count of the built-in wipes that use one
    float wipey = 0.5f;
    std::vector<float> parvals;     // the ISF wipe parameters set by the user (see Layer::snapshot_transparams)
    bool swapped = false;           // ISF wipe: in = old layer, in2 = new layer (progress 0 shows input 0); else in = new, in2 = old
    bool waitinit = false;
    std::chrono::steady_clock::time_point waitstart;
};

class Scene {
	public:
		bool deck = false;
        int pos = 0;
		Boxx* box;
		Button* button;
        LoopStation *lpst = nullptr;
        Layer *currlay = nullptr;
		bool loaded = false;
		std::vector<Layer*> scnblayers;
		std::vector<float> nbframes;
		std::vector<Layer*> tempscnblayers;
		std::vector<float> tempnbframes;
		int scrollpos = 0;
		float deckspeed = 1.0f;
		float crossfade = 0.5f;

        void switch_to(bool dotempmap);
        Scene();
};

class Mixer {
	private:
		void do_deletelay(Layer *testlay, std::vector<Layer*> &layers, bool add);
		void event_write(std::ostream &wfile, Param *par, Button *but);
		void clip_dragging();
		bool clip_drag_per_layervec(std::vector<Layer*>& layers, bool deck);
		void clip_inside_test(std::vector<Layer*>& layers, bool deck);
	public:
		std::vector<std::vector<Layer*>> layers;
		std::mutex layers_mutex;  // Protects layers vector from concurrent access by audio thread
		std::vector<Scene*> scenes[2];
        int swapscrollpos[2] = {0, 0};
		std::vector<Layer*> bulrs[2][2];
        std::vector<GLuint> butexes[2];
        std::vector<Layer*> newpathlayers;
        std::vector<Clip*> newpathclips;
        std::vector<Layer*> newpathcliplays;
        std::vector<ShelfElement*> newpathshelfelems;
		std::vector<BinElement*> newpathbinels;
		std::vector<StylePreparationElement*> newpathstylelems;
        std::vector<std::string> *newpaths;
        std::vector<std::string> newlaypaths;
        std::vector<std::string> newclippaths;
        std::vector<std::string> newshelfpaths;
		std::vector<std::string> newbinelpaths;
		std::vector<GLuint> newbineltexes;
        std::vector<std::string> newbineljpegpaths;
        std::vector<std::string> newcliplaypaths;
		std::vector<std::string> newstyleimagepaths;
        std::vector<Clip*> newpathlayclips;
		std::vector<Layer*> alllayers;
        int newpathpos = 0;
        int retargetstage = 0;
        bool retargeting = false;
        bool retargetenter = true;
        bool retargetingdone = false;
        bool cliplaying = false;
        bool renaming = false;
        bool skipall = false;
		bool bualive = false;
        bool copycomp_busy = false;
		Layer *currlay[2] = {nullptr, nullptr};
        std::vector<Layer*> currlays[2];
        GLuint minitex;
        std::string mixjpegpath;
        std::string deckjpegpath;

        Layer *templay = nullptr;
        std::vector<float> deckframes;
        std::vector<Layer *> keep0;
        std::vector<Layer *> keep1;
		int dropdeckblue = 0;
		int dropmixblue = 0;
        std::vector<Layer*> bulayers;
		std::vector<Layer*> newlrs[4];
		std::vector<Layer*> newmasks[4];
		std::vector<Layer*> neweffmasks[4];
        bool tempmapislayer = false;

        std::vector<Param*> isfparams;
		bool wipeparsvisible = false;
		bool dontprintname = false;

		GLuint masktex = -1;
		Effect *maskeffect = nullptr;
		std::vector<Layer*> masklayersclose;
		std::unordered_map<Layer*, Layer*> parentlay;
		std::unordered_map<Layer*, Effect*> parenteff;

		int currbank[2] = {0, 0};

        int currclonesize = -1;
        std::unordered_map<int, int> csnrmap;

        Layer *add_layer(std::vector<Layer*> &layers, int pos);
		void delete_layer(std::vector<Layer*> &layers, Layer *lay, bool add);
		void delete_ndi_layer(Layer *lay);
		void delete_layers(std::vector<Layer*>& layers, bool alive);
		void do_delete_layers(std::vector<Layer*> layers, bool alive);
		void copy_to_comp(bool deckA, bool deckB, bool comp);
		void set_mixwipeisf(int comp, int isfnr);
        void copy_pbos(Layer *clay, Layer *lay);
        void set_values(Layer* clay, Layer* lay, bool doclips = true);
        void copy_effects_and_loopstation(Layer* src, Layer* dst);
        Layer* copy_mask_layer(Layer* srcMask, std::vector<Layer*>& dstVec, Layer* parentLay, Effect* parentEff, bool dup);
        void reconnect_mask_children(Layer* lay);
        bool all_masks_loaded(Layer* lay);
        void begin_mask_hold(Layer* lay);
		void copy_effects(Layer* slay, Layer* dlay, bool comp);
        void handle_adaptparam();
		void handle_clips();
		void record_video(std::shared_ptr<RecordSession> session, std::string reccod);
		void new_file(int decks, bool alive, bool add, bool empty = true);
		void save_layerfile(std::string path, Layer* lay, bool doclips, bool dojpeg);
		void save_mix(std::string path);
		void save_mix(std::string path, bool modus, bool save, bool undo = false, bool startsolo = true);
		void save_deck(std::string path, bool save, bool doclips, bool copycomp = false, bool dojpeg = true, bool undo = false, bool startsolo = true);
		Layer* open_layerfile(std::string path, Layer *lay, bool loadevents, bool doclips, bool transition = false, bool cloneaware = false);
		void pend_layerfile(Layer *lay, Layer *lay2, int swapidx);
		// cache: the shelf element's prepared data (ShelfElement::get_cache()), null = read the file as usual
		void open_mix(std::string path, bool alive, bool loadevents = true, ShelfCache *cache = nullptr);
		void open_deck(std::string path, bool alive, bool loadevents = true, int copycomp = 0, ShelfCache *cache = nullptr);
		void new_state();
		void open_state(std::string path, bool undo = false);
		void save_state(std::string path, bool autosave, bool undo = false);
		std::vector<std::string> write_layer(Layer *lay, std::ostream& wfile, bool doclips, bool dojpeg);
		Layer* read_layers(std::istream &rfile, std::string result, std::vector<Layer*> &layers, bool deck, bool isdeck, int type, bool doclips, bool concat, bool load, bool loadevents, bool save, bool keepeff = false, bool masks = false, bool keepmask = false);
		void start_recording();
        void cloneset_destroy(int clnr);
		void handle_genmidibuttons();
		bool open_genmidimenu(Button *but, Layer *lay, int deck);
		Layer *genmidimenulay = nullptr;	// layer whose genmidibut opened genmidimenu (nullptr: deck button)
		int genmidimenudeck = 0;	// deck of the deck button that opened genmidimenu
		void set_prevshelfdragelem_layers(ShelfElement *elem, Layer *lay);
		void vidbox_handle();
		void outputmonitors_handle();
		void layerdrag_handle();
		void deckmixdrag_handle();
        void open_dragbinel(Layer *lay, int i);
        void open_dragbinel(Layer *lay);
		void reconnect_all(std::vector<Layer*> &layers);
		// layer transitions (wipe from the old layer lv[0] to a newly loaded layer lv[1] before the swapmap swap)
		bool prepare_transition(Layer *from, Layer *to);    // for loads that did not go through transfer(): create lv[1]->trans from the settings
		bool transready(Layer *to);                         // is the new layer of a pending transition ready to be wiped in?
		bool suppresstrans = false;                         // set while cloneset peers are reopened for a load that does not transition
		bool transgroupready = true;                       // set per swapmap: all its not yet started wipes are ready, so they start together
		bool transition_step(Layer *from, Layer *to);       // start / tick the transition, returns true when it has finished
		void end_transition(Layer *from, Layer *to);        // finished: hand over everything to lv[1], remove the wipe node
		void cancel_transition(int mapidx);                 // abort all transitions of swapmap[mapidx], discarding the new layers
		bool transition_pending(int mapidx);                // swapmap[mapidx] holds pairs with a transition
		bool clipqueueing = false;                          // Layer::clip_display_next() is running (its loads are clip queue transitions)
		bool swap_blocking(int mapidx);                    // swapmap[mapidx] is busy and a new load has to wait (a pending transition is no obstacle: it restarts)
		void wire_transition(LayerTransition *tr);          // build the node structure (called from reconnect_all)
        void change_currlay(Layer *oldcurr, Layer *newcurr);
        void copy_lpstelem(LoopStationElement *destelem, LoopStationElement *srcelem);
        void copy_lpst(Layer *destlay, Layer *srclay, bool global, bool back);        void get_butimes();
        void event_read(std::istream &rfile, Param *par, Button *but, Layer *lay, int elem = 0);
        void reload_tagged_elems(ShelfElement *elem, bool deck, Layer *singlelay = nullptr);
        void set_layers(ShelfElement *elem, bool deck);
        void set_layer(ShelfElement  *elem, Layer *lay);
        void set_frame(ShelfElement *elem, Layer *lay);
        void setup_tempmap();
        Mixer();

		// Thread-safe recording configuration - copied at recording start
		struct RecordConfig {
			int outputWidth = 0;
			int outputHeight = 0;
			std::string recdir;
			std::string layerFilename;
			bool useCompOutput = false;  // true = comp output (ow[1]/oh[1]), false = deck output (ow[0]/oh[0])
		} recordConfig[2];

		std::shared_ptr<RecordSession> recsession[2];	// the running recordings (main thread only)
        bool recording[2] = {false, false};
        std::string reccodec;
        bool reckind = 1;
        bool recrep = false;
        Layer *reclay = nullptr;
        Button *recbutQ;
        Button *recbutS;
        GLuint recSthumb = -1;
        GLuint recQthumb = -1;
        GLuint recSthumbshow = -1;
        GLuint recQthumbshow = -1;
        std::string recpath[2];
        bool recswitch[2] = {false, false};
		uint8_t *avbuffer = nullptr;
		GLuint ioBuf;
		
		Boxx* decknamebox[2];
		Boxx *modebox;
		int mode = 0;
		bool staged = true;
		Button *genmidi[2];
		Param *crossfade;
		Param *crossfadecomp;
		std::string crossfadename[2];
		float deckcrossfade = 0.5f;

		int currscene[2] = {0, 0};
        int setscene = -1;
        int scenenum = -1;
		bool deck = 0;
		int scrollon = 0;
		int scrollmx;
		float scrolltime[2] = {0.0f, 0.0f};
		int mouseeffect = -1;
        Layer *mouselayer = nullptr;
        Layer *menulayer = nullptr;
		int mousedeck = -1;
		Shelf *mouseshelf;
		int mouseshelfelem;
		Shelf *tempmouseshelf = nullptr;	// shelf to load files into that is not the one the user interacted with (OSC), takes priority over mouseshelf in the shelf file opening
        Param *mouseparam = nullptr;
		bool insert = false;
		Node *mousenode = nullptr;
		Clip* mouseclip;
		LoopStationElement *mouselpstelem = nullptr;
		Param *learnparam;
		Button *learnbutton;
		bool learn = false;
		bool learndouble = false;
		float midi2;
        int prevmidi0 = -1;
        int prevmidi1 = -1;
		Button *midibutton = nullptr;
		std::vector<Button*> midishelfbuttons;  // shelf launches waiting their turn: one control can trigger several
		Param *midiparam = nullptr;
		Param *adaptparam = nullptr;
		Param *prepadaptparam = nullptr;
        Param *adaptnumparam = nullptr;
        Param *adapttextparam = nullptr;
		bool midiisspeed = false;
		bool inmixphase = false;
		int wipe[2] = {-1, -1};
		int wipedir[2] = {0, 0};
		// ISF PROGRESS mixer used as main mix wipe (index into isfmixernames, -1 = none)
		int mixwipeisf[2] = {-1, -1};
		ISFShaderInstance *mixwipeinst[2] = {nullptr, nullptr};
		GLuint mixwipefbo[2] = {(GLuint)-1, (GLuint)-1};
		GLuint mixwipetex[2] = {(GLuint)-1, (GLuint)-1};
		int mixwipew[2] = {0, 0};
		int mixwipeh[2] = {0, 0};
		Layer *moving = nullptr;
		Param *wipex[2];
		Param *wipey[2];
		bool addlay = false;
        bool addbefore = false;
		Param* deckspeed[2][2];
		int fps[25] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
		int fpscount = 0;
		int rate;
		float fpsDelayMs = 0.0f;  // adaptive extra sleep per frame (ms)
		int sleepDebt = 0;        // overshoot from last SDL_Delay (ms), subtracted next frame

		float time = 0.0f;
        float oldtime = 0.0f;
        float oldstrobetime = 0.0f;
		float cbduration = 0.0f;

		std::vector<std::vector<Layer*>> swapmap[4];
		std::vector<std::vector<Layer*>> swapmaskmap[4];
		std::vector<std::vector<Layer*>> swapmaskeffmap[4];
        std::vector<std::vector<Layer*>> openmap;
        bool busyopen = false;
        bool directtransfer = false;
        bool inside = false;
        bool shelftriggering = false;

        std::vector<Layer*> loadinglays;

		Layer* emptylayer[2][2];

		Layer* editedmask[2][2] = {{nullptr, nullptr}, {nullptr, nullptr}};
		Effect* editedmaskeff[2][2] = {{nullptr, nullptr}, {nullptr, nullptr}};
		std::vector<Layer*> passmasks;

		std::unordered_map<Param*, float> buparval;
		std::unordered_map<Param*, Param*> bupar;
		std::unordered_map<Param*, bool> buplaybut;
		std::unordered_map<Param*, bool> buloopbut;
		std::unordered_map<Param*, int> buevpos;
		std::unordered_map<Param*, std::chrono::high_resolution_clock::time_point> bustarttime;
		std::unordered_map<Param*, float> buinterimtime;
		std::unordered_map<Param*, float> butotaltime;
		std::unordered_map<Param*, float> buspeedadaptedtime;
		std::unordered_map<Param*, float> bulpspeed;
		std::unordered_map<Param*, bool> buelembool;
		std::unordered_map<Param*, std::vector<std::tuple<long long, Param*, Button*, float>>> bulpstelem;

		std::unordered_map<bool, std::unordered_map<int, std::unordered_map<int, std::unordered_map<std::string, registered_midi>>>> midi_registrations;
		registered_midi *find_midi_registration(bool comp, int midi0, int midi1, const std::string &midiport);
		void forget_midi_target(const void *target);   // target is destroyed or gets another control
		void unlink_midi_target(bool comp, const void *target);   // removes its registrations in one comp mode

		std::vector<GLuint> fbotexes;

	std::unordered_map<int, std::unordered_set<Layer*>*> clonesets;
	std::unordered_map<int, int> cloneprogresscount;
	std::unordered_map<int, Layer*> firstlayers;  //first decompressed layer per cloneset
	std::unordered_map<int, Layer*> oldfirsts;    //per cloneset: the replaced first layer that still decodes while the cloneset's layers wipe
};
