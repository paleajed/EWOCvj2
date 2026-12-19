/**
 * videogenroom.cpp
 *
 * UI room for ComfyUI-based video and image generation
 *
 * License: GPL3
 */

#if defined(WIN32) && !defined(__linux__)
#define WINDOWS
#elif defined(__linux__) && !defined(WIN32)
#define POSIX
#define LINUX
#elif defined(__APPLE__)
#define POSIX
#define MACOS
#endif

#ifndef USE_GLES
#include "GL/glew.h"
#include "GL/gl.h"
#define FREEGLUT_STATIC
#define _LIB
#define FREEGLUT_LIB_PRAGMAS 0
#include "GL/freeglut.h"
#endif

#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <chrono>
#include <functional>

#include "ImageLoader.h"

#include "program.h"
#include "videogenroom.h"
#include "BeatDetektor.h"
#include "ComfyUIInstaller.h"
#include "VideoUpscaler.h"

// FFmpeg includes for HAP encoding
extern "C" {
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libswscale/swscale.h"
#include "libavutil/avutil.h"
#include "libavutil/pixfmt.h"
#include "libavutil/opt.h"
#include "libavutil/imgutils.h"
#include "libavutil/pixdesc.h"

// true if the image has any pixel that isn't fully opaque (decides between HAP and HAP Alpha)
static bool image_has_alpha(const std::string& path) {
    int w, h;
    auto pixels = ImageLoader::loadImageRGBA(path, &w, &h);
    for (size_t i = 3; i < pixels.size(); i += 4) {
        if (pixels[i] != 255) return true;
    }
    return false;
}
}

// Forward declarations
void enddrag();
static void processPendingOutput(VideoGenRoom* room);

// The old 4-slot LoRA dropdown/install/browse/control-content-box UI has been superseded by
// baked-per-preset LTX workflows (LTX_FIRST_FRAME_EDIT/LTX_CHARACTER_RETENTION/LTX_CUTOUT_GUIDES
// and their workflows/ltx_*/*.json) - kept in place, just switched off here, rather than deleted,
// in case a future LoRA needs the general per-slot mechanism again. Flip this back to true to
// revive it; nothing else needs to change.
static constexpr bool kEnableLegacyLoraSlotsUI = false;

// ComfyUI server process tracking
static bool comfyUIServerStarted = false;
static bool comfyUIServerStartAttempted = false;
static bool comfyUIPipInstalled = false;
#ifdef _WIN32
static HANDLE comfyUIProcessHandle = NULL;
#endif

// ============================================================================
// ComfyUI process throttling — suspend/resume to protect main mix fps
// ============================================================================
bool comfyUIThrottleEnabled = true;

#ifdef _WIN32
static bool comfyUISuspended = false;
typedef LONG (NTAPI *NtSuspendProcessFn)(HANDLE);
typedef LONG (NTAPI *NtResumeProcessFn)(HANDLE);
static NtSuspendProcessFn fnNtSuspendProcess = nullptr;
static NtResumeProcessFn  fnNtResumeProcess  = nullptr;

static void loadNtThrottleFuncs() {
    if (fnNtSuspendProcess) return;
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (ntdll) {
        fnNtSuspendProcess = (NtSuspendProcessFn)GetProcAddress(ntdll, "NtSuspendProcess");
        fnNtResumeProcess  = (NtResumeProcessFn) GetProcAddress(ntdll, "NtResumeProcess");
    }
}
#endif

void throttleComfyUIProcess(bool suspend) {
#ifdef _WIN32
    if (comfyUIProcessHandle == NULL) return;
    loadNtThrottleFuncs();
    if (!fnNtSuspendProcess || !fnNtResumeProcess) return;
    if (suspend && !comfyUISuspended) {
        fnNtSuspendProcess(comfyUIProcessHandle);
        comfyUISuspended = true;
    } else if (!suspend && comfyUISuspended) {
        fnNtResumeProcess(comfyUIProcessHandle);
        comfyUISuspended = false;
    }
#endif
}

// ============================================================================
// Helper: Run command without console window (Windows)
// ============================================================================

#ifdef _WIN32
/**
 * Run a command silently without showing a console window
 * @param cmd Command to run
 * @param output Output from the command (stdout + stderr)
 * @param exitCode Exit code from the process
 * @param waitForCompletion If true, wait for process to finish
 * @return true if process was created successfully
 */
static bool runCommandHidden(const std::string& cmd, std::string* output = nullptr,
                              int* exitCode = nullptr, bool waitForCompletion = true) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    HANDLE hReadPipe = NULL, hWritePipe = NULL;

    // Only create pipes if we need output
    if (output) {
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
            return false;
        }
        SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);
    }

    // Use STARTUPINFOEXA + PROC_THREAD_ATTRIBUTE_HANDLE_LIST so only the pipe
    // write-handle is inherited by the child — not every open handle in the process.
    // Passing bInheritHandles=TRUE without an explicit list causes ALL inheritable
    // handles (including temp files opened on other threads) to be inherited,
    // which prevents DeleteFileW from succeeding until the child exits.
    STARTUPINFOEXA siex;
    ZeroMemory(&siex, sizeof(siex));
    siex.StartupInfo.cb = sizeof(siex);
    siex.StartupInfo.dwFlags = STARTF_USESHOWWINDOW;
    siex.StartupInfo.wShowWindow = SW_HIDE;

    if (output) {
        siex.StartupInfo.hStdError  = hWritePipe;
        siex.StartupInfo.hStdOutput = hWritePipe;
        siex.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
    }

    LPPROC_THREAD_ATTRIBUTE_LIST attrList = NULL;
    DWORD createFlags = CREATE_NO_WINDOW;
    BOOL bInherit = FALSE;

    if (output && hWritePipe) {
        SIZE_T attrSize = 0;
        InitializeProcThreadAttributeList(NULL, 1, 0, &attrSize);
        attrList = (LPPROC_THREAD_ATTRIBUTE_LIST)malloc(attrSize);
        if (attrList && InitializeProcThreadAttributeList(attrList, 1, 0, &attrSize)) {
            HANDLE handles[] = { hWritePipe };
            UpdateProcThreadAttribute(attrList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      handles, sizeof(handles), NULL, NULL);
            siex.lpAttributeList = attrList;
            createFlags |= EXTENDED_STARTUPINFO_PRESENT;
            bInherit = TRUE;
        }
    }

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::string cmdCopy = cmd;

    if (!CreateProcessA(NULL, (LPSTR)cmdCopy.c_str(), NULL, NULL, bInherit,
                        createFlags, NULL, NULL, (LPSTARTUPINFOA)&siex, &pi)) {
        if (attrList) { DeleteProcThreadAttributeList(attrList); free(attrList); }
        if (hReadPipe) CloseHandle(hReadPipe);
        if (hWritePipe) CloseHandle(hWritePipe);
        return false;
    }

    if (attrList) { DeleteProcThreadAttributeList(attrList); free(attrList); }
    if (hWritePipe) CloseHandle(hWritePipe);

    if (output) {
        output->clear();
        char buffer[256];
        DWORD bytesRead;
        while (ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            *output += buffer;
        }
        CloseHandle(hReadPipe);
    }

    if (waitForCompletion) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        if (exitCode) {
            DWORD dwExitCode;
            GetExitCodeProcess(pi.hProcess, &dwExitCode);
            *exitCode = static_cast<int>(dwExitCode);
        }
        CloseHandle(pi.hProcess);
    } else {
        // Return process handle for background processes
        if (exitCode) *exitCode = 0;
    }

    CloseHandle(pi.hThread);
    return true;
}

/**
 * Launch a background process without console window
 * @param cmd Command to run
 * @param workingDir Working directory (optional)
 * @param outProcessHandle Output: process handle for later termination
 * @return true if process was created successfully
 */
static HANDLE comfyUILogHandle = INVALID_HANDLE_VALUE;

static bool launchProcessHidden(const std::string& cmd, const std::string& workingDir,
                                 HANDLE* outProcessHandle) {
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    std::string cmdCopy = cmd;
    const char* workDir = workingDir.empty() ? NULL : workingDir.c_str();

    // Redirect stdout/stderr to a log file so we can parse progress
    std::string logPath = mainprogram->temppath + "/comfyui_output.log";
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    comfyUILogHandle = CreateFileA(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    // Use STARTUPINFOEXA + PROC_THREAD_ATTRIBUTE_HANDLE_LIST so only comfyUILogHandle
    // is inherited by the ComfyUI child — not every open handle in the process.
    STARTUPINFOEXA siex;
    ZeroMemory(&siex, sizeof(siex));
    siex.StartupInfo.cb = sizeof(siex);

    LPPROC_THREAD_ATTRIBUTE_LIST attrList = NULL;
    BOOL bInherit = FALSE;

    if (comfyUILogHandle != INVALID_HANDLE_VALUE) {
        siex.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        siex.StartupInfo.hStdOutput = comfyUILogHandle;
        siex.StartupInfo.hStdError  = comfyUILogHandle;
        siex.StartupInfo.hStdInput  = NULL;

        SIZE_T attrSize = 0;
        InitializeProcThreadAttributeList(NULL, 1, 0, &attrSize);
        attrList = (LPPROC_THREAD_ATTRIBUTE_LIST)malloc(attrSize);
        if (attrList && InitializeProcThreadAttributeList(attrList, 1, 0, &attrSize)) {
            HANDLE handles[] = { comfyUILogHandle };
            UpdateProcThreadAttribute(attrList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      handles, sizeof(handles), NULL, NULL);
            siex.lpAttributeList = attrList;
            bInherit = TRUE;
        }
    } else {
        siex.StartupInfo.dwFlags = STARTF_USESHOWWINDOW;
        siex.StartupInfo.wShowWindow = SW_SHOW;
    }

    // Force unbuffered Python output so tqdm progress appears in the log file immediately
    SetEnvironmentVariableA("PYTHONUNBUFFERED", "1");

    if (!CreateProcessA(NULL, (LPSTR)cmdCopy.c_str(), NULL, NULL, bInherit,
                        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, NULL, workDir,
                        (LPSTARTUPINFOA)&siex, &pi)) {
        DWORD err = GetLastError();
        std::cerr << "[VideoGenRoom] CreateProcess failed with error: " << err << std::endl;
        if (attrList) { DeleteProcThreadAttributeList(attrList); free(attrList); }
        if (comfyUILogHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(comfyUILogHandle);
            comfyUILogHandle = INVALID_HANDLE_VALUE;
        }
        return false;
    }

    if (attrList) { DeleteProcThreadAttributeList(attrList); free(attrList); }

    std::cerr << "[VideoGenRoom] Process created with PID: " << pi.dwProcessId << std::endl;
    std::cerr << "[VideoGenRoom] Log file: " << logPath << std::endl;

    if (outProcessHandle) {
        *outProcessHandle = pi.hProcess;
    } else {
        CloseHandle(pi.hProcess);
    }
    CloseHandle(pi.hThread);
    return true;
}
#endif

// Stop ComfyUI server and Python processes
void deleteHistoryItemOutputFiles(const std::string& path) {
    namespace fs = std::filesystem;
    // Delete the video/image file
    if (!path.empty() && fs::exists(path) && fs::is_regular_file(path)) {
        std::error_code ec;
        fs::remove(path, ec);
    }
    // Delete the frames directory — same name as the file but without extension
    fs::path framesDir = fs::path(path).parent_path() / fs::path(path).stem();
    if (fs::exists(framesDir) && fs::is_directory(framesDir)) {
        std::error_code ec;
        fs::remove_all(framesDir, ec);
    }
}

void stopComfyUIServer() {
    if (!comfyUIServerStarted) {
        return;
    }

    std::cerr << "[VideoGenRoom] Stopping ComfyUI server..." << std::endl;

#ifdef _WIN32
    // Close the log file handle first — child processes inherited it and
    // won't fully terminate while the parent still holds it open
    if (comfyUILogHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(comfyUILogHandle);
        comfyUILogHandle = INVALID_HANDLE_VALUE;
    }

    // Ensure process is not suspended before we kill it
    throttleComfyUIProcess(false);

    // Kill the process tree (/T = tree, kills all child processes too)
    if (comfyUIProcessHandle != NULL) {
        DWORD pid = GetProcessId(comfyUIProcessHandle);
        if (pid != 0) {
            std::string killCmd = "taskkill /F /T /PID " + std::to_string(pid) + " >nul 2>&1";
            runCommandHidden(killCmd);
        }
        TerminateProcess(comfyUIProcessHandle, 0);
        CloseHandle(comfyUIProcessHandle);
        comfyUIProcessHandle = NULL;
    }

    // No kill-by-port fallback here: the port may belong to the user's own ComfyUI (Desktop). We only
    // kill the process tree we launched (above).
#else
    // On Linux/Mac, use pkill to find and kill the process
    if (!ComfyUILocation::isExternal(mainprogram->programData + "/EWOCvj2/ComfyUI")) {
        system("pkill -f 'python.*ComfyUI.*main.py' 2>/dev/null");
        system("pkill -f 'python3.*ComfyUI.*main.py' 2>/dev/null");
    }

    // Kill only what listens on OUR port
    system(("fuser -k " + std::to_string(ComfyUILocation::serverPort()) + "/tcp 2>/dev/null").c_str());
#endif

    comfyUIServerStarted = false;
    comfyUIServerStartAttempted = false;  // Allow restart later
    std::cerr << "[VideoGenRoom] ComfyUI server stopped" << std::endl;
}

// ============================================================================
// Letterbox Drawing Helper
// ============================================================================

/**
 * Draw a texture in letterbox/pillarbox style within a box
 * Maintains aspect ratio with black bars as needed
 *
 * @param box The bounding box to draw within
 * @param tex The texture to draw
 * @param texWidth Actual width of the texture
 * @param texHeight Actual height of the texture
 */
static void draw_box_letterbox(Boxx* box, GLuint tex, int texWidth, int texHeight) {
    if (!box || tex == (GLuint)-1 || texWidth <= 0 || texHeight <= 0) {
        draw_box(box, tex);
        return;
    }

    float boxX = box->vtxcoords->x1;
    float boxY = box->vtxcoords->y1;
    float boxW = box->vtxcoords->w;
    float boxH = box->vtxcoords->h;

    // Account for screen aspect ratio - GL coords don't map 1:1 to pixels
    float screenAspect = (float)glob->w / (float)glob->h;

    // Calculate aspect ratios
    float texAspect = (float)texWidth / (float)texHeight;
    float boxAspect = boxW / boxH;

    // Box aspect in actual pixels (not GL coords)
    float boxPixelAspect = boxAspect * screenAspect;

    float drawX, drawY, drawW, drawH;

    if (texAspect > boxPixelAspect) {
        // Texture is wider than box - letterbox (black bars top/bottom)
        drawW = boxW;
        drawH = boxW * screenAspect / texAspect;
        drawX = boxX;
        drawY = boxY + (boxH - drawH) / 2.0f;
    } else {
        // Texture is taller than box - pillarbox (black bars left/right)
        drawH = boxH;
        drawW = boxH * texAspect / screenAspect;
        drawX = boxX + (boxW - drawW) / 2.0f;
        drawY = boxY;
    }

    // Draw black background first
    draw_box(black, black, boxX, boxY, boxW, boxH, -1);

    // Draw texture with letterbox coordinates
    draw_box(nullptr, nullptr, drawX, drawY, drawW, drawH, tex);
}

// ============================================================================
// HAP Encoding from Frame Sequence
// ============================================================================

/**
 * Encode a sequence of PNG frames to HAP video format
 *
 * @param framesDir Directory containing PNG frames (frame_00001.png, frame_00002.png, etc.)
 * @param outputPath Output path for the .mov file
 * @param fps Frame rate for the output video
 * @param progressCallback Optional callback for progress updates (0.0-1.0)
 * @return true on success, false on failure
 */
// FFmpeg 7.1+ deprecated AVCodec::pix_fmts (now NULL on modern builds) in
// favor of avcodec_get_supported_config() — dereferencing pix_fmts[0]
// directly crashes on current ffmpeg. Query the new API when available,
// falling back to the legacy field for older ffmpeg where it's populated.
static enum AVPixelFormat first_supported_pix_fmt(const AVCodec *codec, enum AVPixelFormat fallback) {
#if LIBAVCODEC_VERSION_MAJOR >= 61
    const void *configs = nullptr;
    if (avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0, &configs, nullptr) == 0 && configs) {
        return ((const enum AVPixelFormat*)configs)[0];
    }
#else
    if (codec->pix_fmts) return codec->pix_fmts[0];
#endif
    return fallback;
}

static bool hapEncodeFrames(const std::string& framesDir,
                            const std::string& outputPath,
                            float fps,
                            std::function<void(float)> progressCallback = nullptr) {
    std::cerr << "[HAP Encode] Starting frame-to-HAP encoding" << std::endl;
    std::cerr << "[HAP Encode] Frames dir: " << framesDir << std::endl;
    std::cerr << "[HAP Encode] Output: " << outputPath << std::endl;
    std::cerr << "[HAP Encode] FPS: " << fps << std::endl;

    // Collect and sort frame files
    std::vector<std::string> framePaths;
    for (const auto& entry : std::filesystem::directory_iterator(framesDir)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                framePaths.push_back(entry.path().string());
            }
        }
    }

    if (framePaths.empty()) {
        std::cerr << "[HAP Encode] No frames found in " << framesDir << std::endl;
        return false;
    }

    std::sort(framePaths.begin(), framePaths.end());
    int numFrames = (int)framePaths.size();
    std::cerr << "[HAP Encode] Found " << numFrames << " frames" << std::endl;

    // Load first frame to get dimensions
    int srcWidth, srcHeight;
    if (!ImageLoader::getImageDimensions(framePaths[0], &srcWidth, &srcHeight)) {
        std::cerr << "[HAP Encode] Failed to load first frame: " << framePaths[0] << std::endl;
        return false;
    }

    std::cerr << "[HAP Encode] Frame dimensions: " << srcWidth << "x" << srcHeight << std::endl;

    // Find HAP encoder
    const AVCodec* codec = avcodec_find_encoder_by_name("hap");
    if (!codec) {
        std::cerr << "[HAP Encode] HAP codec not found - ffmpeg compiled without snappy support" << std::endl;
        return false;
    }

    // Setup encoder context
    AVCodecContext* c = avcodec_alloc_context3(codec);
    if (!c) {
        std::cerr << "[HAP Encode] Failed to allocate codec context" << std::endl;
        return false;
    }

    // HAP alignment requirements: width multiple of 32, height multiple of 4
    int rem = srcWidth % 32;
    c->width = srcWidth + (32 - rem) * (rem > 0);
    rem = srcHeight % 4;
    c->height = srcHeight + (4 - rem) * (rem > 0);

    // Use simple integer time_base: 1 tick per frame
    int fpsInt = (int)(fps + 0.5f);  // Round to nearest integer
    if (fpsInt <= 0) fpsInt = 24;
    c->time_base = {1, fpsInt};
    c->framerate = {fpsInt, 1};
    c->pix_fmt = first_supported_pix_fmt(codec, AV_PIX_FMT_RGBA);  // HAP uses RGBA or similar

    // Force Snappy compression: compressor value is the high nibble of section type
    // Range is [160-176] = [0xA0-0xB0]: 160/0xA0=none, 176/0xB0=snappy
    // 0xB0 (176) + 0x0B (DXT1) = 0xBB (187) = Snappy-compressed DXT1
    AVDictionary* opts = nullptr;
    av_dict_set_int(&opts, "compressor", 0xB0, 0);  // 176 = Snappy compression
    // frames with transparency are encoded to HAP Alpha (DXT5) so the alpha is kept
    if (image_has_alpha(framePaths[0])) av_dict_set(&opts, "format", "hap_alpha", 0);

    int openRet = avcodec_open2(c, codec, &opts);
    av_dict_free(&opts);

    if (openRet < 0) {
        std::cerr << "[HAP Encode] Failed to open HAP encoder" << std::endl;
        avcodec_free_context(&c);
        return false;
    }

    // Setup output format context
    AVFormatContext* dest = nullptr;
    avformat_alloc_output_context2(&dest, av_guess_format("mov", nullptr, "video/mov"),
                                   nullptr, outputPath.c_str());
    if (!dest) {
        std::cerr << "[HAP Encode] Failed to allocate output context" << std::endl;
        avcodec_free_context(&c);
        return false;
    }

    AVStream* destStream = avformat_new_stream(dest, codec);
    destStream->time_base = c->time_base;
    destStream->r_frame_rate = c->framerate;
    avcodec_parameters_from_context(destStream->codecpar, c);

    if (avio_open(&dest->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0) {
        std::cerr << "[HAP Encode] Failed to open output file" << std::endl;
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    if (avformat_write_header(dest, nullptr) < 0) {
        std::cerr << "[HAP Encode] Failed to write header" << std::endl;
        avio_close(dest->pb);
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    // Allocate frame for encoding
    AVFrame* frame = av_frame_alloc();
    frame->format = c->pix_fmt;
    frame->width = c->width;
    frame->height = c->height;

    // Setup color space converter (RGBA -> HAP format)
    SwsContext* swsCtx = sws_getContext(
        srcWidth, srcHeight, AV_PIX_FMT_RGBA,
        c->width, c->height, c->pix_fmt,
        SWS_BILINEAR, nullptr, nullptr, nullptr);

    if (!swsCtx) {
        std::cerr << "[HAP Encode] Failed to create SwsContext" << std::endl;
        av_frame_free(&frame);
        avio_close(dest->pb);
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    int frameIdx = 0;
    bool success = true;

    // Process each frame
    for (const auto& framePath : framePaths) {
        int imgW, imgH;
        auto imagePixels = ImageLoader::loadImageRGBA(framePath, &imgW, &imgH);
        if (imagePixels.empty()) {
            std::cerr << "[HAP Encode] Failed to load frame: " << framePath << std::endl;
            continue;
        }

        // Allocate frame data
        if (av_image_alloc(frame->data, frame->linesize,
                          c->width, c->height, c->pix_fmt, 32) < 0) {
            std::cerr << "[HAP Encode] Failed to allocate frame data" << std::endl;
            success = false;
            break;
        }

        // Setup source pointers for sws_scale
        const uint8_t* srcData[4] = { imagePixels.data(), nullptr, nullptr, nullptr };
        int srcLinesize[4] = { srcWidth * 4, 0, 0, 0 };

        // Convert RGBA to HAP format
        sws_scale(swsCtx, srcData, srcLinesize, 0, srcHeight, frame->data, frame->linesize);

        frame->pts = frameIdx;  // Simple: 1 tick per frame with time_base {1, fps}

        // Encode frame
        int ret = avcodec_send_frame(c, frame);
        if (ret < 0) {
            std::cerr << "[HAP Encode] Error sending frame to encoder" << std::endl;
            av_freep(&frame->data[0]);
            success = false;
            break;
        }

        while (ret >= 0) {
            ret = avcodec_receive_packet(c, pkt);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                break;
            }
            if (ret < 0) {
                std::cerr << "[HAP Encode] Error receiving packet" << std::endl;
                success = false;
                break;
            }

            av_packet_rescale_ts(pkt, c->time_base, destStream->time_base);
            pkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, pkt);
            av_packet_unref(pkt);
        }

        av_freep(&frame->data[0]);

        frameIdx++;
        if (progressCallback) {
            progressCallback((float)frameIdx / (float)numFrames);
        }

        if (!success) break;
    }

    // Flush encoder
    if (success) {
        avcodec_send_frame(c, nullptr);
        while (true) {
            int ret = avcodec_receive_packet(c, pkt);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) break;
            av_packet_rescale_ts(pkt, c->time_base, destStream->time_base);
            pkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, pkt);
            av_packet_unref(pkt);
        }
    }

    // Write trailer and cleanup
    av_write_trailer(dest);
    av_packet_free(&pkt);
    av_frame_free(&frame);
    sws_freeContext(swsCtx);
    avio_close(dest->pb);
    avformat_free_context(dest);
    avcodec_free_context(&c);

    if (success) {
        std::cerr << "[HAP Encode] Successfully encoded " << frameIdx << " frames to " << outputPath << std::endl;
    }
    return success;
}

/**
 * Encode a sequence of PNG frames to H.264 MP4 video
 * Used when HAP output is disabled
 */
static bool h264EncodeFrames(const std::string& framesDir,
                              const std::string& outputPath,
                              float fps,
                              std::function<void(float)> progressCallback = nullptr) {
    std::cerr << "[H264 Encode] Starting frame-to-H264 encoding" << std::endl;
    std::cerr << "[H264 Encode] Frames dir: " << framesDir << std::endl;
    std::cerr << "[H264 Encode] Output: " << outputPath << std::endl;

    // Collect and sort frame files
    std::vector<std::string> framePaths;
    for (const auto& entry : std::filesystem::directory_iterator(framesDir)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                framePaths.push_back(entry.path().string());
            }
        }
    }

    if (framePaths.empty()) {
        std::cerr << "[H264 Encode] No frames found" << std::endl;
        return false;
    }

    std::sort(framePaths.begin(), framePaths.end());
    int numFrames = (int)framePaths.size();
    std::cerr << "[H264 Encode] Found " << numFrames << " frames" << std::endl;

    // Load first frame to get dimensions
    int srcWidth, srcHeight;
    if (!ImageLoader::getImageDimensions(framePaths[0], &srcWidth, &srcHeight)) {
        std::cerr << "[H264 Encode] Failed to load first frame" << std::endl;
        return false;
    }

    // H.264 requires even dimensions
    int encWidth = (srcWidth + 1) & ~1;
    int encHeight = (srcHeight + 1) & ~1;

    std::cerr << "[H264 Encode] Frame dimensions: " << srcWidth << "x" << srcHeight
              << " -> " << encWidth << "x" << encHeight << std::endl;

    // Find H.264 encoder
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!codec) {
        std::cerr << "[H264 Encode] H.264 codec not found" << std::endl;
        return false;
    }

    // Setup encoder context
    AVCodecContext* c = avcodec_alloc_context3(codec);
    if (!c) {
        std::cerr << "[H264 Encode] Failed to allocate codec context" << std::endl;
        return false;
    }

    c->width = encWidth;
    c->height = encHeight;

    // Use simple integer time_base: 1 tick per frame
    int fpsInt = (int)(fps + 0.5f);  // Round to nearest integer
    if (fpsInt <= 0) fpsInt = 24;
    c->time_base = {1, fpsInt};
    c->framerate = {fpsInt, 1};
    c->pix_fmt = AV_PIX_FMT_YUV420P;
    c->gop_size = 12;
    c->max_b_frames = 2;
    // MP4/MOV requires SPS/PPS in the avcC box's global extradata rather than repeated
    // in-band before each keyframe. Without this, libx264 keeps emitting Annex-B NAL data
    // (with start codes) and never populates AVCodecContext::extradata, so the mp4 muxer
    // writes a stream whose avcC framing doesn't match its actual (Annex-B) packet data -
    // any decoder that trusts avcC's length-prefixed framing desyncs on the first start
    // code and starts reading payload bytes as NAL sizes ("Invalid NAL unit size (huge
    // number)"), which is what a later EDVR/FlashVSR upscale pass hit reopening this file.
    c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

    // Quality settings
    av_opt_set(c->priv_data, "preset", "medium", 0);
    av_opt_set(c->priv_data, "crf", "18", 0);  // High quality

    if (avcodec_open2(c, codec, nullptr) < 0) {
        std::cerr << "[H264 Encode] Failed to open H.264 encoder" << std::endl;
        avcodec_free_context(&c);
        return false;
    }

    // Setup output format context
    AVFormatContext* dest = nullptr;
    avformat_alloc_output_context2(&dest, nullptr, "mp4", outputPath.c_str());
    if (!dest) {
        std::cerr << "[H264 Encode] Failed to allocate output context" << std::endl;
        avcodec_free_context(&c);
        return false;
    }

    AVStream* destStream = avformat_new_stream(dest, codec);
    destStream->time_base = c->time_base;
    destStream->r_frame_rate = c->framerate;
    avcodec_parameters_from_context(destStream->codecpar, c);

    if (avio_open(&dest->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0) {
        std::cerr << "[H264 Encode] Failed to open output file" << std::endl;
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    if (avformat_write_header(dest, nullptr) < 0) {
        std::cerr << "[H264 Encode] Failed to write header" << std::endl;
        avio_close(dest->pb);
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    // Allocate frame for encoding
    AVFrame* frame = av_frame_alloc();
    frame->format = c->pix_fmt;
    frame->width = c->width;
    frame->height = c->height;

    // Setup color space converter (RGBA -> YUV420P)
    SwsContext* swsCtx = sws_getContext(
        srcWidth, srcHeight, AV_PIX_FMT_RGBA,
        c->width, c->height, c->pix_fmt,
        SWS_BILINEAR, nullptr, nullptr, nullptr);

    if (!swsCtx) {
        std::cerr << "[H264 Encode] Failed to create SwsContext" << std::endl;
        av_frame_free(&frame);
        avio_close(dest->pb);
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    int frameIdx = 0;
    bool success = true;

    // Process each frame
    for (const auto& framePath : framePaths) {
        int imgW, imgH;
        auto imagePixels = ImageLoader::loadImageRGBA(framePath, &imgW, &imgH);
        if (imagePixels.empty()) continue;

        if (av_image_alloc(frame->data, frame->linesize,
                          c->width, c->height, c->pix_fmt, 32) < 0) {
            success = false;
            break;
        }

        const uint8_t* srcData[4] = { imagePixels.data(), nullptr, nullptr, nullptr };
        int srcLinesize[4] = { srcWidth * 4, 0, 0, 0 };

        sws_scale(swsCtx, srcData, srcLinesize, 0, srcHeight, frame->data, frame->linesize);
        frame->pts = frameIdx;  // Simple: 1 tick per frame with time_base {1, fps}

        int ret = avcodec_send_frame(c, frame);
        if (ret < 0) {
            av_freep(&frame->data[0]);
            success = false;
            break;
        }

        while (ret >= 0) {
            ret = avcodec_receive_packet(c, pkt);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) { success = false; break; }

            av_packet_rescale_ts(pkt, c->time_base, destStream->time_base);
            pkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, pkt);
            av_packet_unref(pkt);
        }

        av_freep(&frame->data[0]);

        frameIdx++;
        if (progressCallback) {
            progressCallback((float)frameIdx / (float)numFrames);
        }

        if (!success) break;
    }

    // Flush encoder
    if (success) {
        avcodec_send_frame(c, nullptr);
        while (true) {
            int ret = avcodec_receive_packet(c, pkt);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) break;
            av_packet_rescale_ts(pkt, c->time_base, destStream->time_base);
            pkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, pkt);
            av_packet_unref(pkt);
        }
    }

    av_write_trailer(dest);
    av_packet_free(&pkt);
    av_frame_free(&frame);
    sws_freeContext(swsCtx);
    avio_close(dest->pb);
    avformat_free_context(dest);
    avcodec_free_context(&c);

    if (success) {
        std::cerr << "[H264 Encode] Successfully encoded " << frameIdx << " frames" << std::endl;
    }
    return success;
}

/**
 * Re-encode a video file to HAP format (video-to-HAP)
 * Uses the video's original frame rate
 */
static bool hapEncodeVideo(const std::string& inputPath,
                           const std::string& outputPath,
                           std::function<void(float)> progressCallback = nullptr) {
    std::cerr << "[HAP Encode] Re-encoding video to HAP: " << inputPath << std::endl;

    // Open input video
    AVFormatContext* source = nullptr;
    if (avformat_open_input(&source, inputPath.c_str(), nullptr, nullptr) < 0) {
        std::cerr << "[HAP Encode] Failed to open input video" << std::endl;
        return false;
    }

    if (avformat_find_stream_info(source, nullptr) < 0) {
        std::cerr << "[HAP Encode] Failed to find stream info" << std::endl;
        avformat_close_input(&source);
        return false;
    }

    // Find video stream
    int videoStreamIdx = -1;
    for (unsigned i = 0; i < source->nb_streams; i++) {
        if (source->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStreamIdx = i;
            break;
        }
    }

    if (videoStreamIdx < 0) {
        std::cerr << "[HAP Encode] No video stream found" << std::endl;
        avformat_close_input(&source);
        return false;
    }

    AVStream* srcStream = source->streams[videoStreamIdx];
    AVCodecParameters* srcParams = srcStream->codecpar;

    // Check if already HAP
    if (srcParams->codec_id == AV_CODEC_ID_HAP) {
        std::cerr << "[HAP Encode] Video is already HAP encoded" << std::endl;
        avformat_close_input(&source);
        return true;
    }

    // Setup decoder
    const AVCodec* decoder = avcodec_find_decoder(srcParams->codec_id);
    AVCodecContext* decCtx = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(decCtx, srcParams);
    avcodec_open2(decCtx, decoder, nullptr);

    // Find HAP encoder
    const AVCodec* encoder = avcodec_find_encoder_by_name("hap");
    if (!encoder) {
        std::cerr << "[HAP Encode] HAP codec not available" << std::endl;
        avcodec_free_context(&decCtx);
        avformat_close_input(&source);
        return false;
    }

    // Setup encoder
    AVCodecContext* encCtx = avcodec_alloc_context3(encoder);
    int rem = srcParams->width % 32;
    encCtx->width = srcParams->width + (32 - rem) * (rem > 0);
    rem = srcParams->height % 4;
    encCtx->height = srcParams->height + (4 - rem) * (rem > 0);
    encCtx->time_base = srcStream->time_base;
    encCtx->framerate = srcStream->r_frame_rate;
    encCtx->pix_fmt = AV_PIX_FMT_RGBA;  // Force RGBA input -> DXT1 output
    // Force Snappy compression
    AVDictionary* opts = nullptr;
    av_dict_set_int(&opts, "compressor", 0xB0, 0);  // 176 = Snappy compression
    // a source with an alpha channel is encoded to HAP Alpha (DXT5) so the alpha is kept
    const AVPixFmtDescriptor* srcDesc = av_pix_fmt_desc_get((AVPixelFormat)srcParams->format);
    if (srcDesc && (srcDesc->flags & AV_PIX_FMT_FLAG_ALPHA)) av_dict_set(&opts, "format", "hap_alpha", 0);
    avcodec_open2(encCtx, encoder, &opts);
    av_dict_free(&opts);

    // Setup output
    AVFormatContext* dest = nullptr;
    avformat_alloc_output_context2(&dest, av_guess_format("mov", nullptr, "video/mov"),
                                   nullptr, outputPath.c_str());
    AVStream* destStream = avformat_new_stream(dest, encoder);
    destStream->time_base = srcStream->time_base;
    destStream->r_frame_rate = srcStream->r_frame_rate;
    avcodec_parameters_from_context(destStream->codecpar, encCtx);

    avio_open(&dest->pb, outputPath.c_str(), AVIO_FLAG_WRITE);
    avformat_write_header(dest, nullptr);

    // Setup color converter
    SwsContext* swsCtx = sws_getContext(
        decCtx->width, decCtx->height, decCtx->pix_fmt,
        encCtx->width, encCtx->height, encCtx->pix_fmt,
        SWS_BILINEAR, nullptr, nullptr, nullptr);

    AVFrame* decFrame = av_frame_alloc();
    AVFrame* encFrame = av_frame_alloc();
    encFrame->format = encCtx->pix_fmt;
    encFrame->width = encCtx->width;
    encFrame->height = encCtx->height;

    AVPacket* pkt = av_packet_alloc();
    int64_t numFrames = srcStream->nb_frames > 0 ? srcStream->nb_frames :
        (int64_t)(source->duration * srcStream->avg_frame_rate.num /
                  srcStream->avg_frame_rate.den / 1000000);
    int frameCount = 0;

    // Encodes one already-decoded frame (shared by the main read loop below and the
    // decoder-flush pass after it - see that flush's own comment for why it exists).
    auto encodeDecodedFrame = [&]() {
        av_image_alloc(encFrame->data, encFrame->linesize,
                      encCtx->width, encCtx->height, encCtx->pix_fmt, 32);

        sws_scale(swsCtx, decFrame->data, decFrame->linesize, 0,
                 decFrame->height, encFrame->data, encFrame->linesize);

        encFrame->pts = decFrame->pts;

        avcodec_send_frame(encCtx, encFrame);
        while (avcodec_receive_packet(encCtx, pkt) >= 0) {
            av_packet_rescale_ts(pkt, encCtx->time_base, destStream->time_base);
            pkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, pkt);
            av_packet_unref(pkt);
        }

        av_freep(&encFrame->data[0]);
        av_frame_unref(decFrame);

        frameCount++;
        if (progressCallback && numFrames > 0) {
            progressCallback((float)frameCount / (float)numFrames);
        }
    };

    // Transcode
    while (av_read_frame(source, pkt) >= 0) {
        if (pkt->stream_index != videoStreamIdx) {
            av_packet_unref(pkt);
            continue;
        }

        avcodec_send_packet(decCtx, pkt);
        av_packet_unref(pkt);

        while (avcodec_receive_frame(decCtx, decFrame) >= 0) {
            encodeDecodedFrame();
        }
    }

    // Flush the DECODER - many decoders buffer several frames internally (reordering/lookahead),
    // so frames can still be sitting inside it even after every packet has been read and sent;
    // without this they're silently dropped. This alone was the root cause of the LTX Camera Warp
    // "generated video is short 3 frames" report (33 requested -> 30 delivered): the decoder was
    // buffering exactly the tail frames that got lost here, nothing to do with the ComfyUI
    // generation pipeline or CrossViewWarp itself.
    avcodec_send_packet(decCtx, nullptr);
    while (avcodec_receive_frame(decCtx, decFrame) >= 0) {
        encodeDecodedFrame();
    }

    // Flush the encoder
    avcodec_send_frame(encCtx, nullptr);
    while (avcodec_receive_packet(encCtx, pkt) >= 0) {
        av_packet_rescale_ts(pkt, encCtx->time_base, destStream->time_base);
        pkt->stream_index = destStream->index;
        av_interleaved_write_frame(dest, pkt);
        av_packet_unref(pkt);
    }

    av_write_trailer(dest);

    // Cleanup
    av_packet_free(&pkt);
    av_frame_free(&decFrame);
    av_frame_free(&encFrame);
    sws_freeContext(swsCtx);
    avio_close(dest->pb);
    avformat_free_context(dest);
    avcodec_free_context(&encCtx);
    avcodec_free_context(&decCtx);
    avformat_close_input(&source);

    std::cerr << "[HAP Encode] Successfully re-encoded to HAP: " << outputPath << std::endl;
    return true;
}

/**
 * Extract all frames from a video to a directory as PNG files
 * Used for VIDEO_CONTINUATION to prepend source video frames
 * @param videoPath Path to source video
 * @param outputDir Directory to write frames (frame_00001.png, etc.)
 * @param startIndex Starting frame number (for proper naming)
 * @return Number of frames extracted, or -1 on error
 */
static int extractVideoFrames(const std::string& videoPath,
                               const std::string& outputDir,
                               int startIndex = 1,
                               int maxFrames = -1) {
    std::cerr << "[Frame Extract] Extracting frames from: " << videoPath << std::endl;

    AVFormatContext* source = nullptr;
    if (avformat_open_input(&source, videoPath.c_str(), nullptr, nullptr) < 0) {
        std::cerr << "[Frame Extract] Failed to open video" << std::endl;
        return -1;
    }

    if (avformat_find_stream_info(source, nullptr) < 0) {
        avformat_close_input(&source);
        return -1;
    }

    // Find video stream
    int videoStreamIdx = -1;
    for (unsigned i = 0; i < source->nb_streams; i++) {
        if (source->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStreamIdx = i;
            break;
        }
    }

    if (videoStreamIdx < 0) {
        avformat_close_input(&source);
        return -1;
    }

    AVStream* srcStream = source->streams[videoStreamIdx];
    AVCodecParameters* srcParams = srcStream->codecpar;

    // Setup decoder
    const AVCodec* decoder = avcodec_find_decoder(srcParams->codec_id);
    AVCodecContext* decCtx = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(decCtx, srcParams);
    avcodec_open2(decCtx, decoder, nullptr);

    // Setup PNG encoder
    const AVCodec* pngEncoder = avcodec_find_encoder(AV_CODEC_ID_PNG);
    AVCodecContext* pngCtx = avcodec_alloc_context3(pngEncoder);
    pngCtx->width = srcParams->width;
    pngCtx->height = srcParams->height;
    pngCtx->pix_fmt = AV_PIX_FMT_RGB24;
    pngCtx->time_base = {1, 25};
    avcodec_open2(pngCtx, pngEncoder, nullptr);

    // Setup scaler to RGB
    SwsContext* swsCtx = sws_getContext(
        srcParams->width, srcParams->height, decCtx->pix_fmt,
        srcParams->width, srcParams->height, AV_PIX_FMT_RGB24,
        SWS_BILINEAR, nullptr, nullptr, nullptr);

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    AVFrame* rgbFrame = av_frame_alloc();
    rgbFrame->format = AV_PIX_FMT_RGB24;
    rgbFrame->width = srcParams->width;
    rgbFrame->height = srcParams->height;
    av_frame_get_buffer(rgbFrame, 32);

    int frameCount = 0;

    // Encodes one already-decoded frame to a numbered PNG - shared by the main read loop below
    // and the decoder-flush pass after it (see that flush's own comment for why it's needed).
    auto encodeDecodedFrame = [&]() {
        if (maxFrames >= 0 && frameCount >= maxFrames) return;  // only the first maxFrames frames wanted

        // Convert to RGB
        sws_scale(swsCtx, frame->data, frame->linesize, 0,
                  srcParams->height, rgbFrame->data, rgbFrame->linesize);

        rgbFrame->pts = 0;

        // Encode to PNG
        AVPacket* pngPkt = av_packet_alloc();
        avcodec_send_frame(pngCtx, rgbFrame);
        if (avcodec_receive_packet(pngCtx, pngPkt) >= 0) {
            // Write PNG file
            char filename[256];
            snprintf(filename, sizeof(filename), "%s/frame_%05d.png",
                     outputDir.c_str(), startIndex + frameCount);
            std::ofstream outFile(filename, std::ios::binary);
            if (outFile.is_open()) {
                outFile.write(reinterpret_cast<const char*>(pngPkt->data), pngPkt->size);
                outFile.close();
                frameCount++;
            }
        }
        av_packet_free(&pngPkt);
    };

    while (av_read_frame(source, pkt) >= 0) {
        if (pkt->stream_index == videoStreamIdx) {
            if (avcodec_send_packet(decCtx, pkt) >= 0) {
                while (avcodec_receive_frame(decCtx, frame) >= 0) {
                    encodeDecodedFrame();
                }
            }
        }
        av_packet_unref(pkt);
        if (maxFrames >= 0 && frameCount >= maxFrames) break;
    }

    // Flush the DECODER - same missing-flush bug fixed in hapEncodeVideo() above (see that fix's
    // comment for the full explanation): decoders can buffer several frames internally, and those
    // are only released by explicitly signalling EOF (send a null packet) and continuing to drain
    // avcodec_receive_frame(). Without this, this function silently extracted fewer of the source
    // video's trailing frames than it actually has - for the video-continuation workflow that
    // uses this function, that meant a few of the *existing* clip's last frames could go missing
    // from the combined output.
    avcodec_send_packet(decCtx, nullptr);
    while (avcodec_receive_frame(decCtx, frame) >= 0) {
        encodeDecodedFrame();
    }

    // Cleanup
    av_frame_free(&rgbFrame);
    av_frame_free(&frame);
    av_packet_free(&pkt);
    sws_freeContext(swsCtx);
    avcodec_free_context(&pngCtx);
    avcodec_free_context(&decCtx);
    avformat_close_input(&source);

    std::cerr << "[Frame Extract] Extracted " << frameCount << " frames" << std::endl;
    return frameCount;
}

// Extracts just the first frame of a video to a PNG file - used by resolveImageInput() below so
// a box that requires a single image can quietly accept a video instead of failing outright.
// Returns false on any failure (unreadable file, no video stream, etc).
static bool extractFirstFramePNG(const std::string& videoPath, const std::string& outputPngPath) {
    AVFormatContext* fmtCtx = nullptr;
    if (avformat_open_input(&fmtCtx, videoPath.c_str(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) { avformat_close_input(&fmtCtx); return false; }

    int videoStreamIdx = -1;
    for (unsigned i = 0; i < fmtCtx->nb_streams; i++) {
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) { videoStreamIdx = i; break; }
    }
    if (videoStreamIdx < 0) { avformat_close_input(&fmtCtx); return false; }

    auto* codecPar = fmtCtx->streams[videoStreamIdx]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(codecPar->codec_id);
    if (!codec) { avformat_close_input(&fmtCtx); return false; }
    AVCodecContext* codecCtx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(codecCtx, codecPar);
    if (avcodec_open2(codecCtx, codec, nullptr) < 0) {
        avcodec_free_context(&codecCtx);
        avformat_close_input(&fmtCtx);
        return false;
    }

    SwsContext* swsCtx = sws_getContext(codecCtx->width, codecCtx->height, codecCtx->pix_fmt,
                                         codecCtx->width, codecCtx->height, AV_PIX_FMT_RGBA,
                                         SWS_BILINEAR, nullptr, nullptr, nullptr);
    AVFrame* frame = av_frame_alloc();
    AVFrame* rgbaFrame = av_frame_alloc();
    rgbaFrame->format = AV_PIX_FMT_RGBA;
    rgbaFrame->width = codecCtx->width;
    rgbaFrame->height = codecCtx->height;
    av_image_alloc(rgbaFrame->data, rgbaFrame->linesize, rgbaFrame->width, rgbaFrame->height, AV_PIX_FMT_RGBA, 32);

    AVPacket* pkt = av_packet_alloc();
    bool gotFrame = false;
    bool saved = false;
    while (av_read_frame(fmtCtx, pkt) >= 0 && !gotFrame) {
        if (pkt->stream_index != videoStreamIdx) { av_packet_unref(pkt); continue; }
        if (avcodec_send_packet(codecCtx, pkt) >= 0 && avcodec_receive_frame(codecCtx, frame) >= 0) {
            sws_scale(swsCtx, frame->data, frame->linesize, 0, codecCtx->height,
                      rgbaFrame->data, rgbaFrame->linesize);
            saved = ImageLoader::saveImagePNG(outputPngPath, rgbaFrame->data[0],
                                               codecCtx->width, codecCtx->height, 4);
            gotFrame = true;
        }
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    av_freep(&rgbaFrame->data[0]);
    av_frame_free(&rgbaFrame);
    av_frame_free(&frame);
    sws_freeContext(swsCtx);
    avcodec_free_context(&codecCtx);
    avformat_close_input(&fmtCtx);
    return saved;
}

// If path is already an image, returns it unchanged. If it's a video, extracts its first frame
// to a cached PNG and returns THAT instead - so a box that requires an image quietly accepts a
// video the same way a person would expect ("just use the first frame"), instead of failing
// outright. Returns the original path unchanged if it's neither an image nor a video, or if
// extraction fails - letting the caller's own validation (or ComfyUI's own upload) surface the
// real problem either way.
static std::string resolveImageInput(const std::string& path) {
    if (path.empty() || isimage(path) || !isvideo(path)) return path;
    std::string outPath = mainprogram->temppath + "firstframe_" + std::filesystem::path(path).stem().string() + ".png";
    return extractFirstFramePNG(path, outPath) ? outPath : path;
}

std::string VideoGenRoom::selectedFramePath(const GLuint& tex, const std::string& path) {
    if (path.empty() || isimage(path)) return path;
    {
        std::lock_guard<std::mutex> lock(this->frameselmutex);
        auto it = this->framesel.find(&tex);
        if (it != this->framesel.end() && !it->second.png.empty()) return it->second.png;
    }
    return resolveImageInput(path);
}

int VideoGenRoom::extendableFrame() {
    if (this->selectedPreset != PresetType::LTX_IMAGE_TO_VIDEO && this->selectedPreset != PresetType::LTX_FLF2V) return 0;
    if (this->inputImagePath.empty() || isimage(this->inputImagePath) || !isvideo(this->inputImagePath)) return 0;
    std::lock_guard<std::mutex> lock(this->frameselmutex);
    auto it = this->framesel.find(&this->inputImageTex);
    if (it == this->framesel.end() || it->second.png.empty()) return 0;  // empty png: still being dragged
    return std::max(it->second.frame, 0);
}

void VideoGenRoom::handleFrameLoop(Boxx* box, GLuint& tex, const std::string& path) {
    // vertical loopbox to the right of an image box that holds a video
    if (path.empty() || isimage(path) || !isvideo(path)) return;

    Boxx loop;
    loop.vtxcoords->x1 = box->vtxcoords->x1 + box->vtxcoords->w;
    loop.vtxcoords->y1 = box->vtxcoords->y1;
    loop.vtxcoords->w = 0.01f;     // the gap between the style reference boxes
    loop.vtxcoords->h = box->vtxcoords->h;
    loop.upvtxtoscr();
    loop.tooltiptitle = "Frame selection ";
    loop.tooltip = "Drag to choose which frame of the video is used as image. Bottom is the first frame, top the last. ";

    float pos = 0.0f;
    {
        std::lock_guard<std::mutex> lock(this->frameselmutex);
        auto it = this->framesel.find(&tex);
        if (it != this->framesel.end()) pos = it->second.pos;
    }
    const float lineh = 0.008f;
    draw_box(grey, green, loop.vtxcoords->x1, loop.vtxcoords->y1, loop.vtxcoords->w, loop.vtxcoords->h, -1);
    draw_box(white, white, loop.vtxcoords->x1, loop.vtxcoords->y1 + pos * (loop.vtxcoords->h - lineh),
             loop.vtxcoords->w, lineh, -1);

    if (loop.in() && mainprogram->leftmousedown && !this->framelay) {
        mainprogram->leftmousedown = false;
        int type = ELEM_FILE;
        this->framelay = open_preview_layer(path, type, this->framevideotex, true);
        if (!this->framelay) return;
        this->framebox = box;
        this->frameboxtex = &tex;
        this->framevideopath = path;
        this->framenr = -1;
    }
}

void VideoGenRoom::updateFrameDrag() {
    if (!this->framelay) return;

    float my = 1.0f - mainprogram->yscrtovtx(mainprogram->my);
    float pos = std::min(std::max((my - this->framebox->vtxcoords->y1) / this->framebox->vtxcoords->h, 0.0f), 1.0f);
    int frame = (int)std::lround(pos * std::max(this->framelay->numf - 1.0f, 0.0f));
    {
        std::lock_guard<std::mutex> lock(this->frameselmutex);
        FrameSel& sel = this->framesel[this->frameboxtex];
        sel.pos = pos;
        sel.png = "";
    }
    if (frame != this->framenr) {
        this->framenr = frame;
        seek_preview_layer(this->framelay, this->framevideotex, frame);
        // The frame count can overestimate the real one by a frame or so: decoding past the end fails and the
        // decoder wraps around to the first frame. Step back to the last frame that really decodes.
        int actual = frame;
        for (int tries = 0; tries < 8 && actual > 0 && (int)this->framelay->frame != actual; tries++) {
            actual--;
            seek_preview_layer(this->framelay, this->framevideotex, actual);
        }
        {
            std::lock_guard<std::mutex> lock(this->frameselmutex);
            this->framesel[this->frameboxtex].frame = actual;
        }
        // the thumbnail in the box becomes the frame shown
        int w, h;
        {
            std::lock_guard<std::mutex> lock(this->framelay->decresult_mutex);
            w = this->framelay->decresult->width;
            h = this->framelay->decresult->height;
        }
        if (*this->frameboxtex != (GLuint)-1) {
            mainprogram->texsizemap.erase(*this->frameboxtex);
            glDeleteTextures(1, this->frameboxtex);
        }
        *this->frameboxtex = copy_tex(this->framevideotex, w, h, false, 0, 0);
    }

    if (mainprogram->leftmouse) this->endFrameDrag();
    // the drag owns the mouse: nothing under the pointer reacts to it
    mainprogram->leftmouse = false;
    mainprogram->leftmousedown = false;
    mainprogram->menuactivation = false;
    mainprogram->mousewheel = 0.0f;
}

void VideoGenRoom::endFrameDrag() {
    // write the selected frame to disk: exactly what the thumbnail shows becomes the generation input
    if (*this->frameboxtex != (GLuint)-1) {
        int w = 0, h = 0;
        gl_get_tex_size(*this->frameboxtex, &w, &h);
        std::vector<uint8_t> pixels((size_t)w * h * 4);
        GLuint fbo;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *this->frameboxtex, 0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        glDeleteFramebuffers(1, &fbo);
        for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;

        std::string png = mainprogram->temppath + "frame_" +
                          std::filesystem::path(this->framevideopath).stem().string() + "_" +
                          std::to_string(this->framenr) + ".png";
        if (ImageLoader::saveImagePNG(png, pixels.data(), w, h, 4)) {
            std::lock_guard<std::mutex> lock(this->frameselmutex);
            this->framesel[this->frameboxtex].png = png;
        } else {
            std::cerr << "[VideoGenRoom] Failed to save the selected frame: " << png << std::endl;
        }
    }

    this->framelay->close();
    this->framelay = nullptr;
    if (this->framevideotex != (GLuint)-1 && this->framevideotex != 0) {
        glDeleteTextures(1, &this->framevideotex);
    }
    this->framevideotex = -1;
}

void VideoGenRoom::drawFramePopup() {
    // the frame being scrubbed as a popup, like when walking a shelf element (pointer at its bottom left)
    if (!this->framelay || this->framevideotex == (GLuint)-1 || this->framevideotex == 0) return;
    const float bw = 0.3f;
    float px = mainprogram->xscrtovtx(mainprogram->mx) - 1.0f;
    float py = 1.0f - mainprogram->yscrtovtx(mainprogram->my);
    float y1 = std::min(py, 1.0f - bw);
    auto svec = this->framelay->get_inside_offsets();
    mainprogram->frontbatch = true;
    float x = px + bw * svec[0];
    float y = y1 + bw * svec[1];
    float w = bw * (1.0f - 2.0f * svec[0]);
    float h = bw * (1.0f - 2.0f * svec[1]);
    draw_box(red, black, x, y, w, h, -1);
    draw_box(nullptr, black, x + 0.001f, y + 0.00185f, w - 0.002f, h - 0.0037f, this->framevideotex);
    mainprogram->frontbatch = false;
}

/**
 * Renumber/copy frames to start at a given index
 * Used to append generated frames after source frames
 */
static bool renumberFrames(const std::string& srcDir, const std::string& destDir, int startIndex) {
    std::vector<std::string> framePaths;
    for (const auto& entry : std::filesystem::directory_iterator(srcDir)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                framePaths.push_back(entry.path().string());
            }
        }
    }

    std::sort(framePaths.begin(), framePaths.end());

    for (size_t i = 0; i < framePaths.size(); i++) {
        char destFilename[256];
        snprintf(destFilename, sizeof(destFilename), "%s/frame_%05d.png",
                 destDir.c_str(), startIndex + (int)i);
        std::filesystem::copy_file(framePaths[i], destFilename,
                                   std::filesystem::copy_options::overwrite_existing);
    }

    return true;
}

// Per-channel (R,G,B) mean and standard deviation of an RGBA image, sampled on a sparse pixel grid
static void imageChannelStats(const std::vector<uint8_t>& px, int w, int h, double mean[3], double sd[3]) {
    double sum[3] = {0, 0, 0}, sum2[3] = {0, 0, 0};
    double n = 0;
    for (int y = 0; y < h; y += 2) {
        for (int x = 0; x < w; x += 2) {
            const uint8_t* p = &px[((size_t)y * w + x) * 4];
            for (int c = 0; c < 3; c++) {
                sum[c] += p[c];
                sum2[c] += (double)p[c] * p[c];
            }
            n++;
        }
    }
    for (int c = 0; c < 3; c++) {
        mean[c] = n > 0 ? sum[c] / n : 0.0;
        sd[c] = n > 0 ? std::sqrt(std::max(sum2[c] / n - mean[c] * mean[c], 0.0)) : 0.0;
    }
}

// Colour transform (out = in * gain + offset, per channel) that makes the image at genPath look like the image at
// refPath: matches mean (brightness/exposure) and standard deviation (contrast/saturation spread) per channel.
// Meant for two pictures of the same content. The gain is limited so a bad pair can't wreck the clip.
// Returns false when either image can't be read.
static bool computeColorMatch(const std::string& refPath, const std::string& genPath, float gain[3], float offset[3]) {
    int rw = 0, rh = 0, gw = 0, gh = 0;
    auto ref = ImageLoader::loadImageRGBA(refPath, &rw, &rh);
    auto gen = ImageLoader::loadImageRGBA(genPath, &gw, &gh);
    if (ref.empty() || gen.empty() || rw <= 0 || rh <= 0 || gw <= 0 || gh <= 0) return false;
    double rm[3], rs[3], gm[3], gs[3];
    imageChannelStats(ref, rw, rh, rm, rs);
    imageChannelStats(gen, gw, gh, gm, gs);
    for (int c = 0; c < 3; c++) {
        double g = gs[c] > 1.0 ? rs[c] / gs[c] : 1.0;
        g = std::min(std::max(g, 0.7), 1.4);
        gain[c] = (float)g;
        offset[c] = (float)(rm[c] - gm[c] * g);
        std::cerr << "[VideoGenRoom] Extend colour match, channel " << c << ": gain " << gain[c]
                  << " offset " << offset[c] << std::endl;
    }
    return true;
}

/**
 * Like renumberFrames(), but every frame is scaled to targetW x targetH when it has another size,
 * so frames from different sources can share one encode. When gain/offset are given, each frame's
 * R,G,B is also transformed (out = in * gain + offset) - used to match the colours of a generated clip
 * to the video it extends.
 */
static bool renumberFramesScaled(const std::string& srcDir, const std::string& destDir, int startIndex,
                                 int targetW, int targetH, const float* gain = nullptr, const float* offset = nullptr) {
    std::vector<std::string> framePaths;
    for (const auto& entry : std::filesystem::directory_iterator(srcDir)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") framePaths.push_back(entry.path().string());
    }
    std::sort(framePaths.begin(), framePaths.end());

    SwsContext* swsCtx = nullptr;
    int swsW = 0, swsH = 0;
    std::vector<uint8_t> scaled((size_t)targetW * targetH * 4);
    for (size_t i = 0; i < framePaths.size(); i++) {
        char destFilename[256];
        snprintf(destFilename, sizeof(destFilename), "%s/frame_%05d.png", destDir.c_str(), startIndex + (int)i);
        int w = 0, h = 0;
        auto pixels = ImageLoader::loadImageRGBA(framePaths[i], &w, &h);
        if (pixels.empty() || w <= 0 || h <= 0) continue;
        if (gain && offset) {
            for (size_t p = 0; p + 3 < pixels.size(); p += 4) {
                for (int c = 0; c < 3; c++) {
                    float v = pixels[p + c] * gain[c] + offset[c];
                    pixels[p + c] = (uint8_t)std::min(std::max(v + 0.5f, 0.0f), 255.0f);
                }
            }
        }
        if (w == targetW && h == targetH) {
            if (gain && offset) {
                ImageLoader::saveImagePNG(destFilename, pixels.data(), w, h, 4);
            } else {
                std::filesystem::copy_file(framePaths[i], destFilename, std::filesystem::copy_options::overwrite_existing);
            }
            continue;
        }
        if (!swsCtx || w != swsW || h != swsH) {
            sws_freeContext(swsCtx);
            swsCtx = sws_getContext(w, h, AV_PIX_FMT_RGBA, targetW, targetH, AV_PIX_FMT_RGBA,
                                    SWS_BICUBIC, nullptr, nullptr, nullptr);
            swsW = w;
            swsH = h;
            if (!swsCtx) return false;
        }
        const uint8_t* srcData[4] = { pixels.data(), nullptr, nullptr, nullptr };
        int srcLinesize[4] = { w * 4, 0, 0, 0 };
        uint8_t* dstData[4] = { scaled.data(), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { targetW * 4, 0, 0, 0 };
        sws_scale(swsCtx, srcData, srcLinesize, 0, h, dstData, dstLinesize);
        ImageLoader::saveImagePNG(destFilename, scaled.data(), targetW, targetH, 4);
    }
    sws_freeContext(swsCtx);
    return true;
}

/**
 * Check if a video file is HAP encoded
 */
static bool isHAPVideo(const std::string& videoPath) {
    AVFormatContext* ctx = nullptr;
    if (avformat_open_input(&ctx, videoPath.c_str(), nullptr, nullptr) < 0) {
        return false;
    }
    if (avformat_find_stream_info(ctx, nullptr) < 0) {
        avformat_close_input(&ctx);
        return false;
    }

    bool isHAP = false;
    for (unsigned i = 0; i < ctx->nb_streams; i++) {
        if (ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            // HAP codec IDs: 187 (HAP), 188 (HAP Alpha), 189 (HAP Q)
            int codecId = ctx->streams[i]->codecpar->codec_id;
            isHAP = (codecId == AV_CODEC_ID_HAP || codecId == 187 || codecId == 188 || codecId == 189);
            break;
        }
    }

    avformat_close_input(&ctx);
    return isHAP;
}

/**
 * Optimized HAP continuation: passthrough source HAP packets + encode only new frames
 * Avoids re-encoding source video when it's already HAP
 *
 * @param sourceHapPath Path to source HAP video (must be HAP encoded)
 * @param newFramesDir Directory containing new PNG frames to append
 * @param outputPath Output HAP .mov path
 * @param fps Frame rate for output
 * @return true on success
 */
static bool hapContinuationPassthrough(const std::string& sourceHapPath,
                                        const std::string& newFramesDir,
                                        const std::string& outputPath,
                                        float fps) {
    std::cerr << "[HAP Passthrough] Source: " << sourceHapPath << std::endl;
    std::cerr << "[HAP Passthrough] New frames: " << newFramesDir << std::endl;
    std::cerr << "[HAP Passthrough] Output: " << outputPath << std::endl;

    // Open source HAP video
    AVFormatContext* source = nullptr;
    if (avformat_open_input(&source, sourceHapPath.c_str(), nullptr, nullptr) < 0) {
        std::cerr << "[HAP Passthrough] Failed to open source" << std::endl;
        return false;
    }
    avformat_find_stream_info(source, nullptr);

    // Find video stream
    int srcVideoIdx = -1;
    for (unsigned i = 0; i < source->nb_streams; i++) {
        if (source->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            srcVideoIdx = i;
            break;
        }
    }
    if (srcVideoIdx < 0) {
        avformat_close_input(&source);
        return false;
    }

    AVStream* srcStream = source->streams[srcVideoIdx];
    AVCodecParameters* srcParams = srcStream->codecpar;

    // Collect and sort new frame files
    std::vector<std::string> newFramePaths;
    for (const auto& entry : std::filesystem::directory_iterator(newFramesDir)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                newFramePaths.push_back(entry.path().string());
            }
        }
    }
    std::sort(newFramePaths.begin(), newFramePaths.end());
    int newFrameCount = (int)newFramePaths.size();

    if (newFrameCount == 0) {
        std::cerr << "[HAP Passthrough] No new frames found" << std::endl;
        avformat_close_input(&source);
        return false;
    }

    // Setup HAP encoder for new frames
    const AVCodec* hapCodec = avcodec_find_encoder_by_name("hap");
    if (!hapCodec) {
        std::cerr << "[HAP Passthrough] HAP codec not found" << std::endl;
        avformat_close_input(&source);
        return false;
    }

    AVCodecContext* encCtx = avcodec_alloc_context3(hapCodec);
    // Match source dimensions (with HAP alignment)
    int rem = srcParams->width % 32;
    encCtx->width = srcParams->width + (32 - rem) * (rem > 0);
    rem = srcParams->height % 4;
    encCtx->height = srcParams->height + (4 - rem) * (rem > 0);

    int fpsInt = (int)(fps + 0.5f);
    if (fpsInt <= 0) fpsInt = 24;
    encCtx->time_base = {1, fpsInt};
    encCtx->framerate = {fpsInt, 1};
    encCtx->pix_fmt = AV_PIX_FMT_RGBA;

    // Force Snappy compression
    AVDictionary* opts = nullptr;
    av_dict_set_int(&opts, "compressor", 0xB0, 0);  // 176 = Snappy compression
    // the new frames must be the same HAP flavor as the source packets (Hap5 = HAP Alpha)
    if (srcParams->codec_tag == MKTAG('H', 'a', 'p', '5')) av_dict_set(&opts, "format", "hap_alpha", 0);
    if (avcodec_open2(encCtx, hapCodec, &opts) < 0) {
        av_dict_free(&opts);
        std::cerr << "[HAP Passthrough] Failed to open HAP encoder" << std::endl;
        avcodec_free_context(&encCtx);
        avformat_close_input(&source);
        return false;
    }
    av_dict_free(&opts);

    // Setup output
    AVFormatContext* dest = nullptr;
    avformat_alloc_output_context2(&dest, av_guess_format("mov", nullptr, "video/mov"),
                                   nullptr, outputPath.c_str());
    if (!dest) {
        avcodec_free_context(&encCtx);
        avformat_close_input(&source);
        return false;
    }

    AVStream* destStream = avformat_new_stream(dest, hapCodec);
    destStream->time_base = encCtx->time_base;
    destStream->r_frame_rate = encCtx->framerate;
    destStream->avg_frame_rate = encCtx->framerate;
    // Copy codec params from source (they're compatible since source is HAP)
    avcodec_parameters_copy(destStream->codecpar, srcParams);
    // Update dimensions to match encoder (aligned)
    destStream->codecpar->width = encCtx->width;
    destStream->codecpar->height = encCtx->height;

    if (avio_open(&dest->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0) {
        avformat_free_context(dest);
        avcodec_free_context(&encCtx);
        avformat_close_input(&source);
        return false;
    }

    avformat_write_header(dest, nullptr);

    // Log actual time_base after muxer initialization (muxer may have changed it)
    std::cerr << "[HAP Passthrough] Stream time_base: " << destStream->time_base.num
              << "/" << destStream->time_base.den << std::endl;

    // Phase 1: Copy source HAP packets directly (passthrough - no re-encoding!)
    std::cerr << "[HAP Passthrough] Copying source packets..." << std::endl;
    AVPacket* pkt = av_packet_alloc();
    int64_t srcFrameCount = 0;

    // Calculate duration per frame in actual dest time_base
    // If time_base is {1, fps}, frameDuration = 1
    // If time_base is {1, 1000}, frameDuration = 1000/fps
    int64_t frameDuration = av_rescale_q(1, encCtx->time_base, destStream->time_base);
    if (frameDuration <= 0) frameDuration = 1;  // Safety fallback
    std::cerr << "[HAP Passthrough] Frame duration: " << frameDuration << std::endl;

    while (av_read_frame(source, pkt) >= 0) {
        if (pkt->stream_index == srcVideoIdx) {
            // Set PTS/DTS based on frame count for consistent timing
            pkt->pts = srcFrameCount * frameDuration;
            pkt->dts = pkt->pts;
            pkt->duration = frameDuration;
            pkt->stream_index = destStream->index;
            av_interleaved_write_frame(dest, pkt);
            srcFrameCount++;
        }
        av_packet_unref(pkt);
    }
    std::cerr << "[HAP Passthrough] Copied " << srcFrameCount << " source packets" << std::endl;

    // New frames will continue from source frame count
    // We'll use encoder time_base (simple frame index) then rescale to dest time_base
    int64_t newFrameStartIdx = srcFrameCount;  // Frame index where new frames start

    // Phase 2: Encode new frames and append
    std::cerr << "[HAP Passthrough] Encoding " << newFrameCount << " new frames..." << std::endl;

    // Setup color converter for new frames
    SwsContext* swsCtx = sws_getContext(
        srcParams->width, srcParams->height, AV_PIX_FMT_RGBA,
        encCtx->width, encCtx->height, encCtx->pix_fmt,
        SWS_BILINEAR, nullptr, nullptr, nullptr);

    AVFrame* frame = av_frame_alloc();
    frame->format = encCtx->pix_fmt;
    frame->width = encCtx->width;
    frame->height = encCtx->height;

    for (int i = 0; i < newFrameCount; i++) {
        int imgWidth, imgHeight;
        auto imagePixels = ImageLoader::loadImageRGBA(newFramePaths[i], &imgWidth, &imgHeight);
        if (imagePixels.empty()) continue;

        // Allocate frame buffer
        if (av_image_alloc(frame->data, frame->linesize,
                          encCtx->width, encCtx->height, encCtx->pix_fmt, 32) < 0) {
            continue;
        }

        // Scale/convert to HAP format
        const uint8_t* srcData[4] = { imagePixels.data(), nullptr, nullptr, nullptr };
        int srcLinesize[4] = { imgWidth * 4, 0, 0, 0 };
        sws_scale(swsCtx, srcData, srcLinesize, 0, imgHeight, frame->data, frame->linesize);

        // Frame PTS in encoder time_base (simple frame index starting from 0)
        frame->pts = i;

        // Encode
        avcodec_send_frame(encCtx, frame);
        while (avcodec_receive_packet(encCtx, pkt) >= 0) {
            // Rescale from encoder time_base to dest time_base
            av_packet_rescale_ts(pkt, encCtx->time_base, destStream->time_base);
            // Add offset for frames after source
            pkt->pts += newFrameStartIdx * frameDuration;
            pkt->dts = pkt->pts;
            pkt->stream_index = destStream->index;
            pkt->duration = frameDuration;
            av_interleaved_write_frame(dest, pkt);
            av_packet_unref(pkt);
        }

        av_freep(&frame->data[0]);
    }

    // Flush encoder
    avcodec_send_frame(encCtx, nullptr);
    while (avcodec_receive_packet(encCtx, pkt) >= 0) {
        // Rescale from encoder time_base to dest time_base
        av_packet_rescale_ts(pkt, encCtx->time_base, destStream->time_base);
        // Add offset for frames after source
        pkt->pts += newFrameStartIdx * frameDuration;
        pkt->dts = pkt->pts;
        pkt->stream_index = destStream->index;
        pkt->duration = frameDuration;
        av_interleaved_write_frame(dest, pkt);
        av_packet_unref(pkt);
    }

    int64_t totalFrames = srcFrameCount + newFrameCount;
    float totalDuration = (float)totalFrames / fpsInt;
    std::cerr << "[HAP Passthrough] Complete: " << srcFrameCount << " source + "
              << newFrameCount << " new = " << totalFrames << " total frames"
              << " (~" << totalDuration << "s at " << fpsInt << "fps)" << std::endl;

    // Cleanup
    av_packet_free(&pkt);
    av_frame_free(&frame);
    sws_freeContext(swsCtx);
    av_write_trailer(dest);
    avio_close(dest->pb);
    avformat_free_context(dest);
    avcodec_free_context(&encCtx);
    avformat_close_input(&source);

    return true;
}

// Helper to install ComfyUI Python requirements
static bool installComfyUIRequirements(const std::string& comfyDir) {
    if (comfyUIPipInstalled) {
        return true;
    }

    std::cerr << "[VideoGenRoom] Installing ComfyUI Python requirements..." << std::endl;

    // Get Python path from environment
    const char* envPython = std::getenv("EWOCVJ2_PYTHON");
    if (!envPython || envPython[0] == '\0') {
        std::cerr << "[VideoGenRoom] Error: EWOCVJ2_PYTHON not set" << std::endl;
        return false;
    }

    // Find pip in Scripts directory relative to Python
    std::filesystem::path pythonPath(envPython);
    std::filesystem::path scriptsDir = pythonPath.parent_path() / "Scripts";
    std::filesystem::path pipPath = scriptsDir / "pip.exe";

    if (!std::filesystem::exists(pipPath)) {
        // Try pip3
        pipPath = scriptsDir / "pip3.exe";
    }

    if (!std::filesystem::exists(pipPath)) {
        std::cerr << "[VideoGenRoom] Warning: pip not found at " << scriptsDir.string() << std::endl;
        std::cerr << "[VideoGenRoom] Trying python -m pip instead..." << std::endl;
        pipPath = "";  // Will use python -m pip
    }

    // Find requirements.txt in ComfyUI directory
    std::filesystem::path requirementsPath = std::filesystem::path(comfyDir) / "requirements.txt";
    if (!std::filesystem::exists(requirementsPath)) {
        std::cerr << "[VideoGenRoom] Warning: requirements.txt not found at " << requirementsPath.string() << std::endl;
        comfyUIPipInstalled = true;  // Don't retry
        return true;  // Not fatal - might already be installed
    }

    std::cerr << "[VideoGenRoom] Found requirements.txt: " << requirementsPath.string() << std::endl;

    // Build pip install command
    std::string cmd;
#ifdef _WIN32
    if (!pipPath.empty()) {
        cmd = "\"" + pipPath.string() + "\" install -r \"" + requirementsPath.string() + "\"";
    } else {
        cmd = "\"" + std::string(envPython) + "\" -m pip install -r \"" + requirementsPath.string() + "\"";
    }

    std::cerr << "[VideoGenRoom] Running: " << cmd << std::endl;

    // Run pip install hidden (no console window)
    // OLD: int result = system(cmd.c_str());
    std::string pipOutput;
    int result = 0;
    if (!runCommandHidden(cmd, &pipOutput, &result)) {
        std::cerr << "[VideoGenRoom] Warning: Failed to run pip install" << std::endl;
    } else if (result != 0) {
        std::cerr << "[VideoGenRoom] Warning: pip install returned " << result << std::endl;
        std::cerr << "[VideoGenRoom] pip output: " << pipOutput << std::endl;
        // Don't fail - requirements might already be satisfied
    }
#else
    cmd = "\"" + std::string(envPython) + "\" -m pip install -r \"" + requirementsPath.string() + "\"";
    std::cerr << "[VideoGenRoom] Running: " << cmd << std::endl;
    system(cmd.c_str());
#endif

    comfyUIPipInstalled = true;
    std::cerr << "[VideoGenRoom] Python requirements installation complete" << std::endl;
    return true;
}

// Helper to start ComfyUI server using EWOCVJ2_PYTHON
// statusCallback is called with status updates for UI display
bool startComfyUIServer(std::function<void(const std::string&)> statusCallback, bool extraVramHeadroom) {
    auto updateStatus = [&](const std::string& status) {
        if (statusCallback) statusCallback(status);
        std::cerr << "[VideoGenRoom] " << status << std::endl;
    };

    if (comfyUIServerStarted || comfyUIServerStartAttempted) {
        return comfyUIServerStarted;
    }
    comfyUIServerStartAttempted = true;

    updateStatus("Checking ComfyUI installation...");

    // Check if ComfyUI is installed
    std::string installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    ComfyUILocation::adoptExistingQuietly(installDir);   // the user's own ComfyUI, if usable, replaces ours
    if (!ComfyUIInstaller::isComfyUIInstalled(installDir)) {
        updateStatus("Installing ComfyUI (first-time setup)...");

        ComfyUIInstaller installer;
        InstallConfig config;
        config.installDir = installDir;
        config.tempDir = installDir + "/temp";

        installer.setProgressCallback([&updateStatus](const InstallProgress& p) {
            std::string msg = "Installing: " + p.status;
            if (p.percentComplete >= 0) {
                msg += " (" + std::to_string((int)p.percentComplete) + "%)";
            }
            updateStatus(msg);
        });

        if (!installer.installComfyUIBase(config)) {
            std::cerr << "[VideoGenRoom] Error: Failed to start ComfyUI installation: "
                      << installer.getLastError() << std::endl;
            return false;
        }

        // Wait for installation to complete
        while (installer.isInstalling()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }

        auto progress = installer.getProgress();
        if (progress.state != InstallProgress::State::COMPLETE) {
            std::cerr << "[VideoGenRoom] Error: ComfyUI installation failed: "
                      << progress.errorMessage << std::endl;
            return false;
        }

        updateStatus("ComfyUI installation complete");
    }

    updateStatus("Locating Python environment...");

    std::string comfyBase = mainprogram->programData + "/EWOCvj2/ComfyUI";

    // Use the python environment ComfyUI runs in: our own venv created during installation, or the
    // one of the user's own ComfyUI if that was adopted instead (see ComfyUILocation.h)
    std::string pythonPath = ComfyUILocation::python(comfyBase);

    // Fall back to EWOCVJ2_PYTHON if venv Python doesn't exist
    if (!std::filesystem::exists(pythonPath)) {
        const char* envPython = std::getenv("EWOCVJ2_PYTHON");
        if (!envPython || envPython[0] == '\0') {
            std::cerr << "[VideoGenRoom] Error: ComfyUI venv Python not found and EWOCVJ2_PYTHON not set" << std::endl;
            return false;
        }
        pythonPath = envPython;
        std::cerr << "[VideoGenRoom] Using Python from EWOCVJ2_PYTHON: " << pythonPath << std::endl;
    } else {
        std::cerr << "[VideoGenRoom] Using venv Python: " << pythonPath << std::endl;
    }

    // ComfyUI main.py search paths (git-clone structure first, legacy fallbacks)
    std::vector<std::string> comfyPaths = {
        ComfyUILocation::root(comfyBase) + "/main.py",
        comfyBase + "/main.py"
    };

    std::string comfyMainPy = "";
    for (const auto& path : comfyPaths) {
        if (std::filesystem::exists(path)) {
            comfyMainPy = path;
            break;
        }
    }

    if (comfyMainPy.empty()) {
        std::cerr << "[VideoGenRoom] Error: ComfyUI main.py not found. Tried:" << std::endl;
        for (const auto& path : comfyPaths) {
            std::cerr << "  - " << path << std::endl;
        }
        return false;
    }

    std::cerr << "[VideoGenRoom] Found ComfyUI at: " << comfyMainPy << std::endl;

    // Get ComfyUI directory for working directory
    std::filesystem::path comfyDir = std::filesystem::path(comfyMainPy).parent_path();

    // The user's own ComfyUI (Desktop...) doesn't have our bundled nodes (EwocSaveText for Enhance, SAM3,
    // depth export...): copy them in from the staging dir the build leaves next to our install
    if (ComfyUILocation::isExternal(comfyBase)) {
        std::string staged = comfyBase + "/bundled_custom_nodes";
        std::error_code nodesEc;
        if (std::filesystem::exists(staged, nodesEc)) {
            // ComfyUI-SAM3 goes in as ComfyUI-SAM3_enhanced (renamed classes) so a SAM3 node the user has stays untouched
            if (ComfyUILocation::deployBundledCustomNodes(comfyBase, staged))
                std::cerr << "[VideoGenRoom] Deployed bundled custom nodes into " << ComfyUILocation::customNodesDir(comfyBase) << std::endl;
            else
                std::cerr << "[VideoGenRoom] Could not fully deploy bundled custom nodes into " << ComfyUILocation::customNodesDir(comfyBase) << std::endl;
        }
    }

    // Install Python requirements first
    updateStatus("Checking Python dependencies...");
    installComfyUIRequirements(comfyDir.string());

    updateStatus("Launching ComfyUI server...");

    // Build command to start ComfyUI server in background
    // --lowvram: keeps models on CPU, moves to GPU only when needed (saves VRAM)
    // --disable-smart-memory: prevents ComfyUI from trying to keep all models loaded
    // --vram-headroom 1 (only when extraVramHeadroom is set - see call site): keeps
    // DynamicVRAM (comfy-aimdo) 1GB further from the edge instead of packing right up
    // against total VRAM. Experimental mitigation for an open Windows bug where
    // DynamicVRAM's overlapped-I/O weight streaming fails with "HostBuffer.read_file_slice
    // failed" (GetOverlappedResult error 1450) on tightly-fitting loads - reproduced upstream
    // on RTX 5090 Laptop with mixed-precision quantized video models (Comfy-Org/comfy-aimdo#61,
    // Comfy-Org/ComfyUI#15255). No confirmed fix exists yet; --disable-dynamic-vram fixes it but
    // costs far too much speed, so this trades a small amount of usable VRAM instead of
    // disabling the fast streaming path entirely. It costs real VRAM headroom though, so it's
    // opt-in per backend rather than always-on - a user on a tightly-fitting card gains nothing
    // from it and could get pushed into an OOM they wouldn't otherwise have hit.
    // 8188 may be taken by the user's own ComfyUI (Desktop): never share or kill it, use a free port
    ComfyUILocation::setServerPort(findFreeLocalPort(8188));
    std::string portArg = std::to_string(ComfyUILocation::serverPort());
    std::cerr << "[VideoGenRoom] ComfyUI server port: " << portArg << std::endl;
    std::string vramHeadroomFlag = extraVramHeadroom ? " --vram-headroom 1" : "";
    // ComfyUI Desktop keeps models/ and custom_nodes/ in a user "base path", apart from the ComfyUI
    // code it ships - point the server at it so the models/nodes we installed there are found
    if (ComfyUILocation::needsBaseDirectoryArg(comfyBase)) {
        vramHeadroomFlag += " --base-directory \"" + ComfyUILocation::baseDir(comfyBase) + "\"";
    }
    // ComfyUI Desktop 2 keeps the models it downloads in a shared folder outside its ComfyUI and starts
    // ComfyUI with a yaml pointing there - pass the same one so those models are seen by our server too
    {
        std::string extraPaths = ComfyUILocation::extraModelPathsConfig(comfyBase);
        if (!extraPaths.empty()) vramHeadroomFlag += " --extra-model-paths-config \"" + extraPaths + "\"";
    }
#ifdef _WIN32
    // On Windows, use CreateProcess with CREATE_NO_WINDOW to run without console
    // Use --output-directory to ensure ComfyUI outputs to our configured directory
    std::string outputDir = mainprogram->gendir;
    std::string cmd = "\"" + pythonPath + "\" -u \"" + comfyMainPy +
                      "\" --listen 127.0.0.1 --port " + portArg + " --lowvram" + vramHeadroomFlag + " --output-directory \"" + outputDir + "\"";

    std::cerr << "[VideoGenRoom] Starting ComfyUI server: " << cmd << std::endl;

    // OLD: Used system() with start /B - shows console window briefly
    // std::string oldCmd = "start /B \"\" \"" + pythonPath + "\" \"" + comfyMainPy +
    //                      "\" --listen 127.0.0.1 --port 8188 --lowvram --output-directory \"" + outputDir + "\"";
    // std::string fullCmd = "cd /d \"" + comfyDir.string() + "\" && " + oldCmd;
    // system(fullCmd.c_str());

    // Launch hidden process and store handle for later termination
    if (!launchProcessHidden(cmd, comfyDir.string(), &comfyUIProcessHandle)) {
        std::cerr << "[VideoGenRoom] Error: Failed to launch ComfyUI process" << std::endl;
        return false;
    }
#else
    // On Linux/Mac, use nohup and & for background
    std::string outputDir = mainprogram->gendir;
    std::string logPath = mainprogram->temppath + "/comfyui_output.log";
    // No --lowvram on Linux: DynamicVRAM's fast streaming path uses Windows overlapped I/O
    // which isn't available on Linux, so --lowvram makes Gemma staging slower not faster.
    // Let DynamicVRAM manage sequencing in normal mode instead.
    std::string cmd = "cd \"" + comfyDir.string() + "\" && nohup \"" + pythonPath +
                      "\" \"" + comfyMainPy + "\" --listen 127.0.0.1 --port " + portArg + vramHeadroomFlag + " --output-directory \"" + outputDir + "\" >> \"" + logPath + "\" 2>&1 &";

    std::cerr << "[VideoGenRoom] Starting ComfyUI server: " << cmd << std::endl;
    system(cmd.c_str());
#endif

    updateStatus("ComfyUI server launched, waiting for startup...");
    comfyUIServerStarted = true;

    // Give the server a moment to start
    // The actual connection retry loop will handle waiting for it
    return true;
}

VideoGenHistoryItem::VideoGenHistoryItem() {
    this->box = new Boxx;
    this->box->vtxcoords->w = 0.15f;
    this->box->vtxcoords->h = 0.10f;
    this->box->lcolor[0] = 0.5f;
    this->box->lcolor[1] = 0.5f;
    this->box->lcolor[2] = 0.5f;
    this->box->lcolor[3] = 1.0f;
}

VideoGenHistoryItem::~VideoGenHistoryItem() {
    if (this->box) delete this->box;
    if (this->tex != (GLuint)-1) glDeleteTextures(1, &this->tex);
    if (this->layer) this->layer->close();
}

// Opens the video of a history item again after it was closed for being out of view.  It starts at the first frame.
static bool reopenHistoryVideo(VideoGenHistoryItem* item) {
    Layer* lay = new Layer(true);
    lay->dummy = true;
    lay->transfered = true;
    lay->open_video(0, item->path, true);

    // wait for video open
    std::unique_lock<std::mutex> olock(lay->endopenlock);
    lay->endopenvar.wait(olock, [&] { return lay->opened; });
    lay->opened = false;
    olock.unlock();
    if (mainprogram->openerr) {
        mainprogram->openerr = false;
        lay->close();
        return false;
    }

    lay->frame = 0.0f;
    lay->prevframe = -1;
    lay->ready = true;
    while (lay->ready) {
        lay->startdecode.notify_all();
    }
    std::unique_lock<std::mutex> lock(lay->enddecodelock);
    lay->enddecodevar.wait(lock, [&] { return lay->processed; });
    lay->processed = false;
    lock.unlock();

    lay->initialize(lay->decresult->width, lay->decresult->height);
    item->layer = lay;
    return true;
}

VideoGenRoom::VideoGenRoom() {
    // Create ComfyUI manager (initialization deferred to startGeneration)
    this->comfyManager = new ComfyUIManager();

    // Set up progress callback
    this->comfyManager->setProgressCallback([this](const GenerationProgress& p) {
        this->progressPercent = p.percentComplete;
        this->progressStatus = p.status;
        this->progressState = p.state;
        if (!p.outputPath.empty()) {
            this->loadOutputToHistory(p.outputPath);
        }
        if (p.state == GenerationProgress::State::COMPLETE) {
            // Reset to idle state after completion
            this->progressStatus = "Ready";
            this->progressState = GenerationProgress::State::IDLE;
        }
    });

    // Create menu
    this->videogenmenu = new Menu;

    // prompt box
    this->promptBox = new Boxx;
    this->promptBox->vtxcoords->x1 = 0.30f;
    this->promptBox->vtxcoords->y1 = -0.65f;
    this->promptBox->vtxcoords->w = 0.6f;
    this->promptBox->vtxcoords->h = 0.6f;
    this->promptBox->upvtxtoscr();

    // "ENHANCE" box - centered above promptBox's top edge (promptBox spans x 0.30-0.90, top
    // edge at y = -0.65+0.6 = -0.05)
    this->enhanceBox = new Boxx;
    this->enhanceBox->vtxcoords->x1 = 0.525f;
    this->enhanceBox->vtxcoords->y1 = this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h;
    this->enhanceBox->vtxcoords->w = 0.15f;
    this->enhanceBox->vtxcoords->h = 0.06f;
    this->enhanceBox->upvtxtoscr();

    // "CLEAR" box - immediately to the left of enhanceBox, same row
    this->clearPromptBox = new Boxx;
    this->clearPromptBox->vtxcoords->x1 = this->enhanceBox->vtxcoords->x1 - 0.02f - 0.10f;
    this->clearPromptBox->vtxcoords->y1 = this->enhanceBox->vtxcoords->y1;
    this->clearPromptBox->vtxcoords->w = 0.10f;
    this->clearPromptBox->vtxcoords->h = this->enhanceBox->vtxcoords->h;
    this->clearPromptBox->upvtxtoscr();

    // prompt history arrows - right of enhanceBox, same row (square, positioned every frame in handle())
    this->promptPrevBox = new Boxx;
    this->promptNextBox = new Boxx;
    for (Boxx* b : {this->promptPrevBox, this->promptNextBox}) {
        b->vtxcoords->y1 = this->enhanceBox->vtxcoords->y1;
        b->vtxcoords->h = this->enhanceBox->vtxcoords->h;
        b->vtxcoords->w = b->vtxcoords->h;
    }

    // negative prompt box
    this->negpromptBox = new Boxx;
    this->negpromptBox->vtxcoords->x1 = 0.30f;
    this->negpromptBox->vtxcoords->y1 = -0.95f;
    this->negpromptBox->vtxcoords->w = 0.6f;
    this->negpromptBox->vtxcoords->h = 0.2f;
    this->negpromptBox->upvtxtoscr();

    // "Multiple subject reference" description boxes - positioned every frame in handle() (they
    // share the prompt column with promptBox, which that preset shrinks to make room)
    for (int i = 0; i < 5; i++) {
        this->msrDescBox[i] = new Boxx;
        this->msrDescBox[i]->vtxcoords->x1 = 0.30f;
        this->msrDescBox[i]->vtxcoords->w = 0.6f;
    }

    // Initialize preview box (large, left side)
    // NOTE: previewBox/historyBox/historyScroll*/inputBoxY are all shifted up by mediaBoxShiftY
    // below to make room for the per-slot IC-LoRA control image strength sliders that sit
    // directly under loraControl1-4Box, just above the LoRA list dropdowns further down.
    const float mediaBoxShiftY = 0.30f;
    this->previewBox = new Boxx;
    this->previewBox->vtxcoords->x1 = -0.80f;
    this->previewBox->vtxcoords->y1 = 0.05f + mediaBoxShiftY;
    this->previewBox->vtxcoords->w = 0.6f;
    this->previewBox->vtxcoords->h = 0.5f;
    this->previewBox->upvtxtoscr();
    this->previewBox->lcolor[0] = 0.5f;
    this->previewBox->lcolor[1] = 0.5f;
    this->previewBox->lcolor[2] = 0.5f;
    this->previewBox->lcolor[3] = 1.0f;
    this->previewBox->tooltiptitle = "Video Preview ";
    this->previewBox->tooltip = "Shows the current or last generated video. ";

    // History container box
    this->historyBox = new Boxx;
    this->historyBox->vtxcoords->x1 = -0.80f;
    this->historyBox->vtxcoords->y1 = -0.25f + mediaBoxShiftY;
    this->historyBox->vtxcoords->w = 0.6f;
    this->historyBox->vtxcoords->h = 0.15f;
    this->historyBox->upvtxtoscr();

    // History scroll buttons
    this->historyScrollLeft = new Boxx;
    this->historyScrollLeft->vtxcoords->x1 = -0.82f;
    this->historyScrollLeft->vtxcoords->y1 = -0.30f + mediaBoxShiftY;
    this->historyScrollLeft->vtxcoords->w = 0.02f;
    this->historyScrollLeft->vtxcoords->h = 0.05f;
    this->historyScrollLeft->upvtxtoscr();

    this->historyScrollRight = new Boxx;
    this->historyScrollRight->vtxcoords->x1 = -0.20f;
    this->historyScrollRight->vtxcoords->y1 = -0.30f + mediaBoxShiftY;
    this->historyScrollRight->vtxcoords->w = 0.02f;
    this->historyScrollRight->vtxcoords->h = 0.05f;
    this->historyScrollRight->upvtxtoscr();


    float presetsx = 0.35f;
    float presetsy = 0.1f;
    float presetsw = 0.3f;
    float presetsh = 0.7f;

    // Presets container box (right side)
    this->presetsBox = new Boxx;
    this->presetsBox->vtxcoords->x1 = presetsx;
    this->presetsBox->vtxcoords->y1 = presetsy;
    this->presetsBox->vtxcoords->w = presetsw;
    this->presetsBox->vtxcoords->h = presetsh;
    this->presetsBox->upvtxtoscr();

    // Presets scroll buttons
    this->presetsScrollUp = new Boxx;
    this->presetsScrollUp->vtxcoords->x1 = presetsx + 0.31f;
    this->presetsScrollUp->vtxcoords->y1 = presetsy + 1.40f;
    this->presetsScrollUp->vtxcoords->w = 0.025f;
    this->presetsScrollUp->vtxcoords->h = 0.05f;
    this->presetsScrollUp->upvtxtoscr();

    this->presetsScrollDown = new Boxx;
    this->presetsScrollDown->vtxcoords->x1 = 0.66f;
    this->presetsScrollDown->vtxcoords->y1 = presetsy + 0.1f;
    this->presetsScrollDown->vtxcoords->w = 0.025f;
    this->presetsScrollDown->vtxcoords->h = 0.05f;
    this->presetsScrollDown->upvtxtoscr();

    // Input image boxes (bottom left area)
    float inputBoxX = -0.80f;
    float inputBoxY = -0.49f + mediaBoxShiftY;
    float inputBoxW = 0.15f;
    float inputBoxH = inputBoxW * glob->w * 9.0f / (glob->h * 16.0f);  // 16:9 in pixel space

    this->inputImageBox = new Boxx;
    this->inputImageBox->vtxcoords->x1 = inputBoxX + 0.22f;
    this->inputImageBox->vtxcoords->y1 = inputBoxY;
    this->inputImageBox->vtxcoords->w = inputBoxW;
    this->inputImageBox->vtxcoords->h = inputBoxH;
    this->inputImageBox->upvtxtoscr();
    this->inputImageBox->lcolor[0] = 0.4f;
    this->inputImageBox->lcolor[1] = 0.4f;
    this->inputImageBox->lcolor[2] = 0.6f;
    this->inputImageBox->lcolor[3] = 1.0f;
    this->inputImageBox->tooltiptitle = "Input Media ";
    this->inputImageBox->tooltip = "Drag an image or video here. Image for I2V presets, video for Remix. ";

    // CAMERA_WARP: "Edit Camera" button, positioned below the input box each frame (see handle())
    // since inputImageBox->vtxcoords->x1 itself shifts for FLF2V.
    this->cameraEditButtonBox = new Boxx;
    this->cameraEditButtonBox->vtxcoords->x1 = this->inputImageBox->vtxcoords->x1;
    this->cameraEditButtonBox->vtxcoords->y1 = inputBoxY - 0.075f;
    this->cameraEditButtonBox->vtxcoords->w = inputBoxW;
    this->cameraEditButtonBox->vtxcoords->h = 0.06f;
    this->cameraEditButtonBox->upvtxtoscr();
    this->cameraEditButtonBox->tooltiptitle = "Edit Camera ";
    this->cameraEditButtonBox->tooltip = "Set the camera angle/path to reproject this video to, using estimated depth. ";

    // LTX-2.5 FLF2V: last frame box, to the right of the input box (its "first frame" slot)
    this->lastFrameImageBox = new Boxx;
    this->lastFrameImageBox->vtxcoords->x1 = inputBoxX + 0.22f + inputBoxW + 0.02f;
    this->lastFrameImageBox->vtxcoords->y1 = inputBoxY;
    this->lastFrameImageBox->vtxcoords->w = inputBoxW;
    this->lastFrameImageBox->vtxcoords->h = inputBoxH;
    this->lastFrameImageBox->upvtxtoscr();
    this->lastFrameImageBox->lcolor[0] = 0.6f;
    this->lastFrameImageBox->lcolor[1] = 0.4f;
    this->lastFrameImageBox->lcolor[2] = 0.4f;
    this->lastFrameImageBox->lcolor[3] = 1.0f;
    this->lastFrameImageBox->tooltiptitle = "Last Frame ";
    this->lastFrameImageBox->tooltip = "Drag the end-frame image here for LTX-2.5 First & Last Frame to Video. ";

    // Single shared Content box, directly below the main input box - see
    // PresetInfo::requiresContentImage (LTX_FIRST_FRAME_EDIT's edited first frame).
    {
        const float contentGapY = 0.12f;  // room for the "INPUT" label + the box itself above
        const float strH = 0.075f;

        this->contentBox = new Boxx;
        this->contentBox->vtxcoords->x1 = inputImageBox->vtxcoords->x1;
        this->contentBox->vtxcoords->y1 = inputBoxY - inputBoxH - contentGapY;
        this->contentBox->vtxcoords->w = inputBoxW;
        this->contentBox->vtxcoords->h = inputBoxH;
        this->contentBox->upvtxtoscr();
        this->contentBox->lcolor[0] = 0.6f;
        this->contentBox->lcolor[1] = 0.5f;
        this->contentBox->lcolor[2] = 0.3f;
        this->contentBox->lcolor[3] = 1.0f;
        this->contentBox->tooltiptitle = "Content ";
        this->contentBox->tooltip = "Drag the content reference image here - the edited first frame for First Frame All Frames, ";

        this->contentStrengthParam = new Param;
        this->contentStrengthParam->name = "Strength";
        this->contentStrengthParam->value = 1.0f;
        this->contentStrengthParam->deflt = 1.0f;
        this->contentStrengthParam->range[0] = 0.0f;
        this->contentStrengthParam->range[1] = 1.5f;
        this->contentStrengthParam->sliding = true;
        this->contentStrengthParam->box->vtxcoords->x1 = this->contentBox->vtxcoords->x1;
        this->contentStrengthParam->box->vtxcoords->y1 = this->contentBox->vtxcoords->y1 - strH - 0.02f;
        this->contentStrengthParam->box->vtxcoords->w = inputBoxW;
        this->contentStrengthParam->box->vtxcoords->h = strH;
        this->contentStrengthParam->box->upvtxtoscr();
        this->contentStrengthParam->box->acolor[0] = 0.4f;
        this->contentStrengthParam->box->acolor[1] = 0.35f;
        this->contentStrengthParam->box->acolor[2] = 0.2f;
        this->contentStrengthParam->box->acolor[3] = 1.0f;
        this->contentStrengthParam->box->tooltiptitle = "Content strength ";
        this->contentStrengthParam->box->tooltip = "How strongly the Content reference is applied. ";
    }

    // FLUX.2 Klein style reference boxes - Text-to-Image is the only preset that shows these
    // (see PresetInfo::supportsStyleImages), and Text-to-Image hides the main input box (nothing
    // for it to hold - see the requiresImage||requiresVideo gate around it), so there's no longer
    // an input box gap to flank. 10 boxes total (FLUX.2's own multi-reference limit), as two rows
    // of 5, each row centered under the preview box/history list below (previewBox/historyBox:
    // x1=-0.80, w=0.6, center=-0.50) rather than centered on the input box's old position.
    float styleBoxW = 0.11f;
    float styleBoxH = styleBoxW * glob->w * 9.0f / (glob->h * 16.0f);
    float styleBoxY = inputBoxY;
    float inputX = inputBoxX + 0.22f;  // same as inputImageBox->vtxcoords->x1 - still used below
                                        // for the (hidden, legacy) LoRA control boxes' own layout
    float styleBoxGap = 0.01f;
    float styleClusterCenterX = -0.50f;  // matches previewBox/historyBox center
    float styleClusterW = 5.0f * styleBoxW + 4.0f * styleBoxGap;
    float styleClusterX0 = styleClusterCenterX - styleClusterW * 0.5f;
    // Row 2 sits below row 1's own strength sliders (strH/gap match the "Per-reference
    // strength sliders" block further down, which positions each slider directly under
    // its box), with an extra gap so the two rows read as visually distinct.
    const float styleStrH = 0.075f;
    float styleRow2Y = styleBoxY - styleStrH - 0.008f - 0.03f - styleBoxH;

    Boxx** styleBoxes[10] = {
        &this->style1ImageBox, &this->style2ImageBox, &this->style3ImageBox, &this->style4ImageBox,
        &this->style5ImageBox, &this->style6ImageBox, &this->style7ImageBox, &this->style8ImageBox,
        &this->style9ImageBox, &this->style10ImageBox,
    };
    for (int i = 0; i < 10; i++) {
        int row = i / 5;
        int col = i % 5;
        *styleBoxes[i] = new Boxx;
        Boxx* b = *styleBoxes[i];
        b->vtxcoords->x1 = styleClusterX0 + (float)col * (styleBoxW + styleBoxGap);
        b->vtxcoords->y1 = (row == 0) ? styleBoxY : styleRow2Y;
        b->vtxcoords->w = styleBoxW;
        b->vtxcoords->h = styleBoxH;
        b->upvtxtoscr();
        b->lcolor[0] = 0.4f; b->lcolor[1] = 0.6f; b->lcolor[2] = 0.4f; b->lcolor[3] = 1.0f;
        std::string n = std::to_string(i + 1);
        b->tooltiptitle = "Style " + n + " ";
        b->tooltip = "Drag an image here as style reference " + n + " for FLUX.2 Klein. ";
    }

    // IC-LoRA control image boxes (LTX-2.5 I2V/FLF2V only) - same box size/arrangement as the
    // FLUX.2 Klein style boxes above (2 left, 2 right of the main input image). Positions here
    // are just the I2V default; handle() repositions them every frame since the anchor point
    // depends on the current preset (single input box for I2V, the input+last-frame pair for
    // FLF2V).
    this->loraControl1Box = new Boxx;
    this->loraControl1Box->vtxcoords->x1 = inputX - 2.0f * (styleBoxW + 0.01f);
    this->loraControl1Box->vtxcoords->y1 = styleBoxY;
    this->loraControl1Box->vtxcoords->w = styleBoxW;
    this->loraControl1Box->vtxcoords->h = styleBoxH;
    this->loraControl1Box->upvtxtoscr();
    this->loraControl1Box->lcolor[0] = 0.5f; this->loraControl1Box->lcolor[1] = 0.3f;
    this->loraControl1Box->lcolor[2] = 0.6f; this->loraControl1Box->lcolor[3] = 1.0f;
    this->loraControl1Box->tooltiptitle = "LoRA 1 Control ";
    this->loraControl1Box->tooltip = "Drag a control image here for LoRA slot 1, if it's an IC-LoRA. ";

    this->loraControl2Box = new Boxx;
    this->loraControl2Box->vtxcoords->x1 = inputX - (styleBoxW + 0.01f);
    this->loraControl2Box->vtxcoords->y1 = styleBoxY;
    this->loraControl2Box->vtxcoords->w = styleBoxW;
    this->loraControl2Box->vtxcoords->h = styleBoxH;
    this->loraControl2Box->upvtxtoscr();
    this->loraControl2Box->lcolor[0] = 0.5f; this->loraControl2Box->lcolor[1] = 0.3f;
    this->loraControl2Box->lcolor[2] = 0.6f; this->loraControl2Box->lcolor[3] = 1.0f;
    this->loraControl2Box->tooltiptitle = "LoRA 2 Control ";
    this->loraControl2Box->tooltip = "Drag a control image here for LoRA slot 2, if it's an IC-LoRA. ";

    this->loraControl3Box = new Boxx;
    this->loraControl3Box->vtxcoords->x1 = inputX + inputBoxW + 0.01f;
    this->loraControl3Box->vtxcoords->y1 = styleBoxY;
    this->loraControl3Box->vtxcoords->w = styleBoxW;
    this->loraControl3Box->vtxcoords->h = styleBoxH;
    this->loraControl3Box->upvtxtoscr();
    this->loraControl3Box->lcolor[0] = 0.5f; this->loraControl3Box->lcolor[1] = 0.3f;
    this->loraControl3Box->lcolor[2] = 0.6f; this->loraControl3Box->lcolor[3] = 1.0f;
    this->loraControl3Box->tooltiptitle = "LoRA 3 Control ";
    this->loraControl3Box->tooltip = "Drag a control image here for LoRA slot 3, if it's an IC-LoRA. ";

    this->loraControl4Box = new Boxx;
    this->loraControl4Box->vtxcoords->x1 = inputX + inputBoxW + 0.01f + (styleBoxW + 0.01f);
    this->loraControl4Box->vtxcoords->y1 = styleBoxY;
    this->loraControl4Box->vtxcoords->w = styleBoxW;
    this->loraControl4Box->vtxcoords->h = styleBoxH;
    this->loraControl4Box->upvtxtoscr();
    this->loraControl4Box->lcolor[0] = 0.5f; this->loraControl4Box->lcolor[1] = 0.3f;
    this->loraControl4Box->lcolor[2] = 0.6f; this->loraControl4Box->lcolor[3] = 1.0f;
    this->loraControl4Box->tooltiptitle = "LoRA 4 Control ";
    this->loraControl4Box->tooltip = "Drag a control image here for LoRA slot 4, if it's an IC-LoRA. ";

    // Per-slot IC-LoRA control image strength sliders, positioned below each loraControlNBox
    // the same way the FLUX.2 Klein reference strength sliders sit below their style boxes
    // (below). x1 is re-synced to the live box position every frame in handle(), since
    // loraControl1-4Box shift horizontally depending on the active preset (I2V vs FLF2V).
    {
        const float strH = 0.075f;
        const float strY = styleBoxY - strH - 0.008f;

        Param** strArr[] = {&this->loraControlStrength1, &this->loraControlStrength2,
                             &this->loraControlStrength3, &this->loraControlStrength4};
        Boxx*  boxes[]  = {this->loraControl1Box, this->loraControl2Box,
                            this->loraControl3Box, this->loraControl4Box};

        for (int i = 0; i < 4; i++) {
            float bx = boxes[i]->vtxcoords->x1;

            *strArr[i] = new Param;
            (*strArr[i])->name = "Strength";
            (*strArr[i])->value = 0.5f;
            (*strArr[i])->deflt = 0.5f;
            (*strArr[i])->range[0] = 0.0f;
            (*strArr[i])->range[1] = 1.0f;
            (*strArr[i])->sliding = true;
            (*strArr[i])->box->vtxcoords->x1 = bx;
            (*strArr[i])->box->vtxcoords->y1 = strY;
            (*strArr[i])->box->vtxcoords->w  = styleBoxW;
            (*strArr[i])->box->vtxcoords->h  = strH;
            (*strArr[i])->box->upvtxtoscr();
            (*strArr[i])->box->acolor[0] = 0.3f;
            (*strArr[i])->box->acolor[1] = 0.3f;
            (*strArr[i])->box->acolor[2] = 0.5f;
            (*strArr[i])->box->acolor[3] = 1.0f;
            (*strArr[i])->box->tooltiptitle = "LoRA " + std::to_string(i + 1) + " control image strength ";
            (*strArr[i])->box->tooltip = "How strongly this LoRA slot's control image anchors its frame. Higher = more faithful to the image, but can overpower the prompt. ";
        }
    }

    // Per-slot CONTENT reference image boxes - a second, appearance-focused reference input
    // alongside the CONTROL boxes above, for whichever future per-LoRA JSON tweak turns out to
    // need one (mode is looked up via ComfyUIInstaller::findLoraModeOverride()'s
    // needsContentImage flag - no currently registered LoRA sets it, so this row stays hidden
    // until one does). Stacked directly below the CONTROL row/strength sliders, same x
    // positions and width so the two rows line up.
    {
        const float strH = 0.075f;
        // The 0.008f gap right after strH used to put this row's TITLE (rendered at
        // contentY+styleBoxH+0.01, i.e. just above the box - see the "LORA N CONTENT"/"Edit CAM"
        // render_text calls below) only ~0.002 clear of the CONTROL-strength slider's own bottom
        // edge - well inside normal glyph height, so the title visibly overlapped/got clipped by
        // that slider box. Widened to give the title real breathing room.
        const float contentY = styleBoxY - strH - 0.03f - styleBoxH - 0.008f;

        Boxx** boxArr[] = {&this->loraContent1Box, &this->loraContent2Box,
                            &this->loraContent3Box, &this->loraContent4Box};
        Boxx*  ctrlBoxes[] = {this->loraControl1Box, this->loraControl2Box,
                               this->loraControl3Box, this->loraControl4Box};

        for (int i = 0; i < 4; i++) {
            float bx = ctrlBoxes[i]->vtxcoords->x1;

            *boxArr[i] = new Boxx;
            (*boxArr[i])->vtxcoords->x1 = bx;
            (*boxArr[i])->vtxcoords->y1 = contentY;
            (*boxArr[i])->vtxcoords->w  = styleBoxW;
            (*boxArr[i])->vtxcoords->h  = styleBoxH;
            (*boxArr[i])->upvtxtoscr();
            (*boxArr[i])->lcolor[0] = 0.6f; (*boxArr[i])->lcolor[1] = 0.5f;
            (*boxArr[i])->lcolor[2] = 0.3f; (*boxArr[i])->lcolor[3] = 1.0f;
            (*boxArr[i])->tooltiptitle = "LoRA " + std::to_string(i + 1) + " Content ";
            (*boxArr[i])->tooltip = "Drag an appearance/content reference image here for LoRA slot " + std::to_string(i + 1) + ", if it needs one. ";
        }
    }

    // CONTENT strength sliders, positioned below each loraContentNBox. Must match the same
    // widened 0.03f gap contentY (above) now uses instead of 0.008f, or this slider would land
    // partway inside the content box it's supposed to sit below.
    {
        const float strH = 0.075f;
        const float strY = styleBoxY - strH - 0.03f - styleBoxH - 0.008f - strH - 0.008f;

        Param** strArr[] = {&this->loraContentStrength1, &this->loraContentStrength2,
                             &this->loraContentStrength3, &this->loraContentStrength4};
        Boxx*  boxes[]  = {this->loraContent1Box, this->loraContent2Box,
                            this->loraContent3Box, this->loraContent4Box};

        for (int i = 0; i < 4; i++) {
            float bx = boxes[i]->vtxcoords->x1;

            *strArr[i] = new Param;
            (*strArr[i])->name = "Strength";
            (*strArr[i])->value = 0.5f;
            (*strArr[i])->deflt = 0.5f;
            (*strArr[i])->range[0] = 0.0f;
            (*strArr[i])->range[1] = 1.0f;
            (*strArr[i])->sliding = true;
            (*strArr[i])->box->vtxcoords->x1 = bx;
            (*strArr[i])->box->vtxcoords->y1 = strY;
            (*strArr[i])->box->vtxcoords->w  = styleBoxW;
            (*strArr[i])->box->vtxcoords->h  = strH;
            (*strArr[i])->box->upvtxtoscr();
            (*strArr[i])->box->acolor[0] = 0.4f;
            (*strArr[i])->box->acolor[1] = 0.35f;
            (*strArr[i])->box->acolor[2] = 0.2f;
            (*strArr[i])->box->acolor[3] = 1.0f;
            (*strArr[i])->box->tooltiptitle = "LoRA " + std::to_string(i + 1) + " content image strength ";
            (*strArr[i])->box->tooltip = "How strongly this LoRA slot's content reference influences appearance. ";
        }
    }

    // Per-reference strength sliders, positioned below each style image box (each row's
    // sliders sit under that row's own boxes - derived from the box's own y1 rather than
    // a single shared row Y, so this doesn't need to know about the two-row layout itself).
    {
        const float strH = 0.075f;

        Param** strArr[] = {
            &this->style1Strength, &this->style2Strength, &this->style3Strength, &this->style4Strength,
            &this->style5Strength, &this->style6Strength, &this->style7Strength, &this->style8Strength,
            &this->style9Strength, &this->style10Strength,
        };
        Boxx* boxes[] = {
            this->style1ImageBox, this->style2ImageBox, this->style3ImageBox, this->style4ImageBox,
            this->style5ImageBox, this->style6ImageBox, this->style7ImageBox, this->style8ImageBox,
            this->style9ImageBox, this->style10ImageBox,
        };

        for (int i = 0; i < 10; i++) {
            float bx = boxes[i]->vtxcoords->x1;
            float strY = boxes[i]->vtxcoords->y1 - strH - 0.008f;

            *strArr[i] = new Param;
            (*strArr[i])->name = "Strength";
            (*strArr[i])->value = 0.85f;
            (*strArr[i])->deflt = 0.85f;
            (*strArr[i])->range[0] = 0.0f;
            (*strArr[i])->range[1] = 2.0f;
            (*strArr[i])->sliding = true;
            (*strArr[i])->box->vtxcoords->x1 = bx;
            (*strArr[i])->box->vtxcoords->y1 = strY;
            (*strArr[i])->box->vtxcoords->w  = styleBoxW;
            (*strArr[i])->box->vtxcoords->h  = strH;
            (*strArr[i])->box->upvtxtoscr();
            (*strArr[i])->box->acolor[0] = 0.2f;
            (*strArr[i])->box->acolor[1] = 0.4f;
            (*strArr[i])->box->acolor[2] = 0.2f;
            (*strArr[i])->box->acolor[3] = 1.0f;
        }
    }

    /*this->controlNetBox = new Boxx;
    this->controlNetBox->vtxcoords->x1 = inputBoxX + 0.22f;
    this->controlNetBox->vtxcoords->y1 = inputBoxY;
    this->controlNetBox->vtxcoords->w = inputBoxW;
    this->controlNetBox->vtxcoords->h = inputBoxH;
    this->controlNetBox->upvtxtoscr();
    this->controlNetBox->lcolor[0] = 0.6f;
    this->controlNetBox->lcolor[1] = 0.4f;
    this->controlNetBox->lcolor[2] = 0.4f;
    this->controlNetBox->lcolor[3] = 1.0f;
    this->controlNetBox->tooltiptitle = "ControlNet Image/Video ";
    this->controlNetBox->tooltip = "Drag a depth/edge/pose image or video here for ControlNet guidance. Video provides per-frame control. ";
*/
    /*this->styleImageBox = new Boxx;
    this->styleImageBox->vtxcoords->x1 = inputBoxX + 0.31f;
    this->styleImageBox->vtxcoords->y1 = inputBoxY;
    this->styleImageBox->vtxcoords->w = inputBoxW;
    this->styleImageBox->vtxcoords->h = inputBoxH;
    this->styleImageBox->upvtxtoscr();
    this->styleImageBox->lcolor[0] = 0.4f;
    this->styleImageBox->lcolor[1] = 0.6f;
    this->styleImageBox->lcolor[2] = 0.4f;
    this->styleImageBox->lcolor[3] = 1.0f;
    this->styleImageBox->tooltiptitle = "Style Image ";
    this->styleImageBox->tooltip = "Drag an image here for style transfer. ";
*/
    // Generate/Cancel buttons - pushed almost to the left screen edge (true edge is -1.0f,
    // as used elsewhere in the app, e.g. mixer.cpp/program.cpp flush-left boxes)
    float genCancelX = -0.98f;
    float genCancelW = 0.15f;

    this->generateButton = new Boxx;
    this->generateButton->vtxcoords->x1 = genCancelX + genCancelW - 0.065f;
    this->generateButton->vtxcoords->y1 = -0.70f;
    this->generateButton->vtxcoords->w = genCancelW;
    this->generateButton->vtxcoords->h = 0.10f;
    this->generateButton->upvtxtoscr();

    // Same slot as Generate (they're mutually exclusive states, never shown together)
    this->cancelButton = new Boxx;
    this->cancelButton->vtxcoords->x1 = genCancelX + genCancelW - 0.065f;
    this->cancelButton->vtxcoords->y1 = -0.70f;
    this->cancelButton->vtxcoords->w = genCancelW;
    this->cancelButton->vtxcoords->h = 0.10f;
    this->cancelButton->upvtxtoscr();

    // Progress box - shifted as far left as possible, immediately right of Generate/Cancel
    this->progressBox = new Boxx;
    this->progressBox->vtxcoords->x1 = genCancelX + genCancelW - 0.065f;
    this->progressBox->vtxcoords->y1 = -0.85f;
    this->progressBox->vtxcoords->w = 0.30f;
    this->progressBox->vtxcoords->h = 0.10f;
    this->progressBox->upvtxtoscr();

    // =====================
    // Create Parameters
    // =====================

    float paramx = -0.02f;
    float paramy = 0.6f;
    float paramw = 0.24f;
    float paramh = 0.1f;

    // Backend selection - options will be built dynamically based on installation status
    this->backendParam = new Param;
    this->backendParam->type = FF_TYPE_OPTION;
    this->backendParam->name = "Backend";
    // Options are populated by rebuildBackendOptions()
    this->backendParam->value = 0;
    this->backendParam->deflt = 0;
    this->backendParam->range[0] = 0;
    this->backendParam->range[1] = 1;  // Will be updated by rebuildBackendOptions()
    this->backendParam->sliding = false;
    this->backendParam->box->vtxcoords->x1 = paramx;
    this->backendParam->box->vtxcoords->y1 = paramy - paramh * 2.0f;
    this->backendParam->box->vtxcoords->w = paramw;
    this->backendParam->box->vtxcoords->h = 0.075f;
    this->backendParam->box->upvtxtoscr();
    this->backendParam->box->acolor[0] = 0.2f;
    this->backendParam->box->acolor[1] = 0.3f;
    this->backendParam->box->acolor[2] = 0.5f;
    this->backendParam->box->acolor[3] = 1.0f;
    this->backendParam->box->tooltiptitle = "Select generation backend ";
    this->backendParam->box->tooltip = "Only installed backends are shown. ";

    // Build backend options based on installation status
    rebuildBackendOptions();

    // Seed
    this->seed = new Param;
    this->seed->name = "Seed";
    this->seed->value = -1;
    this->seed->deflt = -1;
    this->seed->range[0] = -1;
    this->seed->range[1] = 999999;
    this->seed->sliding = false;
    this->seed->box->vtxcoords->x1 = paramx;
    this->seed->box->vtxcoords->y1 = paramy - paramh * 3;
    this->seed->box->vtxcoords->w = paramw * 0.5f;
    this->seed->box->vtxcoords->h = 0.075f;
    this->seed->box->upvtxtoscr();
    this->seed->box->acolor[0] = 0.2f;
    this->seed->box->acolor[1] = 0.2f;
    this->seed->box->acolor[2] = 0.4f;
    this->seed->box->acolor[3] = 1.0f;
    this->seed->box->tooltiptitle = "Random seed ";
    this->seed->box->tooltip = "-1 for random seed, or set a specific value for reproducibility. ";

    // Steps
    this->steps = new Param;
    this->steps->name = "Steps";
    this->steps->value = 20;
    this->steps->deflt = 20;
    this->steps->range[0] = 1;
    this->steps->range[1] = 50;
    this->steps->sliding = false;
    this->steps->box->vtxcoords->x1 = paramx + paramw * 0.55f;
    this->steps->box->vtxcoords->y1 = paramy - paramh * 3;
    this->steps->box->vtxcoords->w = paramw * 0.45f;
    this->steps->box->vtxcoords->h = 0.075f;
    this->steps->box->upvtxtoscr();
    this->steps->box->acolor[0] = 0.2f;
    this->steps->box->acolor[1] = 0.2f;
    this->steps->box->acolor[2] = 0.4f;
    this->steps->box->acolor[3] = 1.0f;
    this->steps->box->tooltiptitle = "Inference steps ";
    this->steps->box->tooltip = "More steps = higher quality but slower. ";

    // CFG Scale
    this->cfgScale = new Param;
    this->cfgScale->name = "Prompt adherence";
    this->cfgScale->value = 10.0f;
    this->cfgScale->deflt = 10.0f;
    this->cfgScale->range[0] = 1.0f;
    this->cfgScale->range[1] = 20.0f;
    this->cfgScale->sliding = true;
    this->cfgScale->box->vtxcoords->x1 = paramx;
    this->cfgScale->box->vtxcoords->y1 = paramy - paramh * 4;
    this->cfgScale->box->vtxcoords->w = paramw;
    this->cfgScale->box->vtxcoords->h = 0.075f;
    this->cfgScale->box->upvtxtoscr();
    this->cfgScale->box->acolor[0] = 0.2f;
    this->cfgScale->box->acolor[1] = 0.2f;
    this->cfgScale->box->acolor[2] = 0.4f;
    this->cfgScale->box->acolor[3] = 1.0f;
    this->cfgScale->box->tooltiptitle = "Prompt adherence ";
    this->cfgScale->box->tooltip = "Classifier-free guidance strength. Higher = more prompt adherence. ";

    // Frames (LTX-2.5 requires 1+8n: 9,17,25,33,41,49,57,65,73,81,89,97,105,113,121,129...)
    this->frames = new Param;
    this->frames->name = "Frames";
    this->frames->value = 65;
    this->frames->deflt = 65;
    this->frames->range[0] = 5;
    this->frames->range[1] = 129;
    this->frames->sliding = false;
    this->frames->box->vtxcoords->x1 = paramx;
    this->frames->box->vtxcoords->y1 = paramy - paramh * 5;
    this->frames->box->vtxcoords->w = paramw * 0.5f;
    this->frames->box->vtxcoords->h = 0.075f;
    this->frames->box->upvtxtoscr();
    this->frames->box->acolor[0] = 0.4f;
    this->frames->box->acolor[1] = 0.2f;
    this->frames->box->acolor[2] = 0.2f;
    this->frames->box->acolor[3] = 1.0f;
    this->frames->box->tooltiptitle = "Number of frames ";
    this->frames->box->tooltip = "LTX-2.5: use 1+8n (9,17,25,33,41,49...129). ";

    // Width
    this->width = new Param;
    this->width->name = "Width";
    this->width->value = 640;
    this->width->deflt = 640;
    this->width->range[0] = 128;
    this->width->range[1] = 1280;
    this->width->sliding = false;
    this->width->box->vtxcoords->x1 = paramx;
    this->width->box->vtxcoords->y1 = paramy - paramh * 6;
    this->width->box->vtxcoords->w = paramw * 0.5f;
    this->width->box->vtxcoords->h = 0.075f;
    this->width->box->upvtxtoscr();
    this->width->box->acolor[0] = 0.4f;
    this->width->box->acolor[1] = 0.2f;
    this->width->box->acolor[2] = 0.2f;
    this->width->box->acolor[3] = 1.0f;
    this->width->box->tooltiptitle = "Output width ";
    this->width->box->tooltip = "Width of generated video in pixels. ";

    // Height
    this->height = new Param;
    this->height->name = "Height";
    this->height->value = 368;
    this->height->deflt = 368;
    this->height->range[0] = 128;
    this->height->range[1] = 720;
    this->height->sliding = false;
    this->height->box->vtxcoords->x1 = paramx + paramw * 0.55f;
    this->height->box->vtxcoords->y1 = paramy - paramh * 6;
    this->height->box->vtxcoords->w = paramw * 0.45f;
    this->height->box->vtxcoords->h = 0.075f;
    this->height->box->upvtxtoscr();
    this->height->box->acolor[0] = 0.4f;
    this->height->box->acolor[1] = 0.2f;
    this->height->box->acolor[2] = 0.2f;
    this->height->box->acolor[3] = 1.0f;
    this->height->box->tooltiptitle = "Output height ";
    this->height->box->tooltip = "Height of generated video in pixels. ";

    // FPS
    this->fps = new Param;
    this->fps->name = "FPS";
    this->fps->value = 8.0f;
    this->fps->deflt = 8.0f;
    this->fps->range[0] = 1.0f;
    this->fps->range[1] = 30.0f;
    this->fps->sliding = true;
    this->fps->box->vtxcoords->x1 = paramx + paramw * 0.55f;
    this->fps->box->vtxcoords->y1 = paramy - paramh * 5;
    this->fps->box->vtxcoords->w = paramw * 0.45f;
    this->fps->box->vtxcoords->h = 0.075f;
    this->fps->box->upvtxtoscr();
    this->fps->box->acolor[0] = 0.4f;
    this->fps->box->acolor[1] = 0.2f;
    this->fps->box->acolor[2] = 0.2f;
    this->fps->box->acolor[3] = 1.0f;
    this->fps->box->tooltiptitle = "Frames per second ";
    this->fps->box->tooltip = "Output video frame rate. ";

    // Denoise strength (for I2V) - higher = more motion/creativity, lower = more faithful
    this->denoiseStrength = new Param;
    this->denoiseStrength->name = "Keep original";
    this->denoiseStrength->value = 1.0f;
    this->denoiseStrength->deflt = 1.0f;
    this->denoiseStrength->range[0] = 0.0f;
    this->denoiseStrength->range[1] = 1.0f;
    this->denoiseStrength->sliding = true;
    this->denoiseStrength->box->vtxcoords->x1 = paramx;
    this->denoiseStrength->box->vtxcoords->y1 = paramy - paramh * 11;
    this->denoiseStrength->box->vtxcoords->w = paramw;
    this->denoiseStrength->box->vtxcoords->h = 0.075f;
    this->denoiseStrength->box->upvtxtoscr();
    this->denoiseStrength->box->acolor[0] = 0.4f;
    this->denoiseStrength->box->acolor[1] = 0.3f;
    this->denoiseStrength->box->acolor[2] = 0.4f;
    this->denoiseStrength->box->acolor[3] = 1.0f;
    this->denoiseStrength->box->tooltiptitle = "Keep input image ";
    this->denoiseStrength->box->tooltip = "In how much do we adhere to the input image? Higher = more faithful to input, lower = more creative freedom. ";

    // FLF2V guide anchor strengths (LTX-2.5 only) - independent per end, same row as
    // denoiseStrength above (mutually exclusive presets, never shown together)
    this->flf2vFirstFrameStrength = new Param;
    this->flf2vFirstFrameStrength->name = "Keep First";
    this->flf2vFirstFrameStrength->value = 0.7f;
    this->flf2vFirstFrameStrength->deflt = 0.7f;
    this->flf2vFirstFrameStrength->range[0] = 0.0f;
    this->flf2vFirstFrameStrength->range[1] = 1.0f;
    this->flf2vFirstFrameStrength->sliding = true;
    this->flf2vFirstFrameStrength->box->vtxcoords->x1 = paramx;
    this->flf2vFirstFrameStrength->box->vtxcoords->y1 = paramy - paramh * 11;
    this->flf2vFirstFrameStrength->box->vtxcoords->w = paramw * 0.48f;
    this->flf2vFirstFrameStrength->box->vtxcoords->h = 0.075f;
    this->flf2vFirstFrameStrength->box->upvtxtoscr();
    this->flf2vFirstFrameStrength->box->acolor[0] = 0.4f;
    this->flf2vFirstFrameStrength->box->acolor[1] = 0.3f;
    this->flf2vFirstFrameStrength->box->acolor[2] = 0.4f;
    this->flf2vFirstFrameStrength->box->acolor[3] = 1.0f;
    this->flf2vFirstFrameStrength->box->tooltiptitle = "Keep first frame ";
    this->flf2vFirstFrameStrength->box->tooltip = "How rigidly the first-frame image anchors the start of the video. Higher = more faithful to it, lower = more creative freedom. ";

    this->flf2vLastFrameStrength = new Param;
    this->flf2vLastFrameStrength->name = "Keep Last";
    this->flf2vLastFrameStrength->value = 0.7f;
    this->flf2vLastFrameStrength->deflt = 0.7f;
    this->flf2vLastFrameStrength->range[0] = 0.0f;
    this->flf2vLastFrameStrength->range[1] = 1.0f;
    this->flf2vLastFrameStrength->sliding = true;
    this->flf2vLastFrameStrength->box->vtxcoords->x1 = paramx + paramw * 0.52f;
    this->flf2vLastFrameStrength->box->vtxcoords->y1 = paramy - paramh * 11;
    this->flf2vLastFrameStrength->box->vtxcoords->w = paramw * 0.48f;
    this->flf2vLastFrameStrength->box->vtxcoords->h = 0.075f;
    this->flf2vLastFrameStrength->box->upvtxtoscr();
    this->flf2vLastFrameStrength->box->acolor[0] = 0.4f;
    this->flf2vLastFrameStrength->box->acolor[1] = 0.3f;
    this->flf2vLastFrameStrength->box->acolor[2] = 0.4f;
    this->flf2vLastFrameStrength->box->acolor[3] = 1.0f;
    this->flf2vLastFrameStrength->box->tooltiptitle = "Keep last frame ";
    this->flf2vLastFrameStrength->box->tooltip = "How rigidly the last-frame image anchors the end of the video. Higher = more faithful to it, lower = more creative freedom. ";

    // LTX Multiple subject reference: Licon MSR LoRA strength, same row as the other
    // preset-specific strength sliders above (mutually exclusive presets)
    this->msrLoraStrength = new Param;
    this->msrLoraStrength->name = "Strength";
    this->msrLoraStrength->value = 1.2f;
    this->msrLoraStrength->deflt = 1.2f;
    this->msrLoraStrength->range[0] = 0.0f;
    this->msrLoraStrength->range[1] = 2.0f;
    this->msrLoraStrength->sliding = true;
    this->msrLoraStrength->box->vtxcoords->x1 = paramx;
    this->msrLoraStrength->box->vtxcoords->y1 = paramy - paramh * 11;
    this->msrLoraStrength->box->vtxcoords->w = paramw;
    this->msrLoraStrength->box->vtxcoords->h = 0.075f;
    this->msrLoraStrength->box->upvtxtoscr();
    this->msrLoraStrength->box->acolor[0] = 0.4f;
    this->msrLoraStrength->box->acolor[1] = 0.3f;
    this->msrLoraStrength->box->acolor[2] = 0.4f;
    this->msrLoraStrength->box->acolor[3] = 1.0f;
    this->msrLoraStrength->box->tooltiptitle = "Subject reference strength ";
    this->msrLoraStrength->box->tooltip = "How strongly the reference images are applied. Higher = better identity/face retention, but too high gives oversaturated, less defined results with less control over e.g. lighting. ";

    // Flux denoise strength (direct, not inverted) - higher = more creative
    this->fluxDenoiseStrength = new Param;
    this->fluxDenoiseStrength->name = "Keep original";
    this->fluxDenoiseStrength->value = 0.25f;
    this->fluxDenoiseStrength->deflt = 0.25f;
    this->fluxDenoiseStrength->range[0] = 0.0f;
    this->fluxDenoiseStrength->range[1] = 1.0f;
    this->fluxDenoiseStrength->sliding = true;
    this->fluxDenoiseStrength->box->vtxcoords->x1 = paramx;
    this->fluxDenoiseStrength->box->vtxcoords->y1 = paramy - paramh * 11;
    this->fluxDenoiseStrength->box->vtxcoords->w = paramw;
    this->fluxDenoiseStrength->box->vtxcoords->h = 0.075f;
    this->fluxDenoiseStrength->box->upvtxtoscr();
    this->fluxDenoiseStrength->box->acolor[0] = 0.3f;
    this->fluxDenoiseStrength->box->acolor[1] = 0.3f;
    this->fluxDenoiseStrength->box->acolor[2] = 0.5f;
    this->fluxDenoiseStrength->box->acolor[3] = 1.0f;
    this->fluxDenoiseStrength->box->tooltiptitle = "Keep input image ";
    this->fluxDenoiseStrength->box->tooltip = "In how much do we adhere to the input image? Higher = more faithful to input, lower = more creative freedom. ";

    // Main input box's own Strength slider - LTX_CHARACTER_RETENTION only (feeds its
    // LTXIdentityOverlapConditioning's phase_scale). Same shared exclusive row as the other
    // per-preset strength sliders above/below - only one of these is ever shown at a time.
    this->inputStrengthParam = new Param;
    this->inputStrengthParam->name = "Strength";
    this->inputStrengthParam->value = 1.0f;
    this->inputStrengthParam->deflt = 1.0f;
    this->inputStrengthParam->range[0] = 0.0f;
    this->inputStrengthParam->range[1] = 2.0f;
    this->inputStrengthParam->sliding = true;
    this->inputStrengthParam->box->vtxcoords->x1 = paramx;
    this->inputStrengthParam->box->vtxcoords->y1 = paramy - paramh * 11;
    this->inputStrengthParam->box->vtxcoords->w = paramw;
    this->inputStrengthParam->box->vtxcoords->h = 0.075f;
    this->inputStrengthParam->box->upvtxtoscr();
    this->inputStrengthParam->box->acolor[0] = 0.5f;
    this->inputStrengthParam->box->acolor[1] = 0.3f;
    this->inputStrengthParam->box->acolor[2] = 0.3f;
    this->inputStrengthParam->box->acolor[3] = 1.0f;
    this->inputStrengthParam->box->tooltiptitle = "Reference strength ";
    this->inputStrengthParam->box->tooltip = "How strongly the input image's identity is imposed. ";

    // Remix strength
    this->remixStrength = new Param;
    this->remixStrength->name = "Remix";
    this->remixStrength->value = 0.5f;
    this->remixStrength->deflt = 0.5f;
    this->remixStrength->range[0] = 0.0f;
    this->remixStrength->range[1] = 1.0f;
    this->remixStrength->sliding = true;
    this->remixStrength->box->vtxcoords->x1 = paramx;
    this->remixStrength->box->vtxcoords->y1 = paramy - paramh * 11;
    this->remixStrength->box->vtxcoords->w = paramw;
    this->remixStrength->box->vtxcoords->h = 0.075f;
    this->remixStrength->box->upvtxtoscr();
    this->remixStrength->box->acolor[0] = 0.3f;
    this->remixStrength->box->acolor[1] = 0.4f;
    this->remixStrength->box->acolor[2] = 0.3f;
    this->remixStrength->box->acolor[3] = 1.0f;
    this->remixStrength->box->tooltiptitle = "Remix strength ";
    this->remixStrength->box->tooltip = "How much to transform from input. Lower = preserves input better (smooth continuation), higher = more creative freedom. ";

    // Style strength for IP2V / style transfer
    this->styleStrength = new Param;
    this->styleStrength->name = "Style";
    this->styleStrength->value = 0.8f;
    this->styleStrength->deflt = 0.8f;
    this->styleStrength->range[0] = 0.0f;
    this->styleStrength->range[1] = 1.0f;
    this->styleStrength->sliding = true;
    this->styleStrength->box->vtxcoords->x1 = paramx;
    this->styleStrength->box->vtxcoords->y1 = paramy - paramh * 10;  // Same row as remixStrength (they're exclusive)
    this->styleStrength->box->vtxcoords->w = paramw;
    this->styleStrength->box->vtxcoords->h = 0.075f;
    this->styleStrength->box->upvtxtoscr();
    this->styleStrength->box->acolor[0] = 0.4f;
    this->styleStrength->box->acolor[1] = 0.5f;
    this->styleStrength->box->acolor[2] = 0.3f;
    this->styleStrength->box->acolor[3] = 1.0f;
    this->styleStrength->box->tooltiptitle = "Style strength ";
    this->styleStrength->box->tooltip = "How strongly to apply the style image. Higher = more style influence, lower = more prompt influence. ";

    // LoRA selection - any LTX-2.5 preset (T2V, I2V, FLF2V), 4 simultaneous slots. Each
    // dropdown+strength pair sits on one compact row, rows 13-16. Options are populated by
    // rebuildLoraOptions() once ComfyUI is connected (querying the live server every frame
    // would be far too expensive), mirroring how rebuildBackendOptions() defers to
    // installation state.
    //
    // Positioned in its own strip between the Generate/Cancel+progress box (far left) and the
    // main green PARAMETERS panel (paramx/paramw) - not using paramx itself, since this needs
    // to sit to the left of that panel, not inside it.
    float loraParamX = genCancelX + genCancelW - 0.035f /* progressBox x1 */ + 0.30f /* progressBox w */ + 0.01f /* gap */;
    {
        Param** loraParams[4]    = {&this->loraParam1, &this->loraParam2, &this->loraParam3, &this->loraParam4};
        Param** loraStrengths[4] = {&this->loraStrength1, &this->loraStrength2, &this->loraStrength3, &this->loraStrength4};
        // Requested width is the base dropdown width x2.5, but that pushes the strength slider
        // past the green PARAMETERS panel's left edge (-0.07f) - dialed back to the largest
        // factor that still lands the strength sliders left of it, with a small margin.
        float dropdownWidthMultiplier = 2.25f;
        float dropdownW = paramw * 0.62f * dropdownWidthMultiplier + 0.075f;
        float strengthW = paramw * 0.35f;
        float strengthX = loraParamX + dropdownW + paramw * 0.03f;

        for (int i = 0; i < 4; i++) {
            float rowY = paramy - paramh * (13 + i);

            *loraParams[i] = new Param;
            (*loraParams[i])->type = FF_TYPE_OPTION;
            (*loraParams[i])->name = "LoRA " + std::to_string(i + 1);
            (*loraParams[i])->options.push_back("None");
            (*loraParams[i])->value = 0;
            (*loraParams[i])->deflt = 0;
            (*loraParams[i])->range[0] = 0;
            (*loraParams[i])->range[1] = 0;
            (*loraParams[i])->sliding = false;
            (*loraParams[i])->box->vtxcoords->x1 = loraParamX;
            (*loraParams[i])->box->vtxcoords->y1 = rowY + 0.06f;
            (*loraParams[i])->box->vtxcoords->w = dropdownW;
            (*loraParams[i])->box->vtxcoords->h = 0.075f;
            (*loraParams[i])->box->upvtxtoscr();
            (*loraParams[i])->box->acolor[0] = 0.3f;
            (*loraParams[i])->box->acolor[1] = 0.3f;
            (*loraParams[i])->box->acolor[2] = 0.4f;
            (*loraParams[i])->box->acolor[3] = 1.0f;
            (*loraParams[i])->box->tooltiptitle = "LoRA " + std::to_string(i + 1) + " ";
            (*loraParams[i])->box->tooltip = "Apply a LoRA on top of the LTX-2.5 model. Only files already installed in ComfyUI's models/loras/ folder (plus the online catalog) are listed. ";

            *loraStrengths[i] = new Param;
            (*loraStrengths[i])->name = "Str " + std::to_string(i + 1);
            (*loraStrengths[i])->value = 2.0f;
            (*loraStrengths[i])->deflt = 2.0f;
            (*loraStrengths[i])->range[0] = 0.0f;
            (*loraStrengths[i])->range[1] = 2.0f;
            (*loraStrengths[i])->sliding = true;
            (*loraStrengths[i])->box->vtxcoords->x1 = strengthX;
            (*loraStrengths[i])->box->vtxcoords->y1 = rowY + 0.06f;
            (*loraStrengths[i])->box->vtxcoords->w = strengthW;
            (*loraStrengths[i])->box->vtxcoords->h = 0.075f;
            (*loraStrengths[i])->box->upvtxtoscr();
            (*loraStrengths[i])->box->acolor[0] = 0.3f;
            (*loraStrengths[i])->box->acolor[1] = 0.3f;
            (*loraStrengths[i])->box->acolor[2] = 0.5f;
            (*loraStrengths[i])->box->acolor[3] = 1.0f;
            (*loraStrengths[i])->box->tooltiptitle = "LoRA " + std::to_string(i + 1) + " strength ";
            (*loraStrengths[i])->box->tooltip = "How strongly to apply this LoRA slot. 1.0 = as trained. ";
        }
    }

    // LoRA install button - copies a locally chosen LoRA file into ComfyUI's models/loras/
    // folder so it shows up in the LoRA dropdowns above. Positioned on the paramx/paramw
    // column (the one used by every "normal" param above, directly under the green
    // PARAMETERS panel) at the same row height as the bottom two LoRA slots (rows 15-16) -
    // rows 17+ on that column, where this used to live, land below the actual screen edge.
    this->loraInstallButton = new Boxx;
    this->loraInstallButton->vtxcoords->x1 = paramx;
    this->loraInstallButton->vtxcoords->y1 = paramy - paramh * 14;
    this->loraInstallButton->vtxcoords->w = paramw * 0.48f;
    this->loraInstallButton->vtxcoords->h = 0.06f;
    this->loraInstallButton->upvtxtoscr();
    this->loraInstallButton->acolor[0] = 0.25f;
    this->loraInstallButton->acolor[1] = 0.25f;
    this->loraInstallButton->acolor[2] = 0.3f;
    this->loraInstallButton->acolor[3] = 1.0f;
    this->loraInstallButton->tooltiptitle = "Install LoRA ";
    this->loraInstallButton->tooltip = "Pick a LoRA file (.safetensors) on disk to copy into ComfyUI's models/loras/ folder. ";

    // "Browse Online LoRAs..." button - fetches the HuggingFace catalog of ComfyUI-ready
    // LTX-2.5/2.3 LoRAs on click and merges them into the dropdowns above
    this->loraBrowseOnlineButton = new Boxx;
    this->loraBrowseOnlineButton->vtxcoords->x1 = paramx + paramw * 0.52f;
    this->loraBrowseOnlineButton->vtxcoords->y1 = paramy - paramh * 14;
    this->loraBrowseOnlineButton->vtxcoords->w = paramw * 0.48f;
    this->loraBrowseOnlineButton->vtxcoords->h = 0.06f;
    this->loraBrowseOnlineButton->upvtxtoscr();
    this->loraBrowseOnlineButton->acolor[0] = 0.25f;
    this->loraBrowseOnlineButton->acolor[1] = 0.3f;
    this->loraBrowseOnlineButton->acolor[2] = 0.25f;
    this->loraBrowseOnlineButton->acolor[3] = 1.0f;
    this->loraBrowseOnlineButton->tooltiptitle = "Browse Online LoRAs ";
    this->loraBrowseOnlineButton->tooltip = "Fetch the catalog of ComfyUI-ready LTX LoRAs from HuggingFace. Selecting one downloads it on demand. ";

    // Batch size for variation generator
    this->batchSize = new Param;
    this->batchSize->name = "Batch";
    this->batchSize->value = 4;
    this->batchSize->deflt = 4;
    this->batchSize->range[0] = 1;
    this->batchSize->range[1] = 8;
    this->batchSize->sliding = false;
    this->batchSize->box->vtxcoords->x1 = paramx;
    this->batchSize->box->vtxcoords->y1 = paramy - paramh * 12;
    this->batchSize->box->vtxcoords->w = paramw * 0.5f;
    this->batchSize->box->vtxcoords->h = 0.075f;
    this->batchSize->box->upvtxtoscr();
    this->batchSize->box->acolor[0] = 0.4f;
    this->batchSize->box->acolor[1] = 0.3f;
    this->batchSize->box->acolor[2] = 0.5f;
    this->batchSize->box->acolor[3] = 1.0f;
    this->batchSize->box->tooltiptitle = "Batch size ";
    this->batchSize->box->tooltip = "Number of variations to generate with different seeds. ";

    // Frame interpolation multiplier (2x, 4x, 8x)
    this->frameMultiplier = new Param;
    this->frameMultiplier->name = "Multiplier";
    this->frameMultiplier->value = 2.0f;
    this->frameMultiplier->deflt = 2.0f;
    this->frameMultiplier->range[0] = 2.0f;
    this->frameMultiplier->range[1] = 8.0f;
    this->frameMultiplier->sliding = false;
    this->frameMultiplier->box->vtxcoords->x1 = paramx;
    this->frameMultiplier->box->vtxcoords->y1 = paramy - paramh * 3;
    this->frameMultiplier->box->vtxcoords->w = paramw;
    this->frameMultiplier->box->vtxcoords->h = 0.075f;
    this->frameMultiplier->box->upvtxtoscr();
    this->frameMultiplier->box->acolor[0] = 0.2f;
    this->frameMultiplier->box->acolor[1] = 0.4f;
    this->frameMultiplier->box->acolor[2] = 0.4f;
    this->frameMultiplier->box->acolor[3] = 1.0f;
    this->frameMultiplier->box->tooltiptitle = "Frame multiplier ";
    this->frameMultiplier->box->tooltip = "Multiply frame count: 2x doubles FPS, 4x quadruples. Output FPS = input FPS x multiplier. ";

    // Append to source (for video continuation)
    this->appendToSource = new Param;
    this->appendToSource->type = FF_TYPE_OPTION;
    this->appendToSource->name = "Append";
    this->appendToSource->options.push_back("OFF");
    this->appendToSource->options.push_back("ON");
    this->appendToSource->value = 1;   // Default ON - append to source video
    this->appendToSource->deflt = 1;
    this->appendToSource->range[0] = 0;
    this->appendToSource->range[1] = 1;
    this->appendToSource->sliding = false;
    this->appendToSource->box->vtxcoords->x1 = paramx;
    this->appendToSource->box->vtxcoords->y1 = paramy - paramh * 12;
    this->appendToSource->box->vtxcoords->w = paramw * 0.5f;
    this->appendToSource->box->vtxcoords->h = 0.075f;
    this->appendToSource->box->upvtxtoscr();
    this->appendToSource->box->acolor[0] = 0.5f;
    this->appendToSource->box->acolor[1] = 0.3f;
    this->appendToSource->box->acolor[2] = 0.4f;
    this->appendToSource->box->acolor[3] = 1.0f;
    this->appendToSource->box->tooltiptitle = "Append to source ";
    this->appendToSource->box->tooltip = "ON: Append new frames to input video. OFF: Create separate clip. ";

    // Extend from input (LTX I2V / FLF2V with a video in the first frame box, on a frame other than the first)
    this->extendFromInput = new Param;
    this->extendFromInput->type = FF_TYPE_OPTION;
    this->extendFromInput->name = "Extend from input";
    this->extendFromInput->options.push_back("OFF");
    this->extendFromInput->options.push_back("ON");
    this->extendFromInput->value = 0;   // Default OFF
    this->extendFromInput->deflt = 0;
    this->extendFromInput->range[0] = 0;
    this->extendFromInput->range[1] = 1;
    this->extendFromInput->sliding = false;
    this->extendFromInput->box->vtxcoords->x1 = paramx;
    this->extendFromInput->box->vtxcoords->y1 = paramy - paramh * 12;
    this->extendFromInput->box->vtxcoords->w = paramw;
    this->extendFromInput->box->vtxcoords->h = 0.075f;
    this->extendFromInput->box->upvtxtoscr();
    this->extendFromInput->box->acolor[0] = 0.5f;
    this->extendFromInput->box->acolor[1] = 0.3f;
    this->extendFromInput->box->acolor[2] = 0.4f;
    this->extendFromInput->box->acolor[3] = 1.0f;
    this->extendFromInput->box->tooltiptitle = "Extend from input ";
    this->extendFromInput->box->tooltip = "ON: the generated clip is glued onto the input video, which is kept up to (not including) the selected first frame. The result extends the input video. OFF: only the generated clip. ";

    // HAP output encoding (for VJ-optimized playback)
    this->hapOutput = new Param;
    this->hapOutput->type = FF_TYPE_OPTION;
    this->hapOutput->name = "HAP Out";
    this->hapOutput->options.push_back("OFF");
    this->hapOutput->options.push_back("ON");
    this->hapOutput->value = 1;   // Default ON for VJ use
    this->hapOutput->deflt = 1;
    this->hapOutput->range[0] = 0;
    this->hapOutput->range[1] = 1;
    this->hapOutput->sliding = false;
    this->hapOutput->box->vtxcoords->x1 = paramx + paramw * 0.55f;
    this->hapOutput->box->vtxcoords->y1 = paramy - paramh * 6;  // Next to Height
    this->hapOutput->box->vtxcoords->w = paramw * 0.45f;
    this->hapOutput->box->vtxcoords->h = 0.075f;
    this->hapOutput->box->upvtxtoscr();
    this->hapOutput->box->acolor[0] = 0.4f;
    this->hapOutput->box->acolor[1] = 0.5f;
    this->hapOutput->box->acolor[2] = 0.2f;
    this->hapOutput->box->acolor[3] = 1.0f;
    this->hapOutput->box->tooltiptitle = "HAP output encoding ";
    this->hapOutput->box->tooltip = "Encode to HAP codec for VJ-optimized playback. GPU-accelerated, minimal quality loss. ";

    // Kick off the online LoRA catalog fetch here at program start, in the background - a
    // delay here is much cheaper than one the first time someone actually wants to pick a
    // LoRA. The "Browse Online LoRAs..." button no longer triggers this (it just opens
    // HuggingFace in a browser); results merge into the dropdowns from handle() once the
    // fetch completes, whenever the user first reaches an LTX preset.
    // Disabled along with the rest of the old 4-slot LoRA UI - see kEnableLegacyLoraSlotsUI.
    if (kEnableLegacyLoraSlotsUI) this->startLoraCatalogFetch();
}

VideoGenRoom::~VideoGenRoom() {
    // Wait for startup thread to finish
    if (this->startupThread && this->startupThread->joinable()) {
        this->startupThread->join();
    }

    // Wait for the enhance startup thread, if one is still running
    if (this->enhanceStartupThread && this->enhanceStartupThread->joinable()) {
        this->enhanceStartupThread->join();
    }

    // Wait for the LoRA catalog fetch thread, if one is still running
    if (this->loraCatalogThread && this->loraCatalogThread->joinable()) {
        this->loraCatalogThread->join();
    }
    if (this->loraInstaller1) delete this->loraInstaller1;
    if (this->loraInstaller2) delete this->loraInstaller2;
    if (this->loraInstaller3) delete this->loraInstaller3;
    if (this->loraInstaller4) delete this->loraInstaller4;

    if (this->comfyManager) delete this->comfyManager;
    if (this->previewBox) delete this->previewBox;
    if (this->historyBox) delete this->historyBox;
    if (this->historyScrollLeft) delete this->historyScrollLeft;
    if (this->historyScrollRight) delete this->historyScrollRight;
    if (this->presetsBox) delete this->presetsBox;
    if (this->presetsScrollUp) delete this->presetsScrollUp;
    if (this->presetsScrollDown) delete this->presetsScrollDown;
    if (this->inputImageBox) delete this->inputImageBox;
    if (this->cameraEditButtonBox) delete this->cameraEditButtonBox;
    if (this->controlNetBox) delete this->controlNetBox;
    if (this->styleImageBox) delete this->styleImageBox;
    if (this->lastFrameImageBox) delete this->lastFrameImageBox;
    if (this->contentBox) delete this->contentBox;
    if (this->contentStrengthParam) delete this->contentStrengthParam;
    if (this->inputStrengthParam) delete this->inputStrengthParam;
    if (this->loraInstallButton) delete this->loraInstallButton;
    if (this->loraBrowseOnlineButton) delete this->loraBrowseOnlineButton;
    if (this->loraControl1Box) delete this->loraControl1Box;
    if (this->loraControl2Box) delete this->loraControl2Box;
    if (this->loraControl3Box) delete this->loraControl3Box;
    if (this->loraControl4Box) delete this->loraControl4Box;
    if (this->loraContent1Box) delete this->loraContent1Box;
    if (this->loraContent2Box) delete this->loraContent2Box;
    if (this->loraContent3Box) delete this->loraContent3Box;
    if (this->loraContent4Box) delete this->loraContent4Box;
    if (this->style1ImageBox) delete this->style1ImageBox;
    if (this->style2ImageBox) delete this->style2ImageBox;
    if (this->style3ImageBox) delete this->style3ImageBox;
    if (this->style4ImageBox) delete this->style4ImageBox;
    if (this->style5ImageBox) delete this->style5ImageBox;
    if (this->style6ImageBox) delete this->style6ImageBox;
    if (this->style7ImageBox) delete this->style7ImageBox;
    if (this->style8ImageBox) delete this->style8ImageBox;
    if (this->style9ImageBox) delete this->style9ImageBox;
    if (this->style10ImageBox) delete this->style10ImageBox;
    if (this->style1Strength) delete this->style1Strength;
    if (this->style2Strength) delete this->style2Strength;
    if (this->style3Strength) delete this->style3Strength;
    if (this->style4Strength) delete this->style4Strength;
    if (this->style5Strength) delete this->style5Strength;
    if (this->style6Strength) delete this->style6Strength;
    if (this->style7Strength) delete this->style7Strength;
    if (this->style8Strength) delete this->style8Strength;
    if (this->style9Strength) delete this->style9Strength;
    if (this->style10Strength) delete this->style10Strength;
    if (this->generateButton) delete this->generateButton;
    if (this->enhanceBox) delete this->enhanceBox;
    if (this->clearPromptBox) delete this->clearPromptBox;
    for (int i = 0; i < 5; i++) {
        if (this->msrDescBox[i]) delete this->msrDescBox[i];
    }
    if (this->cancelButton) delete this->cancelButton;
    if (this->progressBox) delete this->progressBox;
    if (this->videogenmenu) delete this->videogenmenu;

    // Delete params
    if (this->backendParam) delete this->backendParam;
    if (this->seed) delete this->seed;
    if (this->steps) delete this->steps;
    if (this->cfgScale) delete this->cfgScale;
    if (this->frames) delete this->frames;
    if (this->fps) delete this->fps;
    if (this->width) delete this->width;
    if (this->height) delete this->height;
    if (this->seamlessLoop) delete this->seamlessLoop;
    if (this->controlNetType) delete this->controlNetType;
    if (this->controlNetStrength) delete this->controlNetStrength;
    if (this->styleStrength) delete this->styleStrength;
    if (this->preserveColors) delete this->preserveColors;
    if (this->motionType) delete this->motionType;
    if (this->motionStrength) delete this->motionStrength;
    if (this->denoiseStrength) delete this->denoiseStrength;
    if (this->flf2vFirstFrameStrength) delete this->flf2vFirstFrameStrength;
    if (this->flf2vLastFrameStrength) delete this->flf2vLastFrameStrength;
    if (this->msrLoraStrength) delete this->msrLoraStrength;
    if (this->fluxDenoiseStrength) delete this->fluxDenoiseStrength;
    if (this->bpmMode) delete this->bpmMode;
    if (this->manualBpm) delete this->manualBpm;
    if (this->barLength) delete this->barLength;
    if (this->startTexture) delete this->startTexture;
    if (this->endTexture) delete this->endTexture;
    if (this->remixStrength) delete this->remixStrength;
    if (this->loraParam1) delete this->loraParam1;
    if (this->loraParam2) delete this->loraParam2;
    if (this->loraParam3) delete this->loraParam3;
    if (this->loraParam4) delete this->loraParam4;
    if (this->loraStrength1) delete this->loraStrength1;
    if (this->loraStrength2) delete this->loraStrength2;
    if (this->loraStrength3) delete this->loraStrength3;
    if (this->loraStrength4) delete this->loraStrength4;
    if (this->loraControlStrength1) delete this->loraControlStrength1;
    if (this->loraControlStrength2) delete this->loraControlStrength2;
    if (this->loraControlStrength3) delete this->loraControlStrength3;
    if (this->loraControlStrength4) delete this->loraControlStrength4;
    if (this->loraContentStrength1) delete this->loraContentStrength1;
    if (this->loraContentStrength2) delete this->loraContentStrength2;
    if (this->loraContentStrength3) delete this->loraContentStrength3;
    if (this->loraContentStrength4) delete this->loraContentStrength4;
    if (this->frameMultiplier) delete this->frameMultiplier;
    if (this->hapOutput) delete this->hapOutput;
    if (this->extendFromInput) delete this->extendFromInput;

    // Delete history items
    for (auto item : this->historyItems) {
        delete item;
    }
}

void VideoGenRoom::rebuildBackendOptions() {
    // Clear existing options
    this->backendParam->options.clear();
    this->backendOptionMapping.clear();

    // Add only installed backends
    if (this->fluxinstalled) {
        this->backendParam->options.push_back("Flux 2 Klein");
        this->backendOptionMapping.push_back((int)GenerationBackend::FLUX_KLEIN);
    }
    if (this->ltxBF16Installed) {
        this->backendParam->options.push_back("LTX 2 High Quality");
        this->backendOptionMapping.push_back((int)GenerationBackend::LTX_BF16);
    }
    if (this->ltxNVFP4Installed) {
        this->backendParam->options.push_back("LTX 2 Fast Blackwell");
        this->backendOptionMapping.push_back((int)GenerationBackend::LTX_NVFP4);
    }
    if (this->ltxGGUFInstalled) {
        this->backendParam->options.push_back("LTX 2 Consumer");
        this->backendOptionMapping.push_back((int)GenerationBackend::LTX_GGUF);
    }

    // If nothing is installed, show placeholder
    if (this->backendOptionMapping.empty()) {
        this->backendParam->options.push_back("(No backends installed)");
        this->backendOptionMapping.push_back((int)GenerationBackend::FLUX_KLEIN);  // Default
    }

    // Update range
    this->backendParam->range[1] = (float)this->backendParam->options.size();

    // Clamp current value to valid range
    if (this->backendParam->value >= this->backendParam->options.size()) {
        this->backendParam->value = 0;
    }
}

GenerationBackend VideoGenRoom::getSelectedBackend() {
    int optionIndex = (int)this->backendParam->value;
    if (optionIndex >= 0 && optionIndex < (int)this->backendOptionMapping.size()) {
        return (GenerationBackend)this->backendOptionMapping[optionIndex];
    }
    return GenerationBackend::FLUX_KLEIN;  // Default fallback
}

void VideoGenRoom::rebuildLoraOptions() {
    // Capture each slot's currently-selected filename (not its raw index) before rebuilding,
    // so the selection can be re-anchored to the same logical LoRA afterward. The option list
    // order isn't stable across rebuilds - e.g. an online entry moves from the catalog section
    // into the local section the moment its download finishes - so leaving a bare numeric
    // index in place would silently point it at whatever entry now occupies that slot instead
    // of the one actually picked.
    Param* loraParams[4] = {this->loraParam1, this->loraParam2, this->loraParam3, this->loraParam4};
    std::string prevSelected[4];
    for (int i = 0; i < 4; i++) {
        int idx = (int)loraParams[i]->value;
        prevSelected[i] = (idx >= 0 && idx < (int)this->loraOptionMapping.size())
                               ? this->loraOptionMapping[idx] : "";
    }

    // Display only - loraOptionMapping keeps the real filename (with extension) since that's
    // what actually gets sent to ComfyUI as lora_name
    auto stripModelExtension = [](const std::string& filename) -> std::string {
        size_t dot = filename.rfind('.');
        if (dot == std::string::npos) return filename;
        std::string ext = filename.substr(dot);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".safetensors" || ext == ".pt" || ext == ".ckpt") {
            return filename.substr(0, dot);
        }
        return filename;
    };

    std::vector<std::string> options;
    this->loraOptionMapping.clear();
    this->loraOptionCatalogIndex.clear();

    options.push_back("None");
    this->loraOptionMapping.push_back("");
    this->loraOptionCatalogIndex.push_back(-1);

    // Read straight off disk rather than asking the ComfyUI server - the server may not even
    // be running yet (it's only started/connected once the user first clicks GENERATE), and
    // a filesystem scan also picks up a just-installed/downloaded file immediately instead of
    // waiting for ComfyUI's own model-folder cache to catch up.
    std::string installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
    std::vector<std::string> localNames = ComfyUIInstaller::listInstalledLoras(installDir);
    std::cerr << "[VideoGenRoom] rebuildLoraOptions: scanning " << installDir
              << " (" << ComfyUILocation::modelsDir(installDir) << "/loras) -> found " << localNames.size() << " local file(s), "
              << this->loraCatalog.size() << " catalog entries cached" << std::endl;
    for (const auto& name : localNames) {
        const auto* override = ComfyUIInstaller::findLoraModeOverride(name);
        options.push_back(override ? override->displayName : stripModelExtension(name));
        this->loraOptionMapping.push_back(name);
        this->loraOptionCatalogIndex.push_back(-1);
    }


    // Online catalog entries - only listed if ComfyUI doesn't already see a local file of the
    // same name (once downloaded, an entry shows up via the local pass above instead)
    for (size_t i = 0; i < this->loraCatalog.size(); i++) {
        const auto& entry = this->loraCatalog[i];
        bool alreadyLocal = std::find(localNames.begin(), localNames.end(), entry.filename) != localNames.end();
        if (alreadyLocal) continue;
        // A registered override gets its friendly display name even before it's downloaded -
        // no "[online]" prefix, so it reads the same whether it's local or still catalog-only.
        const auto* override = ComfyUIInstaller::findLoraModeOverride(entry.filename);
        options.push_back(override ? override->displayName : "[online] " + entry.repoId);
        this->loraOptionMapping.push_back(entry.filename);
        this->loraOptionCatalogIndex.push_back((int)i);
    }

    // Same option list, copied into all 4 slot dropdowns - each slot re-anchored to the same
    // filename it had selected before (falls back to "None" if that file is no longer listed
    // at all, e.g. it was deleted from disk)
    for (int i = 0; i < 4; i++) {
        Param* p = loraParams[i];
        p->options = options;
        p->range[1] = (float)options.size() - 1;

        int newIdx = 0;
        if (!prevSelected[i].empty()) {
            auto it = std::find(this->loraOptionMapping.begin(), this->loraOptionMapping.end(), prevSelected[i]);
            if (it != this->loraOptionMapping.end()) {
                newIdx = (int)std::distance(this->loraOptionMapping.begin(), it);
            }
        }
        p->value = (float)newIdx;
    }

    this->loraOptionsLoaded = true;
}

void VideoGenRoom::startLoraCatalogFetch() {
    this->loraCatalogFetching = true;
    this->loraCatalogThreadDone.store(false);
    if (this->loraCatalogThread && this->loraCatalogThread->joinable()) {
        this->loraCatalogThread->join();
    }
    this->loraCatalogThread = std::make_unique<std::thread>([this]() {
        std::vector<LoraCatalogEntry> result;
        std::string err;
        ComfyUIInstaller::fetchLtxLoraCatalog(result, err);
        this->loraCatalogPending = result;
        this->loraCatalogError = err;
        this->loraCatalogThreadDone.store(true);
    });
}

void VideoGenRoom::handleLoraSlot(Param* loraParam, Param* loraStrengthParam, Param* loraControlStrengthParam,
                                   float& lastHandledValue, ComfyUIInstaller*& installer,
                                   InstallProgress::State& lastInstallState) {
    // While this slot's selected entry is still downloading, lock the dropdown down to a
    // single "Downloading" entry - no other choices, so the download can't be abandoned
    // mid-flight by picking something else. Swapped in just for this frame's render/handle
    // and restored right after, so rebuildLoraOptions()'s canonical list is never overwritten
    // and the real selection survives untouched underneath.
    bool downloadingBeforeHandle = installer && installer->isInstalling();
    std::vector<std::string> savedOptions;
    float savedValue = 0.0f;
    float savedRange1 = 0.0f;
    if (downloadingBeforeHandle) {
        savedOptions = loraParam->options;
        savedValue = loraParam->value;
        savedRange1 = loraParam->range[1];
        loraParam->options = {"Downloading"};
        loraParam->value = 0;
        loraParam->range[1] = 0;
    }

    loraParam->handle();

    if (downloadingBeforeHandle) {
        loraParam->options = savedOptions;
        loraParam->value = savedValue;
        loraParam->range[1] = savedRange1;
    }

    // Detect a fresh dropdown pick (not just the same value re-rendered) and, if it's an
    // online catalog entry not yet on disk, kick off the download for it - via this slot's
    // own installer instance, so downloads started in different slots run in parallel rather
    // than queuing behind one shared install thread
    int curLoraIdx = (int)loraParam->value;
    if ((float)curLoraIdx != lastHandledValue) {
        lastHandledValue = (float)curLoraIdx;
        // A fresh pick - some LoRAs need a specific fixed IC-LoRA guide strength to work
        // correctly (e.g. Camera Warp at 1.0, see LoraModeOverride::forcedGuideStrength) rather
        // than whatever this slot's guide-strength slider happened to be left at from a
        // previous selection. Snap the slider itself to that value here so what the user sees
        // matches what actually gets sent (resolveGuideStrength() in ComfyUIManager.cpp already
        // forces the same value at generation time regardless, but leaving the slider showing
        // a stale 0.5 was misleading).
        if (curLoraIdx >= 0 && curLoraIdx < (int)this->loraOptionMapping.size() && loraControlStrengthParam) {
            const auto* override = ComfyUIInstaller::findLoraModeOverride(this->loraOptionMapping[curLoraIdx]);
            if (override && override->forcedGuideStrength >= 0.0f) {
                loraControlStrengthParam->value = override->forcedGuideStrength;
            }
        }
        if (curLoraIdx >= 0 && curLoraIdx < (int)this->loraOptionCatalogIndex.size()) {
            int catIdx = this->loraOptionCatalogIndex[curLoraIdx];
            if (catIdx >= 0 && catIdx < (int)this->loraCatalog.size()) {
                const auto& entry = this->loraCatalog[catIdx];
                std::string installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
                if (!ComfyUIInstaller::isLoraInstalled(installDir, entry.filename)) {
                    if (!installer) installer = new ComfyUIInstaller();
                    InstallConfig cfg;
                    cfg.installDir = installDir;
                    std::string url = "https://huggingface.co/" + entry.repoId + "/resolve/main/" + entry.filename;
                    lastInstallState = InstallProgress::State::IDLE;
                    installer->installLoraFromUrl(url, entry.filename, cfg);
                }
            }
        }
    }

    // While this slot's download is active, show its progress in place of the strength
    // slider (irrelevant until the file exists anyway) instead of needing extra row space
    bool downloading = installer && installer->isInstalling();
    if (curLoraIdx > 0 && !downloading) {
        loraStrengthParam->handle();
    } else if (downloading) {
        InstallProgress prog = installer->getProgress();
        render_text(prog.status, white, loraStrengthParam->box->vtxcoords->x1,
                    loraStrengthParam->box->vtxcoords->y1 + 0.025f, 0.00028f, 0.00045f);
    }

    if (installer) {
        InstallProgress prog = installer->getProgress();
        if (prog.state == InstallProgress::State::COMPLETE) {
            if (lastInstallState != InstallProgress::State::COMPLETE) {
                // Newly finished - force a re-check so the local pass in rebuildLoraOptions()
                // picks it up
                lastInstallState = InstallProgress::State::COMPLETE;
                this->loraOptionsLoaded = false;
            }
        } else if (prog.state == InstallProgress::State::FAILED) {
            lastInstallState = InstallProgress::State::FAILED;
            if (curLoraIdx > 0) {
                render_text("Failed: " + prog.errorMessage, white,
                            loraStrengthParam->box->vtxcoords->x1,
                            loraStrengthParam->box->vtxcoords->y1 + 0.025f, 0.00028f, 0.00045f);
            }
        }
    }
}

void VideoGenRoom::handle() {
    // Camera Path Editor (Camera Warp LoRA) - a modal overlay that takes over all input/drawing
    // while open, same as the rest of this function does for the normal room UI. Applying writes
    // its result back into this slot's stored camera fields (buildGenerationParams() picks those
    // up like any other lora* field); cancelling just closes without touching them.
    if (this->cameraPathEditor.isOpen()) {
        this->cameraPathEditor.handle();
        this->cameraPathEditor.draw();
        if (this->cameraPathEditor.consumeApplyRequested()) {
            int slot = this->cameraPathEditor.getSlotIndex();
            float* azArr[] = {&loraCameraAzimuth1, &loraCameraAzimuth2, &loraCameraAzimuth3, &loraCameraAzimuth4};
            float* elArr[] = {&loraCameraElevation1, &loraCameraElevation2, &loraCameraElevation3, &loraCameraElevation4};
            float* distArr[] = {&loraCameraDistance1, &loraCameraDistance2, &loraCameraDistance3, &loraCameraDistance4};
            float* hfovArr[] = {&loraCameraHfov1, &loraCameraHfov2, &loraCameraHfov3, &loraCameraHfov4};
            float* pivotXArr[] = {&loraCameraPivotX1, &loraCameraPivotX2, &loraCameraPivotX3, &loraCameraPivotX4};
            float* pivotYArr[] = {&loraCameraPivotY1, &loraCameraPivotY2, &loraCameraPivotY3, &loraCameraPivotY4};
            float* pivotZArr[] = {&loraCameraPivotZ1, &loraCameraPivotZ2, &loraCameraPivotZ3, &loraCameraPivotZ4};
            std::string* kfArr[] = {&loraCameraKeyframes1, &loraCameraKeyframes2, &loraCameraKeyframes3, &loraCameraKeyframes4};
            if (slot >= 1 && slot <= 4) {
                *azArr[slot - 1] = this->cameraPathEditor.getResultAzimuth();
                *elArr[slot - 1] = this->cameraPathEditor.getResultElevation();
                *distArr[slot - 1] = this->cameraPathEditor.getResultDistance();
                *hfovArr[slot - 1] = this->cameraPathEditor.getResultHfov();
                *pivotXArr[slot - 1] = this->cameraPathEditor.getResultPivotX();
                *pivotYArr[slot - 1] = this->cameraPathEditor.getResultPivotY();
                *pivotZArr[slot - 1] = this->cameraPathEditor.getResultPivotZ();
                *kfArr[slot - 1] = this->cameraPathEditor.getResultKeyframesJson();
            }
            this->cameraPathEditor.close();
        }
        return;
    }

    // monitor target menu: the room on a second display
    mainprogram->handle_roomfloat(1);

   // Process any pending output from ComfyUI (must be done in main thread for OpenGL)
    processPendingOutput(this);

    // Update progress from ComfyUI manager
    this->updateProgress();
    this->updateEnhanceStatus();

    float border = 0.05f;

    // a frame loopbox being dragged gets the mouse before anything else in the room
    this->updateFrameDrag();

    // Check if current preset needs prompts (frame interpolation doesn't)
    bool needsPrompt = (this->selectedPreset != PresetType::FRAME_INTERPOLATION);
    GenerationBackend currentBackendEnum = getSelectedBackend();

    // True from click until updateEnhanceStatus() picks up a done/failed/cancelled result -
    // prompt editing is locked out for the whole span, not just while the manager's own
    // getEnhanceStatus().running is true (there's a gap while ensureComfyUIReady() runs first).
    bool enhanceBusy = this->enhancePending;

    // handle prompt editing (not for frame interpolation)
    if (needsPrompt) {
        // =====================
        // Draw Prompt Area
        // =====================

        // "Multiple subject reference": the prompt column becomes the scene PROMPT box on top
        // plus five description boxes (REF 1-4, BACKGROUND) stacked directly under it with no
        // spacing, down to the bottom edge of the screen. Every other preset keeps the single
        // tall PROMPT box.
        const bool msrLayout = ComfyUIManager::getPresetInfo(this->selectedPreset).supportsMsrImages;
        const float msrDescH = 0.12f;
        if (msrLayout) {
            this->promptBox->vtxcoords->h = 0.35f;
            this->promptBox->vtxcoords->y1 = -0.05f - this->promptBox->vtxcoords->h;
            this->promptBox->upvtxtoscr();
            for (int i = 0; i < 5; i++) {
                this->msrDescBox[i]->vtxcoords->h = msrDescH;
                this->msrDescBox[i]->vtxcoords->y1 = this->promptBox->vtxcoords->y1 - (float)(i + 1) * msrDescH;
                this->msrDescBox[i]->upvtxtoscr();
            }
        } else {
            this->promptBox->vtxcoords->y1 = -0.65f;
            this->promptBox->vtxcoords->h = 0.6f;
            this->promptBox->upvtxtoscr();
            if (mainprogram->renaming == EDIT_MSRDESC) {
                // preset switched away mid-edit - the description boxes are gone
                mainprogram->renaming = EDIT_NONE;
                end_input();
                this->msrEditIdx = -1;
            }
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDrawBuffer_Back();
        mainprogram->directmode = true;
        {
            BoxRoundness round(msrLayout ? 0.0f : 0.1f);
            draw_box(white, darkgreen2, this->promptBox, -1);
            if (msrLayout) {
                for (int i = 0; i < 5; i++) {
                    draw_box(white, darkgreen2, this->msrDescBox[i], -1);
                }
            }
        }
        mainprogram->directmode = false;
        if (msrLayout) {
            // titles sit inside each box's top-left corner, in the small font of the REF boxes
            static const char* msrTitles[5] = {
                "REF 1 DESCRIPTION", "REF 2 DESCRIPTION", "REF 3 DESCRIPTION", "REF 4 DESCRIPTION",
                "BACKGROUND DESCRIPTION"
            };
            render_text("PROMPT", white, this->promptBox->vtxcoords->x1 + 0.008f,
                        this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h - 0.035f,
                        0.00035f, 0.00060f);
            for (int i = 0; i < 5; i++) {
                render_text(msrTitles[i], white, this->msrDescBox[i]->vtxcoords->x1 + 0.008f,
                            this->msrDescBox[i]->vtxcoords->y1 + this->msrDescBox[i]->vtxcoords->h - 0.035f,
                            0.00035f, 0.00060f);
            }
        } else {
            render_text("PROMPT", white, this->promptBox->vtxcoords->x1,
                        this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h + 0.01f,
                        0.0006f, 0.001f);
        }

        // "CLEAR" box - only shown once there's something to clear. Locked out for the same
        // span as prompt editing itself (enhanceBusy), but not during a plain generation - the
        // enhance job already captured its own copy of the prompt text, so clearing the box
        // here doesn't affect it.
        if (!this->promptstr.empty()) {
            {
                BoxRoundness round(mainprogram->paramroundness, true, false, true, false);
                if (enhanceBusy) {
                    draw_box(white, darkgrey, this->clearPromptBox, -1);
                    render_text("CLEAR", grey, this->clearPromptBox->vtxcoords->x1 + 0.02f,
                                this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h + 0.01f,
                                0.0006f, 0.001f);
                    this->clearPromptBox->tooltiptitle = "Clear";
                    this->clearPromptBox->tooltip = "Not available while enhancing. ";
                    if (this->clearPromptBox->in() && mainprogram->leftmouse) {
                        mainprogram->leftmouse = false;  // swallow the click, button is disabled
                    }
                } else {
                    draw_box(white, darkred1, this->clearPromptBox, -1);
                    render_text("CLEAR", white, this->clearPromptBox->vtxcoords->x1 + 0.02f,
                                this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h + 0.01f,
                                0.0006f, 0.001f);
                    if (this->clearPromptBox->in() && mainprogram->leftmouse) {
                        this->promptstr = "";
                        this->promptlines.clear();
                        if (mainprogram->renaming == EDIT_PROMPT) {
                            mainprogram->renaming = EDIT_NONE;
                            SDL_StopTextInput(mainprogram->mainwindow);
                            mainprogram->inputtext = "";
                        }
                        mainprogram->leftmouse = false;
                    }
                }
            }
        }

        // "ENHANCE" box - only shown once there's something to enhance. Runs a short LLM-only
        // workflow (workflows/<backend>/enhance.json) that rewrites promptstr in place, so the
        // GENERATE button below is greyed out for the same span (see isGenerating below).
        if (!this->promptstr.empty()) {
            bool isGeneratingNow = this->comfyManager->isGenerating() || this->startupInProgress.load();
            {
                BoxRoundness round(mainprogram->paramroundness, true, false, true, false);
                if (enhanceBusy || isGeneratingNow) {
                    draw_box(white, darkgrey, this->enhanceBox, -1);
                    render_text("ENHANCE", grey, this->enhanceBox->vtxcoords->x1 + 0.035f,
                                this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h + 0.01f,
                                0.0006f, 0.001f);
                    this->enhanceBox->tooltiptitle = "Enhance";
                    this->enhanceBox->tooltip = isGeneratingNow ?
                        "Not available while generating. " : "Enhancing prompt... ";
                    if (this->enhanceBox->in() && mainprogram->leftmouse) {
                        mainprogram->leftmouse = false;  // swallow the click, button is disabled
                    }
                } else {
                    draw_box(white, darkgreen1, this->enhanceBox, -1);
                    render_text("ENHANCE", white, this->enhanceBox->vtxcoords->x1 + 0.035f,
                                this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h + 0.01f,
                                0.0006f, 0.001f);
                    if (this->enhanceBox->in() && mainprogram->leftmouse) {
                        this->startEnhance();
                        mainprogram->leftmouse = false;
                    }
                }
            }
        }

        // prompt history arrows, right of ENHANCE: back to the previous prompt that was run as a generation, and forward
        this->loadPromptHistory();
        {
            const int key = (int)this->selectedPreset;
            const std::vector<PromptHistoryEntry>& hist = this->promptHistory[key];
            const int histsize = (int)hist.size();
            if (histsize > 0) {
                auto posit = this->promptHistoryPos.find(key);
                const int hpos = (posit == this->promptHistoryPos.end() || posit->second >= histsize) ? -1 : posit->second;
                // targets: an entry's index, -1 for the head (the draft prompt), -2 for nowhere
                // (when the prompt on screen is an edit of the entry it came from, that entry is the first one back:
                // the edit is the draft, and is saved as such when going back)
                bool edited = false;
                if (hpos >= 0) {
                    edited = (hist[hpos].prompt != this->promptstr);
                    if (msrLayout) {
                        for (int i = 0; i < 5 && !edited; i++) edited = (hist[hpos].msrDesc[i] != this->msrDescStr[i]);
                    }
                }
                const int prevTarget = (hpos < 0) ? histsize - 1 : (edited ? hpos : (hpos > 0 ? hpos - 1 : -2));
                int nextTarget = -2;
                if (hpos >= 0) {
                    if (hpos + 1 < histsize) nextTarget = hpos + 1;
                    else if (!edited && this->promptDraft.count(key)) nextTarget = -1;
                }

                // squares: the same height as the ENHANCE box
                const float sq = this->enhanceBox->vtxcoords->h;
                const float sqw = sq * glob->h / glob->w;
                this->promptPrevBox->vtxcoords->x1 = this->enhanceBox->vtxcoords->x1 + this->enhanceBox->vtxcoords->w + 0.02f;
                this->promptNextBox->vtxcoords->x1 = this->promptPrevBox->vtxcoords->x1 + sqw + 0.01f;
                for (Boxx* b : {this->promptPrevBox, this->promptNextBox}) {
                    b->vtxcoords->y1 = this->enhanceBox->vtxcoords->y1;
                    b->vtxcoords->h = sq;
                    b->vtxcoords->w = sqw;
                    b->upvtxtoscr();
                }

                auto arrowbox = [&](Boxx* box, int target, ORIENTATION orient, const std::string& title, const std::string& tip) {
                    const bool enabled = (target != -2 && !enhanceBusy);
                    draw_box(white, enabled ? darkgreen1 : darkgrey, box, -1);
                    const float xs = box->vtxcoords->w * 0.4f;
                    const float ys = box->vtxcoords->h * 0.5f;
                    register_triangle_draw(enabled ? white : grey, enabled ? white : grey,
                                           box->vtxcoords->x1 + (box->vtxcoords->w - xs) / 2.0f,
                                           box->vtxcoords->y1 + (box->vtxcoords->h - ys) / 2.0f, xs, ys, orient, CLOSED);
                    box->tooltiptitle = title;
                    box->tooltip = tip;
                    if (box->in() && mainprogram->leftmouse) {
                        if (enabled) this->showPromptHistory(target);
                        mainprogram->leftmouse = false;
                    }
                };
                arrowbox(this->promptPrevBox, prevTarget, LEFT, "Previous prompt",
                         "Earlier prompt that was run as a generation with this preset. ");
                arrowbox(this->promptNextBox, nextTarget, RIGHT, "Next prompt",
                         "Later prompt that was run as a generation with this preset. ");
            }
        }

        if (msrLayout) {
            // scene PROMPT + the five description boxes: edit handling and text drawing for all
            // six live in handleMsrPromptBoxes()
            this->handleMsrPromptBoxes(enhanceBusy);
        }
        else if (this->promptBox->in() && !enhanceBusy) {
            if (mainprogram->renaming == EDIT_NONE && mainprogram->leftmouse) {
                mainprogram->renaming = EDIT_PROMPT;
                this->oldpromptstr = this->promptstr;
                mainprogram->inputtext = this->promptstr;
                mainprogram->cursorpos0 = mainprogram->inputtext.length();
                mainprogram->textclickplace = true;
                SDL_StartTextInput(mainprogram->mainwindow);
                mainprogram->leftmouse = false;
                mainprogram->recundo = false;
            }
        }
        else {
            if (mainprogram->renaming == EDIT_PROMPT) {
                if (mainprogram->leftmouse) {
                    mainprogram->renaming = EDIT_NONE;
                    end_input();    // also drops the cursor and selection
                    mainprogram->rightmouse = false;
                    mainprogram->menuactivation = false;
                }
            }
        }

        if (msrLayout) {
            // already handled by handleMsrPromptBoxes() above
        }
        else if (mainprogram->renaming == EDIT_PROMPT) {
            // prompt renaming with keyboard
            this->promptlines = do_text_input_multiple_lines(this->promptBox->vtxcoords->x1 + 0.025f, this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h - 0.1f, 0.00072f, 0.00120f, mainprogram->mx, mainprogram->my, mainprogram->xvtxtoscr(this->promptBox->vtxcoords->w - 0.05f), 0.05f, 10, 0, nullptr, &this->promptScroll);
            this->promptstr = "";
            for (auto line : this->promptlines) {
                if (!this->promptstr.empty()) this->promptstr += " ";
                this->promptstr += line;
            }
        }
        else {
            if (this->promptRewrapMask & 1) {
                // a prompt from the history
                this->promptRewrapMask &= ~1;
                this->promptlines = wrap_text_lines(this->promptstr, this->promptBox->vtxcoords->x1 + 0.025f, this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h - 0.1f, 0.00072f, 0.00120f, 0, mainprogram->xvtxtoscr(this->promptBox->vtxcoords->w - 0.05f));
                this->promptScroll = 0;
            }
            render_scrolled_lines(this->promptlines, this->promptBox, this->promptScroll, 10, this->promptBox->vtxcoords->x1 + 0.025f, this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h - 0.1f, 0.00072f, 0.00120f, 0.05f);
        }

    }

    // =====================
    // Draw Preview Area
    // =====================
    {
        BoxRoundness round(0.1f);
        draw_box(white, darkgreen2, this->previewBox->vtxcoords->x1 - border,
             this->previewBox->vtxcoords->y1 - border,
             this->previewBox->vtxcoords->w + border * 2,
             this->previewBox->vtxcoords->h + border * 2, -1);
    }

    GLuint tex = -1;
    int previewTexW = 0, previewTexH = 0;
    if (this->currentPreviewItem) {
        tex = this->currentPreviewItem->tex;
        if (this->currentPreviewItem->layer && this->currentPreviewItem->layer->decresult) {
            previewTexW = this->currentPreviewItem->layer->decresult->width;
            previewTexH = this->currentPreviewItem->layer->decresult->height;
        }
    }
    if (tex != (GLuint)-1 && previewTexW > 0 && previewTexH > 0) {
        draw_box_letterbox(this->previewBox, tex, previewTexW, previewTexH);
    } else if (tex != (GLuint)-1) {
        draw_box(this->previewBox, tex);  // Fallback if dimensions unknown
    } else {
        draw_box(this->previewBox, -1);
        render_text("No preview", grey, this->previewBox->vtxcoords->x1 + 0.2f,
                    this->previewBox->vtxcoords->y1 + 0.22f, 0.0006f, 0.001f);
    }
    render_text("PREVIEW", white, this->previewBox->vtxcoords->x1,
                this->previewBox->vtxcoords->y1 + this->previewBox->vtxcoords->h + 0.01f,
                0.0006f, 0.001f);
    if (tex != (GLuint)-1 && this->previewBox->in() && mainprogram->menuactivation) {
        // right-click menu of the preview box (only when it has content)
        this->menuoptions.clear();
        std::vector<std::string> opts;
        opts.push_back("View fullscreen");
        this->menuoptions.push_back(VGEN_FULLSCREEN);
        mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
        this->videogenmenu->state = 2;
        this->videogenmenu->menux = mainprogram->mx;
        this->videogenmenu->menuy = mainprogram->my;
        mainprogram->menuactivation = false;
    }

    // =====================
    // Draw History Videos
    // =====================
    {
        BoxRoundness round(0.2f);
        draw_box(white, darkgreen2, this->historyBox->vtxcoords->x1 - border * 0.5f,
         this->historyBox->vtxcoords->y1 - border * 0.5f,
         this->historyBox->vtxcoords->w + border,
         this->historyBox->vtxcoords->h + border, -1);
    }
    render_text("HISTORY", white, this->historyBox->vtxcoords->x1,
                this->historyBox->vtxcoords->y1 + this->historyBox->vtxcoords->h - 0.01f,
                0.00045f, 0.00075f);

    float thumbX = this->historyBox->vtxcoords->x1;
    float thumbY = this->historyBox->vtxcoords->y1;
    float thumbH = 0.10f;
    float thumbW = 0.12f;
    int maxVisible = 4;
    int startIdx = this->historyScroll;
    int endIdx = std::min(startIdx + maxVisible, (int)this->historyItems.size());

    // advances a history video by a frame and updates its texture
    auto playItem = [](VideoGenHistoryItem* item) {
             if (!item->layer && !reopenHistoryVideo(item)) return;
             item->layer->progress(0, false, false);

            // Mark for new decode
            {
                std::lock_guard<std::mutex> lock(item->layer->decresult_mutex);
                item->layer->decresult->newdata = false;
            }

            // Trigger decode
            item->layer->ready = true;
            while (item->layer->ready) {
                item->layer->startdecode.notify_all();
            }

            // Wait for decode
            std::unique_lock<std::mutex> lock(item->layer->enddecodelock);
            item->layer->enddecodevar.wait(lock, [&] { return item->layer->processed; });
            item->layer->processed = false;
            lock.unlock();

            // Update texture
            glBindTexture(GL_TEXTURE_2D, item->tex);

            // HAP format uses compressed textures (DXT1/DXT5)
            int vidformat = item->layer->vidformat;
            int compression = item->layer->decresult->compression;
            if (item->layer->decresult->yuv) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, item->layer->decresult->width,
                             item->layer->decresult->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                yuv_to_texture(item->layer, item->tex);
            } else if (vidformat == AV_CODEC_ID_HAP) {
                if (compression == 187 || compression == 171) {
                    // DXT1 (HAP basic)
                    glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
                                           item->layer->decresult->width,
                                           item->layer->decresult->height, 0,
                                           item->layer->decresult->size,
                                           item->layer->decresult->data);
                } else if (compression == 190 || compression == 174) {
                    // DXT5 (HAP Alpha / HAP Q)
                    glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                                           item->layer->decresult->width,
                                           item->layer->decresult->height, 0,
                                           item->layer->decresult->size,
                                           item->layer->decresult->data);
                } else {
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL,
                                 item->layer->decresult->width,
                                 item->layer->decresult->height,
                                 0, GL_BGRA_COMPAT, GL_UNSIGNED_BYTE,
                                 item->layer->decresult->data);
                }
            } else {
                // Standard uncompressed texture
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL,
                             item->layer->decresult->width,
                             item->layer->decresult->height,
                             0, GL_RGBA, GL_UNSIGNED_BYTE,
                             item->layer->decresult->data);
            }
            mainprogram->texsizemap[item->tex] = {item->layer->decresult->width, item->layer->decresult->height};
    };

    // only videos that are playing stay open: the previewed one and one hovered in the list (opening is fast)
    auto closeItem = [](VideoGenHistoryItem* item) {
        // (not while it is being dragged: draglay points at it)
        if (item->isImg || !item->layer || mainprogram->draglay == item->layer) return;
        item->layer->close();
        item->layer = nullptr;
    };
    for (int i = 0; i < (int)this->historyItems.size(); i++) {
        VideoGenHistoryItem* item = this->historyItems[i];
        if (i >= startIdx && i < endIdx) continue;     // visible ones are handled below
        if (item != this->currentPreviewItem) closeItem(item);
        else if (!item->isImg) playItem(item);         // the previewed video plays on when scrolled out of the list
    }

    float curX = thumbX;
    for (int i = startIdx; i < endIdx; i++) {
        VideoGenHistoryItem* item = this->historyItems[i];
        item->box->vtxcoords->x1 = curX;
        item->box->vtxcoords->y1 = thumbY;
        item->box->vtxcoords->w = thumbW;
        item->box->vtxcoords->h = thumbH;
        item->box->upvtxtoscr();
        curX += thumbW + 0.02f;

        if (!item->isImg && (item->box->in() || item == this->currentPreviewItem)) {
            playItem(item);
        } else {
            closeItem(item);
        }

        if (item->tex != (GLuint)-1) {
            draw_box(item->box, (GLuint)-1);
            int texW, texH;
            gl_get_tex_size(item->tex, &texW, &texH);
            draw_box_letterbox_seg(item->box, item->tex, texW, texH);
        } else {
            draw_box(item->box, -1);
        }

        render_text(std::to_string(item->number), white, item->box->vtxcoords->x1 + item->box->vtxcoords->w - 0.02f,
                    this->historyBox->vtxcoords->y1 + this->historyBox->vtxcoords->h - 0.04f,
                    0.00045f, 0.00075f);

        if (item->box->in()) {
            if (mainprogram->leftmousedown) {
                mainprogram->dragbinel = new BinElement;
                if (item->isImg)
                {
                    mainprogram->dragbinel->type = ELEM_IMAGE;
                }
                else
                {
                    mainprogram->dragbinel->type = ELEM_FILE;
                }
                mainprogram->dragbinel->path = item->path;
                mainprogram->dragbinel->tex = item->tex;
                if (item->layer && item->layer->decresult)
                    mainprogram->texsizemap[item->tex] = {item->layer->decresult->width, item->layer->decresult->height};
                mainprogram->draglay = item->layer;
                this->dragging = true;
                mainprogram->leftmousedown = false;
            }
            if (mainprogram->lmover) {
                // Load to preview
                this->currentPreviewItem = item;
                this->promptstr = item->prompt;
                this->promptlines = item->promptlines;
                this->negpromptstr = item->negprompt;
                this->negpromptlines = item->negpromptlines;
            }
            if (mainprogram->menuactivation) {
                // Right-click menu
                this->menuitem = item;
                this->menuoptions.clear();
                std::vector<std::string> opts;
                opts.push_back("Export");
                this->menuoptions.push_back(VGEN_EXPORT);
                opts.push_back("Delete");
                this->menuoptions.push_back(VGEN_DELETE);
                mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
                this->videogenmenu->state = 2;
                this->videogenmenu->menux = mainprogram->mx;
                this->videogenmenu->menuy = mainprogram->my;
                mainprogram->menuactivation = false;
            }
        }
    }

    // History scroll buttons
    if (this->historyItems.size() > (size_t)maxVisible) {
        draw_box(this->historyScrollLeft, -1);
        render_text("<", white, this->historyScrollLeft->vtxcoords->x1 + 0.005f,
                    this->historyScrollLeft->vtxcoords->y1 + 0.015f, 0.0006f, 0.001f);
        if (this->historyScrollLeft->in() && mainprogram->leftmouse) {
            if (this->historyScroll > 0) this->historyScroll--;
            mainprogram->leftmouse = false;
        }

        draw_box(this->historyScrollRight, -1);
        render_text(">", white, this->historyScrollRight->vtxcoords->x1 + 0.005f,
                    this->historyScrollRight->vtxcoords->y1 + 0.015f, 0.0006f, 0.001f);
        if (this->historyScrollRight->in() && mainprogram->leftmouse) {
            if (this->historyScroll < (int)this->historyItems.size() - maxVisible)
                this->historyScroll++;
            mainprogram->leftmouse = false;
        }
    }

    // Handle menu
    int k = mainprogram->handle_menu(this->videogenmenu);
    if (k > -1) {
        if (this->menuoptions[k] == VGEN_EXPORT) {
            mainprogram->pathto = "EXPORTITEM";
            const char* exportTitle = isimage(this->menuitem->path) ? "Export image" : "Export video";
            std::thread filereq(&Program::get_outname, mainprogram, exportTitle, "", mainprogram->currfilesdir_checked());
            filereq.detach();
        }
        else if (this->menuoptions[k] == VGEN_DELETE) {
            // Clear the preview before deleting, while menuitem still points at a live item
            if (this->currentPreviewItem == this->menuitem)
            {
                this->currentPreviewItem = nullptr;
            }
            auto it = std::find(this->historyItems.begin(), this->historyItems.end(), this->menuitem);
            if (it != this->historyItems.end()) {
                deleteHistoryItemOutputFiles(this->menuitem->path);
                delete *it;
                this->historyItems.erase(it);
            }
            this->menuitem = nullptr;
        }
        else if (this->menuoptions[k] == VGEN_FULLSCREEN) {
            // drawn by Program::handle_fullscreen(), left by clicking, doubleclicking or ESC
            // on the display the gen room floats on, when it does (see handle_binwin())
            if (binsmain->floating && binsmain->floatroom == 1) mainprogram->genpreviewfloat = true;
            else mainprogram->fullscreen = FULLSCREEN_GENPREVIEW;
        }
        else if (this->menuoptions[k] == VGEN_CLEARIMAGE) {
            switch (this->menuboxnr) {
                case 0:
                    this->inputImagePath = "";
                    blacken(this->inputImageTex);
                    break;
                case 1:
                    this->controlNetImagePath = "";
                    blacken(this->controlNetImageTex);
                    break;
                case 2:
                    this->styleImagePath = "";
                    blacken(this->styleImageTex);
                    break;
                case 10:
                    this->style1ImagePath = "";
                    if (this->style1ImageTex != (GLuint)-1) blacken(this->style1ImageTex);
                    break;
                case 11:
                    this->style2ImagePath = "";
                    if (this->style2ImageTex != (GLuint)-1) blacken(this->style2ImageTex);
                    break;
                case 12:
                    this->style3ImagePath = "";
                    if (this->style3ImageTex != (GLuint)-1) blacken(this->style3ImageTex);
                    break;
                case 13:
                    this->style4ImagePath = "";
                    if (this->style4ImageTex != (GLuint)-1) blacken(this->style4ImageTex);
                    break;
                case 30:
                    this->style5ImagePath = "";
                    if (this->style5ImageTex != (GLuint)-1) blacken(this->style5ImageTex);
                    break;
                case 31:
                    this->style6ImagePath = "";
                    if (this->style6ImageTex != (GLuint)-1) blacken(this->style6ImageTex);
                    break;
                case 32:
                    this->style7ImagePath = "";
                    if (this->style7ImageTex != (GLuint)-1) blacken(this->style7ImageTex);
                    break;
                case 33:
                    this->style8ImagePath = "";
                    if (this->style8ImageTex != (GLuint)-1) blacken(this->style8ImageTex);
                    break;
                case 34:
                    this->style9ImagePath = "";
                    if (this->style9ImageTex != (GLuint)-1) blacken(this->style9ImageTex);
                    break;
                case 35:
                    this->style10ImagePath = "";
                    if (this->style10ImageTex != (GLuint)-1) blacken(this->style10ImageTex);
                    break;
                case 14:
                    this->lastFrameImagePath = "";
                    if (this->lastFrameImageTex != (GLuint)-1) blacken(this->lastFrameImageTex);
                    break;
                case 20:
                    this->loraControl1ImagePath = "";
                    if (this->loraControl1ImageTex != (GLuint)-1) blacken(this->loraControl1ImageTex);
                    break;
                case 21:
                    this->loraControl2ImagePath = "";
                    if (this->loraControl2ImageTex != (GLuint)-1) blacken(this->loraControl2ImageTex);
                    break;
                case 22:
                    this->loraControl3ImagePath = "";
                    if (this->loraControl3ImageTex != (GLuint)-1) blacken(this->loraControl3ImageTex);
                    break;
                case 23:
                    this->loraControl4ImagePath = "";
                    if (this->loraControl4ImageTex != (GLuint)-1) blacken(this->loraControl4ImageTex);
                    break;
                case 24:
                    this->loraContent1ImagePath = "";
                    if (this->loraContent1ImageTex != (GLuint)-1) blacken(this->loraContent1ImageTex);
                    break;
                case 25:
                    this->loraContent2ImagePath = "";
                    if (this->loraContent2ImageTex != (GLuint)-1) blacken(this->loraContent2ImageTex);
                    break;
                case 26:
                    this->loraContent3ImagePath = "";
                    if (this->loraContent3ImageTex != (GLuint)-1) blacken(this->loraContent3ImageTex);
                    break;
                case 27:
                    this->loraContent4ImagePath = "";
                    if (this->loraContent4ImageTex != (GLuint)-1) blacken(this->loraContent4ImageTex);
                    break;
                case 28:
                    this->contentImagePath = "";
                    if (this->contentImageTex != (GLuint)-1) blacken(this->contentImageTex);
                    break;
            }
            this->menuboxnr = -1;
        }
        else if (this->menuoptions[k] == VGEN_BROWSEIMAGE) {
            mainprogram->pathto = "OPENVIDEOGENIMAGE";
            std::thread filereq(&Program::get_inname, mainprogram, "Open image", "", mainprogram->currfilesdir_checked());
            filereq.detach();
        }
        else if (this->menuoptions[k] == VGEN_QUIT) {
            // quit program
            mainprogram->quitting = "quitted";
        }
    }

    // Dynamically reposition the input/last-frame boxes: FLF2V shifts both left by half the
    // pair's extra width (last-frame box + gap) so that once the LoRA control boxes flank the
    // pair's outer edges below, the whole group centers on the same point the I2V arrangement
    // (a single input box + 4 flanking boxes) already does.
    {
        const float baseInputBoxX = -0.80f;
        const float baseInputImageX = baseInputBoxX + 0.22f;
        const float inputBoxWConst = 0.15f;
        const float baseLastFrameX = baseInputImageX + inputBoxWConst + 0.02f;
        const float flf2vShift = (inputBoxWConst + 0.02f) / 2.0f;

        if (this->selectedPreset == PresetType::LTX_FLF2V) {
            this->inputImageBox->vtxcoords->x1 = baseInputImageX - flf2vShift;
            this->lastFrameImageBox->vtxcoords->x1 = baseLastFrameX - flf2vShift;
        } else {
            this->inputImageBox->vtxcoords->x1 = baseInputImageX;
            this->lastFrameImageBox->vtxcoords->x1 = baseLastFrameX;
        }
        this->inputImageBox->upvtxtoscr();
        this->lastFrameImageBox->upvtxtoscr();
    }

    // =====================
    // Draw Input Image Boxes
    // =====================
    // Hidden for pure text-to-X presets (T2V/T2I) - a preset that needs neither an image nor a
    // video has nothing for this box to hold, and showing it invited drops that would just sit
    // unused (or, worse, look like they should matter when they don't).
    if (ComfyUIManager::getPresetInfo(this->selectedPreset).requiresImage ||
        ComfyUIManager::getPresetInfo(this->selectedPreset).requiresVideo) {
    const char* mainBoxLabel = (this->selectedPreset == PresetType::CONTENT_SCENE) ? "CONTENT" : "INPUT";
    render_text(mainBoxLabel, white, this->inputImageBox->vtxcoords->x1,
                this->inputImageBox->vtxcoords->y1 + this->inputImageBox->vtxcoords->h + 0.01f,
                0.00045f, 0.00075f);
    if (this->inputImageTex != (GLuint)-1) {
        draw_box(this->inputImageBox, (GLuint)-1);
        int texW = 1, texH = 1;
        gl_get_tex_size(this->inputImageTex, &texW, &texH);
        float insetX = 4.0f / glob->w;
        float insetY = 4.0f / glob->h;
        float bx = this->inputImageBox->vtxcoords->x1 + insetX;
        float by = this->inputImageBox->vtxcoords->y1 + insetY;
        float bw = this->inputImageBox->vtxcoords->w - 2.0f * insetX;
        float bh = this->inputImageBox->vtxcoords->h - 2.0f * insetY;
        float screenAspect = glob->w / glob->h;
        float texAspect = (float)texW / (float)texH;
        float boxPixelAspect = (bw / bh) * screenAspect;
        float drawX, drawY, drawW, drawH;
        if (texAspect > boxPixelAspect) {
            drawW = bw;
            drawH = bw * screenAspect / texAspect;
            drawX = bx;
            drawY = by + (bh - drawH) / 2.0f;
        } else {
            drawH = bh;
            drawW = bh * texAspect / screenAspect;
            drawX = bx + (bw - drawW) / 2.0f;
            drawY = by;
        }
        draw_box(nullptr, black, drawX, drawY, drawW, drawH, this->inputImageTex);
    } else {
        draw_box(this->inputImageBox, this->inputImageTex);
    }
    if (ComfyUIManager::getPresetInfo(this->selectedPreset).requiresImage &&
        !ComfyUIManager::getPresetInfo(this->selectedPreset).requiresVideo) {
        this->handleFrameLoop(this->inputImageBox, this->inputImageTex, this->inputImagePath);
    }
    if (this->inputImageBox->in()) {
        // "Everything draggable" consistency - drag the loaded content OUT to a bin/mixer layer/
        // another box, same as history items (videogenroom.cpp's historyItems loop). Only reads
        // this->inputImagePath/inputImageTex into the new BinElement, never clears the box's own
        // state, so the source keeps its content (a copy leaves, nothing is moved/deleted).
        if (mainprogram->leftmousedown && !this->inputImagePath.empty()) {
            mainprogram->dragbinel = new BinElement;
            mainprogram->dragbinel->type = isimage(this->inputImagePath) ? ELEM_IMAGE : ELEM_FILE;
            mainprogram->dragbinel->path = this->inputImagePath;
            mainprogram->dragbinel->tex = this->inputImageTex;
            int dragW = 0, dragH = 0;
            gl_get_tex_size(this->inputImageTex, &dragW, &dragH);
            mainprogram->texsizemap[this->inputImageTex] = {dragW, dragH};
            this->dragging = true;
            mainprogram->leftmousedown = false;
        }
        if (mainprogram->dropfiles.size()) {
            // SDL drag'n'drop
            for (char *df: mainprogram->dropfiles) {
                bool wrong = false;
                std::string path = df;
                if (isdeckfile(path)) {
                    wrong = true;
                }
                if (ismixfile(path)) {
                    wrong = true;
                }
                if (!wrong && (isvideo(path) || isimage(path))) {
                    this->inputImagePath = df;
                    this->loadFirstFramePreview(this->inputImagePath, this->inputImageTex);
                    this->syncEditImageDimensionsFromInput();
                    break;
                }
            }
        }

        if (mainprogram->lmover && (mainprogram->dragbinel || mainmix->moving)) {
            if (mainmix->moving)
            {
                this->inputImagePath = mainprogram->draglay->filename;
            }
            else
            {
                this->inputImagePath = mainprogram->dragbinel->path;
            }

            this->loadFirstFramePreview(this->inputImagePath, this->inputImageTex);
            this->syncEditImageDimensionsFromInput();

            // If it's a video, detect FPS and update the fps parameter
            if (isvideo(this->inputImagePath)) {
                VideoUpscaler upscaler;
                auto videoInfo = upscaler.getVideoInfo(this->inputImagePath);
                if (videoInfo.fps > 0) {
                    this->inputVideoFps = videoInfo.fps;  // Store for frame interpolation
                    this->fps->value = videoInfo.fps;
                    this->fps->deflt = videoInfo.fps;
                }
            } else {
                this->inputVideoFps = 0.0f;  // Not a video
            }

            mainprogram->rightmouse = true;
            binsmain->handle(0);
            enddrag();
            mainprogram->rightmouse = false;
        }
        this->menuboxnr = 0;
        if (mainprogram->menuactivation) {
            std::vector<std::string> opts;
            this->menuoptions.clear();
            opts.push_back("Clear");
            this->menuoptions.push_back(VGEN_CLEARIMAGE);
            opts.push_back("Browse...");
            this->menuoptions.push_back(VGEN_BROWSEIMAGE);
            mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
            this->videogenmenu->state = 2;
            this->videogenmenu->menux = mainprogram->mx;
            this->videogenmenu->menuy = mainprogram->my;
            mainprogram->menuactivation = false;
        }
    }
    }

    // CAMERA_WARP: "Edit Camera" button below the main input box - opens the CameraPathEditor
    // (always slotIndex 1, see PresetType::CAMERA_WARP's comment), which immediately kicks off
    // depth extraction on the loaded input video.
    if (this->selectedPreset == PresetType::CAMERA_WARP) {
        this->cameraEditButtonBox->vtxcoords->x1 = this->inputImageBox->vtxcoords->x1;
        this->cameraEditButtonBox->upvtxtoscr();
        bool hasVideo = !this->inputImagePath.empty();
        draw_box(hasVideo ? white : grey, black, this->cameraEditButtonBox, (GLuint)-1);
        render_text("Edit Camera", hasVideo ? white : grey,
                    this->cameraEditButtonBox->vtxcoords->x1 + 0.01f,
                    this->cameraEditButtonBox->vtxcoords->y1 + this->cameraEditButtonBox->vtxcoords->h * 0.5f,
                    0.00035f, 0.0006f);
        if (hasVideo && this->cameraEditButtonBox->in() && mainprogram->leftmouse) {
            mainprogram->leftmouse = false;
            // this->frames->value is the raw UI slider, not necessarily a valid frame count -
            // LTX-2.5 requires 1+8n frames, snapped down to the nearest valid value at generation
            // time by buildGenerationParams(). Apply that same snap here so the editor's timeline
            // reflects how many frames will actually be generated/used.
            int rawFrames = (int)this->frames->value;
            int n = std::max(0, (rawFrames - 1) / 8);
            int snappedFrames = 1 + 8 * n;
            this->cameraPathEditor.open(this->comfyManager, 1, this->inputImagePath, snappedFrames,
                                         this->loraCameraAzimuth1, this->loraCameraElevation1,
                                         this->loraCameraDistance1, this->loraCameraHfov1,
                                         this->loraCameraPivotX1, this->loraCameraPivotY1,
                                         this->loraCameraPivotZ1, this->loraCameraKeyframes1);
        }
    }

    // Draw LTX-2.5 FLF2V last-frame box, right next to the main input box above (its
    // "first frame" slot) - only when that preset is active
    if (this->selectedPreset == PresetType::LTX_FLF2V) {
        render_text("LAST FRAME", white, this->lastFrameImageBox->vtxcoords->x1,
                    this->lastFrameImageBox->vtxcoords->y1 + this->lastFrameImageBox->vtxcoords->h + 0.01f,
                    0.00035f, 0.00060f);
        if (this->lastFrameImageTex != (GLuint)-1) {
            draw_box(this->lastFrameImageBox, (GLuint)-1);
            int tw = 1, th = 1;
            gl_get_tex_size(this->lastFrameImageTex, &tw, &th);
            float insetX = 4.0f / glob->w;
            float insetY = 4.0f / glob->h;
            float bx = this->lastFrameImageBox->vtxcoords->x1 + insetX;
            float by = this->lastFrameImageBox->vtxcoords->y1 + insetY;
            float bw = this->lastFrameImageBox->vtxcoords->w - 2.0f * insetX;
            float bh = this->lastFrameImageBox->vtxcoords->h - 2.0f * insetY;
            float screenAspect = glob->w / (float)glob->h;
            float texAspect = (float)tw / (float)th;
            float boxPixelAspect = (bw / bh) * screenAspect;
            float drawW, drawH, drawX, drawY;
            if (texAspect > boxPixelAspect) {
                drawW = bw; drawH = bw * screenAspect / texAspect;
                drawX = bx; drawY = by + (bh - drawH) * 0.5f;
            } else {
                drawH = bh; drawW = bh * texAspect / screenAspect;
                drawY = by; drawX = bx + (bw - drawW) * 0.5f;
            }
            draw_box(nullptr, black, drawX, drawY, drawW, drawH, this->lastFrameImageTex);
        } else {
            draw_box(this->lastFrameImageBox, this->lastFrameImageTex);
        }
        this->handleFrameLoop(this->lastFrameImageBox, this->lastFrameImageTex, this->lastFrameImagePath);
        if (this->lastFrameImageBox->in()) {
            // "Everything draggable" consistency - see the main input box's own comment above.
            if (mainprogram->leftmousedown && !this->lastFrameImagePath.empty()) {
                mainprogram->dragbinel = new BinElement;
                mainprogram->dragbinel->type = isimage(this->lastFrameImagePath) ? ELEM_IMAGE : ELEM_FILE;
                mainprogram->dragbinel->path = this->lastFrameImagePath;
                mainprogram->dragbinel->tex = this->lastFrameImageTex;
                int dragW = 0, dragH = 0;
                gl_get_tex_size(this->lastFrameImageTex, &dragW, &dragH);
                mainprogram->texsizemap[this->lastFrameImageTex] = {dragW, dragH};
                this->dragging = true;
                mainprogram->leftmousedown = false;
            }
            if (mainprogram->dropfiles.size()) {
                for (char* df : mainprogram->dropfiles) {
                    std::string path = df;
                    if (isimage(path) || isvideo(path)) {
                        this->lastFrameImagePath = path;
                        this->loadFirstFramePreview(path, this->lastFrameImageTex);
                        break;
                    }
                }
            }
            if (mainprogram->lmover && (mainprogram->dragbinel || mainmix->moving)) {
                std::string src = mainmix->moving ? mainprogram->draglay->filename
                                                   : mainprogram->dragbinel->path;
                if (isimage(src) || isvideo(src)) {
                    this->lastFrameImagePath = src;
                    this->loadFirstFramePreview(src, this->lastFrameImageTex);
                    mainprogram->rightmouse = true;
                    binsmain->handle(0);
                    enddrag();
                    mainprogram->rightmouse = false;
                }
            }
            this->menuboxnr = 14;
            if (mainprogram->menuactivation) {
                std::vector<std::string> opts;
                this->menuoptions.clear();
                opts.push_back("Clear");
                this->menuoptions.push_back(VGEN_CLEARIMAGE);
                opts.push_back("Browse...");
                this->menuoptions.push_back(VGEN_BROWSEIMAGE);
                mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
                this->videogenmenu->state = 2;
                this->videogenmenu->menux = mainprogram->mx;
                this->videogenmenu->menuy = mainprogram->my;
                mainprogram->menuactivation = false;
            }
        }
    }

    // Draw IC-LoRA control image boxes (any LTX-2.5 preset) - flanking the main input image
    // (or the input+last-frame pair for FLF2V) the same way the FLUX.2 Klein style boxes below
    // flank their own input box. inputImageBox is drawn regardless of preset (it's just not
    // required outside I2V/FLF2V), so T2V can anchor to it exactly like I2V does - the backend
    // already handled a T2V control image correctly (the now-removed applyLtxLora() used to add
    // its own LTXVCropGuides when the base workflow didn't have one) - this whole box/preset
    // combination is now hidden behind kEnableLegacyLoraSlotsUI regardless.
    bool isLtxControlImagePreset = kEnableLegacyLoraSlotsUI &&
                                    (this->selectedPreset == PresetType::LTX_TEXT_TO_VIDEO ||
                                     this->selectedPreset == PresetType::LTX_IMAGE_TO_VIDEO ||
                                     this->selectedPreset == PresetType::LTX_FLF2V);
    if (isLtxControlImagePreset) {
        const float styleBoxWConst = 0.11f;
        float leftAnchorX = this->inputImageBox->vtxcoords->x1;
        float rightAnchorEdge = (this->selectedPreset == PresetType::LTX_FLF2V)
            ? (this->lastFrameImageBox->vtxcoords->x1 + this->lastFrameImageBox->vtxcoords->w)
            : (this->inputImageBox->vtxcoords->x1 + this->inputImageBox->vtxcoords->w);

        this->loraControl1Box->vtxcoords->x1 = leftAnchorX - 2.0f * (styleBoxWConst + 0.01f);
        this->loraControl2Box->vtxcoords->x1 = leftAnchorX - (styleBoxWConst + 0.01f);
        this->loraControl3Box->vtxcoords->x1 = rightAnchorEdge + 0.01f;
        this->loraControl4Box->vtxcoords->x1 = rightAnchorEdge + 0.01f + (styleBoxWConst + 0.01f);
        this->loraControl1Box->upvtxtoscr();
        this->loraControl2Box->upvtxtoscr();
        this->loraControl3Box->upvtxtoscr();
        this->loraControl4Box->upvtxtoscr();

        struct ControlEntry {
            Boxx* box;
            GLuint& tex;
            std::string& path;
            const char* label;
            int menuBoxNr;
            Param* loraParam;  // this slot's LoRA dropdown, to look up the selected filename
        };
        ControlEntry controlEntries[] = {
            { loraControl1Box, loraControl1ImageTex, loraControl1ImagePath, "LORA 1", 20, loraParam1 },
            { loraControl2Box, loraControl2ImageTex, loraControl2ImagePath, "LORA 2", 21, loraParam2 },
            { loraControl3Box, loraControl3ImageTex, loraControl3ImagePath, "LORA 3", 22, loraParam3 },
            { loraControl4Box, loraControl4ImageTex, loraControl4ImagePath, "LORA 4", 23, loraParam4 },
        };
        for (auto& e : controlEntries) {
            // Suffix marks a slot whose selected LoRA has an automatic conditioning override
            // registered (ComfyUIInstaller::findLoraModeOverride()) - purely informational, not
            // user-toggleable, so worth surfacing since it's otherwise invisible.
            std::string label = e.label;
            bool hasOverride = false;
            int loraIdx = (int)e.loraParam->value;
            if (loraIdx >= 0 && loraIdx < (int)this->loraOptionMapping.size() &&
                !this->loraOptionMapping[loraIdx].empty()) {
                const auto* override = ComfyUIInstaller::findLoraModeOverride(this->loraOptionMapping[loraIdx]);
                if (override && override->mode == LORA_WIRING_IDENTITY) {
                    label += " (ID)";
                    hasOverride = true;
                } else if (override && override->mode == LORA_WIRING_CROSSVIEW) {
                    label += " (CAM)";
                    hasOverride = true;
                }
            }
            render_text(label, hasOverride ? yellow : white, e.box->vtxcoords->x1,
                        e.box->vtxcoords->y1 + e.box->vtxcoords->h + 0.01f,
                        0.00035f, 0.00060f);
            if (e.tex != (GLuint)-1) {
                draw_box(e.box, (GLuint)-1);
                int tw = 1, th = 1;
                gl_get_tex_size(e.tex, &tw, &th);
                float insetX = 4.0f / glob->w;
                float insetY = 4.0f / glob->h;
                float bx = e.box->vtxcoords->x1 + insetX;
                float by = e.box->vtxcoords->y1 + insetY;
                float bw = e.box->vtxcoords->w - 2.0f * insetX;
                float bh = e.box->vtxcoords->h - 2.0f * insetY;
                float screenAspect = glob->w / (float)glob->h;
                float texAspect = (float)tw / (float)th;
                float boxPixelAspect = (bw / bh) * screenAspect;
                float drawW, drawH, drawX, drawY;
                if (texAspect > boxPixelAspect) {
                    drawW = bw; drawH = bw * screenAspect / texAspect;
                    drawX = bx; drawY = by + (bh - drawH) * 0.5f;
                } else {
                    drawH = bh; drawW = bh * texAspect / screenAspect;
                    drawY = by; drawX = bx + (bw - drawW) * 0.5f;
                }
                draw_box(nullptr, black, drawX, drawY, drawW, drawH, e.tex);
            } else {
                draw_box(e.box, e.tex);
            }
            if (e.box->in()) {
                if (mainprogram->dropfiles.size()) {
                    // CONTROL accepts video too (Union Control mode's structural guide signal is
                    // a frame-aligned control video, e.g. a depth-map sequence - not just a still
                    // image), previewed via its first frame like the main input box does.
                    for (char* df : mainprogram->dropfiles) {
                        std::string path = df;
                        if (isimage(path) || isvideo(path)) {
                            e.path = path;
                            this->loadFirstFramePreview(path, e.tex);
                            break;
                        }
                    }
                }
                if (mainprogram->lmover && (mainprogram->dragbinel || mainmix->moving)) {
                    std::string src = mainmix->moving ? mainprogram->draglay->filename
                                                       : mainprogram->dragbinel->path;
                    if (isimage(src) || isvideo(src)) {
                        e.path = src;
                        this->loadFirstFramePreview(src, e.tex);
                        mainprogram->rightmouse = true;
                        binsmain->handle(0);
                        enddrag();
                        mainprogram->rightmouse = false;
                    }
                }
                this->menuboxnr = e.menuBoxNr;
                if (mainprogram->menuactivation) {
                    std::vector<std::string> opts;
                    this->menuoptions.clear();
                    opts.push_back("Clear");
                    this->menuoptions.push_back(VGEN_CLEARIMAGE);
                    opts.push_back("Browse...");
                    this->menuoptions.push_back(VGEN_BROWSEIMAGE);
                    mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
                    this->videogenmenu->state = 2;
                    this->videogenmenu->menux = mainprogram->mx;
                    this->videogenmenu->menuy = mainprogram->my;
                    mainprogram->menuactivation = false;
                }
            }
        }

        // Per-slot IC-LoRA control image strength sliders, directly below each loraControlNBox.
        // Only shown once that slot actually has a control image loaded (an IC-LoRA needs both
        // a LoRA and a control image - a bare strength slider with nothing to apply to is noise).
        struct ControlStrengthEntry {
            Param* strength;
            Boxx* box;
            std::string& path;
        };
        ControlStrengthEntry controlStrengthEntries[] = {
            { loraControlStrength1, loraControl1Box, loraControl1ImagePath },
            { loraControlStrength2, loraControl2Box, loraControl2ImagePath },
            { loraControlStrength3, loraControl3Box, loraControl3ImagePath },
            { loraControlStrength4, loraControl4Box, loraControl4ImagePath },
        };
        for (auto& se : controlStrengthEntries) {
            if (se.path.empty()) continue;
            se.strength->box->vtxcoords->x1 = se.box->vtxcoords->x1;
            se.strength->box->upvtxtoscr();
            se.strength->handle();
        }

        // Per-slot CONTENT box + strength - dormant unless the selected LoRA's registry override
        // (ComfyUIInstaller::findLoraModeOverride()) asks for a second reference image. Currently
        // nothing does, so these stay hidden - kept wired up (drag-drop, browse, clear, strength)
        // for whichever future LoRA needs them. Same pattern as the CONTROL boxes above, minus
        // the mode indicator (that lives on CONTROL).
        struct ContentEntry {
            Boxx* box;
            GLuint& tex;
            std::string& path;
            const char* label;
            int menuBoxNr;
            Param* loraParam;
        };
        ContentEntry contentEntries[] = {
            { loraContent1Box, loraContent1ImageTex, loraContent1ImagePath, "LORA 1 CONTENT", 24, loraParam1 },
            { loraContent2Box, loraContent2ImageTex, loraContent2ImagePath, "LORA 2 CONTENT", 25, loraParam2 },
            { loraContent3Box, loraContent3ImageTex, loraContent3ImagePath, "LORA 3 CONTENT", 26, loraParam3 },
            { loraContent4Box, loraContent4ImageTex, loraContent4ImagePath, "LORA 4 CONTENT", 27, loraParam4 },
        };
        Boxx* contentAnchorBoxes[] = {loraControl1Box, loraControl2Box, loraControl3Box, loraControl4Box};
        for (int ci = 0; ci < 4; ci++) {
            auto& e = contentEntries[ci];
            int loraIdx = (int)e.loraParam->value;
            bool needsContent = false;
            bool isCrossView = false;
            if (loraIdx >= 0 && loraIdx < (int)this->loraOptionMapping.size() &&
                !this->loraOptionMapping[loraIdx].empty()) {
                const auto* override = ComfyUIInstaller::findLoraModeOverride(this->loraOptionMapping[loraIdx]);
                needsContent = override && override->needsContentImage;
                isCrossView = override && override->mode == LORA_WIRING_CROSSVIEW;
            }

            if (isCrossView) {
                // "Edit CAM" button in this slot's dormant CONTENT-box position - opens the
                // Camera Path Editor for this slot, which immediately kicks off depth extraction.
                e.box->vtxcoords->x1 = contentAnchorBoxes[ci]->vtxcoords->x1;
                e.box->upvtxtoscr();
                draw_box(white, black, e.box, (GLuint)-1);
                render_text("Edit CAM", white, e.box->vtxcoords->x1 + 0.01f,
                            e.box->vtxcoords->y1 + e.box->vtxcoords->h * 0.5f, 0.00035f, 0.0006f);
                if (e.box->in() && mainprogram->leftmouse) {
                    mainprogram->leftmouse = false;
                    std::string* controlPaths[] = {&loraControl1ImagePath, &loraControl2ImagePath,
                                                    &loraControl3ImagePath, &loraControl4ImagePath};
                    float* azArr[] = {&loraCameraAzimuth1, &loraCameraAzimuth2, &loraCameraAzimuth3, &loraCameraAzimuth4};
                    float* elArr[] = {&loraCameraElevation1, &loraCameraElevation2, &loraCameraElevation3, &loraCameraElevation4};
                    float* distArr[] = {&loraCameraDistance1, &loraCameraDistance2, &loraCameraDistance3, &loraCameraDistance4};
                    float* hfovArr[] = {&loraCameraHfov1, &loraCameraHfov2, &loraCameraHfov3, &loraCameraHfov4};
                    float* pivotXArr[] = {&loraCameraPivotX1, &loraCameraPivotX2, &loraCameraPivotX3, &loraCameraPivotX4};
                    float* pivotYArr[] = {&loraCameraPivotY1, &loraCameraPivotY2, &loraCameraPivotY3, &loraCameraPivotY4};
                    float* pivotZArr[] = {&loraCameraPivotZ1, &loraCameraPivotZ2, &loraCameraPivotZ3, &loraCameraPivotZ4};
                    std::string* kfArr[] = {&loraCameraKeyframes1, &loraCameraKeyframes2, &loraCameraKeyframes3, &loraCameraKeyframes4};
                    if (!controlPaths[ci]->empty()) {
                        // this->frames->value is the raw UI slider, not necessarily a valid frame
                        // count - LTX-2.5 (which Camera Warp/CrossViewWarp is specific to) requires
                        // 1+8n frames, snapped down to the nearest valid value at generation time
                        // by ComfyUIManager.cpp's "authoritative last-mile check" (params.frames =
                        // 1 + 8*((params.frames-1)/8)). Apply that same snap here so the editor's
                        // timeline reflects how many frames will actually be generated/used - e.g.
                        // a slider at 32 actually generates 25 frames (8*3+1, the nearest valid
                        // value not exceeding 32), and a keyframe placed near frame 32 would
                        // otherwise sit past the end of what the LoRA ever actually sees.
                        int rawFrames = (int)this->frames->value;
                        int n = std::max(0, (rawFrames - 1) / 8);
                        int snappedFrames = 1 + 8 * n;
                        this->cameraPathEditor.open(this->comfyManager, ci + 1, *controlPaths[ci],
                                                     snappedFrames, *azArr[ci], *elArr[ci],
                                                     *distArr[ci], *hfovArr[ci], *pivotXArr[ci],
                                                     *pivotYArr[ci], *pivotZArr[ci], *kfArr[ci]);
                    }
                }
                continue;
            }

            if (!needsContent) continue;

            e.box->vtxcoords->x1 = contentAnchorBoxes[ci]->vtxcoords->x1;
            e.box->upvtxtoscr();

            render_text(e.label, purple, e.box->vtxcoords->x1,
                        e.box->vtxcoords->y1 + e.box->vtxcoords->h + 0.01f,
                        0.00035f, 0.00060f);
            if (e.tex != (GLuint)-1) {
                draw_box(e.box, (GLuint)-1);
                int tw = 1, th = 1;
                gl_get_tex_size(e.tex, &tw, &th);
                float insetX = 4.0f / glob->w;
                float insetY = 4.0f / glob->h;
                float bx = e.box->vtxcoords->x1 + insetX;
                float by = e.box->vtxcoords->y1 + insetY;
                float bw = e.box->vtxcoords->w - 2.0f * insetX;
                float bh = e.box->vtxcoords->h - 2.0f * insetY;
                float screenAspect = glob->w / (float)glob->h;
                float texAspect = (float)tw / (float)th;
                float boxPixelAspect = (bw / bh) * screenAspect;
                float drawW, drawH, drawX, drawY;
                if (texAspect > boxPixelAspect) {
                    drawW = bw; drawH = bw * screenAspect / texAspect;
                    drawX = bx; drawY = by + (bh - drawH) * 0.5f;
                } else {
                    drawH = bh; drawW = bh * texAspect / screenAspect;
                    drawY = by; drawX = bx + (bw - drawW) * 0.5f;
                }
                draw_box(nullptr, black, drawX, drawY, drawW, drawH, e.tex);
            } else {
                draw_box(e.box, e.tex);
            }
            if (e.box->in()) {
                if (mainprogram->dropfiles.size()) {
                    for (char* df : mainprogram->dropfiles) {
                        std::string path = df;
                        if (isimage(path)) {
                            e.path = path;
                            int w, h;
                            auto imgData = ImageLoader::loadImageRGBA(path, &w, &h);
                            if (!imgData.empty()) {
                                if (e.tex == (GLuint)-1) glGenTextures(1, &e.tex);
                                glBindTexture(GL_TEXTURE_2D, e.tex);
                                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, imgData.data());
                                glBindTexture(GL_TEXTURE_2D, 0);
                                mainprogram->texsizemap[e.tex] = {w, h};
                            }
                            break;
                        }
                    }
                }
                if (mainprogram->lmover && (mainprogram->dragbinel || mainmix->moving)) {
                    std::string src = mainmix->moving ? mainprogram->draglay->filename
                                                       : mainprogram->dragbinel->path;
                    if (isimage(src)) {
                        e.path = src;
                        int w, h;
                        auto imgData = ImageLoader::loadImageRGBA(src, &w, &h);
                        if (!imgData.empty()) {
                            if (e.tex == (GLuint)-1) glGenTextures(1, &e.tex);
                            glBindTexture(GL_TEXTURE_2D, e.tex);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, imgData.data());
                            glBindTexture(GL_TEXTURE_2D, 0);
                            mainprogram->texsizemap[e.tex] = {w, h};
                        }
                        mainprogram->rightmouse = true;
                        binsmain->handle(0);
                        enddrag();
                        mainprogram->rightmouse = false;
                    }
                }
                this->menuboxnr = e.menuBoxNr;
                if (mainprogram->menuactivation) {
                    std::vector<std::string> opts;
                    this->menuoptions.clear();
                    opts.push_back("Clear");
                    this->menuoptions.push_back(VGEN_CLEARIMAGE);
                    opts.push_back("Browse...");
                    this->menuoptions.push_back(VGEN_BROWSEIMAGE);
                    mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
                    this->videogenmenu->state = 2;
                    this->videogenmenu->menux = mainprogram->mx;
                    this->videogenmenu->menuy = mainprogram->my;
                    mainprogram->menuactivation = false;
                }
            }

            if (!e.path.empty()) {
                Param* contentStr = (ci == 0) ? loraContentStrength1 : (ci == 1) ? loraContentStrength2 :
                                     (ci == 2) ? loraContentStrength3 : loraContentStrength4;
                contentStr->box->vtxcoords->x1 = e.box->vtxcoords->x1;
                contentStr->box->upvtxtoscr();
                contentStr->handle();
            }
        }
    }

    // Draw FLUX.2 Klein style reference boxes - only for presets whose own workflow JSON
    // actually reads ${STYLE_IMAGE_1-4} (see PresetInfo::supportsStyleImages's own comment).
    // "Multiple subject reference" (LTX) reuses the first 5 of these same boxes as REF 1-5 - no
    // strength sliders, and only the first row (see the style box layout in the constructor).
    const bool showKleinStyleBoxes = getSelectedBackend() == GenerationBackend::FLUX_KLEIN &&
        ComfyUIManager::getPresetInfo(this->selectedPreset).supportsStyleImages;
    const bool showMsrBoxes = ComfyUIManager::getPresetInfo(this->selectedPreset).supportsMsrImages;
    if (showKleinStyleBoxes || showMsrBoxes) {
        struct StyleEntry {
            Boxx* box;
            GLuint& tex;
            std::string& path;
            const char* label;
            int menuBoxNr;
        };
        StyleEntry styleEntries[] = {
            { style1ImageBox, style1ImageTex, style1ImagePath, "REF 1", 10 },
            { style2ImageBox, style2ImageTex, style2ImagePath, "REF 2", 11 },
            { style3ImageBox, style3ImageTex, style3ImagePath, "REF 3", 12 },
            { style4ImageBox, style4ImageTex, style4ImagePath, "REF 4", 13 },
            { style5ImageBox, style5ImageTex, style5ImagePath, "REF 5", 30 },
            { style6ImageBox, style6ImageTex, style6ImagePath, "REF 6", 31 },
            { style7ImageBox, style7ImageTex, style7ImagePath, "REF 7", 32 },
            { style8ImageBox, style8ImageTex, style8ImagePath, "REF 8", 33 },
            { style9ImageBox, style9ImageTex, style9ImagePath, "REF 9", 34 },
            { style10ImageBox, style10ImageTex, style10ImagePath, "REF 10", 35 },
        };
        const int styleEntryCount = showMsrBoxes ? 5 : 10;
        for (int entryIdx = 0; entryIdx < styleEntryCount; entryIdx++) {
            auto& e = styleEntries[entryIdx];
            render_text((showMsrBoxes && entryIdx == 4) ? "BACKGROUND" : e.label, white, e.box->vtxcoords->x1,
                        e.box->vtxcoords->y1 + e.box->vtxcoords->h + 0.01f,
                        0.00035f, 0.00060f);
            if (e.tex != (GLuint)-1) {
                draw_box(e.box, (GLuint)-1);
                int tw = 1, th = 1;
                gl_get_tex_size(e.tex, &tw, &th);
                float insetX = 4.0f / glob->w;
                float insetY = 4.0f / glob->h;
                float bx = e.box->vtxcoords->x1 + insetX;
                float by = e.box->vtxcoords->y1 + insetY;
                float bw = e.box->vtxcoords->w - 2.0f * insetX;
                float bh = e.box->vtxcoords->h - 2.0f * insetY;
                float screenAspect = glob->w / (float)glob->h;
                float texAspect = (float)tw / (float)th;
                float boxPixelAspect = (bw / bh) * screenAspect;
                float drawW, drawH, drawX, drawY;
                if (texAspect > boxPixelAspect) {
                    drawW = bw; drawH = bw * screenAspect / texAspect;
                    drawX = bx; drawY = by + (bh - drawH) * 0.5f;
                } else {
                    drawH = bh; drawW = bh * texAspect / screenAspect;
                    drawY = by; drawX = bx + (bw - drawW) * 0.5f;
                }
                draw_box(nullptr, black, drawX, drawY, drawW, drawH, e.tex);
            } else {
                draw_box(e.box, e.tex);
            }
            this->handleFrameLoop(e.box, e.tex, e.path);
            if (e.box->in()) {
                // "Everything draggable" consistency - see the main input box's own comment.
                if (mainprogram->leftmousedown && !e.path.empty()) {
                    mainprogram->dragbinel = new BinElement;
                    mainprogram->dragbinel->type = isimage(e.path) ? ELEM_IMAGE : ELEM_FILE;
                    mainprogram->dragbinel->path = e.path;
                    mainprogram->dragbinel->tex = e.tex;
                    int dragW = 0, dragH = 0;
                    gl_get_tex_size(e.tex, &dragW, &dragH);
                    mainprogram->texsizemap[e.tex] = {dragW, dragH};
                    this->dragging = true;
                    mainprogram->leftmousedown = false;
                }
                if (mainprogram->dropfiles.size()) {
                    for (char* df : mainprogram->dropfiles) {
                        std::string path = df;
                        if (isimage(path) || isvideo(path)) {
                            e.path = path;
                            this->loadFirstFramePreview(path, e.tex);
                            break;
                        }
                    }
                }
                if (mainprogram->lmover && (mainprogram->dragbinel || mainmix->moving)) {
                    std::string src = mainmix->moving ? mainprogram->draglay->filename
                                                       : mainprogram->dragbinel->path;
                    if (isimage(src) || isvideo(src)) {
                        e.path = src;
                        this->loadFirstFramePreview(src, e.tex);
                        mainprogram->rightmouse = true;
                        binsmain->handle(0);
                        enddrag();
                        mainprogram->rightmouse = false;
                    }
                }
                this->menuboxnr = e.menuBoxNr;
                if (mainprogram->menuactivation) {
                    std::vector<std::string> opts;
                    this->menuoptions.clear();
                    opts.push_back("Clear");
                    this->menuoptions.push_back(VGEN_CLEARIMAGE);
                    opts.push_back("Browse...");
                    this->menuoptions.push_back(VGEN_BROWSEIMAGE);
                    mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
                    this->videogenmenu->state = 2;
                    this->videogenmenu->menux = mainprogram->mx;
                    this->videogenmenu->menuy = mainprogram->my;
                    mainprogram->menuactivation = false;
                }
            }
        }

        // Strength slider for each style slot
        Param* strArr[] = {
            style1Strength, style2Strength, style3Strength, style4Strength, style5Strength,
            style6Strength, style7Strength, style8Strength, style9Strength, style10Strength,
        };
        if (!showMsrBoxes) {
            for (int i = 0; i < 10; i++) {
                strArr[i]->handle();
            }
        }
    }

    // =====================
    // Draw Presets Panel
    // =====================
    {
        BoxRoundness round(0.1f);
        draw_box(white, darkgreen2, this->presetsBox->vtxcoords->x1 - border,
         this->presetsBox->vtxcoords->y1 - border,
         this->presetsBox->vtxcoords->w + border * 2,
         this->presetsBox->vtxcoords->h + border * 2, -1);
    }
    render_text("PRESETS", white, this->presetsBox->vtxcoords->x1,
                this->presetsBox->vtxcoords->y1 + this->presetsBox->vtxcoords->h - 0.02f,
                0.0006f, 0.001f);

    // Get filtered presets
    std::vector<PresetInfo> filteredPresets = this->getFilteredPresets();

    // Draw preset list
    float presetY = this->presetsBox->vtxcoords->y1 + this->presetsBox->vtxcoords->h - 0.12f;
    float presetH = 0.08f;
    int maxPresets = 17;
    int presetStart = this->presetsScroll;
    int presetEnd = std::min(presetStart + maxPresets, (int)filteredPresets.size());

    for (int i = presetStart; i < presetEnd; i++) {
        PresetInfo& preset = filteredPresets[i];
        Boxx presetBox;
        presetBox.vtxcoords->x1 = this->presetsBox->vtxcoords->x1;
        presetBox.vtxcoords->y1 = presetY - (i - presetStart) * presetH;
        presetBox.vtxcoords->w = this->presetsBox->vtxcoords->w;
        presetBox.vtxcoords->h = presetH - 0.01f;
        presetBox.upvtxtoscr();

        // Highlight selected preset
        if ((int)preset.type == this->selectedPresetIndex) {
            presetBox.acolor[0] = 0.2f;
            presetBox.acolor[1] = 0.4f;
            presetBox.acolor[2] = 0.6f;
            presetBox.acolor[3] = 1.0f;
        } else {
            presetBox.acolor[0] = 0.15f;
            presetBox.acolor[1] = 0.15f;
            presetBox.acolor[2] = 0.15f;
            presetBox.acolor[3] = 1.0f;
        }

        draw_box(&presetBox, -1);
        render_text(preset.name, white, presetBox.vtxcoords->x1 + 0.01f,
                    presetBox.vtxcoords->y1 + 0.025f, 0.00045f, 0.00075f);

        if (presetBox.in()) {
            if (mainprogram->leftmouse) {
                this->selectPreset((int)preset.type);
                mainprogram->leftmouse = false;
            }
            // Show description tooltip
            presetBox.tooltiptitle = preset.name;
            presetBox.tooltip = preset.description;
        }
    }

    // Presets scroll
    if (filteredPresets.size() > (size_t)maxPresets) {
        draw_box(this->presetsScrollUp, -1);
        render_text("^", white, this->presetsScrollUp->vtxcoords->x1 + 0.005f,
                    this->presetsScrollUp->vtxcoords->y1 + 0.015f, 0.0006f, 0.001f);
        if (this->presetsScrollUp->in() && mainprogram->leftmouse) {
            if (this->presetsScroll > 0) this->presetsScroll--;
            mainprogram->leftmouse = false;
        }

        draw_box(this->presetsScrollDown, -1);
        render_text("v", white, this->presetsScrollDown->vtxcoords->x1 + 0.005f,
                    this->presetsScrollDown->vtxcoords->y1 + 0.015f, 0.0006f, 0.001f);
        if (this->presetsScrollDown->in() && mainprogram->leftmouse) {
            if (this->presetsScroll < (int)filteredPresets.size() - maxPresets)
                this->presetsScroll++;
            mainprogram->leftmouse = false;
        }
    }

    // =====================
    // Draw Parameters Panel
    // =====================
    {
        BoxRoundness round(0.2f);
        draw_box(white, darkgreen2, -0.04f, -0.65f, 0.28f, 1.10f, -1);
    }
    render_text("PARAMETERS", white, -0.0f, 0.52f, 0.0006f, 0.001f);

    // Get current preset info to determine which params to show
    const PresetInfo& presetInfo = ComfyUIManager::getPresetInfo(this->selectedPreset);

    // Always show: backend selection
    this->backendParam->handle();

    // Check backend type early for UI decisions
    GenerationBackend currentBackend = getSelectedBackend();
    bool isFluxBackend = (currentBackend == GenerationBackend::FLUX_KLEIN);
    bool isLtxBackend = (currentBackend == GenerationBackend::LTX_BF16 ||
                          currentBackend == GenerationBackend::LTX_NVFP4 ||
                          currentBackend == GenerationBackend::LTX_GGUF);

    // Update frames range per backend
    if (isLtxBackend) {
        // Mirrors Lightricks' own published duration tiers (docs.ltx.io/models/ltx-2-5):
        // up to 20s at <=1080p-equivalent resolution, 10s beyond that (up to 4K). Notably
        // their own data shows 720p and 1080p share the SAME 20s ceiling - i.e. this isn't
        // a pure compute-token-budget curve (lower resolution doesn't buy extra duration
        // in their own numbers), so no extrapolation is applied below that either. This is
        // also intentionally NOT throttled by this machine's speed - same ceiling regardless
        // of whether the user is on a constrained laptop or a 128GB M3 Ultra/Spark-class
        // machine; hardware determines whether pushing toward it is practical, not what the
        // slider allows (same principle as the fixed 129-frame cap below).
        int curWidth = std::max(64, (int)this->width->value);
        int curHeight = std::max(64, (int)this->height->value);
        int64_t pixelArea = (int64_t)curWidth * (int64_t)curHeight;
        const int64_t RES_1080P_AREA = 1920LL * 1080LL;
        float maxSeconds = (pixelArea <= RES_1080P_AREA) ? 20.0f : 10.0f;
        float curFps = (this->fps->value > 0.0f) ? this->fps->value : 24.0f;
        int64_t targetFrames = (int64_t)(maxSeconds * curFps);
        int64_t n = std::max((int64_t)1, targetFrames / 8);  // largest 1+8n <= target
        int64_t computedMax = 8 * n + 1;
        this->frames->range[1] = (float)computedMax;
        if (this->frames->value > this->frames->range[1]) this->frames->value = this->frames->range[1];
    } else {
        this->frames->range[1] = 129;
    }

    // Reset preset to first valid one when backend changes
    if (!this->lastBackendInitialized || this->lastBackend != currentBackend) {
        // Save current dimensions and steps for the old backend (only if initialized)
        if (this->lastBackendInitialized) {
            if (this->lastBackend == GenerationBackend::FLUX_KLEIN) {
                // Was Flux 2 Klein
                this->savedFlux2KleinWidth = (int)this->width->value;
                this->savedFlux2KleinHeight = (int)this->height->value;
                this->savedFlux2KleinSteps = (int)this->steps->value;
            } else if (this->lastBackend == GenerationBackend::LTX_BF16 ||
                       this->lastBackend == GenerationBackend::LTX_NVFP4 ||
                       this->lastBackend == GenerationBackend::LTX_GGUF) {
                // Was one of the LTX-2.5 backends
                this->savedLtxWidth = (int)this->width->value;
                this->savedLtxHeight = (int)this->height->value;
                this->savedLtxSteps = (int)this->steps->value;
                this->savedLtxFps = this->fps->value;
            }
        }

        // Restore dimensions and steps for the new backend
        if (isFluxBackend) {
            // Switching to Flux 2 Klein
            this->width->value = (float)this->savedFlux2KleinWidth;
            this->height->value = (float)this->savedFlux2KleinHeight;
            this->steps->value = (float)this->savedFlux2KleinSteps;
        } else if (isLtxBackend) {
            // Switching to one of the LTX-2.5 backends
            this->width->value = (float)this->savedLtxWidth;
            this->height->value = (float)this->savedLtxHeight;
            this->steps->value = (float)this->savedLtxSteps;
            this->fps->value = this->savedLtxFps;
        }

        this->lastBackend = currentBackend;
        this->lastBackendInitialized = true;
        std::vector<PresetInfo> validPresets = this->getFilteredPresets();
        if (!validPresets.empty()) {
            this->selectPreset((int)validPresets[0].type);
        }
    }

    // Update dimension ranges based on backend
    if (isFluxBackend) {
        // Flux supports up to 2176x1448 (or 1448x2176 for portrait)
        bool portrait = this->height->value > this->width->value;
        this->width->range[1] = portrait ? 1448 : 2176;
        this->height->range[1] = portrait ? 2176 : 1448;
    } else {
        // LTX-2.5 supports up to 4K (3840x2160, or transposed for portrait)
        this->width->range[1] = 3840;
        this->height->range[1] = 3840;
    }

    // LTX-2.5 documents support up to 50fps (720p/1080p) - default Param range (1-30) is
    // too narrow for that; other backends don't expose this slider at all (see fps->handle()
    // below) so widening it here has no effect on them.
    this->fps->range[1] = isLtxBackend ? 50.0f : 30.0f;

    // The distilled LTX tiers (Fast Blackwell, Consumer) run a fixed 8-step schedule with
    // cfg hardcoded to 1.0 in their workflow JSON - steps/cfg aren't tokenized at all for
    // them, so showing sliders that have zero effect would be misleading.
    bool isLtxDistilled = (currentBackend == GenerationBackend::LTX_NVFP4 ||
                            currentBackend == GenerationBackend::LTX_GGUF);

    // Core generation params (always shown)
    // Frame interpolation doesn't need any diffusion params - just multiplier
    if (this->selectedPreset != PresetType::FRAME_INTERPOLATION) {
        this->seed->handle();

        if (!isLtxDistilled) {
            this->steps->handle();
        }

        // CFG Scale hidden for Flux and the distilled LTX tiers
        if (!isFluxBackend && !isLtxDistilled) {
            this->cfgScale->handle();
        }

    }

    // Video dimension params (not for frame interpolation, video continuation - those are fixed/from input)

    if (this->selectedPreset == PresetType::FRAME_INTERPOLATION) {
        // Frame interpolation only needs multiplier
        this->frameMultiplier->handle();
    } else if (this->selectedPreset == PresetType::VIDEO_CONTINUATION) {
        // Video continuation: frames only, width/height come from input video
        this->frames->handle();
    } else if (isFluxBackend) {
        // Flux generates single images - no frames param, only width/height
        this->width->handle();
        this->height->handle();
    } else {
        this->frames->handle();
        this->width->handle();
        this->height->handle();
        // LTX-2.5 actually reads the live fps value - only expose it where it has a real
        // effect, and the frames ceiling above already recomputes against whatever fps is
        // set here.
        if (isLtxBackend) {
            this->fps->handle();
        }
    }

    // Remix strength - for remix preset (direct denoise value)
    if (this->selectedPreset == PresetType::REMIX_EXISTING_CLIP) {
        this->remixStrength->handle();
    }

    // Style strength - shown when style image is provided
    // Not applicable for frame interpolation (RIFE doesn't use style)
    if (!this->styleImagePath.empty() &&
        this->selectedPreset != PresetType::FRAME_INTERPOLATION) {
        this->styleStrength->handle();
    }

    // Denoise strength - for image-to-motion, video continuation, batch i2v, and LTX image-to-video
    if (this->selectedPreset == PresetType::IMAGE_TO_MOTION ||
        this->selectedPreset == PresetType::VIDEO_CONTINUATION ||
        this->selectedPreset == PresetType::BATCH_VARIATION_GENERATOR_I2V ||
        this->selectedPreset == PresetType::LTX_IMAGE_TO_VIDEO) {
        this->denoiseStrength->handle();
    }

    // Guide anchor strength - LTX-2.5 FLF2V only, independent per end
    if (this->selectedPreset == PresetType::LTX_FLF2V) {
        this->flf2vFirstFrameStrength->handle();
        this->flf2vLastFrameStrength->handle();
    }

    // Licon MSR LoRA strength - LTX Multiple subject reference only
    if (this->selectedPreset == PresetType::LTX_MULTIPLE_SUBJECT_REFERENCE) {
        this->msrLoraStrength->handle();
    }

    // Flux denoise strength ("Keep original") is hidden - CONTENT_SCENE's rebuilt workflow (see
    // workflows/flux2klein/content_scene.json) doesn't do denoise-blend img2img, it uses
    // ReferenceLatentPlus content/scene conditioning at a fixed full denoise instead, so
    // ${FLUX_DENOISE_STRENGTH} has no remaining consumer in any workflow.
    // Left allocated (see Param/GenerationParams::fluxDenoiseStrength, buildGenerationParams())
    // rather than deleted, in case a future direct-denoise-blend preset wants it back.

    // Main input box's own Strength slider - LTX_CHARACTER_RETENTION and CONTENT_SCENE
    if (ComfyUIManager::getPresetInfo(this->selectedPreset).requiresInputStrengthSlider) {
        this->inputStrengthParam->handle();
    }

    // Single shared Content box - LTX_FIRST_FRAME_EDIT (required, its edited first frame) or
    // CONTENT_SCENE (optional, doubles as a Scene reference for ReferenceLatentPlus).
    {
    const PresetInfo& contentPresetInfo = ComfyUIManager::getPresetInfo(this->selectedPreset);
    if (contentPresetInfo.requiresContentImage || contentPresetInfo.supportsContentImage) {
        const char* contentLabel = (this->selectedPreset == PresetType::CONTENT_SCENE) ? "SCENE" : "CONTENT";
        render_text(contentLabel, white, this->contentBox->vtxcoords->x1,
                    this->contentBox->vtxcoords->y1 + this->contentBox->vtxcoords->h + 0.01f,
                    0.00045f, 0.00075f);
        if (this->contentImageTex != (GLuint)-1) {
            draw_box(this->contentBox, (GLuint)-1);
            int tw = 1, th = 1;
            gl_get_tex_size(this->contentImageTex, &tw, &th);
            float insetX = 4.0f / glob->w;
            float insetY = 4.0f / glob->h;
            float bx = this->contentBox->vtxcoords->x1 + insetX;
            float by = this->contentBox->vtxcoords->y1 + insetY;
            float bw = this->contentBox->vtxcoords->w - 2.0f * insetX;
            float bh = this->contentBox->vtxcoords->h - 2.0f * insetY;
            float screenAspect = glob->w / (float)glob->h;
            float texAspect = (float)tw / (float)th;
            float boxPixelAspect = (bw / bh) * screenAspect;
            float drawW, drawH, drawX, drawY;
            if (texAspect > boxPixelAspect) {
                drawW = bw; drawH = bw * screenAspect / texAspect;
                drawX = bx; drawY = by + (bh - drawH) * 0.5f;
            } else {
                drawH = bh; drawW = bh * texAspect / screenAspect;
                drawY = by; drawX = bx + (bw - drawW) * 0.5f;
            }
            draw_box(nullptr, black, drawX, drawY, drawW, drawH, this->contentImageTex);
        } else {
            draw_box(this->contentBox, this->contentImageTex);
        }
        this->handleFrameLoop(this->contentBox, this->contentImageTex, this->contentImagePath);
        if (this->contentBox->in()) {
            // "Everything draggable" consistency - see the main input box's own comment above.
            if (mainprogram->leftmousedown && !this->contentImagePath.empty()) {
                mainprogram->dragbinel = new BinElement;
                mainprogram->dragbinel->type = isimage(this->contentImagePath) ? ELEM_IMAGE : ELEM_FILE;
                mainprogram->dragbinel->path = this->contentImagePath;
                mainprogram->dragbinel->tex = this->contentImageTex;
                int dragW = 0, dragH = 0;
                gl_get_tex_size(this->contentImageTex, &dragW, &dragH);
                mainprogram->texsizemap[this->contentImageTex] = {dragW, dragH};
                this->dragging = true;
                mainprogram->leftmousedown = false;
            }
            if (mainprogram->dropfiles.size()) {
                for (char* df : mainprogram->dropfiles) {
                    std::string path = df;
                    if (isimage(path) || isvideo(path)) {
                        this->contentImagePath = path;
                        this->loadFirstFramePreview(path, this->contentImageTex);
                        break;
                    }
                }
            }
            if (mainprogram->lmover && (mainprogram->dragbinel || mainmix->moving)) {
                std::string src = mainmix->moving ? mainprogram->draglay->filename
                                                   : mainprogram->dragbinel->path;
                if (isimage(src) || isvideo(src)) {
                    this->contentImagePath = src;
                    this->loadFirstFramePreview(src, this->contentImageTex);
                    mainprogram->rightmouse = true;
                    binsmain->handle(0);
                    enddrag();
                    mainprogram->rightmouse = false;
                }
            }
            this->menuboxnr = 28;
            if (mainprogram->menuactivation) {
                std::vector<std::string> opts;
                this->menuoptions.clear();
                opts.push_back("Clear");
                this->menuoptions.push_back(VGEN_CLEARIMAGE);
                opts.push_back("Browse...");
                this->menuoptions.push_back(VGEN_BROWSEIMAGE);
                mainprogram->make_menu("videogenmenu", this->videogenmenu, opts);
                this->videogenmenu->state = 2;
                this->videogenmenu->menux = mainprogram->mx;
                this->videogenmenu->menuy = mainprogram->my;
                mainprogram->menuactivation = false;
            }
        }
        this->contentStrengthParam->handle();
    }
    }

    // LoRA selection - any LTX-2.5 preset (T2V, I2V, FLF2V) - see kEnableLegacyLoraSlotsUI
    bool isLtxLoraPreset = kEnableLegacyLoraSlotsUI &&
                            (this->selectedPreset == PresetType::LTX_TEXT_TO_VIDEO ||
                             this->selectedPreset == PresetType::LTX_IMAGE_TO_VIDEO ||
                             this->selectedPreset == PresetType::LTX_FLF2V);
    if (isLtxLoraPreset) {
        // Reads the local models/loras/ folder directly, so this doesn't need ComfyUI running
        // or connected (which normally only happens once the user first clicks GENERATE)
        if (!this->loraOptionsLoaded) {
            this->rebuildLoraOptions();
        }

        // Pick up a finished background catalog fetch (started at program start) and merge
        // it into the dropdowns - done here on the main thread, not inside the worker thread
        if (this->loraCatalogFetching && this->loraCatalogThreadDone.load()) {
            if (this->loraCatalogThread && this->loraCatalogThread->joinable()) {
                this->loraCatalogThread->join();
            }
            this->loraCatalog = this->loraCatalogPending;
            this->loraCatalogFetched = true;
            this->loraCatalogFetching = false;
            this->rebuildLoraOptions();
        }

        this->handleLoraSlot(this->loraParam1, this->loraStrength1, this->loraControlStrength1, this->lastHandledLoraValue1,
                             this->loraInstaller1, this->lastLoraInstallState1);
        this->handleLoraSlot(this->loraParam2, this->loraStrength2, this->loraControlStrength2, this->lastHandledLoraValue2,
                             this->loraInstaller2, this->lastLoraInstallState2);
        this->handleLoraSlot(this->loraParam3, this->loraStrength3, this->loraControlStrength3, this->lastHandledLoraValue3,
                             this->loraInstaller3, this->lastLoraInstallState3);
        this->handleLoraSlot(this->loraParam4, this->loraStrength4, this->loraControlStrength4, this->lastHandledLoraValue4,
                             this->loraInstaller4, this->lastLoraInstallState4);

        draw_box(white, black, this->loraInstallButton, -1);
        render_text("Install LoRA...", white, this->loraInstallButton->vtxcoords->x1 + 0.01f,
                    this->loraInstallButton->vtxcoords->y1 + 0.02f, 0.00045f, 0.00075f);
        if (this->loraInstallButton->in() && mainprogram->leftmouse) {
            mainprogram->pathto = "INSTALLVIDEOGENLORA";
            std::thread filereq(&Program::get_inname, mainprogram, "Install LoRA", "",
                                 mainprogram->currfilesdir_checked());
            filereq.detach();
            mainprogram->leftmouse = false;
        }

        draw_box(white, black, this->loraBrowseOnlineButton, -1);
        render_text("Browse LoRAs...", white,
                    this->loraBrowseOnlineButton->vtxcoords->x1 + 0.01f,
                    this->loraBrowseOnlineButton->vtxcoords->y1 + 0.02f, 0.00045f, 0.00075f);
        if (this->loraBrowseOnlineButton->in() && mainprogram->leftmouse) {
            // Just opens HuggingFace's LTX LoRA search in the default browser - install
            // whatever you find via "Install LoRA..." above.
            open_url_in_browser("https://huggingface.co/models?search=ltx&filter=lora");
            mainprogram->leftmouse = false;
        }

        if (this->loraCatalogFetched && !this->loraCatalogError.empty()) {
            render_text("Background catalog fetch failed: " + this->loraCatalogError, white,
                        this->loraBrowseOnlineButton->vtxcoords->x1,
                        this->loraBrowseOnlineButton->vtxcoords->y1 - 0.03f, 0.00035f, 0.0006f);
        }

    }

    // Batch size - for BATCH_VARIATION_GENERATOR presets
    if (this->selectedPreset == PresetType::BATCH_VARIATION_GENERATOR_T2V ||
        this->selectedPreset == PresetType::BATCH_VARIATION_GENERATOR_I2V) {
        this->batchSize->handle();
    }

    // Append to source - for VIDEO_CONTINUATION preset
    if (this->selectedPreset == PresetType::VIDEO_CONTINUATION) {
        this->appendToSource->handle();
    }

    // Extend from input - LTX I2V/FLF2V, only when the first frame box holds a video on a frame other than the first
    if (this->extendableFrame() > 0) {
        this->extendFromInput->handle();
    }

    // =====================
    // Draw Generate/Cancel Buttons
    // =====================
    bool isGenerating = this->comfyManager->isGenerating() || this->startupInProgress.load();

    // Block generation while any LoRA slot is still downloading - the workflow would submit
    // with a lora_name ComfyUI doesn't have on disk yet
    bool anyLoraDownloading = (this->loraInstaller1 && this->loraInstaller1->isInstalling()) ||
                               (this->loraInstaller2 && this->loraInstaller2->isInstalling()) ||
                               (this->loraInstaller3 && this->loraInstaller3->isInstalling()) ||
                               (this->loraInstaller4 && this->loraInstaller4->isInstalling());

    // Multiple subject reference needs at least one subject (REF 1-4); an empty BACKGROUND box is
    // fine - ComfyUIManager::pruneEmptyMsrRefs() substitutes a blank white image for it.
    bool msrSubjectMissing =
        ComfyUIManager::getPresetInfo(this->selectedPreset).supportsMsrImages &&
        this->style1ImagePath.empty() && this->style2ImagePath.empty() &&
        this->style3ImagePath.empty() && this->style4ImagePath.empty();

    if (isGenerating) {
        // Show Cancel button
        {
            BoxRoundness round(mainprogram->paramroundness);
            draw_box(white, darkred1, this->cancelButton, -1);
        }
        render_text("CANCEL", white, this->cancelButton->vtxcoords->x1 + 0.02f,
                    this->cancelButton->vtxcoords->y1 + 0.035f, 0.0007f, 0.0012f);
        if (this->cancelButton->in() && mainprogram->leftmouse) {
            this->cancelGeneration();
            mainprogram->leftmouse = false;
        }
    } else if (anyLoraDownloading || enhanceBusy || msrSubjectMissing) {
        // Show a disabled Generate button while a LoRA download or the "Enhance" job is in flight,
        // or while "Multiple subject reference" has no subject image (REF 1-4) yet
        draw_box(white, darkgrey, this->generateButton, -1);
        render_text("GENERATE", grey, this->generateButton->vtxcoords->x1 + 0.015f,
                    this->generateButton->vtxcoords->y1 + 0.035f, 0.0007f, 0.0012f);
        this->generateButton->tooltiptitle = "Generate ";
        this->generateButton->tooltip = msrSubjectMissing ?
            "Multiple subject reference needs at least one subject image (REF 1-4). " :
            enhanceBusy ?
            "Waiting for the prompt to finish enhancing. " : "Waiting for LoRA download(s) to finish. ";
        if (this->generateButton->in() && mainprogram->leftmouse) {
            // Disabled - swallow the click without starting generation
            mainprogram->leftmouse = false;
        }
    } else {
        // Show Generate button
        {
            BoxRoundness round(mainprogram->paramroundness);
            draw_box(white, darkgreen1, this->generateButton, -1);
        }
        render_text("GENERATE", white, this->generateButton->vtxcoords->x1 + 0.015f,
                    this->generateButton->vtxcoords->y1 + 0.035f, 0.0007f, 0.0012f);
        if (this->generateButton->in() && mainprogram->leftmouse) {
            this->startGeneration();
            mainprogram->leftmouse = false;
        }
    }

    // Always show status box with current status
    {
        BoxRoundness round(mainprogram->paramroundness);
        if (this->progressState == GenerationProgress::State::FAILED) {
            draw_box(white, darkred1, this->progressBox, -1);
        } else if (isGenerating) {
            draw_box(white, black, this->progressBox, -1);
            // Progress bar fill
            float fillWidth = this->progressBox->vtxcoords->w * (this->progressPercent / 100.0f);
            draw_box(nullptr, darkgreen1, this->progressBox->vtxcoords->x1,
                     this->progressBox->vtxcoords->y1,
                     fillWidth, this->progressBox->vtxcoords->h, -1);
        } else {
            draw_box(white, black, this->progressBox, -1);
        }
    }
    // render_text() has no wrap/clip of its own, so a long status (error messages especially -
    // some include a filename or a raw server response) would otherwise run straight past the
    // edge of this fixed-width box. Truncate a display-only copy - progressStatus itself keeps
    // the full text for anything else that reads it (e.g. cerr logging).
    std::string displayStatus = this->progressStatus;
    const size_t kMaxStatusChars = 42;
    if (displayStatus.size() > kMaxStatusChars) {
        displayStatus = displayStatus.substr(0, kMaxStatusChars - 3) + "...";
    }
    render_text(displayStatus, white, this->progressBox->vtxcoords->x1 + 0.01f,
                this->progressBox->vtxcoords->y1 + 0.035f, 0.00045f, 0.00075f);
    // Quit right-click menu
    if (mainprogram->menuactivation) {
        // Right-click menu
        this->menuoptions.clear();
        std::vector<std::string> opts;
        opts.push_back("Quit");
        this->menuoptions.push_back(VGEN_QUIT);
        mainprogram->make_menu("segmenu", this->videogenmenu, opts);
        this->videogenmenu->state = 2;
        this->videogenmenu->menux = mainprogram->mx;
        this->videogenmenu->menuy = mainprogram->my;
        mainprogram->menuactivation = false;
    }

    // on top of everything else in the room
    this->drawFramePopup();
}

void VideoGenRoom::startGeneration() {
    // Don't start if already in progress, or while the "Enhance" job is still rewriting the prompt
    if (this->startupInProgress.load() || this->comfyManager->isGenerating() || this->enhancePending) {
        return;
    }

    // Build params and do basic validation synchronously (immediate feedback)
    GenerationParams params = this->buildGenerationParams();

    // Validate required inputs for preset
    const PresetInfo& presetInfo = ComfyUIManager::getPresetInfo(params.preset);
    if (presetInfo.requiresControlNet) {
        if (params.inputImagePath.empty()) {
            this->progressStatus = "This preset requires an input image";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }

    // Validate style image for style transfer presets
    if (params.preset == PresetType::STYLE_TRANSFER_LOOP) {
        if (params.styleImagePath.empty()) {
            this->progressStatus = "This preset requires a style image";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }

    // Validate input media type matches preset requirements
    if (presetInfo.requiresImage) {
        if (params.inputImagePath.empty()) {
            this->progressStatus = "This preset requires an input image";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
        // A video in an image-only box quietly becomes "use its first frame" instead of a hard
        // failure - matches what a person would actually want when they drop the wrong file type.
        if (!isimage(params.inputImagePath)) params.inputImagePath = resolveImageInput(params.inputImagePath);
        if (!isimage(params.inputImagePath)) {
            this->progressStatus = "This preset requires an image, not a video";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }
    if (presetInfo.requiresVideo) {
        if (params.inputImagePath.empty()) {
            this->progressStatus = "This preset requires an input video file";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
        if (isimage(params.inputImagePath)) {
            this->progressStatus = "This preset requires a video, not an image";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }
    if (presetInfo.requiresLastFrameImage) {
        if (params.lastFrameImagePath.empty()) {
            this->progressStatus = "This preset requires a last frame image";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
        if (!isimage(params.lastFrameImagePath)) params.lastFrameImagePath = resolveImageInput(params.lastFrameImagePath);
        if (!isimage(params.lastFrameImagePath)) {
            this->progressStatus = "The last frame must be an image, not a video";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }
    if (presetInfo.requiresContentImage) {
        if (params.contentImagePath.empty()) {
            this->progressStatus = "This preset requires a Content reference image";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
        if (!isimage(params.contentImagePath)) params.contentImagePath = resolveImageInput(params.contentImagePath);
        if (!isimage(params.contentImagePath)) {
            this->progressStatus = "The Content reference must be an image, not a video";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }
    if (presetInfo.supportsMsrImages) {
        // Licon MSR: REF 1-4 are the subjects, box 5 the optional BACKGROUND (a blank white image
        // is used when empty - see ComfyUIManager::pruneEmptyMsrRefs()). The Generate button is
        // already greyed out without a subject; this is the hard backstop.
        if (params.styleImage1Path.empty() && params.styleImage2Path.empty() &&
            params.styleImage3Path.empty() && params.styleImage4Path.empty()) {
            this->progressStatus = "This preset requires at least one subject image (REF 1-4)";
            this->progressState = GenerationProgress::State::FAILED;
            return;
        }
    }

    // Verify every selected LoRA slot actually exists on disk before submitting. The Generate
    // button is already greyed out while a download is in flight, but that's a UI-level guard,
    // not a hard backstop - if a download failed, got desynced, or hasn't caught up with a
    // selection change yet, submitting anyway just gets a cryptic server-side rejection from
    // ComfyUI's own combo validation ("Value not in list") after the fact. Check here instead,
    // where we can give a clear, specific error immediately.
    {
        std::string installDir = mainprogram->programData + "/EWOCvj2/ComfyUI";
        const std::string* loraSlots[4] = {&params.loraPath1, &params.loraPath2,
                                            &params.loraPath3, &params.loraPath4};
        for (int i = 0; i < 4; i++) {
            if (loraSlots[i]->empty()) continue;
            if (!ComfyUIInstaller::isLoraInstalled(installDir, *loraSlots[i])) {
                this->progressStatus = "LoRA slot " + std::to_string(i + 1) + " ('" + *loraSlots[i] +
                                        "') isn't available on disk yet - wait for its download to finish";
                this->progressState = GenerationProgress::State::FAILED;
                return;
            }
        }
    }

    // the prompt of this generation goes in the prompt history
    this->recordPromptHistory();

    // Reset state for startup
    this->progressState = GenerationProgress::State::CONNECTING;
    this->progressStatus = "Initializing...";

    // Clean up previous thread if any
    if (this->startupThread && this->startupThread->joinable()) {
        this->startupThread->join();
    }

    // Start background thread for server launch and generation
    this->startupInProgress.store(true);
    this->startupThread = std::make_unique<std::thread>(&VideoGenRoom::startupThreadFunc, this);
}

// VIDEO_CONTINUATION state for frame concatenation (declared here for startupThreadFunc access)
static std::string continuationSourceVideo = "";
static bool continuationAppendToSource = false;

// "Extend from input" (LTX I2V/FLF2V): input video and number of its leading frames to keep
static std::string extendSourceVideo = "";
static int extendKeepFrames = 0;
static std::string extendRefFrame = "";   // the selected input frame (PNG), the colour reference for the generated clip

bool VideoGenRoom::ensureComfyUIReady(std::function<void(const std::string&)> onStatus) {
    // Initialize ComfyUI manager if needed
    if (!this->comfyManager->isInitialized()) {
        if (onStatus) onStatus("Initializing ComfyUI manager...");

        ComfyUIConfig config;
        config.workflowsDir = mainprogram->programData + "/EWOCvj2/ComfyUI/workflows";
        config.outputDir = mainprogram->gendir;
        config.inputDir = mainprogram->programData + "/EWOCvj2/ComfyUI/inputs";
        config.port = ComfyUILocation::serverPort();
        // Create directories if they don't exist
        std::filesystem::create_directories(config.workflowsDir);
        std::filesystem::create_directories(config.outputDir);
        std::filesystem::create_directories(config.inputDir);

        if (!this->comfyManager->initialize(config)) {
            if (onStatus) onStatus("Failed to initialize ComfyUI manager");
            return false;
        }
    }

    // Start ComfyUI server if not already running
    if (!comfyUIServerStarted) {
        // Only LTX 2 Fast Blackwell (NVFP4) needs the --vram-headroom mitigation (see
        // startComfyUIServer) - other backends get nothing from it and shouldn't lose the
        // VRAM. Cheap check: getSelectedBackend() just reads the current UI selection,
        // unlike buildGenerationParams() which is deliberately deferred until after
        // server connect to capture fresh UI state.
        bool needsVramHeadroom = (this->getSelectedBackend() == GenerationBackend::LTX_NVFP4);
        // Pass status callback to show launch progress in UI
        if (!startComfyUIServer([onStatus](const std::string& status) {
            if (onStatus) onStatus(status);
        }, needsVramHeadroom)) {
            if (onStatus) onStatus("Failed to start ComfyUI server");
            return false;
        }
    }
    // the server may have picked another port than the default (8188 can be taken by ComfyUI Desktop)
    {
        ComfyUIConfig cfg = this->comfyManager->getConfig();
        if (cfg.port != ComfyUILocation::serverPort()) {
            cfg.port = ComfyUILocation::serverPort();
            this->comfyManager->setConfig(cfg);
        }
    }

    // Try to connect to ComfyUI server
    if (!this->comfyManager->isConnected()) {
        if (onStatus) onStatus("Connecting to ComfyUI server...");

        // Retry connection with delay (server may still be starting). 60s
        // was too tight on slower hardware — ComfyUI's cold start loads
        // PyTorch, imports every custom node, initializes its SQLite DB,
        // and can hit the network for ComfyUI-Manager's cache updates, all
        // of which can comfortably exceed a minute on modest machines.
        bool connected = false;
        const int maxWaitSeconds = 300;
        for (int retry = 0; retry < maxWaitSeconds; retry++) {
            if (this->comfyManager->connect()) {
                connected = true;
                if (onStatus) onStatus("Connected to ComfyUI");
                if (retry > 0) {
                    std::cerr << "[VideoGenRoom] Connected to ComfyUI after " << (retry + 1) << " seconds" << std::endl;
                }
                break;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
            if (onStatus) onStatus("Waiting for ComfyUI server... (" + std::to_string(retry + 1) + "s)");
        }

        if (!connected) {
            if (onStatus) onStatus("ComfyUI server not responding after " + std::to_string(maxWaitSeconds) + "s");
            return false;
        }
    }

    return true;
}

void VideoGenRoom::startupThreadFunc() {
    if (!this->ensureComfyUIReady([this](const std::string& status) {
        this->progressStatus = status;
    })) {
        this->progressState = GenerationProgress::State::FAILED;
        this->startupInProgress.store(false);
        return;
    }

    // Build params fresh (UI state captured at this point)
    this->progressStatus = "Starting generation...";
    GenerationParams params = this->buildGenerationParams();

    // This is a from-scratch rebuild (see comment above on why it can't just reuse
    // startGeneration()'s already-validated params), so the video-in-an-image-box resolution
    // startGeneration() did for its own validation copy never touched THIS params - redo it here,
    // or an image-only preset silently uploads the raw source video (and blows ComfyUI's upload
    // cap) instead of the first frame startGeneration() confirmed would be used.
    const PresetInfo& presetInfo = ComfyUIManager::getPresetInfo(params.preset);
    if (presetInfo.requiresImage && !isimage(params.inputImagePath)) {
        params.inputImagePath = resolveImageInput(params.inputImagePath);
    }
    if (presetInfo.requiresLastFrameImage && !isimage(params.lastFrameImagePath)) {
        params.lastFrameImagePath = resolveImageInput(params.lastFrameImagePath);
    }
    if (presetInfo.requiresContentImage && !isimage(params.contentImagePath)) {
        params.contentImagePath = resolveImageInput(params.contentImagePath);
    }

    // Handle video preset input path
    if (presetInfo.requiresVideo) {
        params.inputVideoPath = params.inputImagePath;
    }

    // VIDEO_CONTINUATION: Set up state for frame concatenation after generation
    if (params.preset == PresetType::VIDEO_CONTINUATION && params.appendToSource) {
        continuationSourceVideo = params.sourceVideoPath;
        continuationAppendToSource = true;
        std::cerr << "[VideoGenRoom] VIDEO_CONTINUATION: Will append to source video: "
                  << continuationSourceVideo << std::endl;
    } else {
        continuationSourceVideo = "";
        continuationAppendToSource = false;
    }

    // LTX I2V/FLF2V "Extend from input": remember the input video and how many of its frames precede the
    // selected first frame, for gluing onto the generated output afterwards
    int keepFrames = this->extendableFrame();
    if (keepFrames > 0 && this->extendFromInput->value > 0.5f) {
        extendSourceVideo = this->inputImagePath;
        extendKeepFrames = keepFrames;
        extendRefFrame = selectedFramePath(this->inputImageTex, this->inputImagePath);
    } else {
        extendSourceVideo = "";
        extendKeepFrames = 0;
        extendRefFrame = "";
    }

    // Start the actual generation (this spawns ComfyUIManager's own thread)
    if (!this->comfyManager->startGeneration(params)) {
        this->progressStatus = "Failed to start generation";
        this->progressState = GenerationProgress::State::FAILED;
    }

    this->startupInProgress.store(false);
}

void VideoGenRoom::cancelGeneration() {
    this->comfyManager->cancelGeneration();
}

void VideoGenRoom::updateProgress() {
    bool nowGenerating = this->comfyManager->isGenerating();
    if (nowGenerating) {
        GenerationProgress progress = this->comfyManager->getProgress();
        this->progressPercent = progress.percentComplete;
        this->progressStatus = progress.status;
        this->progressState = progress.state;
    } else if (this->wasGenerating) {
        // isGenerating() just flipped false. generationThreadFunc() always sets a terminal
        // state (COMPLETE/FAILED/CANCELLED) via ComfyUIManager's own updateProgress() BEFORE
        // clearing its generating flag, but that final state was only ever picked up above
        // while isGenerating() was still true - if that last poll lands on the same frame (or
        // after) the flag clears, the copy above never runs again and progressStatus freezes
        // on whatever came before (e.g. "Downloading output..."), forever. Do one guaranteed
        // final sync here on the transition edge instead of relying on catching it mid-flight.
        GenerationProgress progress = this->comfyManager->getProgress();
        if (progress.state == GenerationProgress::State::COMPLETE) {
            // Clean finish - go back to idle rather than leaving "Complete" up indefinitely
            this->progressPercent = 0.0f;
            this->progressStatus = "Ready";
            this->progressState = GenerationProgress::State::IDLE;
        } else {
            // FAILED/CANCELLED - keep the message up so the user can see why
            this->progressPercent = progress.percentComplete;
            this->progressStatus = progress.status;
            this->progressState = progress.state;
        }
    }
    this->wasGenerating = nowGenerating;
}

void VideoGenRoom::startEnhance() {
    if (this->promptstr.empty()) return;
    if (this->comfyManager->isGenerating() || this->startupInProgress.load()) return;
    if (this->enhancePending || this->comfyManager->getEnhanceStatus().running) return;

    // the prompt as it was is kept in the prompt history, next to the enhanced one that comes out of this
    this->recordPromptHistory();

    // Lock out prompt editing immediately - same "click outside the box" exit this codepath
    // uses elsewhere, just triggered programmatically instead of by a click.
    if (mainprogram->renaming == EDIT_PROMPT) {
        mainprogram->renaming = EDIT_NONE;
        SDL_StopTextInput(mainprogram->mainwindow);
    }

    this->enhancePending = true;
    this->progressStatus = "Enhancing prompt...";

    if (this->enhanceStartupThread && this->enhanceStartupThread->joinable()) {
        this->enhanceStartupThread->join();
    }
    this->enhanceStartupThread = std::make_unique<std::thread>(
        &VideoGenRoom::enhanceStartupThreadFunc, this, this->promptstr);
}

void VideoGenRoom::enhanceStartupThreadFunc(std::string prompt) {
    if (!this->ensureComfyUIReady([this](const std::string& status) {
        this->progressStatus = status;
    })) {
        this->progressStatus = "Failed to reach ComfyUI for prompt enhancement";
        this->progressState = GenerationProgress::State::FAILED;
        this->enhancePending = false;
        return;
    }

    GenerationBackend backend = this->getSelectedBackend();
    if (!this->comfyManager->startEnhancePrompt(prompt, backend)) {
        this->progressStatus = "Failed to start prompt enhancement";
        this->progressState = GenerationProgress::State::FAILED;
        this->enhancePending = false;
    }
    // Leave enhancePending true otherwise - updateEnhanceStatus() clears it once the manager's
    // own EnhanceStatus reports done/failed.
}

static std::string prompt_history_path() {
    return mainprogram->programData + "/EWOCvj2/genroom_prompts.json";
}

void VideoGenRoom::loadPromptHistory() {
    if (this->promptHistoryLoaded) return;
    this->promptHistoryLoaded = true;
    try {
        std::ifstream in(prompt_history_path(), std::ios::binary);
        if (!in.is_open()) return;
        nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
        if (j.is_discarded() || !j.contains("presets") || !j["presets"].is_object()) return;
        auto readEntry = [](const nlohmann::json& je) {
            PromptHistoryEntry entry;
            entry.prompt = je.value("prompt", "");
            if (je.contains("desc") && je["desc"].is_array()) {
                for (size_t i = 0; i < 5 && i < je["desc"].size(); i++) {
                    if (je["desc"][i].is_string()) entry.msrDesc[i] = je["desc"][i].get<std::string>();
                }
            }
            return entry;
        };
        for (auto it = j["presets"].begin(); it != j["presets"].end(); ++it) {
            if (!it.value().is_array()) continue;
            std::vector<PromptHistoryEntry> entries;
            for (const auto& je : it.value()) entries.push_back(readEntry(je));
            this->promptHistory[std::stoi(it.key())] = entries;
        }
        if (j.contains("drafts") && j["drafts"].is_object()) {
            for (auto it = j["drafts"].begin(); it != j["drafts"].end(); ++it) {
                this->promptDraft[std::stoi(it.key())] = readEntry(it.value());
            }
        }
    }
    catch (...) {
        // an unreadable file just means no history
    }
}

void VideoGenRoom::savePromptHistory() {
    try {
        nlohmann::json j;
        auto writeEntry = [](const PromptHistoryEntry& entry) {
            nlohmann::json je;
            je["prompt"] = entry.prompt;
            je["desc"] = nlohmann::json::array();
            for (int i = 0; i < 5; i++) je["desc"].push_back(entry.msrDesc[i]);
            return je;
        };
        j["presets"] = nlohmann::json::object();
        for (const auto& kv : this->promptHistory) {
            nlohmann::json arr = nlohmann::json::array();
            for (const PromptHistoryEntry& entry : kv.second) arr.push_back(writeEntry(entry));
            j["presets"][std::to_string(kv.first)] = arr;
        }
        j["drafts"] = nlohmann::json::object();
        for (const auto& kv : this->promptDraft) {
            j["drafts"][std::to_string(kv.first)] = writeEntry(kv.second);
        }
        const std::string path = prompt_history_path();
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        // (written beside it and moved in place: a crash halfway must not cost the whole history)
        const std::string tmp = path + ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << j.dump(1, '\t', false, nlohmann::json::error_handler_t::replace);
        }
        std::filesystem::rename(tmp, path);
    }
    catch (...) {
        std::cerr << "[VideoGenRoom] could not save the prompt history" << std::endl;
    }
}

void VideoGenRoom::recordPromptHistory() {
    if (this->selectedPreset == PresetType::FRAME_INTERPOLATION) return;
    this->loadPromptHistory();

    PromptHistoryEntry entry;
    entry.prompt = this->promptstr;
    const bool msr = ComfyUIManager::getPresetInfo(this->selectedPreset).supportsMsrImages;
    if (msr) {
        for (int i = 0; i < 5; i++) entry.msrDesc[i] = this->msrDescStr[i];
    }
    bool empty = entry.prompt.empty();
    for (int i = 0; i < 5; i++) if (!entry.msrDesc[i].empty()) empty = false;
    if (empty) return;

    const int key = (int)this->selectedPreset;
    std::vector<PromptHistoryEntry>& hist = this->promptHistory[key];
    // the prompt is used up: no draft of it needed any more
    const bool hadDraft = (this->promptDraft.erase(key) > 0);
    // (a prompt that is in the batch already isn't new)
    for (size_t i = 0; i < hist.size(); i++) {
        bool same = (hist[i].prompt == entry.prompt);
        for (int d = 0; d < 5 && same; d++) same = (hist[i].msrDesc[d] == entry.msrDesc[d]);
        if (same) {
            this->promptHistoryPos[key] = (int)i;
            if (hadDraft) this->savePromptHistory();
            return;
        }
    }
    // new prompts go at the end of the batch, wherever in it the history was being browsed
    hist.push_back(entry);
    const size_t maxEntries = 1000;
    if (hist.size() > maxEntries) hist.erase(hist.begin(), hist.begin() + (hist.size() - maxEntries));
    this->promptHistoryPos[key] = (int)hist.size() - 1;
    this->savePromptHistory();
}

void VideoGenRoom::showPromptHistory(int pos) {
    const int key = (int)this->selectedPreset;
    const std::vector<PromptHistoryEntry>& hist = this->promptHistory[key];
    // pos: an entry's index, or -1 for the head (the draft)
    if (pos >= (int)hist.size() || (pos < 0 && !this->promptDraft.count(key))) return;

    // a prompt being edited makes way for the one from the history
    if (mainprogram->renaming == EDIT_PROMPT || mainprogram->renaming == EDIT_MSRDESC) {
        mainprogram->renaming = EDIT_NONE;
        end_input();
        this->msrEditIdx = -1;
    }
    const bool msr = ComfyUIManager::getPresetInfo(this->selectedPreset).supportsMsrImages;

    // what is on screen now is the current edit session, unless it is just an entry from the batch: keep it
    {
        PromptHistoryEntry live;
        live.prompt = this->promptstr;
        if (msr) for (int i = 0; i < 5; i++) live.msrDesc[i] = this->msrDescStr[i];
        auto posit = this->promptHistoryPos.find(key);
        const int curpos = (posit == this->promptHistoryPos.end() || posit->second >= (int)hist.size()) ? -1 : posit->second;
        bool isentry = false;
        if (curpos >= 0) {
            isentry = (hist[curpos].prompt == live.prompt);
            for (int i = 0; i < 5 && isentry; i++) isentry = (hist[curpos].msrDesc[i] == live.msrDesc[i]);
        }
        if (!isentry) {
            bool empty = live.prompt.empty();
            for (int i = 0; i < 5; i++) if (!live.msrDesc[i].empty()) empty = false;
            if (empty) this->promptDraft.erase(key);
            else this->promptDraft[key] = live;
            this->savePromptHistory();
        }
    }

    this->promptHistoryPos[key] = pos;
    const PromptHistoryEntry& entry = (pos >= 0) ? hist[pos] : this->promptDraft[key];
    this->promptstr = entry.prompt;
    this->oldpromptstr = this->promptstr;
    this->promptRewrapMask = 1;
    if (msr) {
        for (int i = 0; i < 5; i++) this->msrDescStr[i] = entry.msrDesc[i];
        this->promptRewrapMask |= 0x3E;
    }
}

void VideoGenRoom::updateEnhanceStatus() {
    if (!this->enhancePending) return;

    ComfyUIManager::EnhanceStatus status = this->comfyManager->getEnhanceStatus();
    if (status.done) {
        // Replace the prompt and drop straight into edit mode with the new text, matching the
        // stated workflow (enhance, then tweak it by hand before generating) - the existing
        // do_text_input_multiple_lines() call above re-wraps promptlines on the next frame,
        // same as clicking into the box would.
        this->promptstr = status.enhancedPrompt;
        this->oldpromptstr = this->promptstr;
        // (the enhanced prompt gets its own entry in the prompt history)
        this->recordPromptHistory();
        mainprogram->inputtext = this->promptstr;
        mainprogram->renaming = EDIT_PROMPT;
        mainprogram->cursorpos0 = mainprogram->inputtext.length();
        SDL_StartTextInput(mainprogram->mainwindow);
        this->progressStatus = "Prompt enhanced";
        this->progressState = GenerationProgress::State::IDLE;
        this->enhancePending = false;
    } else if (status.failed) {
        this->progressStatus = "Enhance failed: " + status.error;
        this->progressState = GenerationProgress::State::FAILED;
        this->enhancePending = false;
    } else if (status.running) {
        this->progressStatus = status.statusText;
    }
    // else: the manager-side job hasn't started yet (enhanceStartupThreadFunc is still inside
    // ensureComfyUIReady()) - leave progressStatus alone so its own status callback, writing
    // "Starting ComfyUI server..."/"Waiting for ComfyUI server... (Ns)" directly from that
    // background thread, doesn't get clobbered back to an empty statusText every frame.
}

// Pending output path from callback (for main thread to process)
static std::string pendingOutputPath = "";
static bool hasPendingOutput = false;

void VideoGenRoom::loadOutputToHistory(const std::string& path) {
    std::cerr << "[VideoGenRoom] loadOutputToHistory queued: " << path << std::endl;

    // Just store the path - will be processed in main thread's handle()
    // This is called from the ComfyUI callback thread, so we can't do OpenGL here
    pendingOutputPath = path;
    hasPendingOutput = true;
}

// Called from handle() in main thread to process pending output
static void processPendingOutput(VideoGenRoom* room) {
    if (!hasPendingOutput) return;
    hasPendingOutput = false;

    std::string path = pendingOutputPath;
    std::cerr << "[VideoGenRoom] Processing pending output: " << path << std::endl;

    // Check if path exists
    if (!std::filesystem::exists(path)) {
        std::cerr << "[VideoGenRoom] ERROR: Output path does not exist: " << path << std::endl;
        return;
    }

    // Check if this is a frame directory or a video file
    bool isFrameDirectory = std::filesystem::is_directory(path);

    if (isFrameDirectory) {
        // Count frames
        int frameCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(path)) {
            if (entry.is_regular_file()) frameCount++;
        }
        std::cerr << "[VideoGenRoom] Frame directory found with " << frameCount << " frames" << std::endl;
    } else {
        std::cerr << "[VideoGenRoom] File exists, size: "
                  << std::filesystem::file_size(path) << " bytes" << std::endl;
    }

    // LTX I2V/FLF2V "Extend from input": input video's frames before the selected frame + generated clip.
    // The selected frame itself is left out - it is the generation's own first frame.
    if (extendKeepFrames > 0 && !extendSourceVideo.empty()) {
        std::string genFrames = path;
        if (!isFrameDirectory) {
            // generated output is a video file - turn it into frames first
            genFrames = path + "_genframes";
            std::filesystem::create_directories(genFrames);
            if (extractVideoFrames(path, genFrames, 1) <= 0) genFrames = "";
        }
        std::string extendedDir = (isFrameDirectory ? path : path + "_ext") + "_extended";
        std::filesystem::create_directories(extendedDir);
        int keptCount = genFrames.empty() ? -1 : extractVideoFrames(extendSourceVideo, extendedDir, 1, extendKeepFrames);
        if (keptCount > 0) {
            // the generation may differ slightly in size (LTX snaps to multiples of 32): scale it to the input's size
            int inW = 0, inH = 0;
            char firstName[256];
            snprintf(firstName, sizeof(firstName), "%s/frame_%05d.png", extendedDir.c_str(), 1);
            ImageLoader::loadImageRGBA(firstName, &inW, &inH);
            if (inW > 0 && inH > 0) {
                // LTX shifts exposure/colour a little: match the generated clip to the input. The generation's
                // first frame depicts the same content as the selected input frame, so compare those two.
                float gain[3], offset[3];
                bool matched = false;
                if (!extendRefFrame.empty()) {
                    std::vector<std::string> genList;
                    for (const auto& e : std::filesystem::directory_iterator(genFrames)) {
                        if (e.is_regular_file()) genList.push_back(e.path().string());
                    }
                    std::sort(genList.begin(), genList.end());
                    if (!genList.empty()) matched = computeColorMatch(extendRefFrame, genList.front(), gain, offset);
                }
                renumberFramesScaled(genFrames, extendedDir, keptCount + 1, inW, inH,
                                     matched ? gain : nullptr, matched ? offset : nullptr);
            } else {
                renumberFrames(genFrames, extendedDir, keptCount + 1);
            }
            path = extendedDir;
            isFrameDirectory = true;
            std::cerr << "[VideoGenRoom] Extend from input: " << keptCount << " input frames + generated clip" << std::endl;
        } else {
            std::cerr << "[VideoGenRoom] Extend from input failed, using generated clip only" << std::endl;
        }
        extendSourceVideo = "";
        extendKeepFrames = 0;
        extendRefFrame = "";
    }

    // VIDEO_CONTINUATION: Combine source + generated frames
    // Optimized path: if source is already HAP, use packet passthrough (no re-encoding of source)
    if (isFrameDirectory && continuationAppendToSource && !continuationSourceVideo.empty()) {
        std::cerr << "[VideoGenRoom] VIDEO_CONTINUATION: Combining source + generated frames" << std::endl;
        std::cerr << "[VideoGenRoom] Source video: " << continuationSourceVideo << std::endl;

        bool sourceIsHAP = isHAPVideo(continuationSourceVideo);
        float fps = 24.0f;

        if (sourceIsHAP && room->hapOutput && room->hapOutput->value > 0.5f) {
            // OPTIMIZED PATH: Source is HAP, output is HAP - use packet passthrough!
            std::cerr << "[VideoGenRoom] Source is HAP - using optimized passthrough (no re-encode)" << std::endl;

            std::string hapPath = path + "_continued.mov";
            if (hapContinuationPassthrough(continuationSourceVideo, path, hapPath, fps)) {
                path = hapPath;
                std::cerr << "[VideoGenRoom] HAP passthrough complete" << std::endl;

                // Clear continuation state and skip normal HAP encoding
                continuationSourceVideo = "";
                continuationAppendToSource = false;

                // Skip to history item creation (HAP encoding already done)
                goto skip_encoding;
            } else {
                std::cerr << "[VideoGenRoom] HAP passthrough failed, falling back to full re-encode" << std::endl;
            }
        }

        // STANDARD PATH: Extract source frames and combine (source is not HAP or passthrough failed)
        std::string combinedDir = path + "_combined";
        std::filesystem::create_directories(combinedDir);

        int sourceFrameCount = extractVideoFrames(continuationSourceVideo, combinedDir, 1);
        if (sourceFrameCount > 0) {
            std::cerr << "[VideoGenRoom] Appending generated frames after " << sourceFrameCount << " source frames" << std::endl;
            renumberFrames(path, combinedDir, sourceFrameCount + 1);
            path = combinedDir;
            std::cerr << "[VideoGenRoom] Combined frames directory: " << path << std::endl;
        } else {
            std::cerr << "[VideoGenRoom] Failed to extract source frames, using generated only" << std::endl;
        }

        // Clear continuation state
        continuationSourceVideo = "";
        continuationAppendToSource = false;
    }

    // HAP encode if enabled
    if (room->hapOutput && room->hapOutput->value > 0.5f) {
        if (isFrameDirectory) {
            // Encode frames directly to HAP (lossless path)
            std::string hapPath = path + ".mov";
            std::cerr << "[VideoGenRoom] HAP encoding frames from: " << path << std::endl;
            std::cerr << "[VideoGenRoom] HAP output: " << hapPath << std::endl;

            float fps = 24.0f;
            if (hapEncodeFrames(path, hapPath, fps, nullptr)) {
                // Success - use HAP version, update path
                path = hapPath;
                std::cerr << "[VideoGenRoom] HAP encoding complete" << std::endl;
            } else {
                std::cerr << "[VideoGenRoom] HAP encoding failed" << std::endl;
                // Fall back to using a frame as preview
            }
        } else {
            // Re-encode existing video to HAP
            std::string ext = path.substr(path.find_last_of(".") + 1);
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

            // Only encode video files (not already HAP)
            if (ext == "mp4" || ext == "webm" || ext == "avi" || ext == "mkv") {
                std::string hapPath = path.substr(0, path.find_last_of(".")) + "_hap.mov";
                std::cerr << "[VideoGenRoom] HAP re-encoding video to: " << hapPath << std::endl;

                if (hapEncodeVideo(path, hapPath, nullptr)) {
                    // Success - use HAP version
                    path = hapPath;
                    std::cerr << "[VideoGenRoom] HAP encoding complete" << std::endl;
                } else {
                    std::cerr << "[VideoGenRoom] HAP encoding failed, using original" << std::endl;
                }
            }
        }
    } else if (isFrameDirectory) {
        // HAP disabled - encode frames to H.264
        std::string mp4Path = path + ".mp4";
        std::cerr << "[VideoGenRoom] HAP disabled, encoding frames to H.264: " << mp4Path << std::endl;

        float fps = room->fps ? room->fps->value : 24.0f;
        if (h264EncodeFrames(path, mp4Path, fps, nullptr)) {
            path = mp4Path;
            std::cerr << "[VideoGenRoom] H.264 encoding complete" << std::endl;
        } else {
            std::cerr << "[VideoGenRoom] H.264 encoding failed" << std::endl;
        }
    }

skip_encoding:
    VideoGenHistoryItem* item = new VideoGenHistoryItem();
    item->path = path;
    item->isImg = isimage(path);
    item->name = basename(path);
    item->preset = room->selectedPreset;
    item->prompt = mainvideogenroom->promptstr;
    item->promptlines = mainvideogenroom->promptlines;
    item->negprompt = mainvideogenroom->negpromptstr;
    item->negpromptlines = mainvideogenroom->negpromptlines;
    item->tex = -1;

    item->number = ++room->historyCount;
    room->historyItems.insert(room->historyItems.begin(), item);

    // Set as preview path
    room->currentPreviewItem = item;

    // Check if video file
    room->previewIsVideo = !isimage(path);

    if (room->previewIsVideo) {
        std::cerr << "[VideoGenRoom] Opening video with Layer system..." << std::endl;

        // Create new Layer for history video playback
        item->layer = new Layer(true);
        item->layer->dummy = true;
        item->layer->transfered = true;
        item->layer->open_video(0, path, true);

        // Wait for video to open
        std::unique_lock<std::mutex> olock2(item->layer->endopenlock);
        item->layer->endopenvar.wait(olock2, [&] { return item->layer->opened; });
        item->layer->opened = false;
        olock2.unlock();

        item->layer->frame = 0.0f;
        item->layer->prevframe = -1;

        // Start decode for first frame
        item->layer->ready = true;
        while (item->layer->ready) {
            item->layer->startdecode.notify_all();
        }

        // Wait for decode
        std::unique_lock<std::mutex> lock3(item->layer->enddecodelock);
        item->layer->enddecodevar.wait(lock3, [&] { return item->layer->processed; });
        item->layer->processed = false;
        lock3.unlock();

        // Check decode result is valid
        if (!item->layer->decresult || (!item->layer->decresult->data && !item->layer->decresult->yuv)) {
            std::cerr << "[VideoGenRoom] ERROR: Decode result is null" << std::endl;
            delete item;
            return;
        }

        int w = item->layer->decresult->width;
        int h = item->layer->decresult->height;
        std::cerr << "[VideoGenRoom] Video decoded: " << w << "x" << h << std::endl;

        // Initialize layer texture
        item->layer->initialize(w, h);

        // Create preview texture from first frame
        if (item->tex == (GLuint)-1) {
            glGenTextures(1, &item->tex);
        }
        if (item->tex == 0 || item->tex == (GLuint)-1) {
            std::cerr << "[VideoGenRoom] ERROR: Failed to generate texture" << std::endl;
            delete item;
            return;
        }
        glBindTexture(GL_TEXTURE_2D, item->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        // HAP format uses compressed textures (DXT1/DXT5)
        int vidformat = item->layer->vidformat;
        int compression = item->layer->decresult->compression;
        if (item->layer->decresult->yuv) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            yuv_to_texture(item->layer, item->tex);
        } else if (vidformat == AV_CODEC_ID_HAP) {
            // HAP compressed texture upload
            if (compression == 187 || compression == 171) {
                // DXT1 (HAP basic)
                glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
                                       w, h, 0, item->layer->decresult->size,
                                       item->layer->decresult->data);
            } else if (compression == 190 || compression == 174) {
                // DXT5 (HAP Alpha / HAP Q)
                glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                                       w, h, 0, item->layer->decresult->size,
                                       item->layer->decresult->data);
            } else {
                std::cerr << "[VideoGenRoom] Unknown HAP compression: " << compression << std::endl;
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_BGRA_COMPAT, GL_UNSIGNED_BYTE,
                             item->layer->decresult->data);
            }
        } else {
            // Standard uncompressed texture
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         item->layer->decresult->data);
        }
        mainprogram->texsizemap[item->tex] = {w, h};
    } else {
        // Try to load as image with FFmpeg
        std::cerr << "[VideoGenRoom] Loading as image..." << std::endl;

        int w, h;
        auto imgData = ImageLoader::loadImageRGBA(path, &w, &h);

        if (!imgData.empty()) {
            item->layer = new Layer(true);
            item->layer->dummy = true;
            item->layer->decresult->width = w;
            item->layer->decresult->height = h;

            if (item->tex == (GLuint)-1) {
                glGenTextures(1, &item->tex);
            }
            glBindTexture(GL_TEXTURE_2D, item->tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, imgData.data());
            mainprogram->texsizemap[item->tex] = {w, h};

            std::cerr << "[VideoGenRoom] Image loaded: " << w << "x" << h << std::endl;
        } else {
            std::cerr << "[VideoGenRoom] Could not load file" << std::endl;
        }
    }

    std::cerr << "[VideoGenRoom] Added to history, total items: "
              << room->historyItems.size() << std::endl;
}

float VideoGenRoom::getDetectedBpm() {
    BeatInfo bi = mainprogram->get_beat_info();
    if (bi.valid) {
        return (float)bi.bpm;
    }
    return 120.0f;  // fallback
}

void VideoGenRoom::handleMsrPromptBoxes(bool enhanceBusy) {
    // Six stacked text boxes, index 0 = the scene PROMPT box (promptstr, EDIT_PROMPT) and
    // 1..5 = the REF 1-4 / BACKGROUND description boxes (msrDescStr[i-1], EDIT_MSRDESC) - laid out
    // by handle() right before this is called.
    Boxx* boxes[6] = {this->promptBox, this->msrDescBox[0], this->msrDescBox[1], this->msrDescBox[2],
                      this->msrDescBox[3], this->msrDescBox[4]};

    int hover = -1;
    if (!enhanceBusy) {
        for (int k = 0; k < 6; k++) {
            if (boxes[k]->in()) { hover = k; break; }
        }
    }
    int editing = -1;
    if (mainprogram->renaming == EDIT_PROMPT) editing = 0;
    else if (mainprogram->renaming == EDIT_MSRDESC) editing = 1 + this->msrEditIdx;

    if (mainprogram->leftmouse) {
        if (editing >= 0 && hover != editing) {
            // clicked outside the box being edited (or on another one): leave it
            mainprogram->renaming = EDIT_NONE;
            end_input();
            mainprogram->rightmouse = false;
            mainprogram->menuactivation = false;
            this->msrEditIdx = -1;
            editing = -1;
        }
        if (editing < 0 && hover >= 0 && mainprogram->renaming == EDIT_NONE) {
            if (hover == 0) {
                mainprogram->renaming = EDIT_PROMPT;
                this->oldpromptstr = this->promptstr;
                mainprogram->inputtext = this->promptstr;
            } else {
                mainprogram->renaming = EDIT_MSRDESC;
                this->msrEditIdx = hover - 1;
                mainprogram->inputtext = this->msrDescStr[hover - 1];
            }
            mainprogram->cursorpos0 = mainprogram->inputtext.length();
            mainprogram->textclickplace = true;
            SDL_StartTextInput(mainprogram->mainwindow);
            mainprogram->leftmouse = false;
            mainprogram->recundo = false;
            editing = hover;
        }
    }

    for (int k = 0; k < 6; k++) {
        Boxx* b = boxes[k];
        // the scene prompt uses the normal prompt font; descriptions are short, so smaller
        const bool scene = (k == 0);
        const float sx = scene ? 0.00072f : 0.00050f;
        const float sy = scene ? 0.00120f : 0.00085f;
        const float lineH = scene ? 0.05f : 0.038f;
        const int maxLines = scene ? 6 : 2;
        const float tx = b->vtxcoords->x1 + 0.012f;
        const float ty = b->vtxcoords->y1 + b->vtxcoords->h - (scene ? 0.085f : 0.07f);

        std::vector<std::string>& lines = scene ? this->promptlines : this->msrDescLines[k - 1];
        std::string& str = scene ? this->promptstr : this->msrDescStr[k - 1];

        int &scroll = scene ? this->promptScroll : this->msrDescScroll[k - 1];

        if (k == editing && mainprogram->renaming != EDIT_NONE) {
            lines = do_text_input_multiple_lines(tx, ty, sx, sy, mainprogram->mx, mainprogram->my,
                                                  mainprogram->xvtxtoscr(b->vtxcoords->w - 0.03f),
                                                  lineH, maxLines, 0, nullptr, &scroll);
            str = "";
            for (const auto& line : lines) {
                if (!str.empty()) str += " ";
                str += line;
            }
        } else {
            if (this->promptRewrapMask & (1 << k)) {
                // a prompt from the history
                this->promptRewrapMask &= ~(1 << k);
                lines = wrap_text_lines(str, tx, ty, sx, sy, 0, mainprogram->xvtxtoscr(b->vtxcoords->w - 0.03f));
                scroll = 0;
            }
            render_scrolled_lines(lines, b, scroll, maxLines, tx, ty, sx, sy, lineH);
        }
    }
}

std::vector<PresetInfo> VideoGenRoom::getFilteredPresets() {
    std::vector<PresetInfo> result;

    // Check current backend using the mapping
    GenerationBackend backend = getSelectedBackend();
    bool isFluxBackend = (backend == GenerationBackend::FLUX_KLEIN);
    bool isLtxBackend = (backend == GenerationBackend::LTX_BF16 ||
                          backend == GenerationBackend::LTX_NVFP4 ||
                          backend == GenerationBackend::LTX_GGUF);

    // Get all presets and filter by backend support
    for (int i = 0; i < (int)PresetType::PRESET_COUNT; i++) {
        PresetInfo preset = ComfyUIManager::getPresetInfo((PresetType)i);

        bool supported = false;
        if (isFluxBackend) {
            // Flux only supports image presets
            supported = preset.supportedByFlux;
        } else if (isLtxBackend) {
            // LTX-2.5 only supports its own video presets
            supported = preset.supportedByLtx;
        }

        // CONTENT_SCENE ("Content+Scene") hidden from the preset picker - its generation
        // code, workflow, and UI (Content/Scene boxes, ReferenceLatentPlus wiring) all stay
        // fully intact, so re-showing it later is just deleting this one condition.
        if (preset.type == PresetType::CONTENT_SCENE) {
            continue;
        }

        // LTX_CHARACTER_RETENTION ("Character Retention") hidden from the preset picker the same
        // way - workflows, registry entry and UI code stay intact; delete this condition (and
        // un-comment its LoRA in ComfyUIInstaller::getLtxLoraPresetsComponent) to bring it back.
        if (preset.type == PresetType::LTX_CHARACTER_RETENTION) {
            continue;
        }

        if (supported) {
            result.push_back(preset);
        }
    }

    // "Multiple subject reference" has the highest PresetType value (the registry is positional,
    // so it couldn't be inserted numerically) - list it right before Cutout Guides instead
    // (where it sat after Character Retention, which is currently hidden).
    auto msrIt = std::find_if(result.begin(), result.end(), [](const PresetInfo& p) {
        return p.type == PresetType::LTX_MULTIPLE_SUBJECT_REFERENCE;
    });
    auto cutoutIt = std::find_if(result.begin(), result.end(), [](const PresetInfo& p) {
        return p.type == PresetType::LTX_CUTOUT_GUIDES;
    });
    if (msrIt != result.end() && cutoutIt != result.end()) {
        PresetInfo msr = *msrIt;
        result.erase(msrIt);
        cutoutIt = std::find_if(result.begin(), result.end(), [](const PresetInfo& p) {
            return p.type == PresetType::LTX_CUTOUT_GUIDES;
        });
        result.insert(cutoutIt, msr);
    }

    return result;
}

void VideoGenRoom::selectPreset(int presetIndex) {
    this->selectedPresetIndex = presetIndex;
    this->selectedPreset = (PresetType)presetIndex;
    this->applyPresetDefaults();

    // Force a fresh LoRA folder scan on (re-)entering an LTX preset - the "only once" caching
    // in rebuildLoraOptions() is meant to avoid re-scanning every single frame, not to miss a
    // file the user added to models/loras/ after the first scan already ran this session.
    if (this->selectedPreset == PresetType::LTX_TEXT_TO_VIDEO ||
        this->selectedPreset == PresetType::LTX_IMAGE_TO_VIDEO ||
        this->selectedPreset == PresetType::LTX_FLF2V) {
        this->loraOptionsLoaded = false;
    }

    this->syncEditImageDimensionsFromInput();
}

void VideoGenRoom::syncEditImageDimensionsFromInput() {
    // EDIT_IMAGE (FLUX): the input image IS the edit target, so output size should match it.
    // LTX_FIRST_FRAME_EDIT / LTX_CUTOUT_GUIDES: the input is a frame-aligned reference/control
    // video, so output size should match its resolution the same way.
    if (this->selectedPreset != PresetType::EDIT_IMAGE &&
        this->selectedPreset != PresetType::LTX_FIRST_FRAME_EDIT &&
        this->selectedPreset != PresetType::LTX_CUTOUT_GUIDES) return;
    if (this->inputImagePath.empty()) return;

    int w = 0, h = 0;
    if (isimage(this->inputImagePath)) {
        ImageLoader::getImageDimensions(this->inputImagePath, &w, &h);
    } else if (isvideo(this->inputImagePath)) {
        VideoUpscaler upscaler;
        auto info = upscaler.getVideoInfo(this->inputImagePath);
        w = info.width;
        h = info.height;
    }
    if (w > 0 && h > 0) {
        // Too big for the backend: scale down to fit its maxima, keeping the input's aspect ratio
        // (Flux: 2176x1448 landscape / 1448x2176 portrait, LTX: 3840 on either side - the same
        // maxima as the Width/Height slider ranges set in handle()).
        int maxw = 3840, maxh = 3840;
        if (getSelectedBackend() == GenerationBackend::FLUX_KLEIN) {
            maxw = (h > w) ? 1448 : 2176;
            maxh = (h > w) ? 2176 : 1448;
        }
        if (w > maxw || h > maxh) {
            double scale = std::min((double)maxw / w, (double)maxh / h);
            w = std::max(1, (int)std::floor(w * scale));
            h = std::max(1, (int)std::floor(h * scale));
        }
        this->width->value = (float)w;
        this->height->value = (float)h;
    }
}

void VideoGenRoom::applyPresetDefaults() {
    // Frames, width, height persist across preset changes
    // Only apply defaults that are truly preset-specific

    // First Frame All Frames' Content box Strength (contentStrengthParam is shared with
    // Content+Scene's "Scene" strength, so this can't just be the Param's own global default -
    // 0.85 only makes sense for this preset's propagation strength).
    if (this->selectedPreset == PresetType::LTX_FIRST_FRAME_EDIT) {
        this->contentStrengthParam->value = 0.85f;
    }
}

GenerationParams VideoGenRoom::buildGenerationParams() {
    GenerationParams params;

    params.preset = this->selectedPreset;
    params.backend = getSelectedBackend();

    params.prompt = this->promptstr;
    params.negativePrompt = this->negpromptstr;
    for (int i = 0; i < 5; i++) params.msrDescriptions[i] = this->msrDescStr[i];
    params.seed = (int)this->seed->value;
    params.cfgScale = this->cfgScale->value;

    bool isLtxBackend = (params.backend == GenerationBackend::LTX_BF16 ||
                          params.backend == GenerationBackend::LTX_NVFP4 ||
                          params.backend == GenerationBackend::LTX_GGUF);

    params.steps = (int)this->steps->value;
    // Flux 2 Klein generates single images
    if (params.backend == GenerationBackend::FLUX_KLEIN) {
        params.frames = 1;
    } else if (isLtxBackend) {
        // LTX-2.5 requires frame count to be 1 + a multiple of 8
        int requested = (int)this->frames->value;
        params.frames = 1 + std::max(0, (requested - 1) / 8) * 8;
    } else {
        params.frames = (int)this->frames->value;
    }
    params.width = (int)this->width->value;
    params.height = (int)this->height->value;
    params.fps = this->fps->value;

    // "Extend from input": generate at the input video's resolution (on LTX's multiple-of-32 grid, within its maxima)
    if (isLtxBackend && this->extendFromInput->value > 0.5f && this->extendableFrame() > 0) {
        VideoUpscaler upscaler;
        auto info = upscaler.getVideoInfo(this->inputImagePath);
        if (info.width > 0 && info.height > 0) {
            int w = info.width, h = info.height;
            if (w > 3840 || h > 3840) {
                double scale = std::min(3840.0 / w, 3840.0 / h);
                w = (int)std::floor(w * scale);
                h = (int)std::floor(h * scale);
            }
            params.width = std::max(32, (w + 16) / 32 * 32);
            params.height = std::max(32, (h + 16) / 32 * 32);
        }
    }

    // boxes that expect an image turn a video into its selected frame; video presets get the video itself
    const PresetInfo& inputInfo = ComfyUIManager::getPresetInfo(params.preset);
    params.inputImagePath = (inputInfo.requiresImage && !inputInfo.requiresVideo)
                                ? selectedFramePath(this->inputImageTex, this->inputImagePath)
                                : this->inputImagePath;
    params.controlNetImagePath = this->controlNetImagePath;
    params.styleImagePath = this->styleImagePath;
    params.lastFrameImagePath = selectedFramePath(this->lastFrameImageTex, this->lastFrameImagePath);

    // Single shared Content box + main input box's own Strength slider - see
    // PresetInfo::requiresContentImage/requiresInputStrengthSlider.
    params.contentImagePath = selectedFramePath(this->contentImageTex, this->contentImagePath);
    params.contentStrength = this->contentStrengthParam->value;
    params.inputStrength = this->inputStrengthParam->value;

    // IC-LoRA control images (LTX-2.5 I2V/FLF2V only, legacy per-slot system - see
    // kEnableLegacyLoraSlotsUI in videogenroom.cpp; nothing currently consumes these fields since
    // the runtime-splicing applyLtxLora() that used to read them was removed)
    params.loraControlImagePath1 = this->loraControl1ImagePath;
    params.loraControlImagePath2 = this->loraControl2ImagePath;
    params.loraControlImagePath3 = this->loraControl3ImagePath;
    params.loraControlImagePath4 = this->loraControl4ImagePath;
    params.icLoraGuideStrength1 = this->loraControlStrength1->value;
    params.icLoraGuideStrength2 = this->loraControlStrength2->value;
    params.icLoraGuideStrength3 = this->loraControlStrength3->value;
    params.icLoraGuideStrength4 = this->loraControlStrength4->value;
    // Conditioning mode isn't sent here - it used to be looked up automatically from the LoRA's
    // own filename by applyLtxLora() (now removed; see ComfyUIInstaller::findLoraModeOverride(),
    // still kept for the hidden legacy per-slot UI).
    // Currently unused by anything - kept flowing through for whichever future LoRA needs a
    // second reference image alongside the control image.
    params.loraContentImagePath1 = this->loraContent1ImagePath;
    params.loraContentImagePath2 = this->loraContent2ImagePath;
    params.loraContentImagePath3 = this->loraContent3ImagePath;
    params.loraContentImagePath4 = this->loraContent4ImagePath;
    params.loraContentStrength1 = this->loraContentStrength1->value;
    params.loraContentStrength2 = this->loraContentStrength2->value;
    params.loraContentStrength3 = this->loraContentStrength3->value;
    params.loraContentStrength4 = this->loraContentStrength4->value;

    // Camera Warp (LORA_WIRING_CROSSVIEW) per-slot camera state, legacy per-slot system (see
    // kEnableLegacyLoraSlotsUI) - nothing currently consumes these fields; Camera Warp's baked
    // workflow (workflows/ltx_*/camera_warp.json, not yet registered as a preset) uses its own
    // static identity-pose placeholders instead.
    params.loraCameraAzimuth1 = this->loraCameraAzimuth1;
    params.loraCameraAzimuth2 = this->loraCameraAzimuth2;
    params.loraCameraAzimuth3 = this->loraCameraAzimuth3;
    params.loraCameraAzimuth4 = this->loraCameraAzimuth4;
    params.loraCameraElevation1 = this->loraCameraElevation1;
    params.loraCameraElevation2 = this->loraCameraElevation2;
    params.loraCameraElevation3 = this->loraCameraElevation3;
    params.loraCameraElevation4 = this->loraCameraElevation4;
    params.loraCameraDistance1 = this->loraCameraDistance1;
    params.loraCameraDistance2 = this->loraCameraDistance2;
    params.loraCameraDistance3 = this->loraCameraDistance3;
    params.loraCameraDistance4 = this->loraCameraDistance4;
    params.loraCameraHfov1 = this->loraCameraHfov1;
    params.loraCameraHfov2 = this->loraCameraHfov2;
    params.loraCameraHfov3 = this->loraCameraHfov3;
    params.loraCameraHfov4 = this->loraCameraHfov4;
    params.loraCameraPivotX1 = this->loraCameraPivotX1;
    params.loraCameraPivotX2 = this->loraCameraPivotX2;
    params.loraCameraPivotX3 = this->loraCameraPivotX3;
    params.loraCameraPivotX4 = this->loraCameraPivotX4;
    params.loraCameraPivotY1 = this->loraCameraPivotY1;
    params.loraCameraPivotY2 = this->loraCameraPivotY2;
    params.loraCameraPivotY3 = this->loraCameraPivotY3;
    params.loraCameraPivotY4 = this->loraCameraPivotY4;
    params.loraCameraPivotZ1 = this->loraCameraPivotZ1;
    params.loraCameraPivotZ2 = this->loraCameraPivotZ2;
    params.loraCameraPivotZ3 = this->loraCameraPivotZ3;
    params.loraCameraPivotZ4 = this->loraCameraPivotZ4;
    params.loraCameraKeyframes1 = this->loraCameraKeyframes1;
    params.loraCameraKeyframes2 = this->loraCameraKeyframes2;
    params.loraCameraKeyframes3 = this->loraCameraKeyframes3;
    params.loraCameraKeyframes4 = this->loraCameraKeyframes4;

    // LoRA (LTX-2.5, any preset - up to 4 slots)
    {
        auto resolveLoraPath = [this](Param* loraParam) -> std::string {
            int idx = (int)loraParam->value;
            return (idx >= 0 && idx < (int)this->loraOptionMapping.size())
                       ? this->loraOptionMapping[idx] : "";
        };
        params.loraPath1 = resolveLoraPath(this->loraParam1);
        params.loraPath2 = resolveLoraPath(this->loraParam2);
        params.loraPath3 = resolveLoraPath(this->loraParam3);
        params.loraPath4 = resolveLoraPath(this->loraParam4);
    }
    params.loraStrength1 = this->loraStrength1->value;
    params.loraStrength2 = this->loraStrength2->value;
    params.loraStrength3 = this->loraStrength3->value;
    params.loraStrength4 = this->loraStrength4->value;

    // FLUX.2 Klein style references
    params.styleImage1Path = selectedFramePath(this->style1ImageTex, this->style1ImagePath);
    params.styleImage2Path = selectedFramePath(this->style2ImageTex, this->style2ImagePath);
    params.styleImage3Path = selectedFramePath(this->style3ImageTex, this->style3ImagePath);
    params.styleImage4Path = selectedFramePath(this->style4ImageTex, this->style4ImagePath);
    params.styleImage5Path = selectedFramePath(this->style5ImageTex, this->style5ImagePath);
    params.styleImage6Path = selectedFramePath(this->style6ImageTex, this->style6ImagePath);
    params.styleImage7Path = selectedFramePath(this->style7ImageTex, this->style7ImagePath);
    params.styleImage8Path = selectedFramePath(this->style8ImageTex, this->style8ImagePath);
    params.styleImage9Path = selectedFramePath(this->style9ImageTex, this->style9ImagePath);
    params.styleImage10Path = selectedFramePath(this->style10ImageTex, this->style10ImagePath);
    params.styleImage1Strength = this->style1Strength->value;
    params.styleImage2Strength = this->style2Strength->value;
    params.styleImage3Strength = this->style3Strength->value;
    params.styleImage4Strength = this->style4Strength->value;
    params.styleImage5Strength = this->style5Strength->value;
    params.styleImage6Strength = this->style6Strength->value;
    params.styleImage7Strength = this->style7Strength->value;
    params.styleImage8Strength = this->style8Strength->value;
    params.styleImage9Strength = this->style9Strength->value;
    params.styleImage10Strength = this->style10Strength->value;

    // Denoise strength from GUI (for image-to-motion and video continuation)
    params.denoiseStrength = this->denoiseStrength->value;

    // FLF2V guide anchor strengths from GUI (independent per end)
    params.flf2vFirstFrameStrength = this->flf2vFirstFrameStrength->value;
    params.flf2vLastFrameStrength = this->flf2vLastFrameStrength->value;

    // Licon MSR LoRA strength from GUI
    params.msrLoraStrength = this->msrLoraStrength->value;

    // Flux denoise strength from GUI (for Flux image-to-image)
    params.fluxDenoiseStrength = this->fluxDenoiseStrength->value;

    // Remix strength from GUI (for remix workflow)
    params.remixStrength = this->remixStrength->value;

    // Style strength from GUI (for IP2V / style-to-video)
    params.styleStrength = this->styleStrength->value;

    // Batch variation
    params.batchSize = (int)this->batchSize->value;

    // Video continuation
    params.appendToSource = (this->appendToSource->value > 0.5f);
    params.sourceVideoPath = this->inputImagePath;  // Input video path for continuation

    // Frame interpolation - round to nearest integer (2-8)
    int mult = (int)(this->frameMultiplier->value + 0.5f);
    if (mult < 2) mult = 2;
    if (mult > 8) mult = 8;
    params.interpolationFactor = mult;

    // For frame interpolation, set FPS to input FPS * multiplier
    if (params.preset == PresetType::FRAME_INTERPOLATION && this->inputVideoFps > 0) {
        params.fps = this->inputVideoFps * mult;
    }

    return params;
}

void VideoGenRoom::loadFirstFramePreview(const std::string& path, GLuint& outTex) {
    if (path.empty()) return;
    {
        // new content: the frame selection of this box starts again at the first frame
        std::lock_guard<std::mutex> lock(this->frameselmutex);
        this->framesel.erase(&outTex);
    }

    if (isimage(path)) {
        int w, h;
        auto imgData = ImageLoader::loadImageRGBA(path, &w, &h);
        if (!imgData.empty()) {
            if (outTex != (GLuint)-1) {
                glDeleteTextures(1, &outTex);
                outTex = (GLuint)-1;
            }
            glGenTextures(1, &outTex);
            glBindTexture(GL_TEXTURE_2D, outTex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, imgData.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            mainprogram->texsizemap[outTex] = {w, h};
        }
        return;
    }

    // Video: extract first frame using FFmpeg
    AVFormatContext* fmtCtx = nullptr;
    if (avformat_open_input(&fmtCtx, path.c_str(), nullptr, nullptr) < 0) return;
    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) { avformat_close_input(&fmtCtx); return; }

    int videoStreamIdx = -1;
    for (unsigned i = 0; i < fmtCtx->nb_streams; i++) {
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) { videoStreamIdx = i; break; }
    }
    if (videoStreamIdx < 0) { avformat_close_input(&fmtCtx); return; }

    auto* codecPar = fmtCtx->streams[videoStreamIdx]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(codecPar->codec_id);
    AVCodecContext* codecCtx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(codecCtx, codecPar);
    avcodec_open2(codecCtx, codec, nullptr);

    SwsContext* swsCtx = sws_getContext(codecCtx->width, codecCtx->height, codecCtx->pix_fmt,
                                         codecCtx->width, codecCtx->height, AV_PIX_FMT_RGBA,
                                         SWS_BILINEAR, nullptr, nullptr, nullptr);
    AVFrame* frame = av_frame_alloc();
    AVFrame* rgbaFrame = av_frame_alloc();
    rgbaFrame->format = AV_PIX_FMT_RGBA;
    rgbaFrame->width = codecCtx->width;
    rgbaFrame->height = codecCtx->height;
    av_image_alloc(rgbaFrame->data, rgbaFrame->linesize, rgbaFrame->width, rgbaFrame->height, AV_PIX_FMT_RGBA, 32);

    AVPacket* pkt = av_packet_alloc();
    bool gotFrame = false;
    while (av_read_frame(fmtCtx, pkt) >= 0 && !gotFrame) {
        if (pkt->stream_index != videoStreamIdx) { av_packet_unref(pkt); continue; }
        if (avcodec_send_packet(codecCtx, pkt) >= 0) {
            if (avcodec_receive_frame(codecCtx, frame) >= 0) {
                sws_scale(swsCtx, frame->data, frame->linesize, 0, codecCtx->height,
                          rgbaFrame->data, rgbaFrame->linesize);
                int w = codecCtx->width, h = codecCtx->height;
                if (outTex != (GLuint)-1) {
                    glDeleteTextures(1, &outTex);
                    outTex = (GLuint)-1;
                }
                glGenTextures(1, &outTex);
                glBindTexture(GL_TEXTURE_2D, outTex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaFrame->data[0]);
                glBindTexture(GL_TEXTURE_2D, 0);
                mainprogram->texsizemap[outTex] = {w, h};
                gotFrame = true;
            }
        }
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    av_freep(&rgbaFrame->data[0]);
    av_frame_free(&rgbaFrame);
    av_frame_free(&frame);
    sws_freeContext(swsCtx);
    avcodec_free_context(&codecCtx);
    avformat_close_input(&fmtCtx);
}

bool VideoGenRoom::decodeVideoFramesRGBA(const std::string& path, int frameCount,
                                          std::vector<std::vector<uint8_t>>& outFrames,
                                          int& outW, int& outH) {
    outFrames.clear();
    outW = outH = 0;
    if (path.empty() || frameCount <= 0) return false;

    AVFormatContext* fmtCtx = nullptr;
    if (avformat_open_input(&fmtCtx, path.c_str(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) { avformat_close_input(&fmtCtx); return false; }

    int videoStreamIdx = -1;
    for (unsigned i = 0; i < fmtCtx->nb_streams; i++) {
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) { videoStreamIdx = i; break; }
    }
    if (videoStreamIdx < 0) { avformat_close_input(&fmtCtx); return false; }

    auto* codecPar = fmtCtx->streams[videoStreamIdx]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(codecPar->codec_id);
    AVCodecContext* codecCtx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(codecCtx, codecPar);
    avcodec_open2(codecCtx, codec, nullptr);

    SwsContext* swsCtx = sws_getContext(codecCtx->width, codecCtx->height, codecCtx->pix_fmt,
                                         codecCtx->width, codecCtx->height, AV_PIX_FMT_RGBA,
                                         SWS_BILINEAR, nullptr, nullptr, nullptr);
    AVFrame* frame = av_frame_alloc();
    AVFrame* rgbaFrame = av_frame_alloc();
    rgbaFrame->format = AV_PIX_FMT_RGBA;
    rgbaFrame->width = codecCtx->width;
    rgbaFrame->height = codecCtx->height;
    av_image_alloc(rgbaFrame->data, rgbaFrame->linesize, rgbaFrame->width, rgbaFrame->height, AV_PIX_FMT_RGBA, 32);

    outW = codecCtx->width;
    outH = codecCtx->height;
    size_t frameBytes = (size_t)outW * outH * 4;

    AVPacket* pkt = av_packet_alloc();
    while ((int)outFrames.size() < frameCount && av_read_frame(fmtCtx, pkt) >= 0) {
        if (pkt->stream_index != videoStreamIdx) { av_packet_unref(pkt); continue; }
        if (avcodec_send_packet(codecCtx, pkt) >= 0) {
            while ((int)outFrames.size() < frameCount && avcodec_receive_frame(codecCtx, frame) >= 0) {
                sws_scale(swsCtx, frame->data, frame->linesize, 0, codecCtx->height,
                          rgbaFrame->data, rgbaFrame->linesize);
                // linesize may exceed width*4 (row padding) - copy row by row into a tightly
                // packed buffer so downstream consumers can assume stride == width*4.
                std::vector<uint8_t> pixels(frameBytes);
                int rowBytes = outW * 4;
                for (int row = 0; row < outH; row++) {
                    memcpy(pixels.data() + (size_t)row * rowBytes,
                           rgbaFrame->data[0] + (size_t)row * rgbaFrame->linesize[0],
                           rowBytes);
                }
                outFrames.push_back(std::move(pixels));
            }
        }
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    av_freep(&rgbaFrame->data[0]);
    av_frame_free(&rgbaFrame);
    av_frame_free(&frame);
    sws_freeContext(swsCtx);
    avcodec_free_context(&codecCtx);
    avformat_close_input(&fmtCtx);

    return !outFrames.empty();
}

void VideoGenRoom::clearInputImage() {
    this->inputImagePath = "";
    this->inputVideoFps = 0.0f;
    if (this->inputImageTex != (GLuint)-1) {
        glDeleteTextures(1, &this->inputImageTex);
        this->inputImageTex = -1;
    }
}

void VideoGenRoom::clearControlNetImage() {
    this->controlNetImagePath = "";
    this->controlNetIsVideo = false;
    if (this->controlNetImageTex != (GLuint)-1) {
        glDeleteTextures(1, &this->controlNetImageTex);
        this->controlNetImageTex = -1;
    }
}

void VideoGenRoom::clearStyleImage() {
    this->styleImagePath = "";
    if (this->styleImageTex != (GLuint)-1) {
        glDeleteTextures(1, &this->styleImageTex);
        this->styleImageTex = -1;
    }
}
