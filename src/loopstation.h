#include <iostream>
#include <chrono>
#include <ctime>
#include <set>
#include <functional>
#include <memory>

class LoopStationElement;

// user-editable bezier curve that is sampled into a loopstation row
struct CurveKnot {
	float x = 0.0f, y = 0.0f;  // x in seconds, y in Param units
	int type = 0;              // 0 CONSTANT, 1 FLUID, 2 BROKEN
	float hinx = 0.0f, hiny = 0.0f;    // handle offsets relative to the knot (hinx <= 0)
	float houtx = 0.0f, houty = 0.0f;  // (houtx >= 0)
};

class LoopCurve {
	public:
		float totalsize = 1.0f;
		float rmin = 0.0f, rmax = 1.0f;  // Param range
		float minhandle = 0.0f;          // shortest default handle of a new knot, as a fraction of totalsize (not saved)
		std::vector<CurveKnot> knots;    // sorted by x
		void init_default(float rangemin, float rangemax);
		void normalize();                // sort, pin end knots, clamp handles and values
		void set_type(int knotnr, int type);
		float eval(float t) const;
		void sample(std::vector<std::pair<long long, float>>& out) const;
		// points (time in seconds, value) for drawing from 0 to tmax: steps+1 samples, plus the exact start and end
		// of the jump between knots sharing an x
		void polyline(int steps, float tmax, std::vector<std::pair<float, float>>& pts) const;
		void set_totalsize(float ts);    // rescales knot x positions
};

// curve copied with the lpstmenu "Copy curve" entry
extern LoopCurve lpcurveclip;
extern bool lpcurveclipvalid;

class LoopStationElement;

class LoopCurveEditor {
	public:
		bool active = false;
		LoopStationElement* elem = nullptr;
		Param* target = nullptr;
		LoopCurve curve;
		int selknot = -1;
		int selhandle = 0;   // 0 none (the knot itself), 1 in-handle, 2 out-handle
		int dragging = 0;    // 0 no, 1 knot (or the selected group of knots), 2 handle, 3 box select
		std::set<int> selset;  // all selected knots (box select); selknot is the one the widgets show
		std::vector<float> dragox, dragoy;  // knot positions when a group drag started
		float dragstartx = 0.0f, dragstarty = 0.0f;  // pointer position (curve units) when it started
		float boxx0 = 0.0f, boxy0 = 0.0f;  // box select start (vertex coords)
		// moves the selected knots (end knots only in y) by dx / dy from the positions ox / oy, keeping them in order and range
		void shift_selected(const std::vector<float>& ox, const std::vector<float>& oy, float dx, float dy);
		int curtype = 0;
		Param* totalsize = nullptr;
		Param* knotx = nullptr;
		Param* knoty = nullptr;
		Button* typebut[3] = {nullptr, nullptr, nullptr};
		Button* applybut = nullptr;
		// beat synced: the line the curve is on is beatmatched (LoopStationElement::beats).  The curve length and the
		// knot positions are then in beats (one beat is one "second" of curve time, as at 60 bpm), the total length
		// slider sets the number of beats of the line, and the line follows the tempo (beat_phase_lock()).
		bool beatmode = false;
		float origbeats = 0.0f;      // beatmatching of the line when the editor was opened (put back on cancel)
		LoopStationElement* tgtelem = nullptr;  // another line that the edit moved to and set the beats of, with its own beats
		float tgtbeats = 0.0f;
		Boxx* plot = nullptr;
		Boxx* area = nullptr;
		bool prevdown = false;
		bool pressedonitem = false;
		float grabx = 0.0f, graby = 0.0f;   // handle grab offset (curve units)
		bool boxadd = false;        // the box select adds to the current selection
		bool toggledoff = false;    // the press removed a knot from the selection (shift / ctrl click)
		bool lastpickknot = false;   // the previous press picked a knot ...
		int lastpickx = -1, lastpicky = -1;  // ... at this mouse position: pressing again there picks a handle
		bool dragended = false;
		int skipframes = 0;
		float px0 = 0.0f, py0 = 0.0f, pw = 1.0f, ph = 1.0f;  // data region inside the plot box (vertex coords)
		float oldtotalsize = 1.0f;
		float oldknotx = 0.0f;
		float oldknoty = 0.0f;
		int oldsel = -2;
		Button* targetbut = nullptr;  // when editing a Button curve (target is then nullptr)
		// all Params / Buttons the curve drives (one or several, a line can steer all its recorded elements)
		std::vector<Param*> tpars;
		std::vector<Button*> tbuts;
		bool multi() const { return tpars.size() + tbuts.size() > 1; }
		void open(Param* par, Button* but = nullptr);
		void open_row(LoopStationElement* e);  // edit the curve of a whole line, or turn a recorded line into a curve line
		// FFT automation: the curve x axis is frequency (log, 20Hz - 20kHz, 0 - 1), y the sensitivity to that frequency;
		// the "total" slider becomes "Depth", the loop switch previews the FFT steering on the Param
		bool fftmode = false;
		bool fftpreview = false;
		float fftsaveval = 0.0f;     // Param value before the preview started
		void open_fft(Param* par);
		void handle();
		void apply();
		size_t lastsig = 0;
		size_t signature() const;
		Boxx* loopsw = nullptr;      // loopbut switch of the edited row
		int initialloop = 0;         // loopbut state when the editor was opened
		bool hadcurve = false;       // row already held a curve of this param when opened
		bool touched = false;        // row was (re)filled while the editor was open
		LoopCurve backup;            // curve at open time, restored on cancel
		bool hadrecording = false;   // the row held a normally recorded line (overwritten on apply, restored on cancel)
		std::vector<std::tuple<long long, Param*, Button*, float>> bu_events;
		std::unordered_set<Param*> bu_params;
		std::unordered_set<Button*> bu_buttons;
		std::set<Layer*> bu_layers;
		float bu_totaltime = 0.0f;
		float bu_speed = 1.0f;
		float bu_beats = 0.0f;
		// running state of the recorded line at open time (it keeps running while the curve is not being tested)
		int bu_loop = 0, bu_play = 0;
		std::chrono::high_resolution_clock::time_point bu_start;
		float bu_interim = 0.0f, bu_spadt = 0.0f;
		std::vector<float> bu_parvals;   // values of the Params / Buttons when the editor was opened,
		std::vector<int> bu_butvals;     // put back on cancel when they were not automated before
		// Undo of the curve edit: every finished edit step (knot / handle drag, knot insert / delete, type change,
		// slider change) is registered in the global param / button undo list (Program::register_curve_undo), so
		// it is intertwined with the other undo steps.  The list entries point to snapshots in undostates.
		struct UndoState {
			LoopCurve curve;
			float size = 1.0f;       // value of the total / depth slider
		};
		std::vector<UndoState> undostates;
		int undocur = 0;             // snapshot the editor is at (0: as when it was opened)
		uint64_t undosession = 0;    // identifies the entries of this edit in the undo list
		size_t undosig = 0;
		size_t undo_signature() const;
		void reset_undo();           // fresh undo history for a newly opened edit (also drops the entries of the previous one)
		void drop_undo();            // the edit is over: its entries leave the undo list
		void register_undo_step();   // the curve changed: register the new snapshot
		void restore_undo(int state);  // called by the undo / redo of the program
		bool testing = false;        // the curve (not the recorded line) is running on the row
		void restore_recording();    // put the recorded line (of origelem) back, running as it was
		LoopStationElement* origelem = nullptr;  // the line the edit started on (elem can be moved to another line)
		bool claimed = false;        // the original line has been emptied because the edit moved to another line
		void move_to(LoopStationElement* ne);    // select another line: the curve edit moves there (a taken line gives a free one)
		void undo_test();            // everything back to how it was when the editor was opened
		void claim_row();            // call before the curve is put on elem
		void cancel();
		// while a knot / handle is dragged the rest of the program must not see the mouse:
		// start.cpp hides it at the start of the frame and restores it before the events are polled
		bool hid = false;
		int rmx = 0, rmy = 0;
		bool rdown = false, rleft = false;
		LoopCurveEditor();
	private:
		void init_widgets();
		void set_beat_ui();   // the total length slider and the tooltips follow beatmode
		void set_row_beats(); // beat mode: the line is beatmatched to the length of the curve in beats
		void handle_impl();
		void begin(LoopStationElement* e, bool hadrec, float rmin, float rmax);  // shared start of open() / open_row()
		float tox(float t) const;
		float toy(float v) const;
		float fromx(float vx) const;
		float fromy(float vy) const;
		void set_current_type(int type);
		void draw_curve();
};
extern LoopCurveEditor* lpcurveeditor();
// Param menu helpers for the curve entries
// (a Param or a Button is passed, the other one nullptr)
// the single Param / Button a line can take a curve for: the one of its curve, or the only one a recorded line automates
extern bool lpst_curve_target(LoopStationElement* e, Param*& par, Button*& but);
extern bool lpst_has_targets(LoopStationElement* e);  // the line automates at least one Param / Button
extern void lpst_paste_curve(LoopStationElement* e);  // the copied curve drives all elements of the line
// FFT automation of Params
extern void fft_set_param(Param* par, const LoopCurve& curve, float depth);  // start (or update) FFT steering
extern void fft_forget_param(Param* par);  // stop FFT steering and free its curve
extern void fft_steer_params(const float* mags, int n);  // called by the audio thread with FFT_BINS magnitudes
extern bool button_curvable(Button* but);  // false for the loopstation line buttons and buttons the loopstation can not automate
extern bool target_has_curve(Param* par, Button* but);
extern void target_copy_curve(Param* par, Button* but);
extern void target_paste_curve(Param* par, Button* but);

class LoopStation {
	public:
		std::vector<LoopStationElement*> elements;
		std::mutex elements_mutex;  // Protects elements vector from concurrent access by audio thread
		int numelems = 256;
		std::vector<LoopStationElement*> readelems;
		std::vector<int> readelemnrs;
        std::unordered_map<int, int> readmap;
		std::unordered_set<Param*> allparams;
		std::unordered_set<Button*> allbuttons;
		std::unordered_map<Param*, Param*> parmap;
		std::unordered_map<Button*, Button*> butmap;
		std::unordered_map<Param*, LoopStationElement*> parelemmap;
		std::unordered_map<Button*, LoopStationElement*> butelemmap;
        std::unordered_set<LoopStationElement*> odelems;
		std::vector<float> colvals = {0.7f, 0.2f, 0.2f
									, 0.4f, 0.6f, 0.4f
									, 0.3f, 0.3f, 0.7f
									, 0.7f, 0.7f, 0.3f
									, 0.7f, 0.3f, 0.7f
									, 0.3f, 0.7f, 0.7f
									, 0.7f, 0.4f, 0.3f
									, 0.3f, 0.1f, 0.06f
									, 0.7f, 0.3f, 0.4f
									, 0.4f, 0.3f, 0.7f
									, 0.3f, 0.7f, 0.4f
									, 0.3f, 0.4f, 0.7f
									, 0.4f, 0.3f, 0.3f
									, 0.3f, 0.4f, 0.3f
									, 0.3f, 0.3f, 0.4f
									, 0.3f, 0.2f, 0.5f
									, 0.3f, 0.4f, 0.4f};
        Boxx *upscrbox;
        Boxx *downscrbox;
        Boxx *confupscrbox;
        Boxx *confdownscrbox;
        int scrpos = 0;
        int confscrpos = 0;
        bool foundrec = false;
		LoopStationElement* currelem;
        std::chrono::high_resolution_clock::time_point bunow;
		LoopStationElement* add_elem();
		LoopStationElement* free_element();
		void init();
		void handle();
		// Multiple line selection (shift / ctrl click on a line): one MIDI control (selmaster) steers all selected lines
		std::set<LoopStationElement*> selection;
		LoopStationElement* selbase = nullptr;  // the line the shift-click range starts from
		Param* selmaster = nullptr;             // intermediate "master" Param that a MIDI slider / knob is learned to
		// the lines the master controls: the selection at the moment the MIDI control was learned.  They stay assigned
		// when the visual selection is cancelled.
		std::set<LoopStationElement*> mastertargets;
		Button* selmasterbut = nullptr;        // idem for a MIDI button: each press toggles the lines between 0% and 100%
		void clear_selection();
		bool is_selected(LoopStationElement* e) const { return this->selection.count(e) > 0; }
		bool selclickdown = false;              // a shift / ctrl press was taken as a selection click (its release is swallowed too)
		LoopStationElement* row_at(int mx, int my);  // the visible line that position is over (anywhere on it), or nullptr
		LoopStationElement* row_at_mouse();
		void handle_selection();                // clicks that make / cancel the selection, rightclick menu
		void apply_master();                    // master Param changed: move all selected lines together
        void remove_entries(int copycomp, bool deck);
        std::function<void()> snapshot_removal(int copycomp, bool deck, bool all);
		LoopStation();
        ~LoopStation();

        // A LoopStation is expensive to make (256 rows of buttons, params and boxes: thousands of allocations),
        // and every Layer has one.  A background thread keeps a stock of ready-made ones.
        static void start_prebuilding();   // once, after the globals the constructor reads exist
        static LoopStation* acquire();     // a ready-made one if available, else a new one
        static void recycle(LoopStation *lpst);   // a Layer is gone: keep its LoopStation for reuse if it was never used, else delete it
        bool pristine();   // nothing recorded / automated / MIDI-mapped: safe to hand to another Layer after reset()
        void reset();      // only for a pristine station: puts the trivial state (toggles, scroll position) back

	private:
		static void setbut(Button *but, float r, float g, float b);
};

class LoopStationElement {
	public:
		int pos = 0;
        int comparepos = -1;
		std::unordered_set<Param*> params;
		std::unordered_set<Button*> buttons;
        std::set<Layer*> layers;
        LoopStation* lpst;
		Button *recbut;
		Button *loopbut;
		Button *playbut;
		Boxx *colbox;
        Boxx *box;
        Param *scritch;
        int scritching = 0;
        bool midiscritch = false;
        bool oscforce = false;	// OSC changed a button/scrubber of this line: handle it also when the line is scrolled out of view
		std::chrono::high_resolution_clock::time_point starttime;
        float totaltime = 0;
        float interimtime = 0;
        float speedadaptedtime = 0;
        float buinterimtime = 0;
        float buspeedadaptedtime = 0;
		Param *speed;
		std::vector<std::tuple<long long, Param*, Button*, float>> eventlist;
		LoopCurve* curve = nullptr;  // curve definition when this row was filled by the curve editor
		Param* curvepar = nullptr;
		Button* curvebut = nullptr;  // button curves: on for the top half of the curve, off for the bottom half
		// fills this row with the curve for either a Param or a Button (the other one nullptr)
		void apply_curve(Param* par, Button* but, const LoopCurve& lc);
		// the curve drives all of these: Params follow the curve scaled to their own range, Buttons are on in the top half
		void apply_curve(const std::vector<Param*>& pars, const std::vector<Button*>& buts, const LoopCurve& lc);
		Param* curve_param();  // the Param this row's curve drives (re-adopted when the Param object was replaced)
		Button* curve_button();  // idem for a Button
		bool curve_is_for(Param* par, Button* but);  // the row holds a curve driving exactly this Param / Button
		bool automates(Param* par, Button* but);
		void draw_selection_border();  // thick white border when the line is part of the multiple selection
		void clear_curve();
		int eventpos = 0;
		bool atend = false;
		bool didsomething = false;
        float beats = 0;
        float buspeed = 1.0f;
		// the line is beatmatched (beats), looping, and follows the beat position exactly instead of counting time:
		// always for an exact beat (Ableton Link), and for curve lines with any beat source
		bool beat_locked(const BeatInfo& bi) const;
		void init();
		void handle();
		void erase_elem();
        void add_param_automationentry(Param* par);
        void add_param_automationentry(Param* par, long long mc);
		void add_button_automationentry(Button* but);
		void set_values();
		// put the loopbox position at the start (first event) or the end (last event) of the line and make the
		// Params / Buttons it automates take the values of that first / last event
		void jump_to(bool end);
        void get_state_from(LoopStationElement* loop);
        LoopStationElement();
		~LoopStationElement();
		
	private:
		bool beat_phase_lock();
		void visualize();
		void mouse_handle();
};