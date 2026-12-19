#include <string>
#include <vector>
#if defined(POSIX) && !defined(MACOS)
#include "GL/glx.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#ifdef index
#undef index
#endif
#ifdef rindex
#undef rindex
#endif
#endif

class HdrPresent;
namespace lut { struct Lut; }   // LUT.h

class EWindow {
	public:
		SDL_Window *win;
		HdrPresent *hdr = nullptr;   // HDR presentation of this window, or nullptr (HdrPresent.h)
		// HDR output on an SDR display: drawn into this float canvas first, then tone mapped to the window
		GLuint sdrtex = 0, sdrfbo = 0;
		int sdrw = 0, sdrh = 0;
		// output calibration LUT (Program::outputluts): the picture is drawn into this canvas first, then run through the LUT
		GLuint luttex = 0, lutfbo = 0;
		int lutw = 0, luth = 0;
		SDL_GLContext glc;
		int w;
		int h;
		GLuint vao;
		GLuint vbuf;
		GLuint tbuf;
        int mixid;
        Layer *lay = nullptr;
		bool closethread = false;
		std::mutex syncmutex;
		std::condition_variable sync;
		bool syncnow = false;
		std::mutex syncendmutex;
		std::condition_variable syncend;
		bool syncendnow = false;
        #if defined(POSIX) && !defined(MACOS)
		Display *dpy;
		GLXContext ctx;
        #endif

		// Thread-safe render data - copied during sync, used during render
		struct RenderData {
			GLuint tex = 0;           // Main texture to render
			GLuint tex1 = 0;          // Additional texture for wipe mode
			GLuint tex2 = 0;          // Additional texture for wipe mode
			bool useWipe = false;     // Whether to apply wipe effect
			float cf = 0.0f;          // Crossfade value
			int wipeKind = 0;         // Wipe kind
			int wipeDir = 0;          // Wipe direction
			float wipeX = 0.0f;       // Wipe X position
			float wipeY = 0.0f;       // Wipe Y position
			const lut::Lut *lut = nullptr;   // calibration LUT of the display this window is on, or nullptr
		} renderData;

		~EWindow();
};

class Menu {
	public:
		std::string name;
		std::vector<std::string> entries;
		Boxx *box = nullptr;   // set by Program::make_menu; a Menu that was only 'new'ed (e.g. the videogen room's
		                       // menu, handled every frame before its first make_menu) must not hold garbage here
		int state = 0;
		int x = 0, y = 0;
		int menux = 0;
		int menuy = 0;
		float width = 0.156f;
		int value = 0;
		int currsub = -1;

		// Split positioning for wide submenus
		int splitColumnsOnLeft = -1;  // -1 means no split, >= 0 means split mode
		float splitGapWidth = 0.0f;   // Width of gap (main menu) to skip over
		int splitScrollOffset = 0;    // Column scroll offset for oversized split submenus
		bool splitNeedsScrolling = false;  // True if submenu is too wide even when split

        ~Menu();
};