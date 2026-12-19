typedef enum
{
	BET_DELETE = 0,
	BET_RENAME = 1,
	BET_OPENFILES = 2,
	BET_LOADMIX = 3,
	BET_LOADDECKA = 4,
	BET_LOADDECKB = 5,
	BET_INSDECKA = 6,
	BET_INSDECKB = 7,
	BET_INSMIX = 8,
	BET_LOADSHELFA = 9,
	BET_LOADSHELFB = 10,
	BET_HAPELEM = 11,
	BET_HAPBIN = 12,
    BET_QUIT = 13,
    BET_SAVPROJ = 14,
    BET_MOVSEL = 15,
    BET_DELSEL = 16,
    BET_HAPSEL = 17,
    BET_UPSCALEIMAGE = 18,
    BET_UPSCALEVIDEO = 19,
    BET_CANCELUPSCALE = 20,
    BET_EXPORT = 21,
} BINELMENU_OPTION;

class Bin;
class BinElement;
class VideoUpscaler;
class RealESRGANUpscaler;

class BinsMain {
	public:
		std::vector<Bin*> bins;
		std::recursive_mutex binsmutex;  // Protects bins vector from concurrent access (recursive for nested calls)
        Bin *currbin;
        std::vector<std::tuple<Bin*, std::string>> undobins;
        int undopos = 0;
		std::vector<Boxx*> elemboxes;
		BinElement *currbinel = nullptr;
		BinElement *prevbinel = nullptr;
		std::vector<BINELMENU_OPTION> binelmenuoptions;
        int previ;
        int prevj;
        int firsti;
        int firstj;
        Boxx* binsbox;
		GLuint binelpreviewtex;
		bool binpreview = false;
		std::string newpath;
		std::string binpath;
		std::vector<std::string> addpaths;
		std::string tempjpegpath;
		GLuint movingtex = -1;
		int movinglaunchtype = 0;
		std::vector<GLuint> inputtexes;
		std::vector<ELEM_TYPE> inputtypes;
		std::vector<std::string> inputjpegpaths;
		std::vector<int> inputlaunchtypes;
		std::vector<int> inputwidths;
		std::vector<int> inputheights;
		std::vector<GLuint> inserttexes[2];
		std::vector<ELEM_TYPE> inserttypes[2];
		std::vector<std::string> insertpaths[2];
		std::vector<std::string> insertjpegpaths[2];
		std::string previewimage = "";
		Shelf* insertshelf = nullptr;
		BinElement* previewbinel = nullptr;
		BinElement* previewopenbinel = nullptr;     // the element mainprogram->prelay (the hover preview) was opened for
		int previewtype = 0;                        // ELEM_IMAGE / ELEM_FILE / ELEM_LAYER: what the preview layer holds
		BinElement* movingbinel = nullptr;
		BinElement *backupbinel = nullptr;
		BinElement* menubinel = nullptr;
		BinElement* menuactbinel = nullptr;
		std::vector<BinElement*> delbinels;
		std::vector<BinElement*> movebinels;
		Bin* dragbin = nullptr;
		int dragbinpos = -1;
		bool dragbinsense = false;
		bool indragbox = false;
		Boxx* dragbox;
		int binsscroll = 0;
		Boxx* binsscrolldown;
        Boxx* binsscrollup;

        Boxx* floatbox;
        bool floating = false;
        int floatpending = 0;       // the room whose monitor menu is open (becomes floatroom when a monitor is chosen)
        int floatroom = 0;         // what the floating window shows: 0 = the bins, 1 = the gen room, 2 = the style room,
                                    // 3 = the segment room (see Program::handle_roomfloat)
        bool floatingsync = false;
        volatile int floatstage = 0;   // where the floating thread is in its frame (diagnostics for a hang: 1 = waiting for the
                                        // main thread, 2 = running the room, 3 = drawing the queued elements, 4 = glFinish, 5 = swap)
        bool floatset = false;
        bool inbin = false;
        bool inbinwin = false;
        SDL_Window *win;
        SDL_GLContext glc;
        int screen;
        float globw;
        float globh;
        std::mutex syncmutex;
        std::condition_variable sync;
        bool syncnow = false;
        std::mutex syncendmutex;
        std::condition_variable syncend;
        bool syncendnow = false;
		bool vidupscaling = false;

        std::unordered_map<std::string, std::string> binrenamemap;
		std::string backupname;
        bool openfilesbin = false;
 		bool importbins = false;
		int binscount;
		bool movingstruct = false;
		std::vector<BinElement*> prevelems;
		int mouseshelfnum = -1;
		int oldmouseshelfnum = -1;
		bool selboxing = false;
		int selboxx;
		int selboxy;
		std::vector<BinElement*> binelstochange;
		Boxx *hapmodebox;
		BinElement *renamingelem = nullptr;
        std::string exportbinelpath;
        // incoming shared bin messages (filled by the network threads, handled in order on the main thread)
        struct NetMsg {
            int kind = 0;  // 0 = BIN_SENT, 1 = TEX_SENT, 2 = FILE_SENT
            std::string payload;  // frame payload, starts with the owner seatname
            std::string sockname;  // seatname of the connection it came in on (server only)
        };
        std::deque<NetMsg> netq;
        std::mutex netmutex;  // protects netq
        std::unordered_map<std::string, std::string> sharedbinnamesmap;
        std::unordered_map<std::string, std::string> idtonamemap;
        std::unordered_set<std::string> ignoredshareids;  // ids of shared bins the user deleted: incoming updates are ignored

        void handle(bool draw);
		int read_binslist();
		void save_binslist();
		void make_currbin(int pos);
		bool insert_shelf_in_block(Shelf *shelf, int block);	// put a shelf in a shelf block (0..8) of the current bin (OSC)
		bool load_block_in_shelf(Shelf *shelf, int block, Bin *bin = nullptr);	// put a shelf block (0..8) of a bin (default the current bin) in a shelf (OSC, timecode)
		Bin *new_bin(std::string name, bool shared = false);
		void open_bin(std::string path, Bin *bin, bool newbin = false);
		void save_bin(std::string path);
		void import_bins();
		void open_files_bin();
		void open_handlefile(std::string path, GLuint tex = -1);
		std::tuple<std::string, std::string> hap_binel(BinElement *binel, BinElement* bdm, int upscalemodel = -1, bool bulkbin = false);
		void hap_deck(BinElement * bd);
		void hap_mix(BinElement * bm);
		void hap_encode(std::string srcpath, BinElement* binel, BinElement* bdm, int upscalemodel = -1, bool bulkbin = false);
        void undo_redo(char offset);
        void clear_undo();
        void save_binjpegs();
		void send_shared_bins(Bin *bin = nullptr);
		void queue_net_message(NetMsg &&msg);
		void receive_shared();
		void process_net_message(NetMsg &msg);
		Bin *find_shared_bin(const std::string &idstr);
        void solve_nameclashes();
        bool isAnyUpscaling();  // Check if any bin element is currently upscaling
        BinsMain();

	private:
		void do_save_bin(std::string path);
};
		
class Bin {
	public:
        std::string name = "";
        std::string oldname = "";
		std::string path = "";
		std::string owner = "";  // Seatname of the client that owns/created this bin
		std::chrono::steady_clock::time_point pending_stamp;  // last time a message of an incoming update arrived
		std::vector<BinElement*> elements;
        std::unordered_set<int> open_positions;
        bool blackdone = false;  // every empty element of this bin has its black tex storage (see BinElement::blackinit)
		std::atomic<int> encthreads{0};
		int pos;
		bool shared = false;
        std::string idstr;
        bool saved = false;
        std::vector<std::string> sendtonames;
        std::vector<std::string> prevtexes;
        std::vector<std::string> prevfiles;
        std::vector<std::string> prevnames;  // Track previous element names to detect name changes
        std::vector<std::string> prevpaths;  // previous element path fields (type marker for layer/deck/mix)
        int pending_textures = 0;  // Number of TEX_SENT messages expected before bin is complete
        int pending_files = 0;  // Number of FILE_SENT messages expected before bin is complete
		Bin(int pos);
		~Bin();
		
		Boxx *box;
};

class BinElement {
	public:
		Bin *bin;
        int pos = -1;
		ELEM_TYPE type = ELEM_FILE;
		ELEM_TYPE oldtype = ELEM_FILE;
		std::string name = "";
        std::string oldname = "";
        std::string oldnamefordisplay = "";
        std::string displayname = "";
		std::string path = "";
        std::string oldpath = "";
        std::string relpath = "";
        std::string absjpath = "";
        std::string reljpath = "";
		std::string jpegpath = "";
		std::string oldjpegpath = "";
		std::string replacejpegpath = "";
		std::string copypath = "";
        std::string autosavecheckedpath = "";  // path/dir for which the autosave copy step was last done,
        std::string autosavecheckeddir = "";   // lets save_binjpegs() skip unchanged elements
        bool autosavejpegsaved = false;
        bool blackinit = false;  // black storage of an empty element's tex is made lazily by save_binjpegs()
        long long filesize = 0;
		GLuint tex;
		GLuint oldtex;
		bool full = false;
		bool oldfull = false;
		bool select = false;
		bool oldselect = false;
		bool boxselect = false;
        bool temp = false;
		bool encwaiting = false;
		bool encoding = false;
		std::atomic<int> encthreads{0};
		float encodeprogress = 0.0f;
        std::string encodingend;
		int allhaps = 0;
		Layer *otflay = nullptr;
		VideoUpscaler *upscaler = nullptr;
		RealESRGANUpscaler *esrganUpscaler = nullptr;
		bool vidupscaling = false;
		std::string vidupscalingpath = "";
		std::string vidupscalinglayerorigvid = "";  // original video path extracted from .layer file
		int launchtype = 0;
		int oldlaunchtype = 0;
		Boxx *sbox = nullptr;
		Boxx *pbox = nullptr;
		Boxx *cbox = nullptr;

		// Upscaling state (async worker thread)
		std::atomic<bool> upscaling{false};
		std::atomic<bool> upscaleComplete{false};
		std::atomic<bool> upscaleSuccess{false};
		std::string upscaledPath;
		std::unique_ptr<std::thread> upscaleThread;

		void erase(bool deletetex = true);
        void upscale_image(int model);
        void upscale_image_async(int model);
        void check_upscale_complete();
        BinElement();
		~BinElement();
};