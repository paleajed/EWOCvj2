/**
 * ComfyUIManager.cpp
 *
 * Implementation of ComfyUI video generation backend integration
 *
 * License: GPL3
 */

#include "ComfyUIManager.h"
#include "Camera3D.h"  // for the shared boostAzimuth/boostElevation/boostDistance overshoot compensation
#include "ImageLoader.h"  // for buildFirstFramePrependedVideo()'s content-image load
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <random>
#include <algorithm>
#include <filesystem>
#include <regex>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <winhttp.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winhttp.lib")
// Undefine Windows macros that conflict with our code
#undef RIGHT
#undef LEFT
#undef near
#undef far
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <curl/curl.h>
#endif

// FFmpeg includes for video frame extraction
extern "C" {
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libswscale/swscale.h"
#include "libavutil/avutil.h"
#include "libavutil/pixfmt.h"
#include "libavutil/opt.h"
#include "libavutil/imgutils.h"
}

// Include GL and program headers after Windows headers with undefs
#ifndef USE_GLES
#include "GL/glew.h"
#endif
#include "program.h"
#include "VideoUpscaler.h"

// External for user notification
extern Program* mainprogram;

namespace fs = std::filesystem;

int findFreeLocalPort(int preferred) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    for (int port = preferred; port < preferred + 50; port++) {
#ifdef _WIN32
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        if (s == INVALID_SOCKET) continue;
#else
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) continue;
#endif
        sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(static_cast<unsigned short>(port));
        // Not SO_REUSEADDR on purpose: on Windows that would let us "bind" a port someone listens on.
        bool ok = (bind(s, (sockaddr*)&addr, sizeof(addr)) == 0);
#ifdef _WIN32
        closesocket(s);
#else
        close(s);
#endif
        if (ok) return port;
    }
    return preferred;
}

// ============================================================================
// Static Members
// ============================================================================

std::vector<PresetInfo> ComfyUIManager::presetRegistry;
bool ComfyUIManager::registryInitialized = false;

// ============================================================================
// Preset Registry Initialization
// ============================================================================

void ComfyUIManager::initPresetRegistry() {
    if (registryInitialized) return;

    presetRegistry.resize(static_cast<size_t>(PresetType::PRESET_COUNT));

    // Video presets (legacy - unreachable now that Hunyuan has been removed)
    presetRegistry[0] = {
        PresetType::TEXT_TO_VIDEO,
        "Text-to-Video",
        "Generate video from text prompts",
        true, true, false, true, false,  // supportedBySD, supportedByHunyuan, supportedByFlux, hunyuanPartialSupport, requiresHunyuanFull
        "No seamless loop control - generates standard video",
        true, false, false, false, false, {},
        16, 512, 512, 8.0f,
        "text_to_video"
    };

    presetRegistry[1] = {
        PresetType::IMAGE_TO_MOTION,
        "Image-to-Motion",
        "Animate a still image with camera or object motion",
        true, true, false, false, false, "",
        true, true, false, false, false, {},
        16, 512, 512, 8.0f,
        "image_to_motion"
    };

    presetRegistry[2] = {
        PresetType::STYLE_TRANSFER_LOOP,
        "Style Transfer Loop",
        "Apply artistic style from a reference image using IPAdapter",
        true, false, false, false, false,  // Not supported yet
        "Not supported - requires IPAdapter (future implementation)",
        true, false, false, true, false, {},
        16, 512, 512, 8.0f,
        "style_transfer"
    };

    presetRegistry[3] = {
        PresetType::MORPHING_SEQUENCES,
        "Morphing Sequences",
        "Smooth transitions between different concepts",
        true, false, false, false, false,
        "Not supported - requires BatchPromptSchedule unavailable in Hunyuan",
        true, false, false, false, false, {},
        24, 512, 512, 8.0f,
        "morphing"
    };

    presetRegistry[4] = {
        PresetType::VIDEO_CONTINUATION,
        "Video Continuation",
        "Continue video from last frame with new prompt (like Veo3)",
        false, true, false, false, false,  // Hunyuan only
        "",
        true, false, true, false, false, {},  // requires prompt, requires input video
        65, 0, 0, 24.0f,  // frames only, width/height from input
        "video_continuation"
    };

    presetRegistry[5] = {
        PresetType::CONTROLLABLE_CHARACTER,
        "Controllable Face/Character",
        "Maintain consistent character across clips using reference images",
        true, false, false, false, false,  // Not supported yet
        "Not supported - requires InstantID/IPAdapter (future implementation)",
        true, true, false, false, false, {},
        16, 512, 512, 8.0f,
        "character"
    };

    presetRegistry[6] = {
        PresetType::TEXTURE_EVOLUTION,
        "Texture Evolution",
        "Organic material transformations between textures",
        true, false, false, false, false,  // Not supported yet
        "Not supported - requires BatchPromptSchedule",
        true, false, false, false, false, {},
        24, 512, 512, 8.0f,
        "texture_evolution"
    };

    presetRegistry[7] = {
        PresetType::BATCH_VARIATION_GENERATOR_T2V,
        "Batch Variation Generator T2V",
        "Generate multiple text-to-video variations with seed sweeps",
        true, true, false, false, false, "",
        true, false, false, false, false, {},
        16, 512, 512, 8.0f,
        "batch_variation_t2v"
    };

    presetRegistry[8] = {
        PresetType::BATCH_VARIATION_GENERATOR_I2V,
        "Batch Variation Generator I2V",
        "Generate multiple image-to-video variations with seed sweeps",
        true, true, false, false, false, "",
        true, true, false, false, false, {},  // requiresImage = true
        16, 512, 512, 8.0f,
        "batch_variation_i2v"
    };

    presetRegistry[9] = {
        PresetType::CONTROLNET_DIRECTOR,
        "ControlNet Director",
        "Guide generation with sketch, depth, pose, or edge maps",
        true, false, false, false, false,  // Not supported yet
        "Not supported - ControlNet integration (future implementation)",
        true, true, false, false, true,
        {ControlNetType::DEPTH, ControlNetType::CANNY, ControlNetType::POSE,
         ControlNetType::SKETCH, ControlNetType::NORMAL},
        16, 512, 512, 8.0f,
        "controlnet_director"
    };

    presetRegistry[10] = {
        PresetType::FRAME_INTERPOLATION,
        "Frame Interpolation",
        "Increase video FPS using RIFE motion interpolation",
        true, true, false, false, false, "",
        false, false, true, false, false, {},
        0, 0, 0, 0.0f,  // Resolution/FPS from input video
        "frame_interpolation"
    };

    presetRegistry[11] = {
        PresetType::REMIX_EXISTING_CLIP,
        "Remix Existing Clip",
        "Create variations on a previously generated clip",
        true, true, false, true, false,
        "Basic variations only - no full remixing capabilities",
        true, false, true, false, false, {},
        16, 512, 512, 8.0f,
        "remix_clip"
    };

    // Style presets
    presetRegistry[12] = {
        PresetType::STYLE_TO_VIDEO,
        "Style-to-Video (IP2V)",
        "Use an image as style reference via VLM to generate video (requires Hunyuan Full)",
        false, true, false, false, true,  // supportedBySD, supportedByHunyuan, supportedByFlux, hunyuanPartialSupport, requiresHunyuanFull
        "",
        true, true, false, false, false, {},  // requires prompt and input image
        65, 720, 1280, 24.0f,
        "style_to_video"
    };

    // Image presets (Flux)
    presetRegistry[13] = {
        PresetType::TEXT_TO_IMAGE,
        "Text-to-Image",
        "Generate image from text prompt (Flux Klein - 4 steps)",
        true, false, true, false, false,  // supportedBySD, supportedByHunyuan, supportedByFlux, hunyuanPartialSupport, requiresHunyuanFull
        "",
        true, false, false, false, false, {},
        1, 1024, 1024, 0.0f,  // 1 frame (single image), 1024x1024 default
        "text_to_image"
    };
    presetRegistry[13].supportsStyleImages = true;

    // presetRegistry[14] (old PresetType::IMAGE_TO_IMAGE / "Identity+Scene") deliberately left
    // default-constructed (supportedByFlux=false, never listed) - see PresetType's own comment
    // on why 14 stays reserved/unused rather than being renumbered away.

    // LTX-2.5 (all three quantizations share this preset surface via supportedByLtx,
    // trailing bool appended after workflowFile - see PresetInfo in ComfyUIManager.h)
    presetRegistry[15] = {
        PresetType::LTX_TEXT_TO_VIDEO,
        "Text-to-Video",
        "Generate video from text prompt (LTX-2.5)",
        true, false, false, false, false,  // supportedBySD, supportedByHunyuan, supportedByFlux, hunyuanPartialSupport, requiresHunyuanFull
        "",
        true, false, false, false, false, {},
        121, 1920, 1056, 24.0f,  // 1056 = nearest multiple of 32 to 1080 (LTX's latent grid step)
        "text_to_video"
    };
    presetRegistry[15].supportedByLtx = true;

    presetRegistry[16] = {
        PresetType::LTX_IMAGE_TO_VIDEO,
        "Image-to-Video",
        "Animate a still image into video (LTX-2.5)",
        true, false, false, false, false,
        "",
        true, true, false, false, false, {},  // requires prompt and input image
        121, 1920, 1056, 24.0f,  // 1056 = nearest multiple of 32 to 1080 (LTX's latent grid step)
        "image_to_video"
    };
    presetRegistry[16].supportedByLtx = true;

    presetRegistry[17] = {
        PresetType::LTX_FLF2V,
        "First & Last Frame to Video",
        "Interpolate between a first and last frame image (LTX-2.5)",
        true, false, false, false, false,
        "",
        true, true, false, false, false, {},  // requires prompt and (first-frame) input image
        121, 1920, 1056, 24.0f,  // 1056 = nearest multiple of 32 to 1080 (LTX's latent grid step)
        "flf2v"
    };
    presetRegistry[17].supportedByLtx = true;
    presetRegistry[17].requiresLastFrameImage = true;

    presetRegistry[18] = {
        PresetType::EDIT_IMAGE,
        "Edit Image",
        "Describe the change to make - full instruction-following edit, everything else stays (Flux.2 Klein)",
        true, false, true, false, false,  // supportedBySD, supportedByHunyuan, supportedByFlux, hunyuanPartialSupport, requiresHunyuanFull
        "",
        true, true, false, false, false, {},  // requires prompt and input image
        1, 1024, 1024, 0.0f,
        "edit_image"
    };

    // LTX-2.5, LoRA-baked presets - each a fully static workflow JSON per backend, promoted
    // from the old runtime-spliced 4-slot LoRA system. See PresetType's own comment.
    presetRegistry[19] = {
        PresetType::LTX_FIRST_FRAME_EDIT,
        "First Frame All Frames",
        "Propagate an edited first frame's changes across the whole clip (LTX-2.5)",
        true, false, false, false, false,
        "",
        true, false, true, false, false, {},  // requires prompt and input VIDEO (main box), plus Content
        121, 1920, 1056, 24.0f,
        "first_frame_all_frames"
    };
    presetRegistry[19].supportedByLtx = true;
    presetRegistry[19].requiresContentImage = true;

    presetRegistry[20] = {
        PresetType::LTX_CHARACTER_RETENTION,
        "Character Retention",
        "Keep a character consistent using a reference face image (LTX-2.5)",
        true, false, false, false, false,
        "",
        true, true, false, false, false, {},  // requires prompt and input image
        121, 1920, 1056, 24.0f,
        "character_retention"
    };
    presetRegistry[20].supportedByLtx = true;
    presetRegistry[20].requiresInputStrengthSlider = true;

    presetRegistry[21] = {
        PresetType::LTX_CUTOUT_GUIDES,
        "Cutout Guides",
        "Guide generation from a frame-aligned cutout/control video (LTX-2.5)",
        true, false, false, false, false,
        "",
        // requires prompt and input VIDEO - the LoRA (TTM_IC-lora_ltx2.3, ss_lora_target_preset
        // "v2v", trained on 121-frame video clips per its own safetensors metadata) expects a
        // frame-aligned structural guide throughout the clip, not a single still image. A lone
        // image starves the guide of per-frame signal and reads as the output barely moving.
        true, false, true, false, false, {},
        121, 1920, 1056, 24.0f,
        "cutout_guides"
    };
    presetRegistry[21].supportedByLtx = true;

    presetRegistry[22] = {
        PresetType::CONTENT_SCENE,
        "Content+Scene",
        "Keep visual content consistent while placing it in a new Scene reference - unmasked, works for non-human subjects (Flux Klein, ReferenceLatentPlus)",
        true, false, true, false, false,  // supportedBySD, supportedByHunyuan, supportedByFlux, hunyuanPartialSupport, requiresHunyuanFull
        "",
        true, true, false, false, false, {},  // requires prompt and input image
        1, 1024, 1024, 0.0f,
        "content_scene"
    };
    presetRegistry[22].supportsContentImage = true;  // reuses the shared Content box as "Scene"
    presetRegistry[22].requiresInputStrengthSlider = true;  // main input box's own "Reference strength" -> image1_strength

    presetRegistry[23] = {
        PresetType::CAMERA_WARP,
        "Camera Warp",
        "Reproject a video from a new camera angle using estimated depth (LTX-2.5)",
        true, false, false, false, false,
        "",
        // requires prompt and input VIDEO - CrossViewWarp needs a frame-aligned MoGe depth
        // estimate of the actual source clip, not a single still image.
        true, false, true, false, false, {},
        121, 1920, 1056, 24.0f,
        "camera_warp"
    };
    presetRegistry[23].supportedByLtx = true;

    presetRegistry[24] = {
        PresetType::LTX_MULTIPLE_SUBJECT_REFERENCE,
        "Multiple Subject Reference",
        "Keep up to 4 subjects (REF 1-4) consistent, optionally placed in a BACKGROUND image - blank white if left empty (LTX-2.5, Licon MSR)",
        true, false, false, false, false,
        "",
        true, false, false, false, false, {},  // requires prompt; images come from the REF 1-5 boxes, not the main input
        121, 1920, 1056, 24.0f,
        "multiple_subject_reference"
    };
    presetRegistry[24].supportedByLtx = true;
    presetRegistry[24].supportsMsrImages = true;

    registryInitialized = true;
}

// ============================================================================
// Constructor / Destructor
// ============================================================================

ComfyUIManager::ComfyUIManager() {
    initPresetRegistry();
    currentClientId = generateClientId();

#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
}

ComfyUIManager::~ComfyUIManager() {
    disconnect();

    if (generationThread && generationThread->joinable()) {
        shouldStop.store(true);
        generationThread->join();
    }

#ifdef _WIN32
    WSACleanup();
#endif
}

// ============================================================================
// Initialization
// ============================================================================

bool ComfyUIManager::initialize(const ComfyUIConfig& cfg) {
    if (initialized) {
        disconnect();
    }

    config = cfg;

    // Validate and create directories
    if (!config.workflowsDir.empty()) {
        if (!fs::exists(config.workflowsDir)) {
            setError("Workflows directory does not exist: " + config.workflowsDir);
            return false;
        }
        if (!loadWorkflows(config.workflowsDir)) {
            return false;
        }
    }

    if (!config.outputDir.empty()) {
        try {
            fs::create_directories(config.outputDir);
        } catch (const std::exception& e) {
            setError("Failed to create output directory: " + std::string(e.what()));
            return false;
        }
    }

    if (!config.inputDir.empty()) {
        try {
            fs::create_directories(config.inputDir);
        } catch (const std::exception& e) {
            setError("Failed to create input directory: " + std::string(e.what()));
            return false;
        }
    }

    initialized = true;
    clearError();
    return true;
}

// ============================================================================
// Connection Management
// ============================================================================

bool ComfyUIManager::connect() {
    if (!initialized) {
        setError("Manager not initialized");
        return false;
    }

    if (connected.load()) {
        return true;
    }

    // Test HTTP connection first
    if (!testConnection()) {
        return false;
    }

    // Start WebSocket thread
    wsThreadRunning.store(true);
    webSocketThread = std::make_unique<std::thread>(&ComfyUIManager::webSocketThreadFunc, this);

    // Wait briefly for connection
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    if (!connected.load()) {
        setError("Failed to establish WebSocket connection");
        wsThreadRunning.store(false);
        if (webSocketThread && webSocketThread->joinable()) {
            webSocketThread->join();
        }
        return false;
    }

    clearError();
    return true;
}

void ComfyUIManager::disconnect() {
    wsThreadRunning.store(false);
    connected.store(false);

    if (webSocketThread && webSocketThread->joinable()) {
        webSocketThread->join();
        webSocketThread.reset();
    }
}

bool ComfyUIManager::testConnection() {
    std::string response = httpGet("/system_stats");
    if (response.empty()) {
        setError("Failed to connect to ComfyUI at " + config.getHTTPURL());
        return false;
    }

    try {
        nlohmann::json stats = nlohmann::json::parse(response);
        // Connection successful
        return true;
    } catch (const std::exception& e) {
        setError("Invalid response from ComfyUI: " + std::string(e.what()));
        return false;
    }
}

// ============================================================================
// Preset Information (Static)
// ============================================================================

const PresetInfo& ComfyUIManager::getPresetInfo(PresetType preset) {
    initPresetRegistry();
    size_t index = static_cast<size_t>(preset);
    if (index >= presetRegistry.size()) {
        static PresetInfo empty;
        return empty;
    }
    return presetRegistry[index];
}

std::vector<PresetType> ComfyUIManager::getPresetsForBackend(GenerationBackend backend,
                                                               bool includePartial) {
    initPresetRegistry();
    std::vector<PresetType> result;
    for (const auto& info : presetRegistry) {
        bool supported = false;
        if (backend == GenerationBackend::FLUX_KLEIN) {
            supported = info.supportedByFlux;
        } else if (backend == GenerationBackend::LTX_BF16 || backend == GenerationBackend::LTX_NVFP4 ||
                   backend == GenerationBackend::LTX_GGUF) {
            supported = info.supportedByLtx;
        }
        if (supported) {
            result.push_back(info.type);
        }
    }
    return result;
}

bool ComfyUIManager::isPresetSupported(PresetType preset, GenerationBackend backend) {
    const auto& info = getPresetInfo(preset);
    if (backend == GenerationBackend::FLUX_KLEIN) {
        return info.supportedByFlux;
    } else if (backend == GenerationBackend::LTX_BF16 || backend == GenerationBackend::LTX_NVFP4 ||
               backend == GenerationBackend::LTX_GGUF) {
        return info.supportedByLtx;
    }
    return false;
}

std::string ComfyUIManager::presetToString(PresetType preset) {
    return getPresetInfo(preset).name;
}

std::string ComfyUIManager::backendToString(GenerationBackend backend) {
    switch (backend) {
        case GenerationBackend::FLUX_KLEIN:
            return "Flux 2 Klein";
        case GenerationBackend::LTX_BF16:
            return "LTX 2 High Quality";
        case GenerationBackend::LTX_NVFP4:
            return "LTX 2 Fast Blackwell";
        case GenerationBackend::LTX_GGUF:
            return "LTX 2 Consumer";
        default:
            return "Unknown";
    }
}

// ============================================================================
// Generation
// ============================================================================

bool ComfyUIManager::startGeneration(const GenerationParams& params) {
    if (!initialized || !connected.load()) {
        setError("Not connected to ComfyUI");
        return false;
    }

    if (generating.load()) {
        setError("Generation already in progress");
        return false;
    }

    // Validate preset and backend compatibility
    if (!isPresetSupported(params.preset, params.backend)) {
        const auto& info = getPresetInfo(params.preset);
        setError("Preset '" + info.name + "' not supported by " +
                backendToString(params.backend));
        return false;
    }

    // Make a copy and apply defaults
    GenerationParams workParams = params;
    applyPresetDefaults(workParams);

    // Start generation thread
    generating.store(true);
    shouldStop.store(false);

    if (generationThread && generationThread->joinable()) {
        generationThread->join();
    }

    generationThread = std::make_unique<std::thread>(
        &ComfyUIManager::generationThreadFunc, this, workParams);

    return true;
}

void ComfyUIManager::cancelGeneration() {
    if (!generating.load()) return;

    shouldStop.store(true);
    interruptGeneration();

    GenerationProgress prog;
    prog.state = GenerationProgress::State::CANCELLED;
    prog.status = "Cancelled by user";
    updateProgress(prog);
}

GenerationProgress ComfyUIManager::getProgress() const {
    std::lock_guard<std::mutex> lock(progressMutex);
    return progress;
}

void ComfyUIManager::setProgressCallback(
    std::function<void(const GenerationProgress&)> callback) {
    progressCallback = std::move(callback);
}

// ============================================================================
// Queue Management
// ============================================================================

int ComfyUIManager::getQueueLength() {
    nlohmann::json queue = getQueue();
    if (queue.is_null()) return -1;

    int count = 0;
    if (queue.contains("queue_running")) {
        count += queue["queue_running"].size();
    }
    if (queue.contains("queue_pending")) {
        count += queue["queue_pending"].size();
    }
    return count;
}

bool ComfyUIManager::clearQueue() {
    std::string response = httpPost("/queue", nlohmann::json{{"clear", true}});
    return !response.empty();
}

// ============================================================================
// Workflow Management
// ============================================================================

bool ComfyUIManager::loadWorkflows(const std::string& dir) {
    // Flux/LTX workflows are loaded on demand (see prepareWorkflow()/getWorkflowPath()) rather
    // than bulk-loaded up front, so this just records the directory.
    workflowsDir = dir;
    loadedWorkflows.clear();
    return true;
}

bool ComfyUIManager::reloadWorkflow(PresetType preset) {
    return true;
}

std::vector<std::string> ComfyUIManager::getAvailableWorkflows() {
    std::vector<std::string> result;

    for (const auto& [key, _] : loadedWorkflows) {
        result.push_back(key);
    }

    return result;
}

bool ComfyUIManager::loadWorkflowFile(const std::string& path, GenerationBackend backend) {
    try {
        std::ifstream file(path);
        if (!file.is_open()) {
            setError("Cannot open workflow file: " + path);
            return false;
        }

        nlohmann::json workflow;
        file >> workflow;

        std::string name = fs::path(path).stem().string();
        loadedWorkflows[name] = workflow;

        return true;
    } catch (const std::exception& e) {
        setError("Error loading workflow: " + std::string(e.what()));
        return false;
    }
}

// ============================================================================
// Backend Detection
// ============================================================================

bool ComfyUIManager::checkBackendAvailability(GenerationBackend backend) {
    std::vector<std::string> models = getAvailableModels(backend);
    return !models.empty();
}

std::vector<std::string> ComfyUIManager::getAvailableModels(GenerationBackend backend) {
    // Not implemented for Flux/LTX (future implementation)
    return {};
}

std::vector<std::string> ComfyUIManager::getAvailableLoRAs() {
    std::vector<std::string> result;

    std::string response = httpGet("/object_info/LoraLoader");
    if (response.empty()) return result;

    try {
        nlohmann::json info = nlohmann::json::parse(response);
        if (info.contains("LoraLoader") &&
            info["LoraLoader"].contains("input") &&
            info["LoraLoader"]["input"].contains("required") &&
            info["LoraLoader"]["input"]["required"].contains("lora_name")) {

            auto& loras = info["LoraLoader"]["input"]["required"]["lora_name"];
            if (loras.is_array() && loras.size() > 0 && loras[0].is_array()) {
                for (const auto& lora : loras[0]) {
                    result.push_back(lora.get<std::string>());
                }
            }
        }
    } catch (const std::exception& e) {
        // Ignore parsing errors
    }

    return result;
}

std::vector<std::string> ComfyUIManager::getAvailableControlNets() {
    std::vector<std::string> result;

    std::string response = httpGet("/object_info/ControlNetLoader");
    if (response.empty()) return result;

    try {
        nlohmann::json info = nlohmann::json::parse(response);
        if (info.contains("ControlNetLoader") &&
            info["ControlNetLoader"].contains("input") &&
            info["ControlNetLoader"]["input"].contains("required") &&
            info["ControlNetLoader"]["input"]["required"].contains("control_net_name")) {

            auto& nets = info["ControlNetLoader"]["input"]["required"]["control_net_name"];
            if (nets.is_array() && nets.size() > 0 && nets[0].is_array()) {
                for (const auto& net : nets[0]) {
                    result.push_back(net.get<std::string>());
                }
            }
        }
    } catch (const std::exception& e) {
        // Ignore parsing errors
    }

    return result;
}

// ============================================================================
// Output
// ============================================================================

std::string ComfyUIManager::getLastOutputPath() const {
    std::lock_guard<std::mutex> lock(historyMutex);
    if (outputHistory.empty()) return "";
    return outputHistory.back();
}

std::string ComfyUIManager::getComfyOutputDir() const {
    // ComfyUI is configured to output to config.outputDir
    // (set via --output-directory when starting ComfyUI)
    return config.outputDir;
}

std::string ComfyUIManager::getFramesDirectory() const {
    // Get the frames output directory for the current batch
    // ComfyUI SaveImage outputs to: output/<prefix>/<batchId>/frame_00001.png
    // The prefix is based on the workflow (text_to_video, image_to_video, etc.)

    if (currentBatchId.empty()) {
        return "";
    }

    // Search for a directory containing the batch ID
    std::string outputDir = getComfyOutputDir();
    if (!fs::exists(outputDir)) {
        return "";
    }

    // Look for directories containing our batch ID
    for (const auto& entry : fs::directory_iterator(outputDir)) {
        if (entry.is_directory()) {
            fs::path batchDir = entry.path() / currentBatchId;
            if (fs::exists(batchDir) && fs::is_directory(batchDir)) {
                return batchDir.string();
            }
        }
    }

    return "";
}

// ============================================================================
// Camera Warp depth preview (Camera Path Editor)
// ============================================================================
//
// A one-off, whole-clip MoGe depth-extraction job, completely independent of the
// generationThreadFunc()/waitForCompletion()/currentPromptId state machine above (it must be
// usable while nothing is generating). Reuses this class's own private HTTP helpers
// (uploadImage/submitWorkflow/getHistory) rather than standing up a second HTTP client the way
// SAMSegmentation does - this manager already owns the live connection to the right server.

bool ComfyUIManager::extractCameraWarpDepthPreview(const std::string& videoPath, int frameCount) {
    {
        std::lock_guard<std::mutex> lock(depthPreviewMutex);
        if (depthPreviewStatus.running) {
            return false;  // already in flight
        }
        depthPreviewStatus = DepthPreviewStatus();
        depthPreviewStatus.running = true;
        depthPreviewStatus.totalFrames = frameCount;
        depthPreviewStatus.statusText = "Uploading video...";
    }
    depthPreviewCancel.store(false);

    if (depthPreviewThread && depthPreviewThread->joinable()) {
        depthPreviewThread->join();
    }
    depthPreviewThread = std::make_unique<std::thread>(
        &ComfyUIManager::depthPreviewThreadFunc, this, videoPath, frameCount);
    return true;
}

ComfyUIManager::DepthPreviewStatus ComfyUIManager::getDepthPreviewStatus() const {
    std::lock_guard<std::mutex> lock(depthPreviewMutex);
    return depthPreviewStatus;
}

void ComfyUIManager::cancelDepthPreview() {
    depthPreviewCancel.store(true);
}

void ComfyUIManager::depthPreviewThreadFunc(std::string videoPath, int frameCount) {
    auto setStatus = [this](const std::string& text) {
        std::lock_guard<std::mutex> lock(depthPreviewMutex);
        depthPreviewStatus.statusText = text;
    };
    auto fail = [this](const std::string& err) {
        std::lock_guard<std::mutex> lock(depthPreviewMutex);
        depthPreviewStatus.failed = true;
        depthPreviewStatus.error = err;
        depthPreviewStatus.running = false;
    };

    std::cerr << "[CameraWarp] Depth preview: uploading '" << videoPath << "'" << std::endl;
    std::string uploadedName;
    if (!uploadImage(videoPath, uploadedName)) {
        std::string reason = getLastError();
        std::cerr << "[CameraWarp] Depth preview upload failed: " << reason << std::endl;
        fail("Failed to upload video: " + reason);
        return;
    }
    std::cerr << "[CameraWarp] Depth preview: uploaded as '" << uploadedName << "'" << std::endl;

    auto now = std::chrono::system_clock::now();
    auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    depthPreviewBatchId = std::to_string(millis);

    setStatus("Building depth-extraction job...");

    // Node-for-node identical prefix to workflows/ltx_*/camera_warp.json's own MoGe nodes (see
    // "Camera Warp Input Video"/"MoGe Model"/"MoGe Geometry" nodes above) - same frame cap, same
    // proven MoGeInference widget values.
    nlohmann::json workflow;

    nlohmann::json loadVideoNode;
    loadVideoNode["class_type"] = "VHS_LoadVideo";
    loadVideoNode["inputs"]["video"] = uploadedName;
    loadVideoNode["inputs"]["force_rate"] = 0;
    loadVideoNode["inputs"]["custom_width"] = 0;
    loadVideoNode["inputs"]["custom_height"] = 0;
    loadVideoNode["inputs"]["frame_load_cap"] = frameCount;
    loadVideoNode["inputs"]["skip_first_frames"] = 0;
    loadVideoNode["inputs"]["select_every_nth"] = 1;
    loadVideoNode["inputs"]["format"] = "AnimateDiff";
    loadVideoNode["_meta"]["title"] = "Camera Path Preview Input Video";
    workflow["1"] = loadVideoNode;

    nlohmann::json mogeModelNode;
    mogeModelNode["class_type"] = "LoadMoGeModel";
    mogeModelNode["inputs"]["model_name"] = "moge_2_vitl_normal_fp16.safetensors";
    mogeModelNode["_meta"]["title"] = "MoGe Model";
    workflow["2"] = mogeModelNode;

    nlohmann::json mogeInferNode;
    mogeInferNode["class_type"] = "MoGeInference";
    mogeInferNode["inputs"]["moge_model"] = nlohmann::json::array({"2", 0});
    mogeInferNode["inputs"]["image"] = nlohmann::json::array({"1", 0});
    mogeInferNode["inputs"]["resolution_level"] = 2;
    mogeInferNode["inputs"]["fov_x_degrees"] = 0;
    mogeInferNode["inputs"]["batch_size"] = 4;
    mogeInferNode["inputs"]["force_projection"] = true;
    mogeInferNode["inputs"]["apply_mask"] = true;
    mogeInferNode["_meta"]["title"] = "MoGe Geometry";
    workflow["3"] = mogeInferNode;

    // EwocMogeMetricExport (src/custom_nodes/EWOCvj2-MogeMetricExport - deployed into ComfyUI's
    // custom_nodes/ the same way as ComfyUI-SAM3, see start.cpp's post-install copy step) dumps
    // moge_geometry's raw METRIC depth straight to a binary file, instead of MoGeRender's "depth"
    // output which only gives a percentile-normalized visualization image with the real scale
    // thrown away. CameraPathEditor.cpp's buildPointCloudsThreadFunc() reads this file directly -
    // no PNG decode needed - so the in-app orbit preview can reconstruct the scene in the exact
    // same metric coordinate system CrossViewWarp's own pivot/distance math operates in, instead
    // of an arbitrary preview-only scale.
    std::string metricPath = config.outputDir + "/depth_preview_" + depthPreviewBatchId + "/metric.bin";
    nlohmann::json metricExportNode;
    metricExportNode["class_type"] = "EwocMogeMetricExport";
    metricExportNode["inputs"]["moge_geometry"] = nlohmann::json::array({"3", 0});
    metricExportNode["inputs"]["output_path"] = metricPath;
    metricExportNode["_meta"]["title"] = "EWOCvj2 MoGe Metric Export";
    workflow["4"] = metricExportNode;

    setStatus("Submitting depth-extraction job...");
    nlohmann::json response = submitWorkflow(workflow);
    if (response.is_null() || !response.contains("prompt_id")) {
        std::string err = "Failed to submit depth-extraction workflow";
        if (response.contains("error")) {
            auto& e = response["error"];
            err += ": " + (e.is_string() ? e.get<std::string>() : e.dump());
        }
        fail(err);
        return;
    }
    std::string promptId = response["prompt_id"].get<std::string>();

    // No websocket for this one-off job (keeping it independent/simple, matching
    // SAMSegmentation's own one-off pattern) - so progress here is coarse (queued/running/done),
    // not a live per-frame count. Polls /history every ~1.5s.
    setStatus("Extracting depth (this can take a minute)...");
    auto startTime = std::chrono::steady_clock::now();
    while (true) {
        if (depthPreviewCancel.load()) {
            std::lock_guard<std::mutex> lock(depthPreviewMutex);
            depthPreviewStatus.running = false;
            depthPreviewStatus.statusText = "Cancelled";
            return;
        }

        nlohmann::json history = getHistory(promptId);
        if (!history.is_null() && history.contains(promptId)) {
            auto& promptData = history[promptId];
            if (promptData.contains("status")) {
                auto& status = promptData["status"];
                if (status.contains("status_str") && status["status_str"].get<std::string>() == "error") {
                    fail("ComfyUI reported an error during depth extraction");
                    return;
                }
                // EwocMogeMetricExport writes straight to the absolute path we gave it
                // (metricPath, above) - both processes are local, so no ComfyUI output-folder
                // resolution/move dance is needed the way image outputs require. "completed" is
                // the same signal waitForCompletion() already uses for the main generation path;
                // the file-exists check is a defensive belt-and-suspenders (the node's own file
                // write is synchronous and finishes before it returns, well before ComfyUI marks
                // the prompt complete).
                if (status.contains("completed") && status["completed"].get<bool>()
                    && fs::exists(metricPath)) {
                    std::lock_guard<std::mutex> lock(depthPreviewMutex);
                    depthPreviewStatus.depthMetricPath = metricPath;
                    depthPreviewStatus.done = true;
                    depthPreviewStatus.running = false;
                    depthPreviewStatus.statusText = "Depth extraction complete";
                    depthPreviewStatus.progress = 1.0f;
                    return;
                }
            }
        }

        float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();
        {
            std::lock_guard<std::mutex> lock(depthPreviewMutex);
            depthPreviewStatus.statusText = "Extracting depth... (" + std::to_string((int)elapsed) + "s)";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    }
}

bool ComfyUIManager::startEnhancePrompt(const std::string& prompt, GenerationBackend backend) {
    {
        std::lock_guard<std::mutex> lock(enhanceMutex);
        if (enhanceStatus.running) {
            return false;  // already in flight
        }
        enhanceStatus = EnhanceStatus();
        enhanceStatus.running = true;
        enhanceStatus.statusText = "Enhancing prompt...";
    }
    enhanceCancel.store(false);

    if (enhanceThread && enhanceThread->joinable()) {
        enhanceThread->join();
    }
    enhanceThread = std::make_unique<std::thread>(&ComfyUIManager::enhanceThreadFunc, this, prompt, backend);
    return true;
}

ComfyUIManager::EnhanceStatus ComfyUIManager::getEnhanceStatus() const {
    std::lock_guard<std::mutex> lock(enhanceMutex);
    return enhanceStatus;
}

void ComfyUIManager::cancelEnhance() {
    enhanceCancel.store(true);
}

void ComfyUIManager::enhanceThreadFunc(std::string prompt, GenerationBackend backend) {
    auto fail = [this](const std::string& err) {
        std::lock_guard<std::mutex> lock(enhanceMutex);
        enhanceStatus.failed = true;
        enhanceStatus.error = err;
        enhanceStatus.running = false;
    };

    std::string path = workflowsDir + "/" + backendFolderName(backend) + "/enhance.json";
    nlohmann::json workflow;
    {
        std::ifstream file(path);
        if (!file.is_open()) {
            fail("Enhance workflow not found: " + path);
            return;
        }
        try {
            file >> workflow;
        } catch (const std::exception& e) {
            fail("Failed to parse enhance workflow: " + std::string(e.what()));
            return;
        }
    }

    // Unique output path for this run - EwocSaveText (custom_nodes/EWOCvj2-TextExport) writes
    // the LLM's text output here; both processes are local, so no ComfyUI output-folder
    // resolution/move dance is needed (same reasoning as the depth preview's metricPath above).
    auto now = std::chrono::system_clock::now();
    auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    std::string outputPath = config.outputDir + "/enhance/" + std::to_string(millis) + ".txt";
    fs::create_directories(fs::path(outputPath).parent_path());

    // Simple placeholder substitution - just ${PROMPT} and ${OUTPUT_PATH} - deliberately not the
    // full substituteParameters() machinery (that's built around the whole GenerationParams
    // struct and the main preset/generation pipeline; this is a small, independent one-off job).
    std::function<void(nlohmann::json&)> substitute = [&](nlohmann::json& node) {
        if (node.is_string()) {
            std::string str = node.get<std::string>();
            auto replace = [&str](const std::string& from, const std::string& to) {
                size_t pos = 0;
                while ((pos = str.find(from, pos)) != std::string::npos) {
                    str.replace(pos, from.length(), to);
                    pos += to.length();
                }
            };
            replace("${PROMPT}", prompt);
            replace("${OUTPUT_PATH}", outputPath);
            node = str;
        } else if (node.is_object()) {
            for (auto& [key, value] : node.items()) substitute(value);
        } else if (node.is_array()) {
            for (auto& element : node) substitute(element);
        }
    };
    substitute(workflow);

    {
        std::lock_guard<std::mutex> lock(enhanceMutex);
        enhanceStatus.statusText = "Submitting enhance job...";
    }
    nlohmann::json response = submitWorkflow(workflow);
    if (response.is_null() || !response.contains("prompt_id")) {
        std::string err = "Failed to submit enhance workflow";
        if (response.contains("error")) {
            auto& e = response["error"];
            err += ": " + (e.is_string() ? e.get<std::string>() : e.dump());
        }
        fail(err);
        return;
    }
    std::string promptId = response["prompt_id"].get<std::string>();

    // No websocket for this one-off job (same reasoning as the depth preview above) - polls
    // /history. The LLM call is quick, so poll faster than the depth preview's 1500ms.
    auto startTime = std::chrono::steady_clock::now();
    while (true) {
        if (enhanceCancel.load()) {
            std::lock_guard<std::mutex> lock(enhanceMutex);
            enhanceStatus.running = false;
            enhanceStatus.statusText = "Cancelled";
            return;
        }

        nlohmann::json history = getHistory(promptId);
        if (!history.is_null() && history.contains(promptId)) {
            auto& promptData = history[promptId];
            if (promptData.contains("status")) {
                auto& status = promptData["status"];
                if (status.contains("status_str") && status["status_str"].get<std::string>() == "error") {
                    fail("ComfyUI reported an error while enhancing the prompt");
                    return;
                }
                if (status.contains("completed") && status["completed"].get<bool>()) {
                    if (fs::exists(outputPath)) {
                        std::ifstream resultFile(outputPath, std::ios::binary);
                        std::string text((std::istreambuf_iterator<char>(resultFile)),
                                          std::istreambuf_iterator<char>());
                        while (!text.empty() &&
                               (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
                            text.pop_back();
                        }
                        std::lock_guard<std::mutex> lock(enhanceMutex);
                        enhanceStatus.enhancedPrompt = text;
                        enhanceStatus.done = true;
                        enhanceStatus.running = false;
                        enhanceStatus.statusText = "Prompt enhanced";
                    } else {
                        fail("Enhance job completed but produced no output");
                    }
                    return;
                }
            }
        }

        float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();
        {
            std::lock_guard<std::mutex> lock(enhanceMutex);
            enhanceStatus.statusText = "Enhancing prompt... (" + std::to_string((int)elapsed) + "s)";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
    }
}

std::vector<std::string> ComfyUIManager::getOutputHistory(int count) {
    std::lock_guard<std::mutex> lock(historyMutex);
    int start = std::max(0, static_cast<int>(outputHistory.size()) - count);
    return std::vector<std::string>(outputHistory.begin() + start, outputHistory.end());
}

void ComfyUIManager::addToHistory(const std::string& path) {
    std::lock_guard<std::mutex> lock(historyMutex);
    outputHistory.push_back(path);
    // Keep last 100 entries
    if (outputHistory.size() > 100) {
        outputHistory.erase(outputHistory.begin());
    }
}

// ============================================================================
// Error Handling
// ============================================================================

std::string ComfyUIManager::getLastError() const {
    std::lock_guard<std::mutex> lock(errorMutex);
    return lastError;
}

void ComfyUIManager::clearError() {
    std::lock_guard<std::mutex> lock(errorMutex);
    lastError.clear();
}

void ComfyUIManager::setError(const std::string& error) {
    std::lock_guard<std::mutex> lock(errorMutex);
    lastError = error;
    std::cerr << "[ComfyUIManager] Error: " << error << std::endl;
}

void ComfyUIManager::freeVRAM() {
    if (!connected.load()) return;

    std::cerr << "[ComfyUIManager] Freeing VRAM - unloading models from GPU..." << std::endl;

    // Call ComfyUI /free endpoint to unload models and free GPU memory
    nlohmann::json freeRequest;
    freeRequest["unload_models"] = true;
    freeRequest["free_memory"] = true;

    std::string response = httpPost("/free", freeRequest);
    if (response.empty()) {
        std::cerr << "[ComfyUIManager] Warning: /free endpoint returned empty response" << std::endl;
    } else {
        std::cerr << "[ComfyUIManager] VRAM freed successfully" << std::endl;
    }
}

// ============================================================================
// Configuration
// ============================================================================

void ComfyUIManager::setConfig(const ComfyUIConfig& cfg) {
    bool needReconnect = (config.host != cfg.host || config.port != cfg.port);
    config = cfg;

    if (needReconnect && connected.load()) {
        disconnect();
        connect();
    }
}

// ============================================================================
// Private Methods - HTTP
// ============================================================================

std::string ComfyUIManager::httpGet(const std::string& endpoint) {
    return httpPost(endpoint, "", "");  // Empty POST is treated as GET
}

std::string ComfyUIManager::httpPost(const std::string& endpoint, const nlohmann::json& data) {
    return httpPost(endpoint, data.dump(), "application/json");
}

std::string ComfyUIManager::httpPost(const std::string& endpoint, const std::string& data,
                                      const std::string& contentType) {
#ifdef _WIN32
    std::string result;

    HINTERNET hSession = WinHttpOpen(L"ComfyUIManager/1.0",
                                      WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME,
                                      WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return result;

    std::wstring wHost(config.host.begin(), config.host.end());
    HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(),
                                         static_cast<INTERNET_PORT>(config.port), 0);
    if (!hConnect) {
        std::cerr << "[ComfyUIManager] httpPost " << endpoint << ": WinHttpConnect failed (error "
                  << GetLastError() << ")" << std::endl;
        WinHttpCloseHandle(hSession);
        return result;
    }

    std::wstring wEndpoint(endpoint.begin(), endpoint.end());
    LPCWSTR verb = data.empty() ? L"GET" : L"POST";

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, verb, wEndpoint.c_str(),
                                             nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!hRequest) {
        std::cerr << "[ComfyUIManager] httpPost " << endpoint << ": WinHttpOpenRequest failed (error "
                  << GetLastError() << ")" << std::endl;
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return result;
    }

    // Set timeouts. WINHTTP_OPTION_SEND_TIMEOUT matters a lot for large uploads (e.g. a Camera
    // Warp control video) - it was missing here entirely, silently leaving WinHTTP's own default
    // (30s) in effect regardless of config.connectionTimeout, which a large POST body can
    // plausibly exceed if ComfyUI's server is momentarily busy and slow to drain the socket even
    // over localhost. Set all three explicitly to the same configured value.
    DWORD timeout = config.connectionTimeout;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(hRequest, WINHTTP_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(hRequest, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    BOOL bResults = FALSE;
    if (!contentType.empty()) {
        std::wstring wContentType(contentType.begin(), contentType.end());
        std::wstring headers = L"Content-Type: " + wContentType;
        bResults = WinHttpSendRequest(hRequest, headers.c_str(), -1,
                                       (LPVOID)data.c_str(), static_cast<DWORD>(data.length()),
                                       static_cast<DWORD>(data.length()), 0);
    } else {
        bResults = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                       WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    }
    if (!bResults) {
        std::cerr << "[ComfyUIManager] httpPost " << endpoint << ": WinHttpSendRequest failed (error "
                  << GetLastError() << ", " << data.length() << " bytes)" << std::endl;
    }

    if (bResults) {
        bResults = WinHttpReceiveResponse(hRequest, nullptr);
        if (!bResults) {
            std::cerr << "[ComfyUIManager] httpPost " << endpoint << ": WinHttpReceiveResponse failed (error "
                      << GetLastError() << ")" << std::endl;
        }
    }

    if (bResults) {
        DWORD dwSize = 0;
        do {
            dwSize = 0;
            if (WinHttpQueryDataAvailable(hRequest, &dwSize)) {
                if (dwSize > 0) {
                    std::vector<char> buffer(dwSize + 1);
                    DWORD dwDownloaded = 0;
                    if (WinHttpReadData(hRequest, buffer.data(), dwSize, &dwDownloaded)) {
                        result.append(buffer.data(), dwDownloaded);
                    }
                }
            }
        } while (dwSize > 0);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    return result;
#else
    // Linux/macOS: Use libcurl
    std::string result;
    CURL* curl = curl_easy_init();
    if (!curl) return result;

    std::string url = config.getHTTPURL() + endpoint;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, config.connectionTimeout);

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,
        +[](char* ptr, size_t size, size_t nmemb, std::string* data) -> size_t {
            data->append(ptr, size * nmemb);
            return size * nmemb;
        });
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &result);

    struct curl_slist* headers = nullptr;
    if (!data.empty()) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, data.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (curl_off_t)data.size());
        if (!contentType.empty()) {
            headers = curl_slist_append(headers, ("Content-Type: " + contentType).c_str());
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        }
    }

    CURLcode res = curl_easy_perform(curl);
    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        result.clear();
    }

    return result;
#endif
}

nlohmann::json ComfyUIManager::submitWorkflow(const nlohmann::json& workflow) {
    nlohmann::json payload;
    payload["prompt"] = workflow;
    payload["client_id"] = currentClientId;

    std::string response = httpPost("/prompt", payload);
    if (response.empty()) {
        return nlohmann::json();
    }

    try {
        return nlohmann::json::parse(response);
    } catch (const std::exception& e) {
        setError("Failed to parse workflow response: " + std::string(e.what()));
        return nlohmann::json();
    }
}

bool ComfyUIManager::interruptGeneration() {
    // ComfyUI's /interrupt endpoint expects a JSON body (not null)
    // Send prompt_id if we have one, otherwise send empty object
    nlohmann::json body = nlohmann::json::object();  // Creates {} not null
    if (!currentPromptId.empty()) {
        body["prompt_id"] = currentPromptId;
    }
    std::string response = httpPost("/interrupt", body);
    return !response.empty();
}

nlohmann::json ComfyUIManager::getHistory(const std::string& promptId) {
    std::string response = httpGet("/history/" + promptId);
    if (response.empty()) return nlohmann::json();

    try {
        return nlohmann::json::parse(response);
    } catch (const std::exception& e) {
        return nlohmann::json();
    }
}

nlohmann::json ComfyUIManager::getQueue() {
    std::string response = httpGet("/queue");
    if (response.empty()) return nlohmann::json();

    try {
        return nlohmann::json::parse(response);
    } catch (const std::exception& e) {
        return nlohmann::json();
    }
}

nlohmann::json ComfyUIManager::getSystemStats() {
    std::string response = httpGet("/system_stats");
    if (response.empty()) return nlohmann::json();

    try {
        return nlohmann::json::parse(response);
    } catch (const std::exception& e) {
        return nlohmann::json();
    }
}

bool ComfyUIManager::downloadOutput(const std::string& filename, const std::string& subfolder,
                                     const std::string& localPath) {
    std::string endpoint = "/view?filename=" + filename;
    if (!subfolder.empty()) {
        endpoint += "&subfolder=" + subfolder;
    }
    endpoint += "&type=output";

    std::string data = httpGet(endpoint);
    if (data.empty()) {
        setError("Failed to download output: " + filename);
        return false;
    }

    // Create parent directories if they don't exist
    fs::path outputPath(localPath);
    if (outputPath.has_parent_path()) {
        try {
            fs::create_directories(outputPath.parent_path());
        } catch (const std::exception& e) {
            setError("Failed to create output directory: " + std::string(e.what()));
            return false;
        }
    }

    std::ofstream file(localPath, std::ios::binary);
    if (!file.is_open()) {
        setError("Failed to create output file: " + localPath);
        return false;
    }

    file.write(data.data(), data.size());
    file.close();
    return true;
}

// ============================================================================
// Private Methods - WebSocket
// ============================================================================

void ComfyUIManager::webSocketThreadFunc() {
    // Simplified WebSocket implementation
    // In production, use a proper WebSocket library like Boost.Beast or libwebsockets

#ifdef _WIN32
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        setError("Failed to create WebSocket socket");
        return;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(static_cast<u_short>(config.port));
    inet_pton(AF_INET, config.host.c_str(), &serverAddr.sin_addr);

    if (::connect(sock, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        closesocket(sock);
        setError("Failed to connect WebSocket");
        return;
    }

    // Send WebSocket upgrade request
    std::string upgradeRequest =
        "GET /ws?clientId=" + currentClientId + " HTTP/1.1\r\n"
        "Host: " + config.host + ":" + std::to_string(config.port) + "\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 13\r\n\r\n";

    send(sock, upgradeRequest.c_str(), static_cast<int>(upgradeRequest.length()), 0);

    // Receive upgrade response
    char buffer[4096];
    int bytesReceived = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (bytesReceived <= 0) {
        closesocket(sock);
        setError("WebSocket upgrade failed");
        return;
    }
    buffer[bytesReceived] = '\0';

    std::string response(buffer);
    if (response.find("101") == std::string::npos) {
        closesocket(sock);
        setError("WebSocket upgrade rejected");
        return;
    }

    connected.store(true);

    // Set non-blocking mode
    u_long mode = 1;
    ioctlsocket(sock, FIONBIO, &mode);

    // Message loop with proper frame accumulation
    std::vector<unsigned char> frameBuffer;
    std::string messageAccumulator;  // For fragmented messages

    while (wsThreadRunning.load()) {
        bytesReceived = recv(sock, buffer, sizeof(buffer), 0);
        if (bytesReceived > 0) {
            // Append received data to frame buffer
            frameBuffer.insert(frameBuffer.end(), buffer, buffer + bytesReceived);

            // Process complete frames from buffer
            while (frameBuffer.size() >= 2) {
                unsigned char opcode = frameBuffer[0] & 0x0F;
                bool fin = (frameBuffer[0] & 0x80) != 0;
                bool masked = (frameBuffer[1] & 0x80) != 0;
                uint64_t payloadLen = frameBuffer[1] & 0x7F;
                size_t headerLen = 2;

                // Extended payload length
                if (payloadLen == 126) {
                    if (frameBuffer.size() < 4) break;  // Need more data
                    payloadLen = (static_cast<uint64_t>(frameBuffer[2]) << 8) |
                                  static_cast<uint64_t>(frameBuffer[3]);
                    headerLen = 4;
                } else if (payloadLen == 127) {
                    if (frameBuffer.size() < 10) break;  // Need more data
                    payloadLen = 0;
                    for (int i = 0; i < 8; i++) {
                        payloadLen = (payloadLen << 8) | static_cast<uint64_t>(frameBuffer[2 + i]);
                    }
                    headerLen = 10;
                }

                // Masking key (server->client messages should not be masked, but handle it)
                size_t maskOffset = headerLen;
                if (masked) {
                    headerLen += 4;
                }

                // Check if we have the complete frame
                size_t totalFrameLen = headerLen + static_cast<size_t>(payloadLen);
                if (frameBuffer.size() < totalFrameLen) break;  // Need more data

                // Extract payload
                std::string payload;
                if (payloadLen > 0) {
                    payload.resize(static_cast<size_t>(payloadLen));
                    for (size_t i = 0; i < payloadLen; i++) {
                        unsigned char byte = frameBuffer[headerLen + i];
                        if (masked) {
                            byte ^= frameBuffer[maskOffset + (i % 4)];
                        }
                        payload[i] = static_cast<char>(byte);
                    }
                }

                // Remove processed frame from buffer
                frameBuffer.erase(frameBuffer.begin(), frameBuffer.begin() + totalFrameLen);

                // Handle frame based on opcode
                if (opcode == 0x01 || opcode == 0x00) {  // Text frame or continuation
                    messageAccumulator += payload;
                    if (fin) {
                        // Complete message received
                        handleWebSocketMessage(messageAccumulator);
                        messageAccumulator.clear();
                    }
                } else if (opcode == 0x08) {  // Close frame
                    wsThreadRunning.store(false);
                    break;
                } else if (opcode == 0x09) {  // Ping - send pong
                    // Build pong frame (opcode 0x0A)
                    std::vector<unsigned char> pong;
                    pong.push_back(0x8A);  // FIN + Pong opcode
                    pong.push_back(static_cast<unsigned char>(payload.size()));
                    pong.insert(pong.end(), payload.begin(), payload.end());
                    send(sock, reinterpret_cast<char*>(pong.data()), static_cast<int>(pong.size()), 0);
                }
                // Ignore pong (0x0A) and other frames
            }
        } else if (bytesReceived == 0) {
            // Connection closed by server
            std::cerr << "[ComfyUIManager] WebSocket connection closed by server" << std::endl;
            if (mainprogram && generating.load()) {
                mainprogram->infostr = "ComfyUI connection lost. Server may have crashed. Retry generation.";
            }
            break;
        } else {
            // WSAEWOULDBLOCK is expected for non-blocking
            int err = WSAGetLastError();
            if (err != WSAEWOULDBLOCK) {
                std::cerr << "[ComfyUIManager] WebSocket error: " << err << std::endl;
                if (mainprogram && generating.load()) {
                    mainprogram->infostr = "ComfyUI connection error. Will reconnect on next generation.";
                }
                break;  // Real error
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    closesocket(sock);

    // If connection lost unexpectedly during generation, notify user
    if (generating.load() && !shouldStop.load()) {
        std::cerr << "[ComfyUIManager] Connection lost during generation" << std::endl;
        GenerationProgress prog = getProgress();
        if (prog.state != GenerationProgress::State::FAILED &&
            prog.state != GenerationProgress::State::COMPLETE) {
            prog.state = GenerationProgress::State::FAILED;
            prog.status = "Connection to ComfyUI lost";
            prog.errorMessage = "WebSocket connection lost. ComfyUI may have crashed or restarted.";
            if (mainprogram) {
                mainprogram->infostr = "ComfyUI connection lost. Try reducing settings or restart ComfyUI.";
            }
            updateProgress(prog);
        }
    }
#else
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        setError("Failed to create WebSocket socket");
        return;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(static_cast<uint16_t>(config.port));
    inet_pton(AF_INET, config.host.c_str(), &serverAddr.sin_addr);

    if (::connect(sock, (sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        close(sock);
        setError("Failed to connect WebSocket");
        return;
    }

    // Send WebSocket upgrade request
    std::string upgradeRequest =
        "GET /ws?clientId=" + currentClientId + " HTTP/1.1\r\n"
        "Host: " + config.host + ":" + std::to_string(config.port) + "\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 13\r\n\r\n";

    send(sock, upgradeRequest.c_str(), static_cast<int>(upgradeRequest.length()), 0);

    // Receive upgrade response
    char buffer[4096];
    int bytesReceived = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (bytesReceived <= 0) {
        close(sock);
        setError("WebSocket upgrade failed");
        return;
    }
    buffer[bytesReceived] = '\0';

    std::string response(buffer);
    if (response.find("101") == std::string::npos) {
        close(sock);
        setError("WebSocket upgrade rejected");
        return;
    }

    connected.store(true);

    // Set non-blocking mode
    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    // Message loop with proper frame accumulation
    std::vector<unsigned char> frameBuffer;
    std::string messageAccumulator;

    while (wsThreadRunning.load()) {
        bytesReceived = recv(sock, buffer, sizeof(buffer), 0);
        if (bytesReceived > 0) {
            frameBuffer.insert(frameBuffer.end(), buffer, buffer + bytesReceived);

            while (frameBuffer.size() >= 2) {
                unsigned char opcode = frameBuffer[0] & 0x0F;
                bool fin = (frameBuffer[0] & 0x80) != 0;
                bool masked = (frameBuffer[1] & 0x80) != 0;
                uint64_t payloadLen = frameBuffer[1] & 0x7F;
                size_t headerLen = 2;

                if (payloadLen == 126) {
                    if (frameBuffer.size() < 4) break;
                    payloadLen = (static_cast<uint64_t>(frameBuffer[2]) << 8) |
                                  static_cast<uint64_t>(frameBuffer[3]);
                    headerLen = 4;
                } else if (payloadLen == 127) {
                    if (frameBuffer.size() < 10) break;
                    payloadLen = 0;
                    for (int i = 0; i < 8; i++) {
                        payloadLen = (payloadLen << 8) | static_cast<uint64_t>(frameBuffer[2 + i]);
                    }
                    headerLen = 10;
                }

                size_t maskOffset = headerLen;
                if (masked) {
                    headerLen += 4;
                }

                size_t totalFrameLen = headerLen + static_cast<size_t>(payloadLen);
                if (frameBuffer.size() < totalFrameLen) break;

                std::string payload;
                if (payloadLen > 0) {
                    payload.resize(static_cast<size_t>(payloadLen));
                    for (size_t i = 0; i < payloadLen; i++) {
                        unsigned char byte = frameBuffer[headerLen + i];
                        if (masked) {
                            byte ^= frameBuffer[maskOffset + (i % 4)];
                        }
                        payload[i] = static_cast<char>(byte);
                    }
                }

                frameBuffer.erase(frameBuffer.begin(), frameBuffer.begin() + totalFrameLen);

                if (opcode == 0x01 || opcode == 0x00) {  // Text or continuation
                    messageAccumulator += payload;
                    if (fin) {
                        handleWebSocketMessage(messageAccumulator);
                        messageAccumulator.clear();
                    }
                } else if (opcode == 0x08) {  // Close
                    wsThreadRunning.store(false);
                    break;
                } else if (opcode == 0x09) {  // Ping - send pong
                    std::vector<unsigned char> pong;
                    pong.push_back(0x8A);
                    pong.push_back(static_cast<unsigned char>(payload.size()));
                    pong.insert(pong.end(), payload.begin(), payload.end());
                    send(sock, reinterpret_cast<char*>(pong.data()), static_cast<int>(pong.size()), 0);
                }
            }
        } else if (bytesReceived == 0) {
            std::cerr << "[ComfyUIManager] WebSocket connection closed by server" << std::endl;
            if (mainprogram && generating.load()) {
                mainprogram->infostr = "ComfyUI connection lost. Server may have crashed. Retry generation.";
            }
            break;
        } else {
            int err = errno;
            if (err != EAGAIN && err != EWOULDBLOCK) {
                std::cerr << "[ComfyUIManager] WebSocket error: " << err << std::endl;
                if (mainprogram && generating.load()) {
                    mainprogram->infostr = "ComfyUI connection error. Will reconnect on next generation.";
                }
                break;
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    close(sock);

    // If connection lost unexpectedly during generation, notify user
    if (generating.load() && !shouldStop.load()) {
        std::cerr << "[ComfyUIManager] Connection lost during generation" << std::endl;
        GenerationProgress prog = getProgress();
        if (prog.state != GenerationProgress::State::FAILED &&
            prog.state != GenerationProgress::State::COMPLETE) {
            prog.state = GenerationProgress::State::FAILED;
            prog.status = "Connection to ComfyUI lost";
            prog.errorMessage = "WebSocket connection lost. ComfyUI may have crashed or restarted.";
            if (mainprogram) {
                mainprogram->infostr = "ComfyUI connection lost. Try reducing settings or restart ComfyUI.";
            }
            updateProgress(prog);
        }
    }
#endif

    connected.store(false);
}

void ComfyUIManager::handleWebSocketMessage(const std::string& message) {
    // Any message at all proves the websocket is alive and delivering updates right now - see
    // lastWsMessageTimeMs's doc comment in ComfyUIManager.h for what this gates.
    lastWsMessageTimeMs.store(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());

    try {
        nlohmann::json msg = nlohmann::json::parse(message);

        if (!msg.contains("type")) return;

        std::string type = msg["type"].get<std::string>();
        std::cerr << "[ComfyUI WS] Message type: " << type << std::endl;

        if (type == "status") {
            parseStatusMessage(msg);
        } else if (type == "progress") {
            parseProgressMessage(msg);
        } else if (type == "executing") {
            parseExecutionMessage(msg);
        } else if (type == "executed") {
            parseExecutedMessage(msg);
        } else if (type == "execution_error") {
            parseErrorMessage(msg);
        }

    } catch (const std::exception& e) {
        // Ignore parsing errors for malformed messages
        std::cerr << "[ComfyUI WS] Parse error: " << e.what() << std::endl;
    }
}

// a node that encodes a text (a prompt), with that text empty
static bool emptyTextNode(const nlohmann::json& node) {
    if (!node.contains("inputs") || !node["inputs"].is_object() || !node["inputs"].contains("text")) return false;
    const auto& t = node["inputs"]["text"];
    if (!t.is_string()) return false;
    const std::string s = t.get<std::string>();
    return s.find_first_not_of(" \t\r\n") == std::string::npos;
}

void ComfyUIManager::parseStatusMessage(const nlohmann::json& msg) {
    if (!msg.contains("data")) return;
    auto& data = msg["data"];

    GenerationProgress prog = getProgress();

    if (data.contains("status") && data["status"].contains("exec_info")) {
        auto& execInfo = data["status"]["exec_info"];
        if (execInfo.contains("queue_remaining")) {
            prog.queueSize = execInfo["queue_remaining"].get<int>();
        }
    }

    updateProgress(prog);
}

void ComfyUIManager::parseProgressMessage(const nlohmann::json& msg) {
    if (!msg.contains("data")) return;
    auto& data = msg["data"];

    GenerationProgress prog = getProgress();
    prog.state = GenerationProgress::State::GENERATING;

    if (data.contains("value")) {
        prog.currentStep = data["value"].get<int>();
    }
    if (data.contains("max")) {
        prog.totalSteps = data["max"].get<int>();
    }

    if (prog.totalSteps > 0) {
        prog.percentComplete = (static_cast<float>(prog.currentStep) / prog.totalSteps) * 100.0f;
    }

    if (prog.totalBatchCount > 1) {
        prog.status = "Generating batch " + std::to_string(prog.currentBatchIdx + 1) + "/" +
                      std::to_string(prog.totalBatchCount) + "... " +
                      std::to_string(prog.currentStep) + "/" + std::to_string(prog.totalSteps);
    } else {
        prog.status = "Generating... " + std::to_string(prog.currentStep) + "/" +
                      std::to_string(prog.totalSteps);
    }

    updateProgress(prog);
}

void ComfyUIManager::parseExecutionMessage(const nlohmann::json& msg) {
    if (!msg.contains("data")) return;
    auto& data = msg["data"];

    GenerationProgress prog = getProgress();

    if (data.contains("node")) {
        if (data["node"].is_null()) {
            // Execution completed for this prompt
            std::cerr << "[ComfyUI WS] Execution complete (node=null), setting DOWNLOADING state" << std::endl;
            prog.state = GenerationProgress::State::DOWNLOADING;
            prog.status = "Downloading output...";
        } else {
            prog.currentNode = data["node"].get<std::string>();
            prog.nodesCompleted++;
            prog.state = GenerationProgress::State::GENERATING;
            auto labelIt = nodeLabels.find(prog.currentNode);
            std::string label = (labelIt != nodeLabels.end()) ? labelIt->second : prog.currentNode;
            // (an empty label: a prompt node without text, say no negative prompt - nothing worth showing)
            if (!label.empty()) prog.status = "Executing: " + label;
            std::cerr << "[ComfyUI WS] Executing node: " << prog.currentNode << " (" << label << ")" << std::endl;
        }
    }

    updateProgress(prog);
}

void ComfyUIManager::parseExecutedMessage(const nlohmann::json& msg) {
    std::cerr << "[ComfyUI WS] Received 'executed' message" << std::endl;

    if (!msg.contains("data")) return;
    auto& data = msg["data"];

    if (data.contains("prompt_id") &&
        data["prompt_id"].get<std::string>() == currentPromptId) {
        // This prompt completed - set to DOWNLOADING state
        std::cerr << "[ComfyUI WS] Our prompt completed: " << currentPromptId << std::endl;
        GenerationProgress prog = getProgress();
        prog.nodesCompleted++;
        prog.state = GenerationProgress::State::DOWNLOADING;
        prog.status = "Downloading output...";
        std::cerr << "[ComfyUI WS] Setting DOWNLOADING state from executed message" << std::endl;
        updateProgress(prog);
    }
}

void ComfyUIManager::parseErrorMessage(const nlohmann::json& msg) {
    GenerationProgress prog = getProgress();
    prog.state = GenerationProgress::State::FAILED;

    if (msg.contains("data") && msg["data"].contains("exception_message")) {
        prog.errorMessage = msg["data"]["exception_message"].get<std::string>();
    } else {
        prog.errorMessage = "Unknown error during execution";
    }

    // the failing node and the Python traceback, for EWOCvj2.log: the message alone ("No module named ...")
    // doesn't tell which package or node it came from
    if (msg.contains("data")) {
        const auto& data = msg["data"];
        for (const char* key : {"node_id", "node_type", "exception_type"}) {
            if (data.contains(key) && data[key].is_string())
                std::cerr << "[ComfyUIManager] " << key << ": " << data[key].get<std::string>() << std::endl;
        }
        if (data.contains("traceback") && data["traceback"].is_array()) {
            for (const auto& line : data["traceback"]) {
                if (line.is_string()) std::cerr << line.get<std::string>();
            }
            std::cerr << std::endl;
        }
    }

    // Check for VRAM/OOM errors - these are recoverable
    bool isVRAMError = false;
    std::string errorLower = prog.errorMessage;
    std::transform(errorLower.begin(), errorLower.end(), errorLower.begin(), ::tolower);

    if (errorLower.find("cuda out of memory") != std::string::npos ||
        errorLower.find("out of memory") != std::string::npos ||
        errorLower.find("outofmemoryerror") != std::string::npos ||
        errorLower.find("vram") != std::string::npos ||
        errorLower.find("allocate") != std::string::npos && errorLower.find("memory") != std::string::npos ||
        errorLower.find("torch.cuda.outofmemoryerror") != std::string::npos) {
        isVRAMError = true;
    }

    if (isVRAMError) {
        std::cerr << "[ComfyUIManager] VRAM error detected - attempting recovery..." << std::endl;

        // Notify user via mainprogram->infostr
        if (mainprogram) {
            mainprogram->infostr = "Out of VRAM! Reduce resolution, frames, or batch size. Freeing GPU memory...";
        }

        prog.status = "Out of VRAM - freeing GPU memory...";
        updateProgress(prog);

        // Free VRAM by unloading models
        freeVRAM();

        // Keep connection alive - don't disconnect
        // The user can retry with lower settings
        std::cerr << "[ComfyUIManager] VRAM freed. Connection maintained. User can retry with lower settings." << std::endl;

        prog.status = "Out of VRAM. Reduce resolution/frames and try again.";
        prog.errorMessage = "GPU ran out of memory. Try: lower resolution, fewer frames, or smaller batch size.";
    } else {
        prog.status = "Failed: " + prog.errorMessage;

        // For other errors, also notify user
        if (mainprogram && !prog.errorMessage.empty()) {
            // Truncate long error messages for infostr display
            std::string shortError = prog.errorMessage;
            if (shortError.length() > 80) {
                shortError = shortError.substr(0, 77) + "...";
            }
            mainprogram->infostr = "ComfyUI error: " + shortError;
        }
    }

    setError(prog.errorMessage);
    updateProgress(prog);
}

// ============================================================================
// Video Utilities - Frame Extraction
// ============================================================================

/**
 * Extract the last frame from a video and save it as PNG
 * Used for VIDEO_CONTINUATION preset
 * @param videoPath Path to input video
 * @param outputPngPath Path where to save the extracted frame
 * @param outWidth Output: video width
 * @param outHeight Output: video height
 * @return true if extraction successful
 */
static bool extractLastFrameFromVideo(const std::string& videoPath,
                                      const std::string& outputPngPath,
                                      int& outWidth, int& outHeight) {
    std::cerr << "[ComfyUI] Extracting last frame from: " << videoPath << std::endl;

    AVFormatContext* formatCtx = nullptr;
    if (avformat_open_input(&formatCtx, videoPath.c_str(), nullptr, nullptr) < 0) {
        std::cerr << "[ComfyUI] Could not open video: " << videoPath << std::endl;
        return false;
    }

    if (avformat_find_stream_info(formatCtx, nullptr) < 0) {
        std::cerr << "[ComfyUI] Could not find stream information" << std::endl;
        avformat_close_input(&formatCtx);
        return false;
    }

    // Find video stream
    int videoStreamIdx = -1;
    for (unsigned int i = 0; i < formatCtx->nb_streams; i++) {
        if (formatCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStreamIdx = static_cast<int>(i);
            break;
        }
    }

    if (videoStreamIdx < 0) {
        std::cerr << "[ComfyUI] No video stream found" << std::endl;
        avformat_close_input(&formatCtx);
        return false;
    }

    AVStream* videoStream = formatCtx->streams[videoStreamIdx];
    AVCodecParameters* codecpar = videoStream->codecpar;
    outWidth = codecpar->width;
    outHeight = codecpar->height;

    // Find decoder
    const AVCodec* decoder = avcodec_find_decoder(codecpar->codec_id);
    if (!decoder) {
        std::cerr << "[ComfyUI] Could not find video decoder" << std::endl;
        avformat_close_input(&formatCtx);
        return false;
    }

    AVCodecContext* decCtx = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(decCtx, codecpar);
    if (avcodec_open2(decCtx, decoder, nullptr) < 0) {
        std::cerr << "[ComfyUI] Could not open video decoder" << std::endl;
        avcodec_free_context(&decCtx);
        avformat_close_input(&formatCtx);
        return false;
    }

    // Seek to near the end of the video
    // We use the duration to calculate where to seek
    int64_t duration = formatCtx->duration;
    if (duration <= 0 && videoStream->duration > 0) {
        duration = av_rescale_q(videoStream->duration, videoStream->time_base, AV_TIME_BASE_Q);
    }

    // Seek to 99% of the video to ensure we're near the last frame
    if (duration > 0) {
        int64_t seekTarget = duration - (duration / 100);  // 99% position
        if (seekTarget < 0) seekTarget = 0;
        av_seek_frame(formatCtx, -1, seekTarget, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(decCtx);
    }

    // Read frames until we get to the last one
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    AVFrame* lastFrame = av_frame_alloc();
    bool hasLastFrame = false;

    while (av_read_frame(formatCtx, packet) >= 0) {
        if (packet->stream_index == videoStreamIdx) {
            if (avcodec_send_packet(decCtx, packet) >= 0) {
                while (avcodec_receive_frame(decCtx, frame) >= 0) {
                    // Copy frame data to lastFrame (we want to keep the last one)
                    av_frame_unref(lastFrame);
                    av_frame_ref(lastFrame, frame);
                    hasLastFrame = true;
                }
            }
        }
        av_packet_unref(packet);
    }

    // Flush decoder to get any remaining frames
    avcodec_send_packet(decCtx, nullptr);
    while (avcodec_receive_frame(decCtx, frame) >= 0) {
        av_frame_unref(lastFrame);
        av_frame_ref(lastFrame, frame);
        hasLastFrame = true;
    }

    if (!hasLastFrame) {
        std::cerr << "[ComfyUI] Could not decode any frames from video" << std::endl;
        av_frame_free(&frame);
        av_frame_free(&lastFrame);
        av_packet_free(&packet);
        avcodec_free_context(&decCtx);
        avformat_close_input(&formatCtx);
        return false;
    }

    std::cerr << "[ComfyUI] Got last frame: " << outWidth << "x" << outHeight << std::endl;

    // Convert frame to RGB for PNG encoding
    SwsContext* swsCtx = sws_getContext(
        outWidth, outHeight, decCtx->pix_fmt,
        outWidth, outHeight, AV_PIX_FMT_RGB24,
        SWS_BILINEAR, nullptr, nullptr, nullptr);

    if (!swsCtx) {
        std::cerr << "[ComfyUI] Could not create SWS context" << std::endl;
        av_frame_free(&frame);
        av_frame_free(&lastFrame);
        av_packet_free(&packet);
        avcodec_free_context(&decCtx);
        avformat_close_input(&formatCtx);
        return false;
    }

    AVFrame* rgbFrame = av_frame_alloc();
    rgbFrame->format = AV_PIX_FMT_RGB24;
    rgbFrame->width = outWidth;
    rgbFrame->height = outHeight;
    av_frame_get_buffer(rgbFrame, 32);

    sws_scale(swsCtx, lastFrame->data, lastFrame->linesize, 0, outHeight,
              rgbFrame->data, rgbFrame->linesize);

    // Encode to PNG
    const AVCodec* pngEncoder = avcodec_find_encoder(AV_CODEC_ID_PNG);
    if (!pngEncoder) {
        std::cerr << "[ComfyUI] PNG encoder not found" << std::endl;
        sws_freeContext(swsCtx);
        av_frame_free(&rgbFrame);
        av_frame_free(&frame);
        av_frame_free(&lastFrame);
        av_packet_free(&packet);
        avcodec_free_context(&decCtx);
        avformat_close_input(&formatCtx);
        return false;
    }

    AVCodecContext* pngCtx = avcodec_alloc_context3(pngEncoder);
    pngCtx->width = outWidth;
    pngCtx->height = outHeight;
    pngCtx->pix_fmt = AV_PIX_FMT_RGB24;
    pngCtx->time_base = {1, 25};

    if (avcodec_open2(pngCtx, pngEncoder, nullptr) < 0) {
        std::cerr << "[ComfyUI] Could not open PNG encoder" << std::endl;
        avcodec_free_context(&pngCtx);
        sws_freeContext(swsCtx);
        av_frame_free(&rgbFrame);
        av_frame_free(&frame);
        av_frame_free(&lastFrame);
        av_packet_free(&packet);
        avcodec_free_context(&decCtx);
        avformat_close_input(&formatCtx);
        return false;
    }

    // Encode the frame
    AVPacket* pngPacket = av_packet_alloc();
    rgbFrame->pts = 0;

    if (avcodec_send_frame(pngCtx, rgbFrame) < 0) {
        std::cerr << "[ComfyUI] Error sending frame to PNG encoder" << std::endl;
        av_packet_free(&pngPacket);
        avcodec_free_context(&pngCtx);
        sws_freeContext(swsCtx);
        av_frame_free(&rgbFrame);
        av_frame_free(&frame);
        av_frame_free(&lastFrame);
        av_packet_free(&packet);
        avcodec_free_context(&decCtx);
        avformat_close_input(&formatCtx);
        return false;
    }

    bool success = false;
    if (avcodec_receive_packet(pngCtx, pngPacket) >= 0) {
        // Write PNG to file
        std::ofstream outFile(outputPngPath, std::ios::binary);
        if (outFile.is_open()) {
            outFile.write(reinterpret_cast<const char*>(pngPacket->data), pngPacket->size);
            outFile.close();
            success = true;
            std::cerr << "[ComfyUI] Saved last frame to: " << outputPngPath << std::endl;
        } else {
            std::cerr << "[ComfyUI] Could not write PNG file: " << outputPngPath << std::endl;
        }
    }

    // Cleanup
    av_packet_free(&pngPacket);
    avcodec_free_context(&pngCtx);
    sws_freeContext(swsCtx);
    av_frame_free(&rgbFrame);
    av_frame_free(&frame);
    av_frame_free(&lastFrame);
    av_packet_free(&packet);
    avcodec_free_context(&decCtx);
    avformat_close_input(&formatCtx);

    return success;
}

// Locally prepends a resized copy of the "edited first frame" content image as frame 0 of a
// fresh H.264 video built from controlVideoPath's own frames, so a single downstream IC-LoRA
// guide sees [edited-first-frame, video frames...] as ONE continuous clip - matching what
// LORA_WIRING_FIRSTFRAME's own reference workflow builds server-side via ImageResizeKJv2 +
// BatchImagesNode + Frames Slice, done locally instead so this app doesn't have to depend on
// those custom nodes. Output has exactly totalFrames frames (the content image + up to
// totalFrames-1 video frames - matching the reference workflow's own "Frames Slice" to the
// target length; a shorter source clip just contributes fewer frames). Returns empty string on
// any failure - caller falls back to wiring the raw control video alone.
static std::string buildFirstFramePrependedVideo(const std::string& contentImagePath,
                                                   const std::string& controlVideoPath,
                                                   int totalFrames, float fps,
                                                   const std::string& outputPath) {
    if (totalFrames < 2) return "";

    AVFormatContext* source = nullptr;
    if (avformat_open_input(&source, controlVideoPath.c_str(), nullptr, nullptr) < 0) {
        std::cerr << "[ComfyUI] FirstFrame prepend: could not open control video: " << controlVideoPath << std::endl;
        return "";
    }
    if (avformat_find_stream_info(source, nullptr) < 0) {
        avformat_close_input(&source);
        return "";
    }
    int videoStreamIdx = -1;
    for (unsigned i = 0; i < source->nb_streams; i++) {
        if (source->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) { videoStreamIdx = (int)i; break; }
    }
    if (videoStreamIdx < 0) {
        std::cerr << "[ComfyUI] FirstFrame prepend: no video stream in control video" << std::endl;
        avformat_close_input(&source);
        return "";
    }

    AVStream* srcStream = source->streams[videoStreamIdx];
    AVCodecParameters* srcParams = srcStream->codecpar;
    const AVCodec* decoder = avcodec_find_decoder(srcParams->codec_id);
    AVCodecContext* decCtx = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(decCtx, srcParams);
    if (!decoder || avcodec_open2(decCtx, decoder, nullptr) < 0) {
        std::cerr << "[ComfyUI] FirstFrame prepend: could not open control video decoder" << std::endl;
        avcodec_free_context(&decCtx);
        avformat_close_input(&source);
        return "";
    }

    // H.264 requires even dimensions - matches h264EncodeFrames()'s own rounding (videogenroom.cpp).
    int encWidth = (srcParams->width + 1) & ~1;
    int encHeight = (srcParams->height + 1) & ~1;

    // Force software encoder — avcodec_find_encoder() picks the first registered H.264
    // encoder which may be a hardware variant (h264_v4l2m2m) that fails without a device.
    // Fall back through mpeg4 (always built-in) if libx264 is unavailable.
    const AVCodec* encoder = avcodec_find_encoder_by_name("libx264");
    if (!encoder) encoder = avcodec_find_encoder_by_name("mpeg4");
    if (!encoder) encoder = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!encoder) {
        avcodec_free_context(&decCtx);
        avformat_close_input(&source);
        return "";
    }
    AVCodecContext* encCtx = avcodec_alloc_context3(encoder);
    encCtx->width = encWidth;
    encCtx->height = encHeight;
    int fpsInt = (int)(fps + 0.5f);
    if (fpsInt <= 0) fpsInt = 24;
    encCtx->time_base = {1, fpsInt};
    encCtx->framerate = {fpsInt, 1};
    encCtx->pix_fmt = AV_PIX_FMT_YUV420P;
    encCtx->gop_size = 12;
    encCtx->bit_rate = 8000000;  // 8 Mbps — good quality for mpeg4 fallback
    // x264-specific options; silently ignored by other encoders
    av_opt_set(encCtx->priv_data, "preset", "medium", AV_OPT_SEARCH_CHILDREN);
    av_opt_set(encCtx->priv_data, "crf", "18", AV_OPT_SEARCH_CHILDREN);
    if (avcodec_open2(encCtx, encoder, nullptr) < 0) {
        std::cerr << "[ComfyUI] FirstFrame prepend: could not open video encoder" << std::endl;
        avcodec_free_context(&encCtx);
        avcodec_free_context(&decCtx);
        avformat_close_input(&source);
        return "";
    }

    AVFormatContext* dest = nullptr;
    avformat_alloc_output_context2(&dest, nullptr, "mp4", outputPath.c_str());
    if (!dest) {
        avcodec_free_context(&encCtx);
        avcodec_free_context(&decCtx);
        avformat_close_input(&source);
        return "";
    }
    AVStream* destStream = avformat_new_stream(dest, encoder);
    destStream->time_base = encCtx->time_base;
    destStream->r_frame_rate = encCtx->framerate;
    avcodec_parameters_from_context(destStream->codecpar, encCtx);
    if (avio_open(&dest->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0 ||
        avformat_write_header(dest, nullptr) < 0) {
        std::cerr << "[ComfyUI] FirstFrame prepend: could not open output file: " << outputPath << std::endl;
        avformat_free_context(dest);
        avcodec_free_context(&encCtx);
        avcodec_free_context(&decCtx);
        avformat_close_input(&source);
        return "";
    }

    SwsContext* toYuv = sws_getContext(srcParams->width, srcParams->height, decCtx->pix_fmt,
                                        encWidth, encHeight, AV_PIX_FMT_YUV420P,
                                        SWS_BILINEAR, nullptr, nullptr, nullptr);

    AVFrame* yuvFrame = av_frame_alloc();
    yuvFrame->format = AV_PIX_FMT_YUV420P;
    yuvFrame->width = encWidth;
    yuvFrame->height = encHeight;
    av_frame_get_buffer(yuvFrame, 32);

    int64_t nextPts = 0;
    AVPacket* outPkt = av_packet_alloc();
    bool encFailed = !toYuv;

    // Encodes whatever is currently sitting in yuvFrame (either the content image or a decoded
    // video frame - both get scaled into it before this is called) and drains the encoder.
    auto encodeYuvFrame = [&]() -> bool {
        yuvFrame->pts = nextPts++;
        if (avcodec_send_frame(encCtx, yuvFrame) < 0) return false;
        while (avcodec_receive_packet(encCtx, outPkt) >= 0) {
            av_packet_rescale_ts(outPkt, encCtx->time_base, destStream->time_base);
            outPkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, outPkt);
            av_packet_unref(outPkt);
        }
        return true;
    };

    // Frame 0: the edited first frame, center-cropped to the control video's aspect ratio then
    // scaled to match it exactly - mirrors ImageResizeKJv2(keep_proportion="crop",
    // crop_position="center") in the reference workflow; a plain stretch would visibly distort
    // the edit relative to the real video content it needs to blend into.
    if (!encFailed) {
        int contentW = 0, contentH = 0;
        auto contentRGB = ImageLoader::loadImageRGB(contentImagePath, &contentW, &contentH);
        if (contentRGB.empty() || contentW <= 0 || contentH <= 0) {
            std::cerr << "[ComfyUI] FirstFrame prepend: could not load content image: " << contentImagePath << std::endl;
            encFailed = true;
        } else {
            double srcAspect = (double)contentW / contentH;
            double dstAspect = (double)encWidth / encHeight;
            int cropW = contentW, cropH = contentH, cropX = 0, cropY = 0;
            if (srcAspect > dstAspect) { cropW = (int)(contentH * dstAspect); cropX = (contentW - cropW) / 2; }
            else if (srcAspect < dstAspect) { cropH = (int)(contentW / dstAspect); cropY = (contentH - cropH) / 2; }

            SwsContext* imgSws = sws_getContext(cropW, cropH, AV_PIX_FMT_RGB24,
                                                 encWidth, encHeight, AV_PIX_FMT_YUV420P,
                                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!imgSws) {
                encFailed = true;
            } else {
                const uint8_t* srcData[1] = { contentRGB.data() + (size_t)cropY * contentW * 3 + (size_t)cropX * 3 };
                int srcLinesize[1] = { contentW * 3 };
                sws_scale(imgSws, srcData, srcLinesize, 0, cropH, yuvFrame->data, yuvFrame->linesize);
                sws_freeContext(imgSws);
                if (!encodeYuvFrame()) encFailed = true;
            }
        }
    }

    // Frames 1..totalFrames-1: the control video's own frames, decoded and re-encoded in place.
    AVPacket* srcPkt = av_packet_alloc();
    AVFrame* decFrame = av_frame_alloc();
    int videoFramesWritten = 0;
    int videoFramesNeeded = totalFrames - 1;

    auto consumeDecoded = [&]() {
        while (!encFailed && videoFramesWritten < videoFramesNeeded &&
               avcodec_receive_frame(decCtx, decFrame) >= 0) {
            sws_scale(toYuv, decFrame->data, decFrame->linesize, 0, srcParams->height,
                      yuvFrame->data, yuvFrame->linesize);
            if (!encodeYuvFrame()) encFailed = true;
            else videoFramesWritten++;
        }
    };

    while (!encFailed && videoFramesWritten < videoFramesNeeded && av_read_frame(source, srcPkt) >= 0) {
        if (srcPkt->stream_index == videoStreamIdx && avcodec_send_packet(decCtx, srcPkt) >= 0) {
            consumeDecoded();
        }
        av_packet_unref(srcPkt);
    }
    // Flush the DECODER - matches the fix in videogenroom.cpp's hapEncodeVideo()/
    // extractVideoFrames() for the same reason: several frames can still be buffered internally.
    if (!encFailed && videoFramesWritten < videoFramesNeeded) {
        avcodec_send_packet(decCtx, nullptr);
        consumeDecoded();
    }

    // Flush the encoder.
    if (!encFailed) {
        avcodec_send_frame(encCtx, nullptr);
        while (avcodec_receive_packet(encCtx, outPkt) >= 0) {
            av_packet_rescale_ts(outPkt, encCtx->time_base, destStream->time_base);
            outPkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, outPkt);
            av_packet_unref(outPkt);
        }
        av_write_trailer(dest);
    }

    av_packet_free(&srcPkt);
    av_packet_free(&outPkt);
    av_frame_free(&decFrame);
    av_frame_free(&yuvFrame);
    if (toYuv) sws_freeContext(toYuv);
    avio_close(dest->pb);
    avformat_free_context(dest);
    avcodec_free_context(&encCtx);
    avcodec_free_context(&decCtx);
    avformat_close_input(&source);

    if (encFailed || videoFramesWritten == 0) {
        std::cerr << "[ComfyUI] FirstFrame prepend failed (wrote " << videoFramesWritten << " video frames)" << std::endl;
        return "";
    }
    std::cerr << "[ComfyUI] FirstFrame prepend: wrote 1 content frame + " << videoFramesWritten
              << " video frames to " << outputPath << std::endl;
    return outputPath;
}

// ============================================================================
// Private Methods - Generation
// ============================================================================

void ComfyUIManager::generationThreadFunc(GenerationParams params) {
    auto startTime = std::chrono::steady_clock::now();

    GenerationProgress prog;
    prog.state = GenerationProgress::State::CONNECTING;
    prog.status = "Preparing workflow...";
    prog.totalFrames = params.frames;
    updateProgress(prog);

    currentParams = params;

    // Determine batch count - only for BATCH_VARIATION_GENERATOR presets
    int batchCount = 1;
    if ((params.preset == PresetType::BATCH_VARIATION_GENERATOR_T2V ||
         params.preset == PresetType::BATCH_VARIATION_GENERATOR_I2V) && params.batchSize > 1) {
        batchCount = params.batchSize;
    }

    // Generate base seed if random
    int baseSeed = params.seed;
    if (baseSeed < 0) {
        baseSeed = static_cast<int>(std::random_device()() % 999999999);
    }

    // VIDEO_CONTINUATION: Extract last frame from source video
    std::string extractedFramePath;
    std::string sourceVideoForConcat;  // Store for later concatenation
    if (params.preset == PresetType::VIDEO_CONTINUATION && !params.sourceVideoPath.empty()) {
        prog.status = "Extracting last frame from source video...";
        updateProgress(prog);

        // Create temp path for extracted frame
        std::string tempDir = fs::temp_directory_path().string();
        extractedFramePath = tempDir + "/comfyui_continuation_frame_" +
                             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".png";

        int videoWidth = 0, videoHeight = 0;
        if (!extractLastFrameFromVideo(params.sourceVideoPath, extractedFramePath, videoWidth, videoHeight)) {
            prog.state = GenerationProgress::State::FAILED;
            prog.status = "Failed to extract last frame from source video";
            prog.errorMessage = "Could not extract frame from: " + params.sourceVideoPath;
            updateProgress(prog);
            generating.store(false);
            return;
        }

        // Use extracted frame as input image
        params.inputImagePath = extractedFramePath;

        // Use source video dimensions (override any user-set values)
        if (videoWidth > 0 && videoHeight > 0) {
            params.width = videoWidth;
            params.height = videoHeight;
            std::cerr << "[ComfyUI] Using source video dimensions: " << videoWidth << "x" << videoHeight << std::endl;
        }

        // Store source video path for later concatenation
        if (params.appendToSource) {
            sourceVideoForConcat = params.sourceVideoPath;
        }
    }

    // LTX_FIRST_FRAME_EDIT: locally prepend the edited-first-frame Content image onto the main
    // input video BEFORE either one gets uploaded below - buildFirstFramePrependedVideo()
    // decodes real local files, so this MUST run before the generic input-image upload block
    // turns params.inputImagePath into a bare server-side filename it can no longer open.
    if (params.preset == PresetType::LTX_FIRST_FRAME_EDIT && !params.contentImagePath.empty()) {
        std::string combinedPath = mainprogram->temppath + "firstframe_edit.mp4";
        std::string built = buildFirstFramePrependedVideo(params.contentImagePath, params.inputImagePath,
                                                            params.frames, params.fps, combinedPath);
        if (!built.empty()) {
            params.inputImagePath = built;
            // The edit is now baked into the video itself - clear this so the upload step below
            // doesn't waste a round-trip on an image nothing downstream reads any more.
            params.contentImagePath.clear();
        }
        // else: leave both untouched - the raw input video still gets uploaded/wired below, and
        // the workflow generates without the edit-propagation content rather than failing outright.
    }

    // Upload input images if needed (only once, before batch loop)
    if (!params.inputImagePath.empty()) {
        std::string uploadedName;
        if (!uploadImage(params.inputImagePath, uploadedName)) {
            prog.state = GenerationProgress::State::FAILED;
            prog.errorMessage = getLastError();
            prog.status = "Failed to upload input image: " + prog.errorMessage;
            updateProgress(prog);
            generating.store(false);
            return;
        }
        params.inputImagePath = uploadedName;
    }

    // Upload the FLF2V last-frame image, if present (only once, before batch loop)
    if (!params.lastFrameImagePath.empty()) {
        std::string uploadedName;
        if (!uploadImage(params.lastFrameImagePath, uploadedName)) {
            prog.state = GenerationProgress::State::FAILED;
            prog.errorMessage = getLastError();
            prog.status = "Failed to upload last frame image: " + prog.errorMessage;
            updateProgress(prog);
            generating.store(false);
            return;
        }
        params.lastFrameImagePath = uploadedName;
    }

    // Upload the single shared Content box image, if still set (only once, before batch loop) -
    // cleared above when LTX_FIRST_FRAME_EDIT's local prepend succeeded, so this only fires for
    // a Content-requiring preset whose prepend step hasn't (yet) consumed it.
    if (!params.contentImagePath.empty()) {
        std::string uploadedName;
        if (!uploadImage(params.contentImagePath, uploadedName)) {
            prog.state = GenerationProgress::State::FAILED;
            prog.errorMessage = getLastError();
            prog.status = "Failed to upload content image: " + prog.errorMessage;
            updateProgress(prog);
            generating.store(false);
            return;
        }
        params.contentImagePath = uploadedName;
    }

    // Upload IC-LoRA control images/videos, per slot (only once, before batch loop). Same
    // /upload/image endpoint works for a control video too (it's just a raw file save into
    // ComfyUI's input/ dir keyed by filename - LoadVideo reads from the same shared directory).
    for (std::string* pathPtr : {&params.loraControlImagePath1, &params.loraControlImagePath2,
                                  &params.loraControlImagePath3, &params.loraControlImagePath4}) {
        if (pathPtr->empty()) continue;
        std::string uploadedName;
        if (!uploadImage(*pathPtr, uploadedName)) {
            prog.state = GenerationProgress::State::FAILED;
            prog.errorMessage = getLastError();
            prog.status = "Failed to upload LoRA control image: " + prog.errorMessage;
            updateProgress(prog);
            generating.store(false);
            return;
        }
        *pathPtr = uploadedName;
    }

    // Upload Union Control CONTENT images, per slot (only once, before batch loop)
    for (std::string* pathPtr : {&params.loraContentImagePath1, &params.loraContentImagePath2,
                                  &params.loraContentImagePath3, &params.loraContentImagePath4}) {
        if (pathPtr->empty()) continue;
        std::string uploadedName;
        if (!uploadImage(*pathPtr, uploadedName)) {
            prog.state = GenerationProgress::State::FAILED;
            prog.errorMessage = getLastError();
            prog.status = "Failed to upload LoRA content image: " + prog.errorMessage;
            updateProgress(prog);
            generating.store(false);
            return;
        }
        *pathPtr = uploadedName;
    }

    // Upload style reference images for FLUX.2 Klein (only once, before batch loop).
    // Use a unique timestamped filename to prevent ComfyUI from serving cached results
    // when the same source file is re-used or replaced between runs.
    {
        auto ts = std::chrono::system_clock::now().time_since_epoch().count();
        int slotIdx = 0;
        for (std::string* pathPtr : {&params.styleImage1Path, &params.styleImage2Path,
                                      &params.styleImage3Path, &params.styleImage4Path,
                                      &params.styleImage5Path, &params.styleImage6Path,
                                      &params.styleImage7Path, &params.styleImage8Path,
                                      &params.styleImage9Path, &params.styleImage10Path}) {
            if (!pathPtr->empty()) {
                std::string stem = fs::path(*pathPtr).stem().string();
                std::string ext  = fs::path(*pathPtr).extension().string();
                std::string uniqueName = "style" + std::to_string(slotIdx) +
                                         "_" + std::to_string(ts) + ext;
                std::string uploadedName;
                if (!uploadImage(*pathPtr, uploadedName, uniqueName)) {
                    prog.state = GenerationProgress::State::FAILED;
                    prog.errorMessage = getLastError();
                    prog.status = "Failed to upload style image: " + prog.errorMessage;
                    updateProgress(prog);
                    generating.store(false);
                    return;
                }
                std::cerr << "[ComfyUI] Uploaded style slot " << slotIdx
                          << ": " << *pathPtr << " -> " << uploadedName << std::endl;
                *pathPtr = uploadedName;
            }
            ++slotIdx;
        }
    }

    // All LTX backends: pre-encode the prompt with Gemma so subsequent generations with the
    // same prompt skip the expensive model staging step. GGUF and NVFP4 share the same
    // int8-convrot encoder and cache files; BF16 uses a separate bf16 encoder and files.
    const bool isLtxInt8 = (params.backend == GenerationBackend::LTX_GGUF ||
                             params.backend == GenerationBackend::LTX_NVFP4);
    const bool isLtxBf16 = (params.backend == GenerationBackend::LTX_BF16);
    bool ltxGgufCached = false;
    // Multiple subject reference encodes its prompt inside the graph with Prompt Relay (which
    // needs the live CLIP model and patches the diffusion model), so the Gemma pre-encode/cache
    // swap used by the other LTX presets can't apply to it.
    if ((isLtxInt8 || isLtxBf16) && params.preset != PresetType::LTX_MULTIPLE_SUBJECT_REFERENCE) {
        prog.status = "Encoding prompts...";
        updateProgress(prog);

        // NVFP4 reuses the GGUF encode workflow (same int8-convrot encoder and cache files)
        std::string encodeFolder = isLtxBf16 ? "ltx_bf16" : "ltx_gguf";

        // Extract the actual prompts as the generation workflow will see them — some presets
        // add a workflow-specific prefix to the positive prompt (e.g. first_frame_all_frames).
        // Without this, we'd encode a shorter prompt than the generation step expects.
        std::string actualPositiveText = params.prompt;
        std::string actualNegativeText = params.negativePrompt;
        {
            std::string genPath = getWorkflowPath(params.preset, params.backend);
            if (loadWorkflowFile(genPath, params.backend)) {
                std::string genName = std::filesystem::path(genPath).stem().string();
                nlohmann::json genWf = loadedWorkflows[genName];
                substituteParameters(genWf, params);
                if (genWf.contains("4") && genWf["4"].contains("inputs") &&
                    genWf["4"]["inputs"].contains("text") && genWf["4"]["inputs"]["text"].is_string())
                    actualPositiveText = genWf["4"]["inputs"]["text"].get<std::string>();
                if (genWf.contains("5") && genWf["5"].contains("inputs") &&
                    genWf["5"]["inputs"].contains("text") && genWf["5"]["inputs"]["text"].is_string())
                    actualNegativeText = genWf["5"]["inputs"]["text"].get<std::string>();
            }
        }

        std::string encodePath = workflowsDir + "/" + encodeFolder + "/encode_text.json";
        if (loadWorkflowFile(encodePath, params.backend)) {
            nlohmann::json encodeWorkflow = loadedWorkflows["encode_text"];
            substituteParameters(encodeWorkflow, params);
            // Override with the workflow-specific expanded texts
            if (encodeWorkflow.contains("2") && encodeWorkflow["2"].contains("inputs"))
                encodeWorkflow["2"]["inputs"]["text"] = actualPositiveText;
            if (encodeWorkflow.contains("3") && encodeWorkflow["3"].contains("inputs"))
                encodeWorkflow["3"]["inputs"]["text"] = actualNegativeText;
            {
                std::lock_guard<std::mutex> lock(progressMutex);
                nodeLabels.clear();
                for (auto it = encodeWorkflow.begin(); it != encodeWorkflow.end(); ++it) {
                    if (it.value().contains("_meta") && it.value()["_meta"].contains("title"))
                        nodeLabels[it.key()] = emptyTextNode(it.value()) ? "" : it.value()["_meta"]["title"].get<std::string>();
                }
            }
            nlohmann::json encodeResp = submitWorkflow(encodeWorkflow);
            if (!encodeResp.is_null() && encodeResp.contains("prompt_id")) {
                currentPromptId = encodeResp["prompt_id"].get<std::string>();
                if (waitForCompletion(config.generationTimeout)) {
                    ltxGgufCached = true;
                } else if (shouldStop.load()) {
                    prog.state = GenerationProgress::State::CANCELLED;
                    prog.status = "Cancelled";
                    updateProgress(prog);
                    generating.store(false);
                    return;
                }
                // encode timed out or failed: fall through to full workflow
            }
            // submit failed: fall through to full workflow
        }
        // file missing: fall through to full workflow
    }

    // Batch generation loop
    for (int batchIdx = 0; batchIdx < batchCount; batchIdx++) {
        if (shouldStop.load()) {
            prog.state = GenerationProgress::State::CANCELLED;
            prog.status = "Cancelled";
            updateProgress(prog);
            generating.store(false);
            return;
        }

        // For batch variation, use incrementing seeds
        GenerationParams batchParams = params;
        prog.currentBatchIdx = batchIdx;
        prog.totalBatchCount = batchCount;
        if (batchCount > 1) {
            batchParams.seed = baseSeed + batchIdx;
            prog.status = "Batch " + std::to_string(batchIdx + 1) + "/" +
                          std::to_string(batchCount) + " - Preparing...";
            updateProgress(prog);
        }

        // Prepare workflow with this batch's parameters
        nlohmann::json workflow = prepareWorkflow(batchParams.preset, batchParams);
        if (ltxGgufCached && !workflow.is_null()) {
            // Swap the Gemma CLIPLoader + CLIPTextEncode nodes for LTXVLoadConditioning nodes.
            // All LTX workflows share layout: node 2=CLIPLoader, 4=pos encode, 5=neg encode,
            // 6=LTXVConditioning. The transformation is generic across all presets.
            bool isBf16 = (batchParams.backend == GenerationBackend::LTX_BF16);
            const std::string posFile = isBf16 ? "ltx_bf16_pos.safetensors" : "ltx_gguf_pos.safetensors";
            const std::string negFile = isBf16 ? "ltx_bf16_neg.safetensors" : "ltx_gguf_neg.safetensors";
            if (workflow.contains("6") &&
                workflow["6"].value("class_type", "") == "LTXVConditioning") {
                workflow.erase("2");
                workflow.erase("4");
                workflow.erase("5");
                workflow["EWOC_POS_LOAD"] = {
                    {"class_type", "LTXVLoadConditioning"},
                    {"_meta", {{"title", "Load Positive Conditioning"}}},
                    {"inputs", {{"file_name", posFile}, {"device", "cpu"}}}
                };
                workflow["EWOC_POS_MARK"] = {
                    {"class_type", "LTXMarkEmbedsUnprocessed"},
                    {"_meta", {{"title", "Restore Embedding Flags (Positive)"}}},
                    {"inputs", {{"conditioning", nlohmann::json::array({"EWOC_POS_LOAD", 0})}}}
                };
                workflow["EWOC_NEG_LOAD"] = {
                    {"class_type", "LTXVLoadConditioning"},
                    {"_meta", {{"title", "Load Negative Conditioning"}}},
                    {"inputs", {{"file_name", negFile}, {"device", "cpu"}}}
                };
                workflow["EWOC_NEG_MARK"] = {
                    {"class_type", "LTXMarkEmbedsUnprocessed"},
                    {"_meta", {{"title", "Restore Embedding Flags (Negative)"}}},
                    {"inputs", {{"conditioning", nlohmann::json::array({"EWOC_NEG_LOAD", 0})}}}
                };
                workflow["6"]["inputs"]["positive"] = nlohmann::json::array({"EWOC_POS_MARK", 0});
                workflow["6"]["inputs"]["negative"] = nlohmann::json::array({"EWOC_NEG_MARK", 0});
            }
            // If layout doesn't match (shouldn't happen), fall through with original workflow
        }
        // TEMP DEBUG: dump submitted workflows for diagnosis.
        if (batchParams.preset == PresetType::CONTENT_SCENE) {
            std::ofstream dbgOut(mainprogram->temppath + "last_i2i_workflow.json");
            if (dbgOut) dbgOut << workflow.dump(2);
        }
        if (batchParams.preset == PresetType::LTX_CHARACTER_RETENTION) {
            std::ofstream dbgOut(mainprogram->temppath + "last_charret_workflow.json");
            if (dbgOut) dbgOut << workflow.dump(2);
        }
        if (batchParams.preset == PresetType::LTX_MULTIPLE_SUBJECT_REFERENCE) {
            std::ofstream dbgOut(mainprogram->temppath + "last_msr_workflow.json");
            if (dbgOut) dbgOut << workflow.dump(2);
        }
        if (batchParams.preset == PresetType::LTX_FIRST_FRAME_EDIT) {
            std::ofstream dbgOut(mainprogram->temppath + "last_fff_workflow.json");
            if (dbgOut) dbgOut << workflow.dump(2);
            std::cerr << "[ComfyUI] FFF ltxGgufCached=" << ltxGgufCached
                      << " inputImagePath=" << batchParams.inputImagePath << std::endl;
        }
        if (workflow.is_null()) {
            prog.state = GenerationProgress::State::FAILED;
            prog.status = "Failed to prepare workflow";
            prog.errorMessage = getLastError();
            updateProgress(prog);
            generating.store(false);
            return;
        }

        // Build node label map from workflow _meta.title fields
        {
            std::lock_guard<std::mutex> lock(progressMutex);
            nodeLabels.clear();
            for (auto it = workflow.begin(); it != workflow.end(); ++it) {
                if (it.value().contains("_meta") && it.value()["_meta"].contains("title")) {
                    nodeLabels[it.key()] = emptyTextNode(it.value()) ? "" : it.value()["_meta"]["title"].get<std::string>();
                }
            }
        }

        // Update workflow with uploaded image name if needed
        if (!params.inputImagePath.empty()) {
            substituteNode(workflow, "${INPUT_IMAGE}", batchParams);
        }

        // Submit workflow
        prog.state = GenerationProgress::State::QUEUED;
        if (batchCount > 1) {
            prog.status = "Batch " + std::to_string(batchIdx + 1) + "/" +
                          std::to_string(batchCount) + " - Queued...";
        } else {
            prog.status = "Submitting to queue...";
        }
        updateProgress(prog);

        nlohmann::json response = submitWorkflow(workflow);
        if (response.is_null() || !response.contains("prompt_id")) {
            prog.state = GenerationProgress::State::FAILED;
            prog.status = "Failed to submit workflow";
            // Log full response for debugging
            std::cerr << "[ComfyUIManager] Workflow submission failed. Response: "
                      << (response.is_null() ? "null" : response.dump(2)) << std::endl;
            if (response.contains("error")) {
                auto& err = response["error"];
                if (err.is_string()) {
                    prog.errorMessage = err.get<std::string>();
                } else if (err.is_object() && err.contains("message")) {
                    prog.errorMessage = err["message"].get<std::string>();
                } else {
                    prog.errorMessage = err.dump();  // Fallback: dump entire error as string
                }
            } else {
                prog.errorMessage = "Unknown error";
            }
            std::cerr << "[ComfyUIManager] Error: " << prog.errorMessage << std::endl;
            updateProgress(prog);
            generating.store(false);
            return;
        }

        currentPromptId = response["prompt_id"].get<std::string>();

        // Wait for completion
        prog.state = GenerationProgress::State::GENERATING;
        if (batchCount > 1) {
            prog.status = "Batch " + std::to_string(batchIdx + 1) + "/" +
                          std::to_string(batchCount) + " - Generating...";
        } else {
            prog.status = "Waiting for generation...";
        }
        updateProgress(prog);

        if (!waitForCompletion(config.generationTimeout)) {
            if (shouldStop.load()) {
                prog.state = GenerationProgress::State::CANCELLED;
                prog.status = "Cancelled";
            } else {
                prog.state = GenerationProgress::State::FAILED;
                prog.status = "Generation timed out";
            }
            updateProgress(prog);
            generating.store(false);
            return;
        }

        // Get history and process output
        prog.state = GenerationProgress::State::DOWNLOADING;
        if (batchCount > 1) {
            prog.status = "Batch " + std::to_string(batchIdx + 1) + "/" +
                          std::to_string(batchCount) + " - Downloading...";
        } else {
            prog.status = "Retrieving output...";
        }
        updateProgress(prog);

        std::cerr << "[ComfyUI] Getting history for prompt: " << currentPromptId << std::endl;
        nlohmann::json history = getHistory(currentPromptId);
        std::cerr << "[ComfyUI] Got history, processing output..." << std::endl;

        if (!processOutput(history)) {
            std::cerr << "[ComfyUI] processOutput failed" << std::endl;
            prog.state = GenerationProgress::State::FAILED;
            prog.status = "Failed to retrieve output";
            updateProgress(prog);
            generating.store(false);
            return;
        }
        std::cerr << "[ComfyUI] Output processed successfully (batch " << (batchIdx + 1) << "/" << batchCount << ")" << std::endl;

        // Update progress after output is processed, notify with this item's path
        if (batchCount > 1) {
            prog.percentComplete = ((float)(batchIdx + 1) / batchCount) * 100.0f;
            prog.status = "Batch " + std::to_string(batchIdx + 1) + "/" +
                          std::to_string(batchCount) + " complete";
        } else {
            prog.status = "Finalizing...";
            prog.percentComplete = 95.0f;
        }
        prog.outputPath = getLastOutputPath();
        updateProgress(prog);
        prog.outputPath = "";  // clear so later updates don't re-trigger history loading
    }

    // Cleanup temp extracted frame if we created one
    if (!extractedFramePath.empty() && fs::exists(extractedFramePath)) {
        fs::remove(extractedFramePath);
    }

    // Complete
    auto endTime = std::chrono::steady_clock::now();
    float elapsed = std::chrono::duration<float>(endTime - startTime).count();

    prog.state = GenerationProgress::State::COMPLETE;
    if (batchCount > 1) {
        prog.status = "Complete - " + std::to_string(batchCount) + " variations";
    } else {
        prog.status = "Complete";
    }
    prog.percentComplete = 100.0f;
    prog.elapsedTime = elapsed;
    // outputPath stays empty here — each item was already notified individually above
    updateProgress(prog);

    // Free VRAM after generation completes - unload models from GPU
    freeVRAM();

    generating.store(false);
}

bool ComfyUIManager::waitForCompletion(int timeoutMs) {
    auto startTime = std::chrono::steady_clock::now();
    auto lastPollTime = startTime;
    const int pollIntervalMs = 2000;  // Poll history API every 2 seconds as fallback

    while (!shouldStop.load()) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime);

        // Only apply timeout if timeoutMs > 0 (0 = wait indefinitely)
        if (timeoutMs > 0 && elapsed.count() > timeoutMs) {
            return false;
        }

        GenerationProgress prog = getProgress();
        if (prog.state == GenerationProgress::State::FAILED ||
            prog.state == GenerationProgress::State::CANCELLED) {
            return false;
        }
        if (prog.state == GenerationProgress::State::DOWNLOADING) {
            return true;  // Ready to download
        }

        // Polling fallback: check history API periodically in case websocket isn't working.
        // Skipped whenever the websocket has delivered a message within the last poll interval -
        // it's clearly alive and already driving prog.state in that case, so there's nothing this
        // poll would catch that the top-of-loop check above wouldn't catch faster anyway. That
        // matters because this poll's getHistory() call is a blocking HTTP request (up to
        // config.connectionTimeout, 60s by default): issuing it while ComfyUI's HTTP server is
        // busy/unresponsive (e.g. mid-load of a large model) can stall this entire loop for that
        // long, which would otherwise mean missing a completion the websocket already reported.
        auto sincePoll = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPollTime);
        int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        int64_t lastWsMs = lastWsMessageTimeMs.load();
        bool wsRecentlyActive = lastWsMs > 0 && (nowMs - lastWsMs) < pollIntervalMs;
        if (sincePoll.count() >= pollIntervalMs && !currentPromptId.empty() && !wsRecentlyActive) {
            lastPollTime = now;
            try {
                nlohmann::json history = getHistory(currentPromptId);
                if (!history.is_null() && history.contains(currentPromptId)) {
                    auto& promptData = history[currentPromptId];
                    if (promptData.contains("status")) {
                        auto& status = promptData["status"];
                        if (status.contains("completed") && status["completed"].get<bool>()) {
                            std::cerr << "[ComfyUI] Polling detected completion" << std::endl;
                            prog.state = GenerationProgress::State::DOWNLOADING;
                            prog.status = "Downloading output...";
                            updateProgress(prog);
                            return true;
                        }
                        if (status.contains("status_str") && status["status_str"].get<std::string>() == "error") {
                            std::cerr << "[ComfyUI] Polling detected error" << std::endl;
                            prog.state = GenerationProgress::State::FAILED;
                            prog.status = "Generation failed";
                            updateProgress(prog);
                            return false;
                        }
                    }
                }
            } catch (...) {
                // Ignore polling errors
            }
        }

        // Update elapsed time
        prog.elapsedTime = elapsed.count() / 1000.0f;
        updateProgress(prog);

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    return false;
}

bool ComfyUIManager::processOutput(const nlohmann::json& historyData) {
    std::cerr << "[ComfyUI] processOutput called" << std::endl;

    if (historyData.is_null() || !historyData.contains(currentPromptId)) {
        std::cerr << "[ComfyUI] No history data for prompt: " << currentPromptId << std::endl;
        std::cerr << "[ComfyUI] History data: " << historyData.dump(2).substr(0, 500) << std::endl;
        setError("No history data for prompt");
        return false;
    }

    auto& promptHistory = historyData[currentPromptId];
    if (!promptHistory.contains("outputs")) {
        std::cerr << "[ComfyUI] No outputs in history. Keys: ";
        for (auto& [key, val] : promptHistory.items()) {
            std::cerr << key << " ";
        }
        std::cerr << std::endl;
        setError("No outputs in history");
        return false;
    }

    std::cerr << "[ComfyUI] Found outputs. Nodes: ";
    for (auto& [nodeId, nodeOutputs] : promptHistory["outputs"].items()) {
        std::cerr << nodeId << "(keys:";
        for (auto& [key, val] : nodeOutputs.items()) {
            std::cerr << key << ",";
        }
        std::cerr << ") ";
    }
    std::cerr << std::endl;

    // Find video/image outputs
    for (auto& [nodeId, nodeOutputs] : promptHistory["outputs"].items()) {
        if (nodeOutputs.contains("gifs")) {
            for (auto& gif : nodeOutputs["gifs"]) {
                std::string filename = gif["filename"].get<std::string>();
                std::string subfolder = gif.value("subfolder", "");

                // Flat gendir/videos/ (not gendir root) - keeps this in step with the
                // "images" branch below and the flat videos/video filename_prefix the
                // workflows themselves now use, regardless of which JSON key this
                // particular save node's output happens to be reported under.
                std::string localPath = config.outputDir + "/videos/"
                    + fs::path(generateOutputPath(currentParams)).filename().string();
                if (downloadOutput(filename, subfolder, localPath)) {
                    addToHistory(localPath);
                    return true;
                }
            }
        }
        if (nodeOutputs.contains("videos")) {
            for (auto& video : nodeOutputs["videos"]) {
                std::string filename = video["filename"].get<std::string>();
                std::string subfolder = video.value("subfolder", "");

                std::string localPath = config.outputDir + "/videos/"
                    + fs::path(generateOutputPath(currentParams)).filename().string();
                if (downloadOutput(filename, subfolder, localPath)) {
                    addToHistory(localPath);
                    return true;
                }
            }
        }
        if (nodeOutputs.contains("images")) {
            // Handle image sequences - collect all frame paths
            std::vector<std::string> framePaths;
            std::string framesSubfolder;

            for (auto& image : nodeOutputs["images"]) {
                std::string filename = image["filename"].get<std::string>();
                std::string subfolder = image.value("subfolder", "");
                framePaths.push_back(filename);
                framesSubfolder = subfolder;
            }

            std::cerr << "[ComfyUI] Found " << framePaths.size() << " images in node " << nodeId << std::endl;
            std::cerr << "[ComfyUI] Subfolder from history: '" << framesSubfolder << "'" << std::endl;
            if (!framePaths.empty()) {
                std::cerr << "[ComfyUI] First frame filename: '" << framePaths[0] << "'" << std::endl;
            }

            // Get ComfyUI's output directory (files are already on disk)
            // Use fs::path for proper path handling across platforms
            fs::path comfyOutputPath = fs::path(getComfyOutputDir());
            std::cerr << "[ComfyUI] Base output dir: " << comfyOutputPath.string() << std::endl;
            if (!framesSubfolder.empty()) {
                // Normalize subfolder separators - ComfyUI may use either
                std::string normalizedSubfolder = framesSubfolder;
                std::replace(normalizedSubfolder.begin(), normalizedSubfolder.end(), '\\', '/');
                comfyOutputPath = comfyOutputPath / normalizedSubfolder;
            }
            std::string comfyOutputDir = comfyOutputPath.string();

            std::cerr << "[ComfyUI] Full ComfyUI output dir: " << comfyOutputDir << std::endl;
            std::cerr << "[ComfyUI] Directory exists: " << (fs::exists(comfyOutputPath) ? "yes" : "no") << std::endl;

            // If we have multiple frames, this is a sequence
            if (framePaths.size() > 1) {
                // The frames are already in comfyOutputDir, just use that as the frames directory
                // No need to move them - they're already organized by batch ID
                if (fs::exists(comfyOutputPath) && fs::is_directory(comfyOutputPath)) {
                    // Verify at least one frame exists
                    fs::path firstFrame = comfyOutputPath / framePaths[0];
                    std::cerr << "[ComfyUI] Checking first frame: " << firstFrame.string() << std::endl;
                    std::cerr << "[ComfyUI] First frame exists: " << (fs::exists(firstFrame) ? "yes" : "no") << std::endl;
                    if (fs::exists(firstFrame)) {
                        std::cerr << "[ComfyUI] Using existing frames directory: " << comfyOutputDir << std::endl;
                        addToHistory(comfyOutputDir);
                        return true;
                    }
                } else {
                    std::cerr << "[ComfyUI] Output path does not exist or is not a directory" << std::endl;
                }

                // Fallback: Create a unique frames directory and move frames there
                std::string framesDir = config.outputDir + "/frames_" + currentBatchId;
                fs::create_directories(framesDir);

                std::cerr << "[ComfyUI] Creating frames directory: " << framesDir << std::endl;

                // Move frames from ComfyUI output to our frames directory
                int moved = 0;
                for (const auto& filename : framePaths) {
                    fs::path srcPath = comfyOutputPath / filename;
                    fs::path dstPath = fs::path(framesDir) / filename;

                    std::cerr << "[ComfyUI] Trying to move: " << srcPath.string() << std::endl;

                    if (fs::exists(srcPath)) {
                        try {
                            fs::rename(srcPath, dstPath);  // Move (faster than copy)
                            moved++;
                        } catch (...) {
                            // If move fails (cross-device), try copy
                            try {
                                fs::copy_file(srcPath, dstPath, fs::copy_options::overwrite_existing);
                                fs::remove(srcPath);
                                moved++;
                            } catch (...) {
                                std::cerr << "[ComfyUI] Failed to move/copy: " << srcPath.string() << std::endl;
                            }
                        }
                    } else {
                        std::cerr << "[ComfyUI] Source file not found: " << srcPath.string() << std::endl;
                    }
                }

                if (moved > 0) {
                    std::cerr << "[ComfyUI] Moved " << moved << " frames to: " << framesDir << std::endl;
                    addToHistory(framesDir);
                    return true;
                }
            }

            // Single image - use directly from ComfyUI output
            if (!framePaths.empty()) {
                fs::path srcPath = comfyOutputPath / framePaths[0];
                if (fs::exists(srcPath)) {
                    addToHistory(srcPath.string());
                    return true;
                }
                // Fallback to download (e.g. a remote ComfyUI server, where srcPath
                // above never exists locally) - keep the reported subfolder
                // (images/ or videos/, per the workflows' own flat filename_prefix)
                // instead of dropping the file directly in gendir root.
                std::string localPath = config.outputDir
                    + (framesSubfolder.empty() ? "" : "/" + framesSubfolder)
                    + "/" + framePaths[0];
                if (downloadOutput(framePaths[0], framesSubfolder, localPath)) {
                    addToHistory(localPath);
                    return true;
                }
            }
        }
    }

    setError("No video/image output found");
    return false;
}

bool ComfyUIManager::uploadImage(const std::string& localPath, std::string& uploadedName,
                                   const std::string& customName) {
    // Read file
    std::ifstream file(localPath, std::ios::binary);
    if (!file.is_open()) {
        setError("Cannot open input image: " + fs::path(localPath).filename().string());
        return false;
    }

    std::vector<char> fileData((std::istreambuf_iterator<char>(file)),
                                std::istreambuf_iterator<char>());
    file.close();

    // ComfyUI's server (aiohttp) enforces a hard request-body cap - fail fast with a clear
    // message instead of transferring the whole file just to get a plain-text rejection back
    // ("Maximum request body size 104857600 exceeded.") that isn't valid JSON and would
    // otherwise surface as a confusing parse-error exception below. Report just the filename,
    // not the full local path - the status box this ends up in is fixed-width and doesn't wrap
    // (see progressStatus's render_text() call in videogenroom.cpp), and the user already knows
    // which file they picked without needing the whole path back.
    constexpr size_t kComfyUIMaxUploadBytes = 100 * 1024 * 1024;
    if (fileData.size() > kComfyUIMaxUploadBytes) {
        setError("File too large for ComfyUI's upload limit (100 MB): " +
                  std::to_string(fileData.size() / (1024 * 1024)) + " MB - " +
                  fs::path(localPath).filename().string());
        return false;
    }

    // Create multipart form data
    std::string boundary = "----ComfyUIBoundary" + std::to_string(
        std::chrono::system_clock::now().time_since_epoch().count());

    std::string filename = customName.empty() ? fs::path(localPath).filename().string() : customName;

    std::ostringstream body;
    body << "--" << boundary << "\r\n";
    body << "Content-Disposition: form-data; name=\"image\"; filename=\"" << filename << "\"\r\n";
    body << "Content-Type: application/octet-stream\r\n\r\n";
    body.write(fileData.data(), fileData.size());
    body << "\r\n--" << boundary << "--\r\n";

    std::string response = httpPost("/upload/image", body.str(),
                                     "multipart/form-data; boundary=" + boundary);

    if (response.empty()) {
        setError("Failed to upload image");
        return false;
    }

    // A non-JSON response means the server rejected the upload before it ever reached the
    // /upload/image handler (e.g. aiohttp's own body-size-limit middleware) - the body is then
    // plain text, not JSON, so report it directly instead of a cryptic parser exception.
    if (response.empty() || response[0] != '{') {
        setError("ComfyUI rejected the upload: " +
                  response.substr(0, 200) + (response.size() > 200 ? "..." : ""));
        return false;
    }

    try {
        nlohmann::json result = nlohmann::json::parse(response);
        if (result.contains("name")) {
            uploadedName = result["name"].get<std::string>();
            return true;
        }
    } catch (const std::exception& e) {
        setError("Failed to parse upload response: " + std::string(e.what()));
    }

    return false;
}

// ============================================================================
// Private Methods - Workflow
// ============================================================================

std::string ComfyUIManager::backendFolderName(GenerationBackend backend) {
    switch (backend) {
        case GenerationBackend::FLUX_KLEIN: return "flux2klein";
        case GenerationBackend::LTX_BF16:   return "ltx_bf16";
        case GenerationBackend::LTX_NVFP4:  return "ltx_nvfp4";
        case GenerationBackend::LTX_GGUF:   return "ltx_gguf";
    }
    return "";
}

std::string ComfyUIManager::getWorkflowPath(PresetType preset, GenerationBackend backend) {
    const auto& info = getPresetInfo(preset);
    return workflowsDir + "/" + backendFolderName(backend) + "/" + info.workflowFile + ".json";
}

nlohmann::json ComfyUIManager::prepareWorkflow(PresetType preset, const GenerationParams& params) {
    const auto& info = getPresetInfo(preset);

    // Get base workflow
    nlohmann::json workflow;
    auto& workflowMap = loadedWorkflows;

    // Always reload workflow from disk to pick up any changes
    std::string path = getWorkflowPath(preset, params.backend);
    if (!loadWorkflowFile(path, params.backend)) {
        setError("Workflow not found: " + path);
        return nlohmann::json();
    }

    // Get workflow name from path (includes _enhanced suffix if applicable)
    std::string workflowName = std::filesystem::path(path).stem().string();
    workflow = workflowMap[workflowName];

    // Substitute parameters
    substituteParameters(workflow, params);

    // Debug: Log the prompt being sent
    for (auto& [nodeId, node] : workflow.items()) {
        if (node.contains("inputs") && node["inputs"].contains("text") &&
            node["inputs"]["text"].is_string()) {
            std::cerr << "[ComfyUI] Node " << nodeId << " text: "
                      << node["inputs"]["text"].get<std::string>() << std::endl;
        }
    }

    // Debug: log style reference image nodes (FLUX Klein)
    if (params.backend == GenerationBackend::FLUX_KLEIN) {
        std::cerr << "[ComfyUI] FLUX Klein style slots:" << std::endl;
        for (const char* nid : {"40","43","46","49"}) {
            if (workflow.contains(nid)) {
                std::string img = workflow[nid]["inputs"].value("image", std::string("<missing>"));
                std::cerr << "  LoadImage node " << nid << ": image=\"" << img << "\"" << std::endl;
            } else {
                std::cerr << "  LoadImage node " << nid << ": PRUNED (empty slot)" << std::endl;
            }
        }
        if (workflow.contains("18")) {
            auto& pos = workflow["18"]["inputs"]["positive"];
            std::cerr << "  KSampler positive: " << pos.dump() << std::endl;
        }
    }

    // Add optional components
    if (params.controlNetType != ControlNetType::NONE) {
        addControlNet(workflow, params);
    }

    return workflow;
}

void ComfyUIManager::substituteParameters(nlohmann::json& workflow,
                                           const GenerationParams& params) {
    // ControlNet model names
    std::string controlNetModel = "";
    switch (params.controlNetType) {
        case ControlNetType::DEPTH:
            controlNetModel = "controlnet-depth-sdxl-1.0.safetensors";
            break;
        case ControlNetType::CANNY:
            controlNetModel = "controlnet-canny-sdxl-1.0.safetensors";
            break;
        case ControlNetType::POSE:
            controlNetModel = "controlnet-openpose-sdxl-1.0.safetensors";
            break;
        case ControlNetType::SKETCH:
            controlNetModel = "controlnet-scribble-sdxl-1.0.safetensors";
            break;
        case ControlNetType::NORMAL:
            controlNetModel = "controlnet-normal-sdxl-1.0.safetensors";
            break;
        default:
            controlNetModel = "none";
            break;
    }

    // Motion type string
    std::string motionTypeStr = "";
    switch (params.motionType) {
        case MotionType::ZOOM_IN: motionTypeStr = "zoom_in"; break;
        case MotionType::ZOOM_OUT: motionTypeStr = "zoom_out"; break;
        case MotionType::PAN_LEFT: motionTypeStr = "pan_left"; break;
        case MotionType::PAN_RIGHT: motionTypeStr = "pan_right"; break;
        case MotionType::ROTATE_CW: motionTypeStr = "rotate_cw"; break;
        case MotionType::ROTATE_CCW: motionTypeStr = "rotate_ccw"; break;
        case MotionType::DRIFT: motionTypeStr = "drift"; break;
        case MotionType::PULSE: motionTypeStr = "pulse"; break;
    }

    // Generate seed if random
    int actualSeed = params.seed >= 0 ? params.seed :
                     static_cast<int>(std::random_device()() % 999999999);

    // Recursive substitution
    std::function<void(nlohmann::json&)> substitute = [&](nlohmann::json& node) {
        if (node.is_string()) {
            std::string str = node.get<std::string>();

            // Replace placeholders
            auto replace = [&str](const std::string& from, const std::string& to) {
                size_t pos = 0;
                while ((pos = str.find(from, pos)) != std::string::npos) {
                    str.replace(pos, from.length(), to);
                    pos += to.length();
                }
            };

            // Core params
            replace("${PROMPT}", params.prompt);
            replace("${NEGATIVE_PROMPT}", params.negativePrompt);
            replace("${SEED}", std::to_string(actualSeed));
            replace("${STEPS}", std::to_string(params.steps));
            replace("${CFG_SCALE}", std::to_string(params.cfgScale));
            replace("${CFG}", std::to_string(params.cfgScale));

            // Video params
            replace("${FRAMES}", std::to_string(params.frames));
            replace("${WIDTH}", std::to_string(params.width));
            replace("${HEIGHT}", std::to_string(params.height));
            replace("${FPS}", std::to_string(params.fps));

            // Frame interpolation params
            replace("${INTERPOLATION_FACTOR}", std::to_string(params.interpolationFactor));
            replace("${TARGET_FPS}", std::to_string(params.fps));

            // Context params for long video generation
            replace("${CONTEXT_LENGTH}", std::to_string(params.contextLength));
            replace("${CONTEXT_OVERLAP}", std::to_string(params.contextOverlap));
            replace("${SEAMLESS_LOOP}", params.seamlessLoop ? "true" : "false");

            // Model names
            replace("${CONTROLNET_MODEL}", controlNetModel);

            // Motion params
            replace("${MOTION_TYPE}", motionTypeStr);
            replace("${MOTION_INTENSITY}", std::to_string(params.motionStrength));
            replace("${MOTION_STRENGTH}", std::to_string(params.motionStrength));
            replace("${MOTION_SCALE}", std::to_string(params.motionStrength));

            // Style params
            replace("${STYLE_STRENGTH}", std::to_string(params.styleStrength));
            replace("${IP2V_STRENGTH}", std::to_string(params.styleStrength));  // IP2V uses style strength
            // IMAGE_INTERLEAVE: convert styleStrength (0-1, higher=more style) to interleave (1-10, lower=more style)
            // Formula: interleave = 1 + (1 - styleStrength) * 9
            int imageInterleave = std::max(1, (int)std::round(1.0f + (1.0f - params.styleStrength) * 9.0f));
            replace("${IMAGE_INTERLEAVE}", std::to_string(imageInterleave));
            replace("${CONTROLNET_STRENGTH}", std::to_string(params.controlNetStrength));
            // REMIX_STRENGTH: direct value (high remix = high denoise = more creative)
            replace("${REMIX_STRENGTH}", std::to_string(params.remixStrength));

            // DENOISE_STRENGTH: inverted (high GUI value = low denoise = more faithful to input)
            replace("${DENOISE_STRENGTH}", std::to_string(params.denoiseStrength));

            // LTX-2.5 FLF2V guide anchor strengths - independent per end
            replace("${FIRST_FRAME_STRENGTH}", std::to_string(params.flf2vFirstFrameStrength));
            replace("${LAST_FRAME_STRENGTH}", std::to_string(params.flf2vLastFrameStrength));

            // LTX Multiple subject reference: Licon MSR IC-LoRA strength
            replace("${MSR_LORA_STRENGTH}", std::to_string(params.msrLoraStrength));

            // FLUX_DENOISE_STRENGTH: direct (high value = more creative)
            replace("${FLUX_DENOISE_STRENGTH}", std::to_string(1.0f - params.fluxDenoiseStrength));

            // Beat sync params
            replace("${BPM}", std::to_string(params.bpm));
            replace("${BAR_LENGTH}", std::to_string(params.barLength));

            // Kaleidoscope
            replace("${SYMMETRY_FOLD}", std::to_string(params.symmetryFold));

            // Morphing prompts - escape for JSON
            auto escapeJson = [](const std::string& s) {
                std::string result;
                for (char c : s) {
                    switch (c) {
                        case '"': result += "\\\""; break;
                        case '\\': result += "\\\\"; break;
                        case '\n': result += "\\n"; break;
                        case '\r': result += "\\r"; break;
                        case '\t': result += "\\t"; break;
                        default: result += c; break;
                    }
                }
                return result;
            };
            replace("${MORPH_PROMPT_START}", escapeJson(params.morphStartPrompt));
            replace("${MORPH_PROMPT_END}", escapeJson(params.morphEndPrompt));
            // Midpoint is the frame where transition completes (percentage of total frames)
            int midpointFrame = (params.frames * params.morphMidpoint) / 100;
            replace("${MORPH_MIDPOINT}", std::to_string(midpointFrame));
            replace("${MORPH_AFTER_MID}", std::to_string(midpointFrame + 1));
            // Last frame for full-video interpolation
            replace("${LAST_FRAME}", std::to_string(params.frames - 1));

            // Texture evolution
            replace("${START_TEXTURE}", escapeJson(params.startTexture));
            replace("${END_TEXTURE}", escapeJson(params.endTexture));

            // Batch ID for frame output directories (timestamp-based unique ID)
            auto now = std::chrono::system_clock::now();
            auto epoch = now.time_since_epoch();
            auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(epoch).count();
            std::string batchId = std::to_string(millis);
            replace("${BATCH_ID}", batchId);

            // Store batch ID for later use in output processing
            currentBatchId = batchId;

            // Input paths (if provided)
            if (!params.inputImagePath.empty()) {
                replace("${INPUT_IMAGE}", params.inputImagePath);
            }
            if (!params.lastFrameImagePath.empty()) {
                replace("${LAST_FRAME_IMAGE}", params.lastFrameImagePath);
            }
            // Single shared Content box (LTX_FIRST_FRAME_EDIT) and the main input box's own
            // Strength slider (LTX_CHARACTER_RETENTION) - see GenerationParams' own comments.
            if (!params.contentImagePath.empty()) {
                replace("${CONTENT_IMAGE}", params.contentImagePath);
            }
            replace("${CONTENT_STRENGTH}", std::to_string(params.contentStrength));
            replace("${INPUT_STRENGTH}", std::to_string(params.inputStrength));
            if (!params.inputVideoPath.empty()) {
                replace("${INPUT_VIDEO}", params.inputVideoPath);
            }
            if (!params.styleImagePath.empty()) {
                replace("${STYLE_IMAGE}", params.styleImagePath);
            }
            if (!params.controlNetImagePath.empty()) {
                replace("${CONTROLNET_IMAGE}", params.controlNetImagePath);
            }

            // FLUX.2 Klein style reference images
            replace("${STYLE_IMAGE_1}", params.styleImage1Path);
            replace("${STYLE_IMAGE_2}", params.styleImage2Path);
            replace("${STYLE_IMAGE_3}", params.styleImage3Path);
            replace("${STYLE_IMAGE_4}", params.styleImage4Path);
            replace("${STYLE_IMAGE_5}", params.styleImage5Path);
            replace("${STYLE_IMAGE_6}", params.styleImage6Path);
            replace("${STYLE_IMAGE_7}", params.styleImage7Path);
            replace("${STYLE_IMAGE_8}", params.styleImage8Path);
            replace("${STYLE_IMAGE_9}", params.styleImage9Path);
            replace("${STYLE_IMAGE_10}", params.styleImage10Path);

            // Note: per-slot ReferenceLatentPlus params (strength, start/end, face, background)
            // are applied as native JSON types in pruneEmptyKleinStyleRefs(), not via template vars.

            // FaceID / Character consistency (uses input image as reference)
            if (!params.inputImagePath.empty()) {
                replace("${REFERENCE_IMAGE}", params.inputImagePath);
            }
            replace("${IDENTITY_STRENGTH}", std::to_string(params.identityStrength));

            node = str;
        } else if (node.is_object()) {
            for (auto& [key, value] : node.items()) {
                substitute(value);
            }
        } else if (node.is_array()) {
            for (auto& element : node) {
                substitute(element);
            }
        }
    };

    substitute(workflow);

    // For FLUX.2 Klein: prune ReferenceLatent triplets for empty style slots. Gated on
    // supportsStyleImages (currently TEXT_TO_IMAGE only) rather than just excluding EDIT_IMAGE -
    // this function hardcodes "image_1".."image_4" as the 4 STYLE slots on node "52", but
    // EDIT_IMAGE's node "52" uses image_1 as the mandatory edit-target reference and
    // CONTENT_SCENE's reuses image_1/image_2 for the subject/Scene references (see
    // pruneEmptyImageToImageBackground() below) - running this on either would silently erase
    // those non-style bindings since their paths never populate styleImage1-4Path.
    if (params.backend == GenerationBackend::FLUX_KLEIN &&
        ComfyUIManager::getPresetInfo(params.preset).supportsStyleImages) {
        pruneEmptyKleinStyleRefs(workflow, params);
    }

    if (params.preset == PresetType::LTX_MULTIPLE_SUBJECT_REFERENCE) {
        pruneEmptyMsrRefs(workflow, params);
    }

    // CONTENT_SCENE: the Scene box (image_2 on node "52") is optional - drop the node and its
    // ReferenceLatentPlus binding when nothing was dropped in it, same idea as
    // pruneEmptyKleinStyleRefs() above but for a single always-optional slot instead of 4.
    if (params.backend == GenerationBackend::FLUX_KLEIN &&
        params.preset == PresetType::CONTENT_SCENE && params.contentImagePath.empty()) {
        pruneEmptyImageToImageBackground(workflow);
    }

    // Camera Warp: wire the CameraPathEditor's result straight into CrossViewWarp (node "24")
    // as native JSON types. Always slot 1 - Camera Warp has one input video and one camera path,
    // never the hidden 4-slot LoRA UI these loraCameraN fields were originally built for (see
    // PresetType::CAMERA_WARP's own comment). Assigned directly rather than through the
    // string-placeholder engine above because several of these are booleans, and a placeholder
    // substituted as the text "true"/"false" stays a JSON string (see ${SEAMLESS_LOOP}, which
    // has this same latent issue) instead of a real bool.
    if (params.preset == PresetType::CAMERA_WARP && workflow.contains("24")) {
        auto& inp = workflow["24"]["inputs"];
        inp["azimuth"] = params.loraCameraAzimuth1;
        inp["elevation"] = params.loraCameraElevation1;
        inp["distance"] = params.loraCameraDistance1;
        inp["hfov"] = params.loraCameraHfov1;
        inp["pivot_x"] = params.loraCameraPivotX1;
        inp["pivot_y"] = params.loraCameraPivotY1;
        inp["pivot_z"] = params.loraCameraPivotZ1;
        bool hasKeyframes = !params.loraCameraKeyframes1.empty();
        std::string keyframesOut = "";
        if (hasKeyframes) {
            // The stored keyframes were captured against whatever Frames value was set when the
            // CameraPathEditor was last open. If Frames is lowered afterward without reopening
            // the editor, a keyframe placed near/at the old last frame now sits past the actual
            // clip length CrossViewWarp receives, and the node rejects the whole submission
            // ("keyframe outside of video frame range"). Drop any keyframe whose frame index no
            // longer fits within the ACTUAL frame count being sent (params.frames, already
            // snapped to LTX's 1+8n rule by buildGenerationParams()) instead of failing outright.
            try {
                nlohmann::json kfArr = nlohmann::json::parse(params.loraCameraKeyframes1);
                nlohmann::json kept = nlohmann::json::array();
                for (auto& kf : kfArr) {
                    int f = kf.value("f", 1);
                    if (f >= 1 && f <= params.frames) kept.push_back(kf);
                }
                if (!kept.empty()) keyframesOut = kept.dump();
            } catch (...) {
                keyframesOut = params.loraCameraKeyframes1;  // malformed - pass through, let the server report it
            }
        }
        // Empty (all keyframes dropped, or none were set) falls back to the static az/el/dist
        // pose above, same as the editor's own "static-camera mode" convention.
        inp["use_keyframes"] = !keyframesOut.empty();
        inp["keyframes"] = keyframesOut;
    }

    // Bust ComfyUI's execution cache for ReferenceLatentPlus on EDIT_IMAGE/CONTENT_SCENE too -
    // same reasoning as pruneEmptyKleinStyleRefs()'s own cache-bust above: a cached run's
    // conditioning can carry stale/freed GPU tensors into a fresh generation (first run after
    // (re)connect is fine, later ones decode garbage/tiled output) unless something makes each
    // run's node-52 inputs look different to ComfyUI's cache. These presets don't go through
    // pruneEmptyKleinStyleRefs() (see its own comment on why), so they need this applied directly.
    if (params.backend == GenerationBackend::FLUX_KLEIN &&
        (params.preset == PresetType::EDIT_IMAGE || params.preset == PresetType::CONTENT_SCENE) &&
        workflow.contains("52")) {
        auto ns = std::chrono::steady_clock::now().time_since_epoch().count();
        float cacheBust = 1.0f + static_cast<float>(ns % 1000) * 0.000001f;
        workflow["52"]["inputs"]["max_megapixels"] = cacheBust;
    }

    // Convert string values to integers/floats for numeric fields - ComfyUI nodes expect real
    // JSON numbers, not strings. Placeholders substitute as text (std::to_string), so any field
    // whose ComfyUI schema type is INT/FLOAT needs to be listed here or it silently reaches the
    // node as a string; some nodes' own execution happens to coerce that back (e.g. via Python's
    // duck typing) without error, others may not - not something to rely on either way.
    std::vector<std::string> intFields = {
        "width", "height", "steps", "noise_seed", "seed", "batch_size",
        "frames", "frame_count", "num_frames", "length",
        "frame_load_cap"  // VHS_LoadVideo (workflows/ltx_*/first_frame_all_frames.json, camera_warp.json)
    };
    std::vector<std::string> floatFields = {
        "strength", "attention_strength",  // LTX_* IC-LoRA guide nodes' ${CONTENT_STRENGTH}
        "strength_model",  // LTXICLoRALoaderModelOnly's ${MSR_LORA_STRENGTH}
        "image1_strength", "image2_strength", "image3_strength", "image4_strength"  // ReferenceLatentPlus
    };

    std::function<void(nlohmann::json&)> convertNumericFields = [&](nlohmann::json& node) {
        if (node.is_object()) {
            for (auto& [key, value] : node.items()) {
                if (value.is_string()) {
                    std::string str = value.get<std::string>();
                    bool looksNumeric = !str.empty() && (std::isdigit((unsigned char)str[0]) || str[0] == '-');
                    bool isIntField = std::find(intFields.begin(), intFields.end(), key) != intFields.end();
                    bool isFloatField = std::find(floatFields.begin(), floatFields.end(), key) != floatFields.end();
                    if (isIntField && looksNumeric) {
                        try { value = std::stoi(str); } catch (...) {}
                    } else if (isFloatField && looksNumeric) {
                        try { value = std::stof(str); } catch (...) {}
                    }
                } else if (value.is_object() || value.is_array()) {
                    convertNumericFields(value);
                }
            }
        } else if (node.is_array()) {
            for (auto& element : node) {
                convertNumericFields(element);
            }
        }
    };

    convertNumericFields(workflow);

    // Debug: print the BatchPromptSchedule text after substitution
    if (workflow.contains("4") && workflow["4"].contains("inputs") &&
        workflow["4"]["inputs"].contains("text")) {
        std::cout << "[ComfyUIManager] BatchPromptSchedule text: "
                  << workflow["4"]["inputs"]["text"].dump() << std::endl;
    }
}

void ComfyUIManager::substituteNode(nlohmann::json& node, const std::string& key,
                                     const GenerationParams& params) {
    // Substitute specific node values based on key
    // Implementation depends on workflow structure
}

void ComfyUIManager::pruneEmptyMsrRefs(nlohmann::json& workflow,
                                        const GenerationParams& params) {
    // Node IDs matching workflows/ltx_*/multiple_subject_reference.json:
    //   LoadImage: 31-35 (REF 1-5), LiconMSR: 21
    //
    // LiconMSR's inputs are "1".."4" (optional subjects) plus "background", always last in its
    // fixed 1 -> 2 -> 3 -> 4 -> background frame order. Box 5 is always the background; the
    // filled boxes among REF 1-4 are used sequentially in box order (gaps skipped, so REF 1 +
    // REF 3 behaves the same as REF 1 + REF 2) and fill "1".."4" in order. The node itself
    // refuses to run without a background (it raises "background input is required"), so an empty
    // box 5 is replaced by node 36, a blank white EmptyImage.
    const std::string loadIds[5] = {"31", "32", "33", "34", "35"};
    const std::string* paths[5] = {&params.styleImage1Path, &params.styleImage2Path,
                                    &params.styleImage3Path, &params.styleImage4Path,
                                    &params.styleImage5Path};

    std::vector<std::string> subjectIds;
    // "Figure N: ..." block for Prompt Relay's global_prompt (node "4"): one line per filled box in
    // the same order the images reach the LiconMSR node - subjects as Figure 1..n, then the
    // background as Figure n+1 - matching the model card's own prompt format.
    std::string figures;
    auto trim = [](const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return std::string();
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    };
    int figureNr = 0;
    const bool blankBackground = paths[4]->empty();
    for (int i = 0; i < 5; i++) {
        if (paths[i]->empty()) {
            workflow.erase(loadIds[i]);
            if (i < 4) continue;
        } else if (i < 4) {
            subjectIds.push_back(loadIds[i]);
        }
        figureNr++;
        std::string desc = trim(params.msrDescriptions[i]);
        if (i == 4 && blankBackground && desc.empty()) desc = "plain white background.";
        if (!figures.empty()) figures += "\n";
        figures += "Figure " + std::to_string(figureNr) + ": " + desc;
    }
    if (!blankBackground) workflow.erase("36");

    // Switch: Prompt Relay (kijai's PromptRelayEncode, node "4" in the workflow JSON) vs. a plain
    // CLIPTextEncode of the same text. Prompt Relay was suspected of cutting the IC-LoRA
    // references off from the scene prompt (its attention matrix also spans the guide tokens) but
    // testing showed it wasn't the cause - the LoRA just needs photorealistic reference images
    // and handles illustration-style ones poorly. Kept on; set to false to compare.
    static constexpr bool kMsrUsePromptRelay = true;

    if (workflow.contains("4") && workflow["4"].value("class_type", "") == "PromptRelayEncode") {
        auto& relay = workflow["4"]["inputs"];
        // local_prompts is "|"-separated into temporal segments; the whole scene prompt is one
        // segment here, so a literal "|" typed by the user must not split it
        std::string scene = params.prompt;
        std::replace(scene.begin(), scene.end(), '|', ',');
        if (kMsrUsePromptRelay) {
            relay["global_prompt"] = figures;
            relay["local_prompts"] = scene;
        } else {
            // Node "4" has two outputs (patched model [0], conditioning [1]); as a plain
            // CLIPTextEncode it only has conditioning [0], so re-point every consumer: the model
            // goes straight to the LoRA loader ("20") and the conditioning moves to output 0.
            for (auto& [nodeId, node] : workflow.items()) {
                if (nodeId == "4" || !node.is_object() || !node.contains("inputs")) continue;
                for (auto& [inKey, inVal] : node["inputs"].items()) {
                    if (!inVal.is_array() || inVal.size() != 2 || !inVal[0].is_string() ||
                        inVal[0].get<std::string>() != "4") continue;
                    if (inVal[1] == 0) inVal = nlohmann::json::array({"20", 0});
                    else inVal = nlohmann::json::array({"4", 0});
                }
            }
            workflow["4"] = {
                {"class_type", "CLIPTextEncode"},
                {"inputs", {{"clip", nlohmann::json::array({"2", 0})},
                            {"text", figures + "\n" + scene}}},
                {"_meta", {{"title", "Positive Prompt"}}}
            };
        }
    }

    if (!workflow.contains("21")) return;
    auto& inp = workflow["21"]["inputs"];
    for (const char* key : {"1", "2", "3", "4"}) inp.erase(key);

    // LiconMSR's frame_count is a COMBO of 17,25,...,65 (1+8n) - any other value fails ComfyUI's
    // validation ("Value not in list"). It must also not exceed the video latent's length (the
    // IC-LoRA guide node asserts on that), so follow the Frames slider, rounded down to 1+8n and
    // clamped to the combo's range; longer videos just get a 65-frame reference.
    int refFrames = std::min(params.frames, 65);
    refFrames = ((refFrames - 1) / 8) * 8 + 1;
    inp["frame_count"] = std::max(refFrames, 17);

    for (size_t i = 0; i < subjectIds.size(); i++) {
        inp[std::to_string(i + 1)] = nlohmann::json::array({subjectIds[i], 0});
    }
    // "background" is wired to node 35 (the BACKGROUND box) in the workflow JSON
    if (blankBackground) inp["background"] = nlohmann::json::array({"36", 0});
}

void ComfyUIManager::pruneEmptyKleinStyleRefs(nlohmann::json& workflow,
                                               const GenerationParams& params) {
    // Node IDs matching workflows/flux2klein/text_to_image.json:
    //   LoadImage: 40,43,46,49 (style 1-4), 60,61,62,63 (style 5-8), 64,65 (style 9-10)
    //   ReferenceLatentPlus chain: 52 (1-4) -> 53 (5-8) -> 54 (9-10)
    //   KSampler: 18
    //
    // ReferenceLatentPlus itself caps at 4 image inputs, so FLUX.2's real 10-image
    // multi-reference limit needs 3 chained instances, each feeding its own output
    // conditioning into the next one's "conditioning" input (confirmed against the
    // node's source: it extends the incoming conditioning via
    // node_helpers.conditioning_set_values rather than discarding it, and ComfyUI's
    // own official FLUX.2 multi-reference example is itself just more of these
    // reference nodes chained the same way). A group with nothing dropped in any of
    // its slots gets its whole node dropped, and the *next* active group's
    // conditioning input is re-pointed past it (to whichever node was last active,
    // or all the way back to FluxGuidance "15" if nothing before it was active
    // either).
    //
    // image_1 is a REQUIRED input on ReferenceLatentPlus (confirmed against the
    // node's own INPUT_TYPES); image_2-4 are optional. So slots can't just be erased
    // in place per their own UI number - e.g. filling ref 10 but not ref 9 would
    // leave node 54 with image_2 connected and image_1 missing, which ComfyUI
    // rejects at validation ("Required input is missing: image_1"). Instead, all
    // active (non-empty) refs across all 10 UI boxes are compacted, in UI order,
    // into the chain's image_1.. slots (4 for node 52, 4 for node 53, 2 for node
    // 54) - so *which* UI box a reference came from never matters, only that
    // active ones always fill each active node from image_1 upward with no gaps.

    struct StyleSlot {
        std::string loadId;
        std::string path;
        float strength;
    };

    std::vector<StyleSlot> allSlots = {
        {"40", params.styleImage1Path,  params.styleImage1Strength},
        {"43", params.styleImage2Path,  params.styleImage2Strength},
        {"46", params.styleImage3Path,  params.styleImage3Strength},
        {"49", params.styleImage4Path,  params.styleImage4Strength},
        {"60", params.styleImage5Path,  params.styleImage5Strength},
        {"61", params.styleImage6Path,  params.styleImage6Strength},
        {"62", params.styleImage7Path,  params.styleImage7Strength},
        {"63", params.styleImage8Path,  params.styleImage8Strength},
        {"64", params.styleImage9Path,  params.styleImage9Strength},
        {"65", params.styleImage10Path, params.styleImage10Strength},
    };

    // Drop every empty slot's own LoadImage node up front. Compaction below only
    // ever wires active slots into image_N positions, so an erased node is never
    // referenced from anywhere in the chain.
    std::vector<StyleSlot> active;
    for (auto& slot : allSlots) {
        if (slot.path.empty()) {
            workflow.erase(slot.loadId);
        } else {
            active.push_back(slot);
        }
    }

    struct RefGroup { std::string nodeId; int maxSlots; };
    std::vector<RefGroup> groups = { {"52", 4}, {"53", 4}, {"54", 2} };

    std::string lastActiveNode = "15";  // FluxGuidance - chain base if nothing is active at all
    bool anyActiveOverall = false;
    size_t nextActiveIdx = 0;

    for (auto& group : groups) {
        int filled = 0;
        if (workflow.contains(group.nodeId)) {
            auto& inp = workflow[group.nodeId]["inputs"];
            for (int slotNum = 1; slotNum <= group.maxSlots; slotNum++) {
                std::string imageKey  = "image_" + std::to_string(slotNum);
                std::string imgPrefix = "image"  + std::to_string(slotNum);
                if (nextActiveIdx < active.size()) {
                    const auto& slot = active[nextActiveIdx++];
                    inp[imageKey] = nlohmann::json::array({slot.loadId, 0});
                    inp[imgPrefix + "_strength"]      = slot.strength;
                    inp[imgPrefix + "_start_percent"] = 0.0f;
                    inp[imgPrefix + "_end_percent"]   = 1.0f;
                    inp[imgPrefix + "_face"]          = false;
                    inp[imgPrefix + "_background"]    = false;
                    filled++;
                } else {
                    inp.erase(imageKey);
                    inp.erase(imgPrefix + "_strength");
                    inp.erase(imgPrefix + "_start_percent");
                    inp.erase(imgPrefix + "_end_percent");
                    inp.erase(imgPrefix + "_face");
                    inp.erase(imgPrefix + "_background");
                }
            }
        }

        if (filled > 0 && workflow.contains(group.nodeId)) {
            anyActiveOverall = true;
            // Re-point this group's own conditioning input at whatever the last
            // active node actually was - may skip past an earlier, now-erased group.
            workflow[group.nodeId]["inputs"]["conditioning"] = nlohmann::json::array({lastActiveNode, 0});
            lastActiveNode = group.nodeId;
        } else {
            // Whole group unused - drop its ReferenceLatentPlus node entirely.
            workflow.erase(group.nodeId);
        }
    }

    // Bust ComfyUI's execution cache for ReferenceLatentPlus: cached conditioning
    // from a previous EWOCvj2 session may have stale/freed GPU tensors, producing
    // a near-zero (dull brown) latent at high strength. Varying max_megapixels
    // by a tiny epsilon changes the node's input hash, forcing fresh execution.
    // Applied to whichever group node ended up last in the (possibly shortened) chain.
    if (anyActiveOverall && workflow.contains(lastActiveNode)) {
        auto ns = std::chrono::steady_clock::now().time_since_epoch().count();
        float cacheBust = 1.0f + static_cast<float>(ns % 1000) * 0.000001f;
        workflow[lastActiveNode]["inputs"]["max_megapixels"] = cacheBust;
    }

    // Update KSampler positive; model always from UnetLoader "12"
    if (workflow.contains("18")) {
        workflow["18"]["inputs"]["model"] = nlohmann::json::array({"12", 0});
        workflow["18"]["inputs"]["positive"] = nlohmann::json::array({lastActiveNode, 0});
    }
}

// CONTENT_SCENE's Scene reference (workflows/flux2klein/content_scene.json's LoadImage "36" ->
// ReferenceLatentPlus "52" image_2) is optional - called only when params.contentImagePath is
// empty, i.e. nothing was dropped in the reused Content box.
void ComfyUIManager::pruneEmptyImageToImageBackground(nlohmann::json& workflow) {
    workflow.erase("36");
    if (workflow.contains("52")) {
        auto& inp = workflow["52"]["inputs"];
        for (const char* key : {"image_2", "image2_strength", "image2_start_percent",
                                 "image2_end_percent", "image2_face", "image2_background"}) {
            inp.erase(key);
        }
    }
}

void ComfyUIManager::applyPresetDefaults(GenerationParams& params) {
    const auto& info = getPresetInfo(params.preset);

    // Apply defaults if not set
    if (params.frames == 0) params.frames = info.defaultFrames;
    if (params.width == 0) params.width = info.defaultWidth;
    if (params.height == 0) params.height = info.defaultHeight;
    if (params.fps == 0.0f) params.fps = info.defaultFPS;

    // Backend-specific validation
    if (params.backend == GenerationBackend::LTX_BF16 || params.backend == GenerationBackend::LTX_NVFP4 ||
               params.backend == GenerationBackend::LTX_GGUF) {
        // LTX-2.5 requires frame count to be 1 + a multiple of 8 (also snapped
        // client-side in VideoGenRoom::buildGenerationParams(), but this is the
        // authoritative last-mile check)
        int n = std::max(0, (params.frames - 1) / 8);
        params.frames = 1 + 8 * n;

        // LTX-2.5's latent grid steps in multiples of 32
        params.width = ((params.width + 16) / 32) * 32;
        params.height = ((params.height + 16) / 32) * 32;
        if (params.width < 64) params.width = 64;
        if (params.height < 64) params.height = 64;
    }

    // Generate output path if not set
    if (params.outputPath.empty()) {
        params.outputPath = generateOutputPath(params);
    }
}

void ComfyUIManager::addControlNet(nlohmann::json& workflow,
                                    const GenerationParams& params) {
    // Add ControlNet nodes to workflow
    // Implementation depends on workflow structure
}

void ComfyUIManager::addIPAdapter(nlohmann::json& workflow,
                                   const GenerationParams& params) {
    // Add IPAdapter nodes for style transfer (future implementation)
}

void ComfyUIManager::setupSeamlessLoop(nlohmann::json& workflow, bool enable) {
    // Configure seamless looping (future implementation)
}

void ComfyUIManager::setupBeatSync(nlohmann::json& workflow,
                                    const GenerationParams& params) {
    // Calculate frame count based on BPM
    // Adjust seed changes to align with beats
    float beatsPerSecond = params.bpm / 60.0f;
    float framesPerBeat = params.fps / beatsPerSecond;

    // Ensure frame count aligns to bars
    int framesPerBar = static_cast<int>(framesPerBeat * 4);  // 4 beats per bar
    int targetFrames = framesPerBar * params.barLength;

    // Update workflow with calculated values
}

// ============================================================================
// Private Methods - Utility
// ============================================================================

void ComfyUIManager::updateProgress(const GenerationProgress& newProgress) {
    {
        std::lock_guard<std::mutex> lock(progressMutex);
        progress = newProgress;
    }

    if (progressCallback) {
        progressCallback(newProgress);
    }
}

std::string ComfyUIManager::generateOutputPath(const GenerationParams& params) {
    // Generate unique output filename
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()).count();

    std::string presetName = presetToString(params.preset);
    std::replace(presetName.begin(), presetName.end(), ' ', '_');
    std::transform(presetName.begin(), presetName.end(), presetName.begin(), ::tolower);

    std::string filename = presetName + "_" + std::to_string(timestamp);

    if (params.seed >= 0) {
        filename += "_s" + std::to_string(params.seed);
    }

    filename += "." + params.outputFormat;

    return config.outputDir + "/" + filename;
}

std::string ComfyUIManager::generateClientId() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 15);

    const char* hex = "0123456789abcdef";
    std::string uuid;
    for (int i = 0; i < 32; i++) {
        if (i == 8 || i == 12 || i == 16 || i == 20) {
            uuid += '-';
        }
        uuid += hex[dis(gen)];
    }
    return uuid;
}
