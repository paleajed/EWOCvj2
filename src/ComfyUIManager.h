/**
 * ComfyUIManager.h
 *
 * Backend integration for ComfyUI video generation
 * Supports FLUX.2 Klein and LTX-2.5 backends
 *
 * Communication:
 * - WebSocket for real-time progress updates
 * - HTTP REST for workflow submission and output retrieval
 * - External JSON workflow files for user customization
 *
 * License: GPL3
 */

#ifndef COMFYUI_MANAGER_H
#define COMFYUI_MANAGER_H

#include <string>
#include <vector>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>
#include <functional>
#include <unordered_map>
#include "nlohmann/json.hpp"

// ============================================================================
// Enums
// ============================================================================

/**
 * Generation backend selection
 */
enum class GenerationBackend {
    FLUX_KLEIN = 0,        // FLUX.2 Klein 4B Distilled (fast image + style ref generation)
    LTX_BF16 = 1,          // LTX 2 High Quality - LTX-2.5 22B dev, BF16 (~44GB VRAM)
    LTX_NVFP4 = 2,         // LTX 2 Fast Blackwell - LTX-2.5 22B distilled, NVFP4 (needs RTX 50xx/B100/B200)
    LTX_GGUF = 3,          // LTX 2 Consumer - LTX-2.5 22B distilled, GGUF Q4_K_M (~14GB)
    BACKEND_COUNT = 4
};

/**
 * All video generation presets
 */
enum class PresetType {
    // Video presets (legacy - unreachable now that Hunyuan has been removed; kept
    // unrenumbered since every later PresetType value and presetRegistry[] index is a
    // hardcoded positional literal throughout ComfyUIManager.cpp)
    TEXT_TO_VIDEO = 0,          // Prompt -> video
    IMAGE_TO_MOTION = 1,        // Still image -> animated video
    STYLE_TRANSFER_LOOP = 2,    // Apply artistic style via IPAdapter
    MORPHING_SEQUENCES = 3,     // Smooth transitions between concepts
    VIDEO_CONTINUATION = 4,     // Continue video from last frame
    CONTROLLABLE_CHARACTER = 5, // Consistent character across clips
    TEXTURE_EVOLUTION = 6,      // Organic material transformations
    BATCH_VARIATION_GENERATOR_T2V = 7,  // Generate multiple T2V variations
    BATCH_VARIATION_GENERATOR_I2V = 8,  // Generate multiple I2V variations
    CONTROLNET_DIRECTOR = 9,            // Guide with sketch/depth/pose
    FRAME_INTERPOLATION = 10,           // Increase FPS using RIFE
    REMIX_EXISTING_CLIP = 11,           // Variation on previous generation

    // Style presets (legacy - unreachable now that Hunyuan has been removed)
    STYLE_TO_VIDEO = 12,        // Use image as style reference via VLM (IP2V)

    // Image presets (Flux)
    TEXT_TO_IMAGE = 13,         // Prompt -> image (Flux)
    // 14 (IMAGE_TO_IMAGE, "Identity+Scene") retired - CONTENT_SCENE ("Content+Scene") does
    // the same subject+scene composition without the MediaPipe masking dependency, and does it
    // better even for human subjects. Value left unused/reserved rather than renumbered, since
    // every later PresetType value and presetRegistry[] index is a hardcoded positional literal
    // throughout ComfyUIManager.cpp - shifting them all down a slot was judged riskier than one
    // permanently-skipped number.

    // Video presets (LTX-2.5)
    LTX_TEXT_TO_VIDEO = 15,     // Prompt -> video (LTX)
    LTX_IMAGE_TO_VIDEO = 16,    // Still image -> video (LTX)
    LTX_FLF2V = 17,             // First + last frame images -> video (LTX)

    // Image presets (Flux), continued
    EDIT_IMAGE = 18,            // Instruction-following image edit (Flux.2 Klein) - full
                                 // denoise from an empty latent conditioned on the input image
                                 // via ReferenceLatent - see workflows/flux2klein/edit_image.json

    // Video presets (LTX-2.5), LoRA-baked - each a fully static workflow JSON per backend
    // (workflows/ltx_{bf16,nvfp4,gguf}/*.json) rather than a runtime-spliced LoRA slot - see
    // that JSON's own node graph for what each one wires. Order matches the order these were
    // promoted from the old 4-slot LoRA system to standalone presets.
    LTX_FIRST_FRAME_EDIT = 19,     // "First Frame All Frames" - propagate an edited first frame
                                    // across the whole clip (workflows/ltx_*/first_frame_all_frames.json)
    LTX_CHARACTER_RETENTION = 20,  // "Character Retention" - identity-overlap conditioning from
                                    // a reference face image (workflows/ltx_*/character_retention.json)
    LTX_CUTOUT_GUIDES = 21,        // "Cutout Guides" - IC-LoRA guide from a frame-aligned
                                    // reference/control video (workflows/ltx_*/cutout_guides.json)

    // "Content+Scene" (Flux Klein) - ReferenceLatentPlus subject+scene composition, unmasked
    // (no MediaPipe dependency) and full-schedule on both references - see
    // workflows/flux2klein/content_scene.json. Outperformed and replaced the earlier
    // MediaPipe-masked "Identity+Scene" variant (formerly PresetType 14) outright, including on
    // human subjects, so that one was retired rather than kept alongside this.
    CONTENT_SCENE = 22,

    // "Camera Warp" - reproject a video from a new camera angle via MoGe depth + CrossViewWarp
    // (workflows/ltx_*/camera_warp.json). Camera pose comes from the CameraPathEditor ("Edit
    // Camera" button on the main input box), stored in the legacy per-slot fields' slot 1
    // (loraCameraAzimuth1 etc., VideoGenRoom/GenerationParams) - this preset always uses slot 1,
    // never the hidden 4-slot LoRA UI those fields were originally built for.
    CAMERA_WARP = 23,

    // "Multiple subject reference" - Licon MSR IC-LoRA (workflows/ltx_*/multiple_subject_reference.json).
    // REF 1-4 (optional subjects, compacted in box order into LiconMSR's "1".."4") plus a required
    // BACKGROUND (box 5) - the boxes share the Klein style boxes/paths. See
    // ComfyUIManager::pruneEmptyMsrRefs(). Value 24 (not renumbered to sit after 20) because every
    // presetRegistry[] index is positional - VideoGenRoom::getFilteredPresets() lists it right
    // after Character Retention instead.
    LTX_MULTIPLE_SUBJECT_REFERENCE = 24,

    PRESET_COUNT = 25
};

/**
 * ControlNet conditioning types
 */
enum class ControlNetType {
    NONE = 0,
    DEPTH = 1,      // Depth maps
    CANNY = 2,      // Edge detection
    POSE = 3,       // OpenPose
    SKETCH = 4,     // Sketch/lineart
    NORMAL = 5      // Normal maps
};

/**
 * Motion types for Image-to-Motion preset
 */
enum class MotionType {
    ZOOM_IN = 0,
    ZOOM_OUT = 1,
    PAN_LEFT = 2,
    PAN_RIGHT = 3,
    ROTATE_CW = 4,
    ROTATE_CCW = 5,
    DRIFT = 6,
    PULSE = 7
};

/**
 * Style presets for Text-to-Video
 */
enum class StylePreset {
    ABSTRACT = 0,
    GEOMETRIC = 1,
    ORGANIC = 2,
    CINEMATIC = 3,
    RETRO = 4,
    CYBERPUNK = 5
};

// ============================================================================
// Structs
// ============================================================================

/**
 * Preset metadata and compatibility information
 */
struct PresetInfo {
    PresetType type;
    std::string name;
    std::string description;

    // Backend compatibility
    bool supportedBySD = true;
    bool supportedByHunyuan = true;     // legacy - Hunyuan backend removed, always unreachable now
    bool supportedByFlux = false;       // Flux.2 Klein support
    bool hunyuanPartialSupport = false; // legacy - Hunyuan backend removed, always unreachable now
    bool requiresHunyuanFull = false;   // legacy - Hunyuan backend removed, always unreachable now
    std::string hunyuanLimitations;     // legacy - Hunyuan backend removed, always unreachable now

    // Required inputs
    bool requiresPrompt = true;
    bool requiresImage = false;
    bool requiresVideo = false;
    bool requiresStyle = false;
    bool requiresControlNet = false;
    std::vector<ControlNetType> supportedControlNets;

    // Default parameters (SDXL native resolution)
    int defaultFrames = 16;
    int defaultWidth = 1024;
    int defaultHeight = 1024;
    float defaultFPS = 8.0f;

    // Workflow file name (without extension, relative to backend folder)
    std::string workflowFile;

    // LTX-2.5 support (all three quantizations share the same preset surface).
    // Appended at the end, not alongside supportedByFlux, so the many positional
    // aggregate-initializers for existing presets in initPresetRegistry() don't shift.
    bool supportedByLtx = false;

    // FLF2V (First & Last Frame to Video): needs a second image beyond requiresImage's
    // first-frame slot. Appended after supportedByLtx for the same reason - keeps every
    // existing positional aggregate-initializer in initPresetRegistry() untouched.
    bool requiresLastFrameImage = false;

    // The single shared Content box (see VideoGenRoom's contentBox) - true only for
    // LTX_FIRST_FRAME_EDIT, whose edited-first-frame image is separate from the main input
    // (a video). Appended at the end for the same positional-initializer reason as above.
    bool requiresContentImage = false;

    // The main input box's own Strength slider - true for LTX_CHARACTER_RETENTION (feeds
    // phase_scale) and CONTENT_SCENE (feeds ReferenceLatentPlus image1_strength); every other
    // preset that takes a main-box reference hardcodes its strength directly in its JSON instead.
    bool requiresInputStrengthSlider = false;

    // Same shared Content box as requiresContentImage, but optional rather than a hard
    // requirement - true only for CONTENT_SCENE, where it doubles as a "Scene" reference
    // (ReferenceLatentPlus image_2). Kept as a separate flag so requiresContentImage's hard
    // validation failure ("This preset requires a Content reference image") doesn't fire when
    // the box is legitimately left empty.
    bool supportsContentImage = false;

    // Gates the 10 FLUX.2 Klein style-reference boxes (REF 1-10) - true only for presets whose
    // own workflow JSON actually wires ${STYLE_IMAGE_1-10} into the chained ReferenceLatentPlus
    // nodes (currently just TEXT_TO_IMAGE). Without this, the boxes used to show for every Klein
    // preset regardless of whether that preset's JSON ever read them (EDIT_IMAGE and
    // CONTENT_SCENE don't).
    bool supportsStyleImages = false;

    // Shows the first 5 of those same reference boxes (REF 1-5, no strength sliders) for an LTX
    // preset - true only for LTX_MULTIPLE_SUBJECT_REFERENCE. Appended last for the same
    // positional-initializer reason as the other trailing flags.
    bool supportsMsrImages = false;
};

/**
 * Configuration for ComfyUI connection and processing
 */
// First free local TCP port from 'preferred' upward (so we never talk to / fight a foreign ComfyUI,
// e.g. ComfyUI Desktop, that already listens on 8188). Defined in ComfyUIManager.cpp (winsock there).
int findFreeLocalPort(int preferred);

struct ComfyUIConfig {
    // Connection settings
    std::string host = "127.0.0.1";
    int port = 8188;
    bool useTLS = false;
    std::string apiKey = "";

    // Paths
    std::string workflowsDir = "";   // Directory with workflow JSON files
    std::string outputDir = "";       // Where to save generated videos
    std::string inputDir = "";        // Temp directory for input images

    // Processing settings
    GenerationBackend preferredBackend = GenerationBackend::FLUX_KLEIN;
    bool autoFallback = true;         // Reserved for future backend fallback
    int maxQueueSize = 5;
    int connectionTimeout = 60000;    // ms — slower hardware can be slow to respond even to normally-quick endpoints under load
    int generationTimeout = 0;        // ms (0 = no timeout, wait indefinitely)

    // GPU settings
    bool useGPU = true;
    int gpuId = 0;

    // Helper methods
    std::string getWebSocketURL() const {
        return (useTLS ? "wss://" : "ws://") + host + ":" + std::to_string(port) + "/ws";
    }

    std::string getHTTPURL() const {
        return (useTLS ? "https://" : "http://") + host + ":" + std::to_string(port);
    }
};

/**
 * Generation request parameters
 * Contains all possible parameters across all presets
 */
struct GenerationParams {
    PresetType preset = PresetType::TEXT_TO_VIDEO;
    GenerationBackend backend = GenerationBackend::FLUX_KLEIN;

    // Core generation parameters
    std::string prompt = "";
    std::string negativePrompt = "blurry, low quality, distorted";
    int seed = -1;                    // -1 = random
    int steps = 20;
    float cfgScale = 7.0f;

    // Video parameters (SDXL native resolution)
    int frames = 16;
    int width = 1024;
    int height = 1024;
    float fps = 8.0f;
    bool seamlessLoop = false;        // Seamless looping (TEXT_TO_VIDEO only)

    // Context parameters for long video generation
    int contextLength = 16;           // Frames processed together (8-32)
    int contextOverlap = 6;           // Overlap between windows (1-16)

    // Input media paths
    std::string inputImagePath = "";
    std::string inputVideoPath = "";
    std::string styleImagePath = "";  // Legacy style ref
    std::string lastFrameImagePath = ""; // LTX-2.5 FLF2V: end anchor image (inputImagePath is the start anchor)

    // Single shared Content box (LTX_FIRST_FRAME_EDIT's edited first frame; inputImagePath is
    // the main box, which holds the reference video for this preset) - see PresetInfo's
    // requiresContentImage.
    std::string contentImagePath = "";
    float contentStrength = 1.0f;
    // Main input box's own Strength slider - only LTX_CHARACTER_RETENTION exposes this (feeds
    // its LTXIdentityOverlapConditioning's phase_scale); stays at the 1.0 default everywhere
    // else, where the equivalent strength is instead hardcoded directly in the workflow JSON.
    float inputStrength = 1.0f;

    // LTX_MULTIPLE_SUBJECT_REFERENCE: description of each reference image, in REF 1-4 /
    // BACKGROUND box order (index 4 = background). Becomes the "Figure N: ..." block that goes to
    // Prompt Relay's global_prompt - see ComfyUIManager::pruneEmptyMsrRefs().
    std::string msrDescriptions[5];

    // FLUX.2 Klein style reference images (up to 10, empty = unused). Wired into three
    // chained ReferenceLatentPlus nodes (52: 1-4, 53: 5-8, 54: 9-10 - see
    // ComfyUIManager::pruneEmptyKleinStyleRefs()) since the node itself caps at 4 image
    // inputs; 10 is FLUX.2's own documented multi-reference limit, not an arbitrary choice.
    std::string styleImage1Path = "";
    std::string styleImage2Path = "";
    std::string styleImage3Path = "";
    std::string styleImage4Path = "";
    std::string styleImage5Path = "";
    std::string styleImage6Path = "";
    std::string styleImage7Path = "";
    std::string styleImage8Path = "";
    std::string styleImage9Path = "";
    std::string styleImage10Path = "";

    // FLUX.2 Klein ReferenceLatent+ per-slot settings
    float styleImage1Strength = 0.85f;
    float styleImage2Strength = 0.85f;
    float styleImage3Strength = 0.85f;
    float styleImage4Strength = 0.85f;
    float styleImage5Strength = 0.85f;
    float styleImage6Strength = 0.85f;
    float styleImage7Strength = 0.85f;
    float styleImage8Strength = 0.85f;
    float styleImage9Strength = 0.85f;
    float styleImage10Strength = 0.85f;

    // ControlNet settings
    std::string controlNetImagePath = "";
    ControlNetType controlNetType = ControlNetType::NONE;
    float controlNetStrength = 1.0f;

    // Style transfer
    float styleStrength = 0.8f;
    bool preserveColors = false;

    // Remix clip
    float remixStrength = 0.5f;       // Denoise amount (0.0-1.0, lower = more original)

    // LTX-2.5 FLF2V guide anchor strength (LTXVAddGuide's "strength" - how rigidly each anchor
    // image constrains its frame vs. how much creative freedom the model has), independent per
    // end since the ideal amount of adherence can differ between the first and last frame
    float flf2vFirstFrameStrength = 0.7f;
    float flf2vLastFrameStrength = 0.7f;

    // LTX Multiple subject reference: strength of the Licon MSR IC-LoRA (LTXICLoRALoaderModelOnly's
    // "strength_model"). Higher locks identity harder but costs saturation/definition/lighting control.
    float msrLoraStrength = 1.2f;

    // Image-to-Motion specific
    MotionType motionType = MotionType::ZOOM_IN;
    float motionStrength = 0.5f;
    float denoiseStrength = 1.0f;     // legacy - Hunyuan denoise (inverted in workflow), unused now
    float fluxDenoiseStrength = 0.75f; // Flux denoise (direct, not inverted)

    // Text-to-Video specific
    StylePreset stylePreset = StylePreset::ABSTRACT;
    float motionIntensity = 0.5f;

    // Kaleidoscope specific
    int symmetryFold = 6;             // 2, 4, 6, or 8-fold symmetry
    float rotationSpeed = 0.5f;

    // Morphing sequences
    std::string morphStartPrompt = "";
    std::string morphEndPrompt = "";
    int morphMidpoint = 50;           // Percentage of frames where transition completes

    // Glitch/Databend specific
    float glitchIntensity = 0.5f;
    bool temporalCoherence = true;

    // Multi-layer composite
    std::vector<std::string> layerPrompts;
    std::vector<float> layerOpacities;

    // Character consistency (future implementation)
    std::vector<std::string> referenceImagePaths;
    float identityStrength = 0.8f;

    // Texture evolution
    std::string startTexture = "";    // e.g., "liquid", "crystal"
    std::string endTexture = "";

    // Beat sync
    float bpm = 120.0f;
    bool syncToAudio = false;
    std::string audioPath = "";
    int barLength = 4;                // Pattern changes every N bars

    // Batch generation
    int batchSize = 1;
    int variationSeed = -1;

    // LoRA settings (LTX-2.5, any preset) - up to 4 simultaneous LoRAs, chained in order;
    // empty path = unused slot
    std::string loraPath1 = "";
    std::string loraPath2 = "";
    std::string loraPath3 = "";
    std::string loraPath4 = "";
    float loraStrength1 = 0.8f;
    float loraStrength2 = 0.8f;
    float loraStrength3 = 0.8f;
    float loraStrength4 = 0.8f;

    // IC-LoRA control image, per slot (LTX-2.5 I2V/FLF2V only) - a slot with both loraPathN
    // and this set is treated as an IC-LoRA: loaded via LTXICLoRALoaderModelOnly instead of a
    // plain LoraLoaderModelOnly, and gets an extra LTXAddVideoICLoRAGuideAdvanced fed by this image
    // (Lightricks' ComfyUI-LTXVideo custom nodes - see getLtxIcLoraCustomNodesComponent()).
    // Empty = plain LoRA.
    std::string loraControlImagePath1 = "";
    std::string loraControlImagePath2 = "";
    std::string loraControlImagePath3 = "";
    std::string loraControlImagePath4 = "";

    // How strongly each slot's IC-LoRA control image anchors its frame (LTXVAddGuide's own
    // "strength"), one independent slider per LoRA slot. 1.0 is a hard anchor and can dominate
    // the prompt entirely (especially on the distilled tiers, whose fixed cfg=1.0 already gives
    // the prompt less pull than a normal CFG-guided model) - default well below that so the
    // prompt still gets meaningful influence.
    float icLoraGuideStrength1 = 0.5f;
    float icLoraGuideStrength2 = 0.5f;
    float icLoraGuideStrength3 = 0.5f;
    float icLoraGuideStrength4 = 0.5f;

    // Conditioning mechanism is no longer a per-slot field here. It used to be looked up
    // automatically from the selected LoRA's filename via ComfyUIInstaller::findLoraModeOverride()
    // to drive a runtime-spliced workflow (applyLtxLora(), now removed) - the four LoRAs that
    // needed non-default wiring are now their own baked presets/workflow JSONs instead (see
    // PresetType's LTX_FIRST_FRAME_EDIT/LTX_CHARACTER_RETENTION/LTX_CUTOUT_GUIDES and
    // workflows/ltx_*/camera_warp.json). findLoraModeOverride() itself is kept (still used by the
    // hidden legacy per-slot UI, see kEnableLegacyLoraSlotsUI in videogenroom.cpp) - see
    // LoraModeOverride's doc comment in ComfyUIInstaller.h.

    // Currently unused by anything (the old Union Control mechanism that consumed this was
    // removed - no tested LoRA needed it), but kept flowing through for whichever future LoRA
    // turns out to need a second reference image alongside the control image.
    std::string loraContentImagePath1 = "";
    std::string loraContentImagePath2 = "";
    std::string loraContentImagePath3 = "";
    std::string loraContentImagePath4 = "";
    float loraContentStrength1 = 1.0f;
    float loraContentStrength2 = 1.0f;
    float loraContentStrength3 = 1.0f;
    float loraContentStrength4 = 1.0f;

    // Camera parameters for LORA_WIRING_CROSSVIEW slots (e.g. "Camera Warp" - CrossView-Warp
    // IC-LoRA). loraControlImagePathN holds the input clip for these slots (a video, not a
    // single frame). Static camera is azimuth/elevation/distance/hfov alone; a non-empty
    // loraCameraKeyframesN switches the CrossViewWarp node into keyframe/moving-camera mode and
    // these four static values are ignored. No UI writes these yet (workflows/ltx_*/camera_warp.json
    // - not registered as a preset yet - uses its own static identity-pose placeholders directly
    // instead of these fields) - kept flowing through for whichever future UI needs them.
    // loraCameraKeyframesN is a JSON string:
    // [{"f":<frame>,"az":<deg>,"el":<deg>,"dist":<float>,"vs":0,"px":0,"py":0,"pz":0}, ...]
    float loraCameraAzimuth1 = 0.0f;
    float loraCameraAzimuth2 = 0.0f;
    float loraCameraAzimuth3 = 0.0f;
    float loraCameraAzimuth4 = 0.0f;
    float loraCameraElevation1 = 0.0f;
    float loraCameraElevation2 = 0.0f;
    float loraCameraElevation3 = 0.0f;
    float loraCameraElevation4 = 0.0f;
    // 1.0 = "unchanged from the source camera" per CrossViewWarp's own semantics (multiplicative,
    // not an absolute distance) - see Camera3D.h's OrbitCamera::distance comment.
    float loraCameraDistance1 = 1.0f;
    float loraCameraDistance2 = 1.0f;
    float loraCameraDistance3 = 1.0f;
    float loraCameraDistance4 = 1.0f;
    float loraCameraHfov1 = 50.0f;
    float loraCameraHfov2 = 50.0f;
    float loraCameraHfov3 = 50.0f;
    float loraCameraHfov4 = 50.0f;
    // CrossViewWarp's pivot_x/y/z with pivot_override=true - a literal METRIC position (metres)
    // in the source camera's own frame, not a preview-scale value (crossview_warp_node.py:
    // "Metric metres straight from the model - no normalisation, so no scale to guess"). Set
    // directly by orbiting/panning in the Camera Path Editor: its point cloud is built from
    // MoGe's real metric depth (see CameraPathEditor.cpp's buildPointCloudsThreadFunc() and the
    // EwocMogeMetricExport custom node), so pivot_x/y/z here are exactly where the user
    // last positioned the orbit centre on screen - not a separately-guessed number. Defaults to
    // (0,0,1.05): straight down the optical axis at the node's own suggested starting depth for a
    // close-up subject.
    float loraCameraPivotX1 = 0.0f;
    float loraCameraPivotX2 = 0.0f;
    float loraCameraPivotX3 = 0.0f;
    float loraCameraPivotX4 = 0.0f;
    float loraCameraPivotY1 = 0.0f;
    float loraCameraPivotY2 = 0.0f;
    float loraCameraPivotY3 = 0.0f;
    float loraCameraPivotY4 = 0.0f;
    float loraCameraPivotZ1 = 1.05f;
    float loraCameraPivotZ2 = 1.05f;
    float loraCameraPivotZ3 = 1.05f;
    float loraCameraPivotZ4 = 1.05f;
    std::string loraCameraKeyframes1 = "";
    std::string loraCameraKeyframes2 = "";
    std::string loraCameraKeyframes3 = "";
    std::string loraCameraKeyframes4 = "";

    // Upscaling
    int upscaleFactor = 2;            // 2x or 4x
    bool frameInterpolation = false;
    int interpolationFactor = 2;      // 2x or 4x frames

    // Video continuation
    bool appendToSource = true;       // Append generated frames to source video
    std::string sourceVideoPath = ""; // Path to source video for continuation

    // Output settings
    std::string outputPath = "";      // If empty, auto-generate
    std::string outputFormat = "mp4";
    int outputQuality = 85;           // 0-100
};

/**
 * Real-time generation progress information
 */
struct GenerationProgress {
    enum class State {
        IDLE = 0,
        CONNECTING = 1,
        QUEUED = 2,
        LOADING_MODEL = 3,
        GENERATING = 4,
        UPSCALING = 5,
        ENCODING = 6,
        DOWNLOADING = 7,
        COMPLETE = 8,
        FAILED = 9,
        CANCELLED = 10
    };

    State state = State::IDLE;
    std::string status = "Idle";

    // Progress tracking
    int currentStep = 0;
    int totalSteps = 0;
    float percentComplete = 0.0f;

    // Frame-based progress
    int currentFrame = 0;
    int totalFrames = 0;

    // Node execution tracking
    std::string currentNode = "";
    int nodesCompleted = 0;
    int totalNodes = 0;

    // Timing
    float elapsedTime = 0.0f;           // seconds
    float estimatedTimeRemaining = 0.0f;

    // Batch info
    int currentBatchIdx = 0;   // 0-based current batch index
    int totalBatchCount = 1;   // total number of batches (1 = not a batch)

    // Queue info
    int queuePosition = 0;
    int queueSize = 0;

    // Output info
    std::string outputPath = "";
    std::string previewImagePath = "";  // Live preview during generation

    // Error info
    std::string errorMessage = "";
    int errorCode = 0;
};

// ============================================================================
// ComfyUIManager Class
// ============================================================================

/**
 * ComfyUIManager - Backend integration for ComfyUI video generation
 *
 * Usage:
 *   ComfyUIManager manager;
 *   ComfyUIConfig config;
 *   config.host = "127.0.0.1";
 *   config.workflowsDir = "C:/Users/<you>/AppData/Local/EWOCvj2/ComfyUI/workflows";
 *
 *   if (manager.initialize(config) && manager.connect()) {
 *       GenerationParams params;
 *       params.preset = PresetType::TEXT_TO_VIDEO;
 *       params.prompt = "A spinning galaxy, cosmic colors";
 *       params.frames = 24;
 *
 *       if (manager.startGeneration(params)) {
 *           while (manager.isGenerating()) {
 *               auto progress = manager.getProgress();
 *               // Update UI with progress
 *           }
 *           std::string output = manager.getLastOutputPath();
 *       }
 *   }
 */
class ComfyUIManager {
public:
    // === Lifecycle ===
    ComfyUIManager();
    ~ComfyUIManager();

    // Prevent copying
    ComfyUIManager(const ComfyUIManager&) = delete;
    ComfyUIManager& operator=(const ComfyUIManager&) = delete;

    // === Initialization ===

    /**
     * Initialize the manager with configuration
     * Loads workflow files and prepares for connection
     * @param config Configuration settings
     * @return true if initialization successful
     */
    bool initialize(const ComfyUIConfig& config = ComfyUIConfig());

    /**
     * Check if manager is initialized
     */
    bool isInitialized() const { return initialized; }

    // === Connection ===

    /**
     * Connect to ComfyUI server
     * Establishes HTTP connection and starts WebSocket thread
     * @return true if connection successful
     */
    bool connect();

    /**
     * Disconnect from ComfyUI server
     * Stops WebSocket thread and cleans up
     */
    void disconnect();

    /**
     * Check if currently connected
     */
    bool isConnected() const { return connected.load(); }

    /**
     * Test connection to ComfyUI server
     * Sends a simple HTTP request to verify server is responding
     * @return true if server responds
     */
    bool testConnection();

    // === Preset Information ===

    /**
     * Get metadata for a specific preset
     * @param preset The preset type
     * @return PresetInfo with name, description, compatibility, etc.
     */
    static const PresetInfo& getPresetInfo(PresetType preset);

    /**
     * Get all presets supported by a specific backend
     * @param backend The generation backend
     * @param includePartial Include presets with partial support
     * @return Vector of preset types
     */
    static std::vector<PresetType> getPresetsForBackend(GenerationBackend backend,
                                                         bool includePartial = true);

    /**
     * Check if a preset is supported by a specific backend
     * @param preset The preset type
     * @param backend The generation backend
     * @return true if fully or partially supported
     */
    static bool isPresetSupported(PresetType preset, GenerationBackend backend);

    /**
     * Get human-readable name for a preset
     */
    static std::string presetToString(PresetType preset);

    /**
     * Get human-readable name for a backend
     */
    static std::string backendToString(GenerationBackend backend);

    // === Generation ===

    /**
     * Start video generation (async)
     * Validates parameters, loads workflow, and submits to ComfyUI
     * @param params Generation parameters
     * @return true if generation started successfully
     */
    bool startGeneration(const GenerationParams& params);

    /**
     * Cancel ongoing generation
     * Sends interrupt signal to ComfyUI
     */
    void cancelGeneration();

    /**
     * Check if generation is in progress
     */
    bool isGenerating() const { return generating.load(); }

    // === Progress ===

    /**
     * Get current generation progress
     * Thread-safe, can be called from UI thread
     * @return Current progress state
     */
    GenerationProgress getProgress() const;

    /**
     * Set progress callback function
     * Called on WebSocket thread when progress updates
     * @param callback Function to call with progress updates
     */
    void setProgressCallback(std::function<void(const GenerationProgress&)> callback);

    // === Queue Management ===

    /**
     * Get current ComfyUI queue length
     * @return Number of items in queue
     */
    int getQueueLength();

    /**
     * Clear the ComfyUI queue
     * @return true if queue cleared successfully
     */
    bool clearQueue();

    // === Workflow Management ===

    /**
     * Load all workflow files from directory
     * @param workflowsDir Directory containing workflow JSON files
     * @return true if workflows loaded successfully
     */
    bool loadWorkflows(const std::string& workflowsDir);

    /**
     * Reload a specific workflow file
     * @param preset The preset to reload
     * @return true if workflow reloaded successfully
     */
    bool reloadWorkflow(PresetType preset);

    /**
     * Get list of available workflow files
     * @return Vector of workflow file paths
     */
    std::vector<std::string> getAvailableWorkflows();

    // === Backend Detection ===

    /**
     * Check if a backend is available in ComfyUI
     * Checks for required models and nodes
     * @param backend The backend to check
     * @return true if backend is available
     */
    bool checkBackendAvailability(GenerationBackend backend);

    /**
     * Get available models for a backend
     * @param backend The generation backend
     * @return Vector of model names
     */
    std::vector<std::string> getAvailableModels(GenerationBackend backend);

    /**
     * Get available LoRAs
     * @return Vector of LoRA file paths
     */
    std::vector<std::string> getAvailableLoRAs();

    /**
     * Get available ControlNet models
     * @return Vector of ControlNet model names
     */
    std::vector<std::string> getAvailableControlNets();

    // === Output ===

    /**
     * Get path to last generated output
     * @return Output file path, empty if no output
     */
    std::string getLastOutputPath() const;

    /**
     * Get recent output history
     * @param count Number of items to retrieve
     * @return Vector of output file paths
     */
    std::vector<std::string> getOutputHistory(int count = 10);

    // === Error Handling ===

    /**
     * Get last error message
     * @return Error string, empty if no error
     */
    std::string getLastError() const;

    /**
     * Clear last error
     */
    void clearError();

    /**
     * Free VRAM by unloading models from GPU
     * Calls ComfyUI /free endpoint to release GPU memory
     */
    void freeVRAM();

    // === Configuration ===

    /**
     * Update configuration
     * May require reconnection if connection settings changed
     * @param config New configuration
     */
    void setConfig(const ComfyUIConfig& config);

    /**
     * Get current configuration
     */
    ComfyUIConfig getConfig() const { return config; }

    /**
     * Get current batch ID (for frame output directory)
     */
    std::string getCurrentBatchId() const { return currentBatchId; }

    /**
     * Get ComfyUI output directory path
     */
    std::string getComfyOutputDir() const;

    /**
     * Get frames directory path for current batch
     * Returns the path where SaveImage stored the frames
     */
    std::string getFramesDirectory() const;

    // === Camera Warp depth preview ===
    // A one-off, whole-clip MoGe depth-extraction job for the Camera Path Editor - completely
    // independent of the main generation state machine above (no currentPromptId/currentParams/
    // generating involvement), so it can run while the user is just previewing, not generating.
    // Reuses this manager's own private HTTP helpers (uploadImage/httpPost/submitWorkflow/
    // getHistory) rather than standing up a second HTTP client - see the plan doc for why.
    struct DepthPreviewStatus {
        bool running = false;
        bool done = false;
        bool failed = false;
        std::string error;
        std::string statusText;
        float progress = 0.0f;            // 0..1
        int totalFrames = 0;
        std::string depthMetricPath;      // path to the metric-depth binary file (EwocMogeMetricExport), valid once done
    };

    // Launches the background job (non-blocking). videoPath = local input clip, frameCount =
    // the same frame count the real generation would use (params.frames) - the clip is capped
    // to that length here too, matching workflows/ltx_*/camera_warp.json's own VHS_LoadVideo
    // frame_load_cap. Returns false without
    // starting anything if a depth-preview job is already running.
    bool extractCameraWarpDepthPreview(const std::string& videoPath, int frameCount);
    DepthPreviewStatus getDepthPreviewStatus() const;
    void cancelDepthPreview();

    // === Prompt Enhance ===
    // A one-off job that runs a short workflow containing only the Qwen instruct LLM step
    // (workflows/<backend>/enhance.json) to turn a short/abstract prompt into a fuller one for
    // the current backend's generation model - same "independent of the main generation state
    // machine" pattern as the Camera Warp depth preview above, so it can run (or be clicked)
    // without touching generating/currentParams/currentBatchId. The LLM's text output is saved
    // to a plain file via the EwocSaveText custom node (custom_nodes/EWOCvj2-TextExport) and
    // read back once ComfyUI reports the job complete - no websocket/history text parsing needed.
    struct EnhanceStatus {
        bool running = false;
        bool done = false;
        bool failed = false;
        std::string error;
        std::string statusText;
        std::string enhancedPrompt;   // valid once done
    };

    // Launches the background job (non-blocking). backend picks which workflows/<folder>/
    // enhance.json to run (and therefore which LLM instruction - image-oriented for FLUX_KLEIN,
    // video-oriented for the three LTX backends). Returns false without starting anything if an
    // enhance job is already running.
    bool startEnhancePrompt(const std::string& prompt, GenerationBackend backend);
    EnhanceStatus getEnhanceStatus() const;
    void cancelEnhance();

private:
    // === Configuration ===
    ComfyUIConfig config;
    bool initialized = false;
    std::atomic<bool> connected{false};
    std::atomic<bool> generating{false};
    std::atomic<bool> shouldStop{false};

    // === Threading ===
    std::unique_ptr<std::thread> webSocketThread;
    std::unique_ptr<std::thread> generationThread;
    std::atomic<bool> wsThreadRunning{false};

    // Timestamp (steady_clock, ms since its epoch) of the last message received on the
    // generation websocket, of any type - written from the websocket listener thread on every
    // message, read from the generation thread by waitForCompletion()'s HTTP fallback poll to
    // decide whether the websocket is clearly still alive (in which case that poll skips itself
    // rather than risk blocking the loop on a slow/stuck HTTP call and missing a
    // websocket-driven completion it would otherwise have noticed within 100ms).
    std::atomic<int64_t> lastWsMessageTimeMs{0};

    // === Progress ===
    mutable std::mutex progressMutex;
    GenerationProgress progress;
    std::function<void(const GenerationProgress&)> progressCallback;

    // === Workflow Storage ===
    std::unordered_map<std::string, nlohmann::json> loadedWorkflows; // cache keyed by workflow filename stem
    std::string workflowsDir;

    // === Error Handling ===
    mutable std::mutex errorMutex;
    std::string lastError;

    // === Output History ===
    std::vector<std::string> outputHistory;
    mutable std::mutex historyMutex;

    // === Current Job ===
    std::string currentPromptId;
    std::string currentClientId;
    GenerationParams currentParams;
    std::string currentBatchId;  // Unique ID for frame output directory
    // === Camera Warp depth preview (own job, independent of the fields above) ===
    std::unique_ptr<std::thread> depthPreviewThread;
    std::atomic<bool> depthPreviewCancel{false};
    mutable std::mutex depthPreviewMutex;
    DepthPreviewStatus depthPreviewStatus;
    std::string depthPreviewBatchId;

    void depthPreviewThreadFunc(std::string videoPath, int frameCount);

    // === Prompt Enhance (own job, independent of the fields above) ===
    std::unique_ptr<std::thread> enhanceThread;
    std::atomic<bool> enhanceCancel{false};
    mutable std::mutex enhanceMutex;
    EnhanceStatus enhanceStatus;

    void enhanceThreadFunc(std::string prompt, GenerationBackend backend);

    // === Node Labels ===
    std::unordered_map<std::string, std::string> nodeLabels; // node_id -> human-readable title

    // === Private Methods ===

    // WebSocket handling
    void webSocketThreadFunc();
    void handleWebSocketMessage(const std::string& message);
    void parseStatusMessage(const nlohmann::json& msg);
    void parseProgressMessage(const nlohmann::json& msg);
    void parseExecutionMessage(const nlohmann::json& msg);
    void parseExecutedMessage(const nlohmann::json& msg);
    void parseErrorMessage(const nlohmann::json& msg);

    // HTTP API
    std::string httpPost(const std::string& endpoint, const nlohmann::json& data);
    std::string httpPost(const std::string& endpoint, const std::string& data,
                         const std::string& contentType = "application/json");
    std::string httpGet(const std::string& endpoint);
    nlohmann::json submitWorkflow(const nlohmann::json& workflow);
    bool interruptGeneration();
    bool downloadOutput(const std::string& filename, const std::string& subfolder,
                        const std::string& localPath);
    nlohmann::json getHistory(const std::string& promptId);
    nlohmann::json getQueue();
    nlohmann::json getSystemStats();

    // Workflow handling
    bool loadWorkflowFile(const std::string& path, GenerationBackend backend);
    static std::string backendFolderName(GenerationBackend backend);
    std::string getWorkflowPath(PresetType preset, GenerationBackend backend);
    nlohmann::json prepareWorkflow(PresetType preset, const GenerationParams& params);
    void substituteParameters(nlohmann::json& workflow, const GenerationParams& params);
    void substituteNode(nlohmann::json& node, const std::string& key,
                        const GenerationParams& params);

    // Generation
    void generationThreadFunc(GenerationParams params);
    bool waitForCompletion(int timeoutMs);
    bool processOutput(const nlohmann::json& historyData);

    // Image upload for input images
    bool uploadImage(const std::string& localPath, std::string& uploadedName,
                     const std::string& customName = "");

    // Utility
    void updateProgress(const GenerationProgress& newProgress);
    void setError(const std::string& error);
    std::string generateOutputPath(const GenerationParams& params);
    std::string generateClientId();
    void addToHistory(const std::string& path);

    // Backend-specific workflow modifications
    void applyPresetDefaults(GenerationParams& params);
    void pruneEmptyKleinStyleRefs(nlohmann::json& workflow, const GenerationParams& params);
    // LTX_MULTIPLE_SUBJECT_REFERENCE: wire the filled REF 1-5 boxes into the LiconMSR node
    void pruneEmptyMsrRefs(nlohmann::json& workflow, const GenerationParams& params);
    void pruneEmptyImageToImageBackground(nlohmann::json& workflow);
    void addControlNet(nlohmann::json& workflow, const GenerationParams& params);
    void addIPAdapter(nlohmann::json& workflow, const GenerationParams& params);
    void setupSeamlessLoop(nlohmann::json& workflow, bool enable);
    void setupBeatSync(nlohmann::json& workflow, const GenerationParams& params);

    // Static preset registry
    static void initPresetRegistry();
    static std::vector<PresetInfo> presetRegistry;
    static bool registryInitialized;
};

#endif // COMFYUI_MANAGER_H
