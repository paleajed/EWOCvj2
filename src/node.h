#include <vector>
#include "FFGLHost.h"

class Boxx;
class Layer;
class Effect;
class Param;

typedef enum
{
	VIDEO = 0,
	MIX = 1,
	EFFECT = 2,
	BLEND = 3,
	MIDI = 4,
} NODE_TYPE;

typedef enum
{
	C_NONE = 0,
	C_OUT = 1,
	C_IN = 2,
	C_IN2 = 3,
} CONN_TYPE;

typedef enum
{
	MIXING = 1,
    ALPHAOVER = 2,
	MULTIPLY = 3,
	SCREEN = 4,
	OVERLAY = 5,
	HARD_LIGHT = 6,
	SOFT_LIGHT = 7,
	DIVIDE = 8,
	ADD = 9,
	SUBTRACT = 10,
	DIFF = 11,
	DODGE = 12,
	COLOR_BURN = 13,
	LINEAR_BURN = 14,
	VIVID_LIGHT = 15,
	LINEAR_LIGHT = 16,
	DARKEN_ONLY = 17,
	LIGHTEN_ONLY = 18,
    COLOURKEY = 19,
    CHROMAKEY = 20,
    LUMAKEY = 21,
	DISPLACEMENT = 22,
	MASK = 23,
	CROSSFADING = 24,
	WIPE = 25,
    FFGL_MIXER = 1000,
    ISF_MIXER = 2000,

} BLEND_TYPE;

// The layer's Factor slider (BlendNode::mixfac) for the native mixmodes (shader.fs applies it):
// - MIX: the mix of the two layers (0.5 = half/half)
// - "fade" modes: 0 = the left (lower) layer only, 0.5 = the full mixmode result, 1 = the right (upper) layer only
// - "amount" modes: 0 = the left layer unaffected, 1 = the full mixmode result
// - WIPE: the wipe position
inline bool blendtype_fades(int bt) {
    return bt == ALPHAOVER || bt == MULTIPLY || bt == SCREEN || bt == ADD || bt == DIFF ||
           bt == DARKEN_ONLY || bt == LIGHTEN_ONLY;
}
inline bool blendtype_amount(int bt) {
    return bt >= ALPHAOVER && bt <= DISPLACEMENT && !blendtype_fades(bt);
}
inline float blendtype_mixfac_default(int bt) {
    return blendtype_amount(bt) ? 1.0f : 0.5f;
}

class NodePage;

class Node {
	public:
		NODE_TYPE type;
		int pos;
		NodePage *page = nullptr;
		Node *in = nullptr;
		std::vector<Node*> out;
		Boxx *box;
		Boxx *monbox;
		Node *align = nullptr;
		int alignpos;
		int aligned = 0;
		bool calc = false;
		bool walked = false;
		int monitor = -1;
		CONN_TYPE dragging = C_NONE;
		bool nocutting = false;
		void draw_connection(Node *node, CONN_TYPE ct);
		void renew_texes(float ow, float oh);
		Node();
		Node(const Node &node);
		~Node();
};

class VideoNode;
class MixNode;
class EffectNode;
class BlendNode;
class Button;

class NodePage {
	public:
		int pos;
		Node *movingnode = nullptr;
		std::vector<Node*> nodescomp;
		std::vector<Node*> nodes;
		void connect_in2(Node *node1, BlendNode *node2);
		void connect_in2(Node *node1, EffectNode *node2);
		void connect_nodes(Node *node1, Node *node2);
		void connect_nodes(Node *node1, Node *node2, BlendNode *bnode);
		VideoNode *add_videonode(int comp);
		MixNode *add_mixnode(int screen, bool comp);
		EffectNode *add_effectnode(Effect *effect, VideoNode *node, int pos, bool comp);
		BlendNode *add_blendnode(BLEND_TYPE btype, bool comp);
		void delete_node(Node *node);
		void handle_nodes();
};

class NodesMain {
    public:
		int numpages = 0;
		NodePage *currpage;
        std::vector<NodePage*> pages;
		std::vector<MixNode*> mixnodes[2];
		bool linked = true;
        Node *floatingnode = nullptr;
        void add_nodepages(int num);
};

class VideoNode: public Node {
	public:
		Layer *layer = nullptr;
		Boxx *vidbox;
		void upeffboxes();
        VideoNode();
        ~VideoNode();
};

class MixNode: public Node {
	public:
		bool fullscreen = false;
		int screen = 0;
		GLuint mixfbo = -1;
		GLuint mixtex = -1;
		GLuint tempmixfbo = -1;
		GLuint tempmixtex = -1;
		bool newmixfbo = false;
        std::shared_ptr<NDIOutput> ndioutput = nullptr;
        NDITexture ndiouttex;
		int aistylnr = -1;
		Effect* aieffect = nullptr;
		MixNode() {}
		MixNode(const MixNode &node);
		~MixNode();
};

class EffectNode: public Node {
	public:
		Effect *effect = nullptr;
		Node *in2 = nullptr;
		EffectNode();
};

class BlendNode: public Node {
	public:
		BLEND_TYPE blendtype = MIXING;
		Param *mixfac = nullptr;
        Layer *layer = nullptr;
		int wipetype = -1;
		int wipedir = 0;
		Param *wipex = nullptr;
		Param *wipey = nullptr;
		Node *in2 = nullptr;
		GLuint intex = -1;
		GLuint in2tex = -1;
		GLuint fbo = -1;
        GLuint fbotex = -1;
        GLuint tempfbo = -1;
        GLuint tempfbotex = -1;
		bool lastblend = false;
		float chred = 0.0f;
		float chgreen = 0.0f;
		float chblue = 0.0f;
        int ffglmixernr = -1;
        FFGLInstanceHandle instance;
        FFInstanceID ffglinstancenr;
        int isfmixernr = -1;
        int isfpluginnr = -1;
        int isfinstancenr = -1;
        int numrows = 0;
        std::vector<Param*> ffglparams;
        std::vector<Param*> isfparams;
        Boxx* mixerbox = nullptr;
        void set_ffglmixer(int mixernr);
        void set_isfmixer(int mixernr);
        void set_native_blendtype(BLEND_TYPE bt);
        void mixfac_switched_from(int oldbt);  // oldbt: previous native blendtype, -1 when it was a plugin mixer
		BlendNode();
		~BlendNode();
};

class MidiNode: public Node {
	public:
		Param *param;
		Button *button;
		MidiNode();
};