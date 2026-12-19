/**
 * segmentationroom.cpp
 *
 * UI room for SAM 3 video segmentation and masking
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
#include <cstdint>
#include <thread>
#include <chrono>
#include <functional>
#include <algorithm>
#include <cmath>
#include <iostream>

#include "ImageLoader.h"

#include "program.h"
#include "segmentationroom.h"
#include "SAMInstaller.h"
#include "videogenroom.h"

// FFmpeg includes for HAP Alpha encoding
extern "C" {
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libswscale/swscale.h"
#include "libavutil/avutil.h"
#include "libavutil/pixfmt.h"
#include "libavutil/opt.h"
#include "libavutil/imgutils.h"
}

// Forward declarations
void enddrag();

namespace fs = std::filesystem;

// ============================================================================
// Letterbox Drawing Helper (same pattern as videogenroom.cpp)
// ============================================================================

void draw_box_letterbox_seg(Boxx* box, GLuint tex, int texWidth, int texHeight) {
    if (!box || tex == (GLuint)-1 || texWidth <= 0 || texHeight <= 0) {
        draw_box(box, tex);
        return;
    }

    float boxX = box->vtxcoords->x1;
    float boxY = box->vtxcoords->y1;
    float boxW = box->vtxcoords->w;
    float boxH = box->vtxcoords->h;

    float screenAspect = (float)glob->w / (float)glob->h;
    float texAspect = (float)texWidth / (float)texHeight;
    float boxAspect = boxW / boxH;
    float boxPixelAspect = boxAspect * screenAspect;

    float drawX, drawY, drawW, drawH;

    if (texAspect > boxPixelAspect) {
        drawW = boxW;
        drawH = boxW * screenAspect / texAspect;
        drawX = boxX;
        drawY = boxY + (boxH - drawH) / 2.0f;
    } else {
        drawH = boxH;
        drawW = boxH * texAspect / screenAspect;
        drawX = boxX + (boxW - drawW) / 2.0f;
        drawY = boxY;
    }

    draw_box(nullptr, black, drawX, drawY, drawW, drawH, tex);
}

void draw_box_letterbox_seg_flip(Boxx* box, GLuint tex, int texWidth, int texHeight) {
    if (!box || tex == (GLuint)-1 || texWidth <= 0 || texHeight <= 0) {
        draw_box(box, tex);
        return;
    }

    float boxX = box->vtxcoords->x1;
    float boxY = box->vtxcoords->y1;
    float boxW = box->vtxcoords->w;
    float boxH = box->vtxcoords->h;

    float screenAspect = (float)glob->w / (float)glob->h;
    float texAspect = (float)texWidth / (float)texHeight;
    float boxAspect = boxW / boxH;
    float boxPixelAspect = boxAspect * screenAspect;

    float drawX, drawY, drawW, drawH;

    if (texAspect > boxPixelAspect) {
        drawW = boxW;
        drawH = boxW * screenAspect / texAspect;
        drawX = boxX;
        drawY = boxY + (boxH - drawH) / 2.0f;
    } else {
        drawH = boxH;
        drawW = boxH * texAspect / screenAspect;
        drawX = boxX + (boxW - drawW) / 2.0f;
        drawY = boxY;
    }

    draw_box(black, black, boxX, boxY, boxW, boxH, -1);
    draw_box(nullptr, nullptr, drawX, drawY + drawH, drawW, -drawH, tex);
}

// ============================================================================
// HAP Frame Readback (reuses the GPU decompression path prelay already uses)
// ============================================================================

// HAP layers only ever hand out block-compressed pixel data (see
// Layer::get_hap_frame() in mixer.cpp: it Snappy-decompresses/reassembles chunks,
// but the result is still DXT1/DXT5 texture blocks). The rest of this app,
// including prelay's own INPUT-box display, never decodes those blocks on the
// CPU - it uploads them with glCompressedTex(Sub)Image2D and lets the GPU
// decompress on sample/draw. The track-scrub preview needs true RGBA pixels on
// the CPU (for chroma classification and display), so reuse that same upload,
// then reuse copy_tex() (program.cpp/.h - already used e.g. by save_thumb() to
// turn an arbitrary source texture into a plain RGBA8 one via the normal
// textured-quad shader pass, compression transparent to it) to get a properly
// renderable RGBA8 copy, and read that back with glReadPixels - a compressed
// texture can't be read back directly, it isn't a valid FBO color attachment.
static std::vector<uint8_t> decodeHapFrameToRGBA(GLuint& scratchTex, Layer* lay) {
    const frame_result* dr = lay->decresult;
    if (!dr || (!dr->data && !dr->yuv) || dr->width <= 0 || dr->height <= 0) return {};

    if (scratchTex == (GLuint)-1) {
        glGenTextures(1, &scratchTex);
    }
    glBindTexture(GL_TEXTURE_2D, scratchTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (dr->yuv) {
        // Hap variants that need a shader
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dr->width, dr->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        yuv_to_texture(lay, scratchTex);
    } else if (dr->compression == 187 || dr->compression == 171) {
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
                                dr->width, dr->height, 0, dr->size, dr->data);
    } else if (dr->compression == 190 || dr->compression == 174) {
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                                dr->width, dr->height, 0, dr->size, dr->data);
    } else {
        glBindTexture(GL_TEXTURE_2D, 0);
        return {};
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    GLuint rgbaTex = copy_tex(scratchTex, dr->width, dr->height);

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rgbaTex, 0);
    // HDR: the model gets a tone mapped picture
    if (const SdrCopy *sdr = to_sdr(rgbaTex)) glBindFramebuffer(GL_FRAMEBUFFER, sdr->fbo);

    std::vector<uint8_t> out;
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        out.resize((size_t)dr->width * dr->height * 4);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glReadPixels(0, 0, dr->width, dr->height, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &rgbaTex);
    return out;
}

// ============================================================================
// HAP Alpha Encoding
// ============================================================================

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

/**
 * Encode RGBA PNG frames to HAP Alpha video (DXT5 for alpha support)
 */
static bool hapAlphaEncodeFrames(const std::string& framesDir,
                                  const std::string& outputPath,
                                  float fps,
                                  std::function<void(float)> progressCallback = nullptr) {
    std::cerr << "[HAP Alpha] Starting frame-to-HAP Alpha encoding" << std::endl;

    // Collect and sort frame files
    std::vector<std::string> framePaths;
    for (const auto& entry : fs::directory_iterator(framesDir)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                framePaths.push_back(entry.path().string());
            }
        }
    }

    if (framePaths.empty()) {
        std::cerr << "[HAP Alpha] No frames found" << std::endl;
        return false;
    }

    std::sort(framePaths.begin(), framePaths.end());
    int numFrames = (int)framePaths.size();

    // Load first frame to get dimensions
    int srcWidth, srcHeight;
    if (!ImageLoader::getImageDimensions(framePaths[0], &srcWidth, &srcHeight)) {
        return false;
    }

    // Find HAP encoder
    const AVCodec* codec = avcodec_find_encoder_by_name("hap");
    if (!codec) {
        std::cerr << "[HAP Alpha] HAP codec not found" << std::endl;
        return false;
    }

    AVCodecContext* c = avcodec_alloc_context3(codec);
    if (!c) return false;

    // HAP alignment: width multiple of 32, height multiple of 4
    int rem = srcWidth % 32;
    c->width = srcWidth + (32 - rem) * (rem > 0);
    rem = srcHeight % 4;
    c->height = srcHeight + (4 - rem) * (rem > 0);

    int fpsInt = (int)(fps + 0.5f);
    if (fpsInt <= 0) fpsInt = 24;
    c->time_base = {1, fpsInt};
    c->framerate = {fpsInt, 1};
    c->pix_fmt = first_supported_pix_fmt(codec, AV_PIX_FMT_RGBA);

    // HAP Alpha uses DXT5 format (section type 0x0E for HAP Alpha)
    // compressor 0xB0 = Snappy compression
    // format 0x0E = HAP Alpha (DXT5)
    AVDictionary* opts = nullptr;
    av_dict_set_int(&opts, "compressor", 0xB0, 0);
    av_dict_set(&opts, "format", "hap_alpha", 0);

    int openRet = avcodec_open2(c, codec, &opts);
    av_dict_free(&opts);

    if (openRet < 0) {
        std::cerr << "[HAP Alpha] Failed to open HAP Alpha encoder" << std::endl;
        avcodec_free_context(&c);
        return false;
    }

    AVFormatContext* dest = nullptr;
    avformat_alloc_output_context2(&dest, av_guess_format("mov", nullptr, "video/mov"),
                                   nullptr, outputPath.c_str());
    if (!dest) {
        avcodec_free_context(&c);
        return false;
    }

    AVStream* destStream = avformat_new_stream(dest, codec);
    destStream->time_base = c->time_base;
    destStream->r_frame_rate = c->framerate;
    avcodec_parameters_from_context(destStream->codecpar, c);

    if (avio_open(&dest->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0) {
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    if (avformat_write_header(dest, nullptr) < 0) {
        avio_close(dest->pb);
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    AVFrame* frame = av_frame_alloc();
    frame->format = c->pix_fmt;
    frame->width = c->width;
    frame->height = c->height;

    // Use padded dimensions for both src and dst to avoid scaling.
    // Frames are padded with transparent pixels to the aligned size below.
    SwsContext* swsCtx = sws_getContext(
        c->width, c->height, AV_PIX_FMT_RGBA,
        c->width, c->height, c->pix_fmt,
        SWS_POINT, nullptr, nullptr, nullptr);

    if (!swsCtx) {
        av_frame_free(&frame);
        avio_close(dest->pb);
        avformat_free_context(dest);
        avcodec_free_context(&c);
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    int frameIdx = 0;
    bool success = true;

    for (const auto& framePath : framePaths) {
        int imgW, imgH;
        auto imagePixels = ImageLoader::loadImageRGBA(framePath, &imgW, &imgH);
        if (imagePixels.empty()) continue;

        if (av_image_alloc(frame->data, frame->linesize,
                          c->width, c->height, c->pix_fmt, 32) < 0) {
            success = false;
            break;
        }

        // Pad source to aligned dimensions with transparent pixels (no rescaling)
        std::vector<uint8_t> paddedData(c->width * c->height * 4, 0);
        for (int row = 0; row < srcHeight; row++) {
            memcpy(&paddedData[row * c->width * 4], imagePixels.data() + row * srcWidth * 4, srcWidth * 4);
        }
        const uint8_t* srcData[4] = { paddedData.data(), nullptr, nullptr, nullptr };
        int srcLinesize[4] = { c->width * 4, 0, 0, 0 };
        sws_scale(swsCtx, srcData, srcLinesize, 0, c->height, frame->data, frame->linesize);

        frame->pts = frameIdx;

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
        std::cerr << "[HAP Alpha] Encoded " << frameIdx << " frames to " << outputPath << std::endl;
    }
    return success;
}

// ============================================================================
// Constructor / Destructor
// ============================================================================

SegmentationRoom::SegmentationRoom() {
    this->samBackend = new SAMSegmentation();
    this->samBackend->initialize();

    // 16:9 box height from width: h_vtx = w_vtx * glob->w * 9.0 / (16.0 * glob->h)
    float ar169 = (float)glob->w * 9.0f / (16.0f * (float)glob->h);

    // Outline preview box (left half)
    float previewW = 0.90f;
    float previewH = previewW * ar169;
    // Clamp height so boxes don't overflow past the top of the screen on narrow aspect ratios
    float maxH = 0.95f - 0.0f;  // top limit minus y1, leaving room for label above
    if (previewH > maxH) {
        previewH = maxH;
        previewW = previewH / ar169;
    }
    
    this->outlinePreviewBox = new Boxx;
    this->outlinePreviewBox->vtxcoords->x1 = -0.95f;
    this->outlinePreviewBox->vtxcoords->y1 = 0.0f;
    this->outlinePreviewBox->vtxcoords->w = previewW;
    this->outlinePreviewBox->vtxcoords->h = previewH;
    this->outlinePreviewBox->upvtxtoscr();
    this->outlinePreviewBox->lcolor[0] = 0.5f;
    this->outlinePreviewBox->lcolor[1] = 0.5f;
    this->outlinePreviewBox->lcolor[2] = 0.5f;
    this->outlinePreviewBox->lcolor[3] = 1.0f;
    this->outlinePreviewBox->tooltiptitle = "Outline Preview ";
    this->outlinePreviewBox->tooltip = "Input with segment outlines. Click segments to select/deselect. ";

    // Masked preview box (right half)
    this->maskedPreviewBox = new Boxx;
    this->maskedPreviewBox->vtxcoords->x1 = 0.0f;
    this->maskedPreviewBox->vtxcoords->y1 = 0.0f;
    this->maskedPreviewBox->vtxcoords->w = previewW;
    this->maskedPreviewBox->vtxcoords->h = previewH;
    this->maskedPreviewBox->upvtxtoscr();
    this->maskedPreviewBox->lcolor[0] = 0.5f;
    this->maskedPreviewBox->lcolor[1] = 0.5f;
    this->maskedPreviewBox->lcolor[2] = 0.5f;
    this->maskedPreviewBox->lcolor[3] = 1.0f;
    this->maskedPreviewBox->acolor[0] = 0.0f;
    this->maskedPreviewBox->acolor[1] = 0.0f;
    this->maskedPreviewBox->acolor[2] = 0.0f;
    this->maskedPreviewBox->acolor[3] = 1.0f;
    this->maskedPreviewBox->tooltiptitle = "Masked Preview ";
    this->maskedPreviewBox->tooltip = "Result with selected masks. Checkerboard = transparency. ";

    // Input box (drag target)
    float inputW = 0.15f;
    float inputH = inputW * ar169;
    this->inputBox = new Boxx;
    this->inputBox->vtxcoords->x1 = -0.95f;
    this->inputBox->vtxcoords->y1 = -0.45f;
    this->inputBox->vtxcoords->w = inputW;
    this->inputBox->vtxcoords->h = inputH;
    this->inputBox->upvtxtoscr();
    this->inputBox->lcolor[0] = 1.0f;
    this->inputBox->lcolor[1] = 1.0f;
    this->inputBox->lcolor[2] = 1.0f;
    this->inputBox->lcolor[3] = 1.0f;
    this->inputBox->tooltiptitle = "Input Video ";
    this->inputBox->tooltip = "Drag a video or image from bins here. ";

    // Output box (drag from)
    this->outputBox = new Boxx;
    this->outputBox->vtxcoords->x1 = 0.75f;
    this->outputBox->vtxcoords->y1 = -0.45f;
    this->outputBox->vtxcoords->w = inputW;
    this->outputBox->vtxcoords->h = inputH;
    this->outputBox->upvtxtoscr();
    this->outputBox->lcolor[0] = 1.0f;
    this->outputBox->lcolor[1] = 1.0f;
    this->outputBox->lcolor[2] = 1.0f;
    this->outputBox->lcolor[3] = 1.0f;
    this->outputBox->tooltiptitle = "Output Video ";
    this->outputBox->tooltip = "Drag this video or image to other rooms. ";

    // Prompt box
    this->promptBox = new Boxx;
    this->promptBox->vtxcoords->x1 = -0.75f;
    this->promptBox->vtxcoords->y1 = -0.55f;
    this->promptBox->vtxcoords->w = 1.45f;
    this->promptBox->vtxcoords->h = 0.30f;
    this->promptBox->upvtxtoscr();

    // Segment button
    this->segmentButton = new Boxx;
    this->segmentButton->vtxcoords->x1 = -0.95f;
    this->segmentButton->vtxcoords->y1 = -0.75f;
    this->segmentButton->vtxcoords->w = 0.20f;
    this->segmentButton->vtxcoords->h = 0.10f;
    this->segmentButton->upvtxtoscr();

    // Invert button
    this->invertButton = new Boxx;
    this->invertButton->vtxcoords->x1 = -0.70f;
    this->invertButton->vtxcoords->y1 = -0.75f;
    this->invertButton->vtxcoords->w = 0.15f;
    this->invertButton->vtxcoords->h = 0.10f;
    this->invertButton->upvtxtoscr();

    // Export button
    this->exportButton = new Boxx;
    this->exportButton->vtxcoords->x1 = -0.50f;
    this->exportButton->vtxcoords->y1 = -0.75f;
    this->exportButton->vtxcoords->w = 0.15f;
    this->exportButton->vtxcoords->h = 0.10f;
    this->exportButton->upvtxtoscr();

    // Threshold slider
    this->thresholdParam = new Param;
    this->thresholdParam->name = "Threshold";
    this->thresholdParam->value = 0.3f;
    this->thresholdParam->deflt = 0.3f;
    this->thresholdParam->range[0] = 0.0f;
    this->thresholdParam->range[1] = 1.0f;
    this->thresholdParam->sliding = true;
    this->thresholdParam->box->vtxcoords->x1 = -0.95f;
    this->thresholdParam->box->vtxcoords->y1 = -0.90f;
    this->thresholdParam->box->vtxcoords->w = 0.40f;
    this->thresholdParam->box->vtxcoords->h = 0.075f;
    this->thresholdParam->box->upvtxtoscr();
    this->thresholdParam->box->acolor[0] = 0.2f;
    this->thresholdParam->box->acolor[1] = 0.2f;
    this->thresholdParam->box->acolor[2] = 0.4f;
    this->thresholdParam->box->acolor[3] = 1.0f;
    this->thresholdParam->box->tooltiptitle = "Detection threshold ";
    this->thresholdParam->box->tooltip = "Score threshold for text prompt detection. Lower = more detections, higher = more confident. ";

    // Progress box
    this->progressBox = new Boxx;
    this->progressBox->vtxcoords->x1 = -0.30f;
    this->progressBox->vtxcoords->y1 = -0.75f;
    this->progressBox->vtxcoords->w = 0.50f;
    this->progressBox->vtxcoords->h = 0.10f;
    this->progressBox->upvtxtoscr();

}

SegmentationRoom::~SegmentationRoom() {
    if (exportThread && exportThread->joinable()) {
        exportThread->join();
    }
    delete samBackend;
    delete outlinePreviewBox;
    delete maskedPreviewBox;
    delete promptBox;
    delete segmentButton;
    delete invertButton;
    delete exportButton;
    delete progressBox;
    delete inputBox;
    delete outputBox;
    delete thresholdParam;
}

// ============================================================================
// Checkerboard Texture
// ============================================================================

void SegmentationRoom::generateCheckerboard() {
    // 16:9 texture so tiles stay square when stretched to the 16:9 preview box
    int w = 256;
    int h = 144;
    int tileSize = 8;
    std::vector<uint8_t> pixels(w * h * 4);

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            bool white = ((x / tileSize) + (y / tileSize)) % 2 == 0;
            uint8_t val = white ? 200 : 160;
            int idx = (y * w + x) * 4;
            pixels[idx + 0] = val;
            pixels[idx + 1] = val;
            pixels[idx + 2] = val;
            pixels[idx + 3] = 255;
        }
    }

    glGenTextures(1, &checkerboardTex);
    glBindTexture(GL_TEXTURE_2D, checkerboardTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

// ============================================================================
// Load First Frame Preview
// ============================================================================

void SegmentationRoom::loadFirstFramePreview(const std::string& path, bool inout) {
    if (path.empty()) return;

    if (!inout) {
        outlineTex = (GLuint)-1;
        maskedTex = (GLuint)-1;

        // A new INPUT means any existing tracked results, and everything SAM3
        // left on disk for them, no longer apply to anything on screen - exit
        // outline/mask mode (cleanupSam3Outputs() closes/discards the
        // propagation data too, so hasPropagation() goes false: trackScrubLay's
        // loopbox disappears and prelay's reappears via handle()'s existing
        // mutual-exclusion gating) and put prelay's loopbox back to covering
        // the whole (new) clip, ready to pick a range for a fresh run. The
        // INPUT box is hidden/disabled during segmentation and export (see
        // handle()), so this never races either one's own temp files.
        samBackend->cleanupSam3Outputs();
        if (!clippedVideoPath.empty()) {
            std::error_code ec;
            fs::remove(clippedVideoPath, ec);
        }
        clippedVideoPath = "";
        segmentedStartFrame = 0;
        segmentedEndFrame = 0;
        if (prelay) {
            prelay->startframe->value = 0.0f;
            prelay->endframe->value = (float)(prelay->numf - 1);
        }
    }

    if (isimage(path)) {
        // Image: load directly with FFmpeg
        int w, h;
        auto imgData = ImageLoader::loadImageRGBA(path, &w, &h);
        if (!imgData.empty()) {
            if (inout){
                if (outputTex == (GLuint)-1) {
                    glGenTextures(1, &outputTex);
                }
                glBindTexture(GL_TEXTURE_2D, outputTex);
            }
            else {
                if (inputTex == (GLuint) -1) {
                    glGenTextures(1, &inputTex);
                }
                glBindTexture(GL_TEXTURE_2D, inputTex);
            }
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA_INTERNAL, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, imgData.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            if (inout) {
                outputTexWidth = w;
                outputTexHeight = h;
            }
            else {
                inputTexWidth = w;
                inputTexHeight = h;
            }
        }
        return;
    }

    // Video: extract first frame using FFmpeg
    Layer *lay = nullptr;
    if (inout)
    {
        lay = mainsegmentationroom->prelayout;
        if (!lay)
        {
            mainsegmentationroom->prelayout = new Layer(true);
        }
        lay = mainsegmentationroom->prelayout;
    }
    else
    {
        lay = mainsegmentationroom->prelay;
        if (!lay)
        {
            mainsegmentationroom->prelay = new Layer(true);
        }
        lay = mainsegmentationroom->prelay;
    }

    lay->loopbox = new Boxx;
    lay->loopbox->tooltiptitle = "Loop bar ";
    lay->loopbox->tooltip = "Loop bar for current input video.  Green area is looped area, white vertical line is video  .  Leftdrag on bar scrubs video.  When hovering over green area edges, the area turns blue; when lay happens ctrl+leftdrag will drag the area edge.  If area is green, ctrl+leftdrag on the area will drag the looparea left/right.  Rightclicking starts a menu allowing to set loop start or end to the current cursor position. ";
    lay->loopbox->lcolor[0] = 0.7;
    lay->loopbox->lcolor[1] = 0.7;
    lay->loopbox->lcolor[2] = 0.7;
    lay->loopbox->lcolor[3] = 1.0;
    lay->loopbox->acolor[0] = 0.3;
    lay->loopbox->acolor[1] = 0.3;
    lay->loopbox->acolor[2] = 0.3;
    lay->loopbox->acolor[3] = 1.0;
    lay->loopbox->vtxcoords->x1 = -0.8f;
    lay->loopbox->vtxcoords->y1 = -0.1f;
    lay->loopbox->vtxcoords->w = mainprogram->layw * 1.5f;
    lay->loopbox->vtxcoords->h = 0.075f;
    lay->loopbox->upvtxtoscr();

    lay->transfered = true;
    lay->open_video(0, path, true);
    // wait for video open
    std::unique_lock<std::mutex> olock(lay->endopenlock);
    lay->endopenvar.wait(olock, [&] {return lay->opened; });
    lay->opened = false;
    olock.unlock();
    lay->frame = 0.0f;
    lay->prevframe = -1;
    lay->ready = true;
    while (lay->ready) {
        // start decode frame
        lay->startdecode.notify_all();
    }
    // wait for decode finished
    std::unique_lock<std::mutex> lock2(lay->enddecodelock);
    lay->enddecodevar.wait(lock2, [&] {return lay->processed; });
    lay->processed = false;
    lock2.unlock();
    lay->initialize(lay->decresult->width, lay->decresult->height);

    if (inout){
        if (outputTex == (GLuint)-1) {
            glGenTextures(1, &outputTex);
        }
        glBindTexture(GL_TEXTURE_2D, outputTex);
    }
    else {
        if (inputTex == (GLuint) -1) {
            glGenTextures(1, &inputTex);
        }
        glBindTexture(GL_TEXTURE_2D, inputTex);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (lay->decresult->yuv) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, lay->decresult->width, lay->decresult->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        yuv_to_texture(lay, inout ? outputTex : inputTex);
    }
    else if (lay->vidformat == AV_CODEC_ID_HAP) {
        if (lay->decresult->compression == 187 || lay->decresult->compression == 171) {
            glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, lay->decresult->width, lay->decresult->height, 0, lay->decresult->size, lay->decresult->data);
        }
        else if (lay->decresult->compression == 190 || lay->decresult->compression == 174) {
            glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, lay->decresult->width, lay->decresult->height, 0, lay->decresult->size, lay->decresult->data);
        }
    }
    else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, lay->decresult->width, lay->decresult->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, lay->decresult->data);
    }

    if (inout) {
        outputTexWidth = lay->decresult->width;
        outputTexHeight = lay->decresult->height;
    }
    else {
        inputTexWidth = lay->decresult->width;
        inputTexHeight = lay->decresult->height;
    }
}

// ============================================================================
// Track-Scrub Layer Setup
// ============================================================================

// (Re)opens the dummy layer that drives the OUTLINE/MASKED preview's own loopbox,
// once propagation finishes. videoPath must be the exact video samBackend tracked
// (the clipped sub-range if segmentation ran on one, otherwise inputVideoPath), so
// this layer's frame numbers line up with masksBin/visBin with no rebasing - its
// decoded pixels are needed for display since vis.bin alone tints masked pixels
// with the object's palette color instead of showing true per-frame colors.
void SegmentationRoom::setupTrackScrubLayer(const std::string& videoPath, int numTrackedFrames) {
    if (videoPath.empty() || numTrackedFrames <= 0) return;

    if (!trackScrubLay) {
        trackScrubLay = new Layer(true);
    }
    Layer* tsl = trackScrubLay;

    tsl->loopbox->tooltiptitle = "Tracked frame loop bar ";
    tsl->loopbox->tooltip = "Scrubs the outline/masked preview across tracked frames. Green area is the loop that gets exported. Leftdrag scrubs, ctrl+leftdrag on the green area's edges resizes the loop, ctrl+leftdrag inside it moves it. Rightclick for a menu to set loop start/end to the current position. ";
    // Deliberately distinct from prelay's loopbox colors (grey/dark-grey). Position
    // and size are intentionally identical to prelay's loopbox (same spot on screen)
    // - the two are gated mutually exclusive on samBackend->hasPropagation() in
    // handle() (prelay's before results exist, this one after) so only one is ever
    // shown/handled at a time.
    tsl->loopbox->lcolor[0] = 0.3f;
    tsl->loopbox->lcolor[1] = 0.6f;
    tsl->loopbox->lcolor[2] = 0.9f;
    tsl->loopbox->lcolor[3] = 1.0f;
    tsl->loopbox->acolor[0] = 0.1f;
    tsl->loopbox->acolor[1] = 0.2f;
    tsl->loopbox->acolor[2] = 0.35f;
    tsl->loopbox->acolor[3] = 1.0f;
    tsl->loopbox->vtxcoords->x1 = -0.8f;
    tsl->loopbox->vtxcoords->y1 = -0.1f;
    tsl->loopbox->vtxcoords->w = mainprogram->layw * 1.5f;
    tsl->loopbox->vtxcoords->h = 0.075f;
    tsl->loopbox->upvtxtoscr();

    tsl->transfered = true;
    tsl->open_video(0, videoPath, true);
    // wait for video open
    std::unique_lock<std::mutex> olock(tsl->endopenlock);
    tsl->endopenvar.wait(olock, [&] { return tsl->opened; });
    tsl->opened = false;
    olock.unlock();

    // Pin the loop range to the whole tracked piece, independent of the source
    // video's own frame count (open_video already reset startframe/endframe to
    // its own full range, based on numf, before this override).
    tsl->numf = numTrackedFrames;
    tsl->frame = 0.0f;
    tsl->prevframe = -1;
    tsl->startframe->value = 0.0f;
    tsl->endframe->value = (float)(numTrackedFrames - 1);

    // open_video() computed millif (ms/frame, used by the loopbox's timecode text)
    // as videoDuration / its OWN numf - now stale since numf was just overridden
    // above, and wildly wrong if that numf estimate was unreliable to begin with
    // (nb_frames missing from the container, common for some HAP-encoded files).
    // Recompute directly from the stream's frame rate instead, independent of numf.
    AVRational fr = tsl->video_stream ? tsl->video_stream->r_frame_rate : AVRational{0, 0};
    if (tsl->video_stream && (fr.num <= 0 || fr.den <= 0)) fr = tsl->video_stream->avg_frame_rate;
    if (fr.num > 0 && fr.den > 0) {
        double fps = (double)fr.num / (double)fr.den;
        tsl->millif = 1000.0 / fps;
    }

    tsl->ready = true;
    while (tsl->ready) {
        // start decode frame
        tsl->startdecode.notify_all();
    }
    // wait for decode finished
    std::unique_lock<std::mutex> lock2(tsl->enddecodelock);
    tsl->enddecodevar.wait(lock2, [&] { return tsl->processed; });
    tsl->processed = false;
    lock2.unlock();
    // get_hap_frame() only sets newdata=true on this very first decode (the
    // "just opened" signal, not a per-frame "new data ready" one) and never
    // clears it again itself - every ongoing decode below relies on the
    // consumer clearing it after use, same as this one must here, or the next
    // scrub-triggered decode hits get_hap_frame()'s early-return guard
    // (newdata==true skips decoding entirely) and reuses this stale frame.
    tsl->decresult->newdata = false;
    tsl->initialize(tsl->decresult->width, tsl->decresult->height);

    trackScrubVideoPath = videoPath;
}

// ============================================================================
// Main Handle Loop
// ============================================================================

void SegmentationRoom::handle()
{
    // Lazy-init checkerboard texture (needs active GL context)
    if (checkerboardTex == (GLuint)-1) {
        generateCheckerboard();
    }

    // monitor target menu: the room on a second display
    mainprogram->handle_roomfloat(3);

    // Update progress from backend.
    // Read while processing, and once more on the transition to idle so the
    // final status ("No objects detected", "Ready", etc.) is not missed.
    bool nowProcessing = samBackend->isProcessing();
    if (nowProcessing || prevProcessing) {
        progressPercent = samBackend->getProgress();
        progressStatus = samBackend->getStatus();
    }
    // Keep the track-scrub layer synced to whatever samBackend last tracked, whenever
    // results are available. A level check rather than an edge on the processing->idle
    // transition, since handle() may not have been running (room not on screen) at
    // the exact moment propagation finished - this self-heals whenever the room is
    // next shown instead of missing the transition and leaving trackScrubLay unset.
    // Compares both frame count and video path so a same-length re-run on a
    // different clip still re-opens the right video.
    if (samBackend->hasPropagation()) {
        std::string trackedVideo = (!clippedVideoPath.empty() && fs::exists(clippedVideoPath))
                                   ? clippedVideoPath : inputVideoPath;
        int trackedFrames = samBackend->getPropagationFrameCount();
        if (!trackScrubLay || trackScrubLay->numf != trackedFrames || trackScrubVideoPath != trackedVideo) {
            setupTrackScrubLayer(trackedVideo, trackedFrames);
        }
    }
    prevProcessing = nowProcessing;

    // Upload pixel data to GL textures on the main thread
    if (samBackend->hasNewResults()) {
        samBackend->uploadResultTextures();
        auto result = samBackend->getResult();
        outlineTex = result.outlineTex;
        maskedTex = result.maskedTex;
    }

    // =====================
    // Draw Outline Preview (left)
    // =====================
    draw_box(white, black, this->outlinePreviewBox, -1);
    render_text("OUTLINE PREVIEW", white, this->outlinePreviewBox->vtxcoords->x1,
                this->outlinePreviewBox->vtxcoords->y1 + this->outlinePreviewBox->vtxcoords->h + 0.01f,
                0.0006f, 0.001f);

    auto result = samBackend->getResult();
    if (outlineTex != (GLuint)-1 && result.width > 0) {
        draw_box_letterbox_seg(this->outlinePreviewBox, outlineTex, result.width, result.height);
    } else if (inputTex != (GLuint)-1 && inputTexWidth > 0 && inputTexHeight > 0) {
        draw_box_letterbox_seg(this->outlinePreviewBox, inputTex, inputTexWidth, inputTexHeight);
    }

    if (mainsegmentationroom->prelay)
    {
        if (samBackend->isProcessing())
        {
            mainsegmentationroom->prelay->frame.store(mainsegmentationroom->prelay->startframe->value);
        }
        else
        {
            mainsegmentationroom->preframe = mainsegmentationroom->prelay->frame;
            // No loop bar for a single-frame image input - nothing to scrub/loop across.
            // Also hidden once tracking has results: trackScrubLay's loopbox sits at
            // the exact same screen spot to scrub the OUTLINE/MASKED preview instead,
            // and the two must never be shown/handled at the same time.
            if (isvideo(mainsegmentationroom->inputVideoPath) && !samBackend->hasPropagation()) {
                mainsegmentationroom->prelay->handle_loopbox();
            }
            if (mainsegmentationroom->prelay->scritching == 1) {
                if ((mainprogram->leftmouse || mainprogram->doubleleftmouse) && !mainprogram->menuondisplay) {
                    mainsegmentationroom->prelay->scritching = 0;
                    mainprogram->recundo = false;
                    mainprogram->leftmouse = false;
                    SDL_SetWindowRelativeMouseMode(mainprogram->mainwindow, false);
                }
            }
            else if (mainsegmentationroom->prelay->scritching) {
                if (mainprogram->leftmouse || mainprogram->doubleleftmouse) {
                    mainsegmentationroom->prelay->scritching = 0;
                    mainprogram->leftmouse = false;
                    SDL_SetWindowRelativeMouseMode(mainprogram->mainwindow, false);
                }
            }
        }

        if (mainsegmentationroom->preframe != mainsegmentationroom->prelay->frame) {
            mainsegmentationroom->prelay->ready = true;
            while (mainsegmentationroom->prelay->ready) {
                // start decode frame
                mainsegmentationroom->prelay->startdecode.notify_all();
            }
            // wait for decode finished
            std::unique_lock<std::mutex> lock2(mainsegmentationroom->prelay->enddecodelock);
            mainsegmentationroom->prelay->enddecodevar.wait(lock2, [&] {return mainsegmentationroom->prelay->processed; });
            mainsegmentationroom->prelay->processed = false;
            lock2.unlock();

            glBindTexture(GL_TEXTURE_2D, inputTex);
            if (mainsegmentationroom->prelay->decresult->yuv) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, mainsegmentationroom->prelay->decresult->width,
                             mainsegmentationroom->prelay->decresult->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                yuv_to_texture(mainsegmentationroom->prelay, inputTex);
            }
            else if (mainsegmentationroom->prelay->vidformat == AV_CODEC_ID_HAP) {
                if (mainsegmentationroom->prelay->decresult->compression == 187 || mainsegmentationroom->prelay->decresult->compression == 171) {
                    glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mainsegmentationroom->prelay->decresult->width,
                                              mainsegmentationroom->prelay->decresult->height,
                                              GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
                                              mainsegmentationroom->prelay->decresult->size, mainsegmentationroom->prelay->decresult->data);
                }
                else if (mainsegmentationroom->prelay->decresult->compression == 190 || mainsegmentationroom->prelay->decresult->compression == 174) {
                    glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mainsegmentationroom->prelay->decresult->width,
                                              mainsegmentationroom->prelay->decresult->height,
                                              GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                                              mainsegmentationroom->prelay->decresult->size, mainsegmentationroom->prelay->decresult->data);
                }
            }
            else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mainsegmentationroom->prelay->decresult->width,
                                mainsegmentationroom->prelay->decresult->height, GL_RGBA, GL_UNSIGNED_BYTE, mainsegmentationroom->prelay->decresult->data);
            }
            mainsegmentationroom->prelay->decresult->newdata = false;
        }
    }

    // =====================
    // Track-scrub layer: a separate dummy layer (not the INPUT box's prelay) whose
    // loopbox scrubs the OUTLINE/MASKED preview across tracked frames and sets the
    // export loop range. Decodes the exact video samBackend tracked (see
    // setupTrackScrubLayer), so frame numbers line up with masksBin/visBin with no
    // rebasing, and its decoded pixels give updatePreviewFrame() true per-frame
    // colors to classify/display with (vis.bin alone tints masked pixels with the
    // object's palette color). Sits at the exact same screen spot as prelay's
    // loopbox and is mutually exclusive with it via hasPropagation() (prelay's is
    // hidden above while this is active).
    // =====================
    if (mainsegmentationroom->trackScrubLay && samBackend->hasPropagation())
    {
        Layer* tsl = mainsegmentationroom->trackScrubLay;
        if (samBackend->isProcessing())
        {
            tsl->frame.store(tsl->startframe->value);
        }
        else
        {
            float preframe = tsl->frame;
            tsl->handle_loopbox();
            if (tsl->scritching == 1) {
                if ((mainprogram->leftmouse || mainprogram->doubleleftmouse) && !mainprogram->menuondisplay) {
                    tsl->scritching = 0;
                    mainprogram->recundo = false;
                    mainprogram->leftmouse = false;
                    SDL_SetWindowRelativeMouseMode(mainprogram->mainwindow, false);
                }
            }
            else if (tsl->scritching) {
                if (mainprogram->leftmouse || mainprogram->doubleleftmouse) {
                    tsl->scritching = 0;
                    mainprogram->leftmouse = false;
                    SDL_SetWindowRelativeMouseMode(mainprogram->mainwindow, false);
                }
            }

            if (preframe != tsl->frame) {
                tsl->ready = true;
                while (tsl->ready) {
                    // start decode frame
                    tsl->startdecode.notify_all();
                }
                // wait for decode finished
                std::unique_lock<std::mutex> lock2(tsl->enddecodelock);
                tsl->enddecodevar.wait(lock2, [&] {return tsl->processed; });
                tsl->processed = false;
                lock2.unlock();

                // Truncate, not round: get_hap_frame()'s own seek math (mixer.cpp)
                // uses (int)this->frame to pick which video frame to decode - using
                // std::lround() here for the masksBin/visBin lookup would pick a
                // different (often later) frame than the one actually decoded
                // whenever the fractional part is >= .5, making the outline visibly
                // lead the video content while scrubbing.
                int frameIndex = (int)tsl->frame.load();
                if (tsl->vidformat == AV_CODEC_ID_HAP) {
                    // HAP frames hand out DXT1/DXT5 compressed blocks (see
                    // get_hap_frame() in mixer.cpp), not raw RGBA - reuse the same
                    // GPU upload + copy_tex() blit prelay's own HAP display relies
                    // on to get true pixels back, since updatePreviewFrame's chroma
                    // classification needs them.
                    std::vector<uint8_t> rgba = decodeHapFrameToRGBA(trackScrubDecodeTex, tsl);
                    if (!rgba.empty()) {
                        samBackend->updatePreviewFrame(frameIndex, rgba.data(),
                            tsl->decresult->width, tsl->decresult->height);
                    }
                } else {
                    samBackend->updatePreviewFrame(frameIndex,
                        reinterpret_cast<const uint8_t*>(tsl->decresult->data),
                        tsl->decresult->width,
                        tsl->decresult->height);
                }
                tsl->decresult->newdata = false;
            }
        }
    }

    // Handle click on outline preview for mask selection
    if (this->outlinePreviewBox->in() && mainprogram->leftmouse && !samBackend->isProcessing()) {
        if (result.width > 0 && result.height > 0) {
            // Convert mouse position to normalized coords within the preview box
            float boxX = this->outlinePreviewBox->vtxcoords->x1;
            float boxY = this->outlinePreviewBox->vtxcoords->y1;
            float boxW = this->outlinePreviewBox->vtxcoords->w;
            float boxH = this->outlinePreviewBox->vtxcoords->h;

            float mx = -1.0f + mainprogram->xscrtovtx((float)mainprogram->mx);
            float my = 1.0f - mainprogram->yscrtovtx((float)mainprogram->my);

            float nx = (mx - boxX) / boxW;
            float ny = 1.0f - (my - boxY) / boxH;  // Flip Y

            if (nx >= 0.0f && nx <= 1.0f && ny >= 0.0f && ny <= 1.0f) {
                int maskId = samBackend->getMaskAtPosition(nx, ny);
                if (maskId >= 0) {
                    samBackend->toggleMaskSelection(maskId);
                    // Re-render outlines and masked output (pixel data only, no GL)
                    samBackend->composeMaskedOutput();
                    // Textures will be uploaded on next frame via hasNewResults()
                }
            }
            mainprogram->leftmouse = false;
        }
    }

    // =====================
    // Draw Masked Preview (right)
    // =====================
    draw_box(white, black, this->maskedPreviewBox, checkerboardTex);
    render_text("MASKED PREVIEW", white, this->maskedPreviewBox->vtxcoords->x1,
                this->maskedPreviewBox->vtxcoords->y1 + this->maskedPreviewBox->vtxcoords->h + 0.01f,
                0.0006f, 0.001f);

    // Draw masked texture on top of checkerboard with alpha blending + letterbox
    if (maskedTex != (GLuint)-1 && result.width > 0) {
        float boxX = maskedPreviewBox->vtxcoords->x1;
        float boxY = maskedPreviewBox->vtxcoords->y1;
        float boxW = maskedPreviewBox->vtxcoords->w;
        float boxH = maskedPreviewBox->vtxcoords->h;
        float screenAspect = (float)glob->w / (float)glob->h;
        float texAspect = (float)result.width / (float)result.height;
        float boxPixelAspect = boxW / boxH * screenAspect;
        float drawX, drawY, drawW, drawH;
        if (texAspect > boxPixelAspect) {
            drawW = boxW;
            drawH = boxW * screenAspect / texAspect;
            drawX = boxX;
            drawY = boxY + (boxH - drawH) / 2.0f;
        } else {
            drawH = boxH;
            drawW = boxH * texAspect / screenAspect;
            drawX = boxX + (boxW - drawW) / 2.0f;
            drawY = boxY;
        }
        mainprogram->frontbatch = true;
        draw_box(nullptr, black, drawX, drawY, drawW, drawH, maskedTex);
        mainprogram->frontbatch = false;
    }

    // =====================
    // Draw Input Box
    // =====================
    // Hidden and non-interactive while segmenting or exporting: the input feeding
    // the current run/export shouldn't be swappable or draggable-out mid-operation
    // - swapping it triggers a disk cleanup below that would race an in-progress
    // export's own temp files.
    if (!samBackend->isProcessing() && !exporting.load()) {
    render_text("INPUT", white, this->inputBox->vtxcoords->x1,
                this->inputBox->vtxcoords->y1 + this->inputBox->vtxcoords->h + 0.01f,
                0.00045f, 0.00075f);
    if (inputTex != (GLuint)-1 && inputTexWidth > 0 && inputTexHeight > 0) {
        draw_box_letterbox_seg(this->inputBox, inputTex, inputTexWidth, inputTexHeight);
    } else {
        draw_box(this->inputBox, -1);
    }

    if (this->inputBox->in()) {
        // "Everything draggable" consistency - drag the loaded input OUT to a bin/mixer layer/
        // another box, same as the output box below. Only reads inputVideoPath/inputTex into
        // the new BinElement, never clears them, so the box keeps its content (a copy leaves).
        if (mainprogram->leftmousedown && !this->inputVideoPath.empty()) {
            mainprogram->dragbinel = new BinElement;
            mainprogram->dragbinel->type = isimage(this->inputVideoPath) ? ELEM_IMAGE : ELEM_FILE;
            mainprogram->dragbinel->path = this->inputVideoPath;
            mainprogram->dragbinel->tex = inputTex;
            this->dragging = true;
            mainprogram->leftmousedown = false;
        }
        // Drag from bins
        // Drag from layer stack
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
                    this->inputVideoPath = df;
                    // Load full first frame as preview (not the small bin thumbnail)
                    loadFirstFramePreview(this->inputVideoPath, 0);
                    break;
                }
            }
        }

        if (mainprogram->lmover && mainmix->moving) {
            this->inputVideoPath = mainprogram->draglay->filename;

            // Load full first frame as preview (not the small bin thumbnail)
            loadFirstFramePreview(this->inputVideoPath, 0);
        }

        if (mainprogram->lmover && mainprogram->dragbinel) {
            this->inputVideoPath = mainprogram->dragbinel->path;

            mainprogram->rightmouse = true;
            binsmain->handle(0);
            enddrag();
            mainprogram->rightmouse = false;

            // Load full first frame as preview (not the small bin thumbnail)
            loadFirstFramePreview(this->inputVideoPath, 0);
        }

        // Right-click menu for browse
        if (mainprogram->menuactivation) {
            // Right-click menu
            this->menuoptions.clear();
            std::vector<std::string> opts;
            opts.push_back("Browse");
            this->menuoptions.push_back(SEG_BROWSEINPUT);
            mainprogram->make_menu("segmenu", this->segmenu, opts);
            this->segmenu->state = 2;
            this->segmenu->menux = mainprogram->mx;
            this->segmenu->menuy = mainprogram->my;
            mainprogram->menuactivation = false;
        }
    }
    } // !isProcessing() && !exporting

    // =====================
    // Draw Output Box
    // =====================
    render_text("OUTPUT", white, this->outputBox->vtxcoords->x1,
                this->outputBox->vtxcoords->y1 + this->outputBox->vtxcoords->h + 0.01f,
                0.00045f, 0.00075f);
    if (outputTex != (GLuint)-1 && outputTexWidth > 0 && outputTexHeight > 0) {
        draw_box_letterbox_seg(this->outputBox, outputTex, outputTexWidth, outputTexHeight);
    } else {
        draw_box(this->outputBox, -1);
    }

    if (this->outputBox->in()) {
        // Drag from bins
        if (mainprogram->leftmousedown) {
            mainprogram->dragbinel = new BinElement;
            if (isimage(this->exportedpath)) {
                mainprogram->dragbinel->type = ELEM_IMAGE;
            }
            else {
                mainprogram->dragbinel->type = ELEM_FILE;
            }
            mainprogram->dragbinel->path = this->exportedpath;
            mainprogram->dragbinel->tex = this->outputTex;
            this->dragging = true;
            mainprogram->leftmousedown = false;
        }
    }

    // Browse result handled in start.cpp pathto handler

    // =====================
    // Draw Prompt Box
    // =====================
    {
        BoxRoundness round(0.3f);
        draw_box(white, darkgreen2, this->promptBox, -1);
    }
    render_text("PROMPT", white, this->promptBox->vtxcoords->x1,
                this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h + 0.01f,
                0.0006f, 0.001f);

    if (mainprogram->renaming == EDIT_SEGPROMPT) {
        this->promptlines = do_text_input_multiple_lines(
            this->promptBox->vtxcoords->x1 + 0.025f,
            this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h - 0.1f,
            0.00072f, 0.00120f,
            mainprogram->mx, mainprogram->my,
            mainprogram->xvtxtoscr(this->promptBox->vtxcoords->w - 0.05f),
            0.05f, 4, 0, nullptr, &this->promptScroll);
        this->promptstr = "";
        for (auto& line : this->promptlines) {
            if (!this->promptstr.empty()) this->promptstr += " ";
            this->promptstr += line;
        }
    } else {
        // (as many lines as while editing, so the scroll position means the same in both)
        render_scrolled_lines(this->promptlines, this->promptBox, this->promptScroll, 4,
                              this->promptBox->vtxcoords->x1 + 0.025f,
                              this->promptBox->vtxcoords->y1 + this->promptBox->vtxcoords->h - 0.1f,
                              0.00072f, 0.00120f, 0.05f);
    }

    if (this->promptBox->in()) {
        if (mainprogram->renaming == EDIT_NONE && mainprogram->leftmouse) {
            mainprogram->renaming = EDIT_SEGPROMPT;
            this->oldpromptstr = this->promptstr;
            mainprogram->inputtext = this->promptstr;
            mainprogram->cursorpos0 = mainprogram->inputtext.length();
            mainprogram->textclickplace = true;
            SDL_StartTextInput(mainprogram->mainwindow);
            mainprogram->leftmouse = false;
            mainprogram->recundo = false;
        }
    } else {
        if (mainprogram->renaming == EDIT_SEGPROMPT) {
            if (mainprogram->leftmouse) {
                mainprogram->renaming = EDIT_NONE;
                end_input();    // also drops the cursor and selection
                mainprogram->rightmouse = false;
                mainprogram->menuactivation = false;
            }
        }
    }

    // =====================
    // Draw Segment / Cancel Button
    // =====================
    bool isWorking = samBackend->isProcessing() || exporting.load();
    bool canSegment = !inputVideoPath.empty() && !promptstr.empty() && !isWorking;

    {
        BoxRoundness round(mainprogram->paramroundness);
        if (isWorking) {
            // Blank the preview only when a fresh SEGMENT run is actually replacing the
            // current results (they're about to go stale) - not while merely exporting
            // the ones already showing, which doesn't touch them at all. Exporting used
            // to hit this too (isWorking covers both), reverting the OUTLINE/MASKED
            // preview to a plain, un-outlined frame until the next scrub restored it.
            if (samBackend->isProcessing()) {
                outlineTex = -1;
            }
            draw_box(white, darkred1, this->segmentButton, -1);
            render_text("CANCEL", white,
                        this->segmentButton->vtxcoords->x1 + 0.02f,
                        this->segmentButton->vtxcoords->y1 + 0.03f,
                        0.00060f, 0.00100f);
        } else if (canSegment) {
            draw_box(white, darkgreen1, this->segmentButton, -1);
            render_text("SEGMENT", white,
                        this->segmentButton->vtxcoords->x1 + 0.02f,
                        this->segmentButton->vtxcoords->y1 + 0.03f,
                        0.00060f, 0.00100f);
        } else {
            draw_box(white, darkgrey, this->segmentButton, -1);
            render_text("SEGMENT", white,
                        this->segmentButton->vtxcoords->x1 + 0.02f,
                        this->segmentButton->vtxcoords->y1 + 0.03f,
                        0.00060f, 0.00100f);
        }

        if (this->segmentButton->in() && mainprogram->leftmouse) {
            if (isWorking) {
                if (samBackend->isProcessing()) {
                    samBackend->cancelSegmentation();
                }
                if (exporting.load()) {
                    exportCancelled.store(true);
                }
            } else if (canSegment) {
                startSegmentation();
            }
            mainprogram->leftmouse = false;
        }

        // =====================
        // Draw Invert Button
        // =====================
        if (inverted) {
            draw_box(white, darkgreen1, this->invertButton, -1);
        } else {
            draw_box(white, darkgrey, this->invertButton, -1);
        }
        render_text("INVERT", white,
                    this->invertButton->vtxcoords->x1 + 0.02f,
                    this->invertButton->vtxcoords->y1 + 0.03f,
                    0.00060f, 0.00100f);

        if (this->invertButton->in() && mainprogram->leftmouse) {
            toggleInvert();
            mainprogram->leftmouse = false;
        }

        // =====================
        // Draw Export Button
        // =====================
        bool canExport = !inputVideoPath.empty() && !samBackend->isProcessing() &&
                         !exporting.load() && result.masks.size() > 0;

        if (canExport) {
            draw_box(white, darkgreen1, this->exportButton, -1);
        } else {
            draw_box(white, darkgrey, this->exportButton, -1);
        }
        render_text("EXPORT", white,
                    this->exportButton->vtxcoords->x1 + 0.02f,
                    this->exportButton->vtxcoords->y1 + 0.03f,
                    0.00060f, 0.00100f);

        if (this->exportButton->in() && mainprogram->leftmouse && canExport) {
            // Launch file dialog in detached thread
            std::thread filereq(&Program::get_outname, mainprogram,
                                "Export masked video", "", mainprogram->currfilesdir_checked());
            filereq.detach();
            mainprogram->pathto = "EXPORTSEGMENTATION";
            mainprogram->leftmouse = false;
        }

        // =====================
        // Draw Progress Box
        // =====================
        draw_box(white, black, this->progressBox, -1);
        if (isWorking) {
            float fillWidth = this->progressBox->vtxcoords->w * (progressPercent / 100.0f);
            draw_box(nullptr, darkgreen1, this->progressBox->vtxcoords->x1,
                     this->progressBox->vtxcoords->y1,
                     fillWidth, this->progressBox->vtxcoords->h, -1);
        }

        std::string statusStr = progressStatus;
        if (samBackend->isProcessing()) {
            statusStr = samBackend->getStatus();
        } else if (exporting.load()) {
            statusStr = "Exporting...";
        }

        render_text(statusStr, white,
                    this->progressBox->vtxcoords->x1 + 0.01f,
                    this->progressBox->vtxcoords->y1 + 0.03f,
                    0.00050f, 0.00085f);

        // Load output preview after successful export (main thread for OpenGL)
        if (exportFinishedSuccess.load()) {
            exportFinishedSuccess.store(false);
            this->loadFirstFramePreview(this->exportedpath, 1);
        }
    }

    // =====================
    // Draw Threshold Slider
    // =====================
    this->thresholdParam->handle();



    // Quit right-click menu
    if (mainprogram->menuactivation) {
        // Right-click menu
        this->menuoptions.clear();
        std::vector<std::string> opts;
        opts.push_back("Quit");
        this->menuoptions.push_back(SEG_QUIT);
        mainprogram->make_menu("segmenu", this->segmenu, opts);
        this->segmenu->state = 2;
        this->segmenu->menux = mainprogram->mx;
        this->segmenu->menuy = mainprogram->my;
        mainprogram->menuactivation = false;
    }

    // =====================
    // Handle menus
    // =====================
    if (this->segmenu) {
        int k = mainprogram->handle_menu(this->segmenu);
        if (k > -1) {
            if (this->menuoptions[k] == SEG_BROWSEINPUT) {
                // Launch file dialog in detached thread
                std::thread filereq(&Program::get_inname, mainprogram,
                                    "Select video or image", "",
                                    mainprogram->currfilesdir_checked());
                filereq.detach();
                mainprogram->pathto = "SEGMENTATIONINPUT";
            }
            else if (this->menuoptions[k] == SEG_QUIT) {
                // quit program
                mainprogram->quitting = "quitted";
            }
        }
    }

    int k = -1;
    // Draw and handle mainprogram->segloopmenu
    k = mainprogram->handle_menu(mainprogram->segloopmenu);
    if (k > -1) {
        if (k == 0) {
            // set start of playloop to frame position
            mainmix->mouselayer->startframe->value = mainmix->mouselayer->frame;
            if (mainmix->mouselayer->startframe->value > mainmix->mouselayer->endframe->value) {
                mainmix->mouselayer->endframe->value = mainmix->mouselayer->startframe->value;
            }
        }
        else if (k == 1) {
            // set end of playloop to frame position
            mainmix->mouselayer->endframe->value = mainmix->mouselayer->frame;
            if (mainmix->mouselayer->startframe->value > mainmix->mouselayer->endframe->value) {
                mainmix->mouselayer->startframe->value = mainmix->mouselayer->endframe->value;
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

// ============================================================================
// Actions
// ============================================================================

// Extract frames [startFrame, endFrame] (inclusive) from inputPath into outputPath.
// Uses stream-copy: fast, but seeks to the nearest prior keyframe so the clip
// may start a few frames early for non-all-keyframe codecs (fine for SAM3).
static bool extractVideoClip(const std::string& inputPath, int startFrame, int endFrame,
                              const std::string& outputPath) {
    AVFormatContext* inFmt = nullptr;
    if (avformat_open_input(&inFmt, inputPath.c_str(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(inFmt, nullptr) < 0) {
        avformat_close_input(&inFmt);
        return false;
    }

    int vidIdx = -1;
    for (unsigned i = 0; i < inFmt->nb_streams; i++) {
        if (inFmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            vidIdx = i;
            break;
        }
    }
    if (vidIdx < 0) { avformat_close_input(&inFmt); return false; }

    AVStream* inVidStream = inFmt->streams[vidIdx];
    AVRational fps = inVidStream->r_frame_rate;
    if (fps.den == 0 || fps.num == 0) fps = {25, 1};

    // Convert frame numbers to stream timebase pts
    int64_t startPts = av_rescale_q(startFrame, av_inv_q(fps), inVidStream->time_base);
    int64_t endPts   = av_rescale_q(endFrame + 1, av_inv_q(fps), inVidStream->time_base);

    // Seek to nearest keyframe at or before startFrame
    av_seek_frame(inFmt, vidIdx, startPts, AVSEEK_FLAG_BACKWARD);

    AVFormatContext* outFmt = nullptr;
    if (avformat_alloc_output_context2(&outFmt, nullptr, nullptr, outputPath.c_str()) < 0) {
        avformat_close_input(&inFmt);
        return false;
    }

    AVStream* outVidStream = avformat_new_stream(outFmt, nullptr);
    if (!outVidStream) {
        avformat_free_context(outFmt);
        avformat_close_input(&inFmt);
        return false;
    }
    avcodec_parameters_copy(outVidStream->codecpar, inVidStream->codecpar);
    outVidStream->time_base = inVidStream->time_base;
    // carry the frame rate over, or the muxer/reader has to guess it from the timestamps
    outVidStream->avg_frame_rate = inVidStream->avg_frame_rate.num > 0 ? inVidStream->avg_frame_rate : fps;
    outVidStream->r_frame_rate = fps;

    if (!(outFmt->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&outFmt->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0) {
            avformat_free_context(outFmt);
            avformat_close_input(&inFmt);
            return false;
        }
    }

    AVDictionary* headerOpts = nullptr;
    if (avformat_write_header(outFmt, &headerOpts) < 0) {
        if (!(outFmt->oformat->flags & AVFMT_NOFILE)) avio_closep(&outFmt->pb);
        avformat_free_context(outFmt);
        avformat_close_input(&inFmt);
        return false;
    }
    av_dict_free(&headerOpts);

    AVPacket* pkt = av_packet_alloc();
    int64_t ptsDelta = AV_NOPTS_VALUE;
    bool started = false;

    while (av_read_frame(inFmt, pkt) >= 0) {
        if (pkt->stream_index != vidIdx) { av_packet_unref(pkt); continue; }

        int64_t pktPts = (pkt->pts != AV_NOPTS_VALUE) ? pkt->pts : pkt->dts;

        // Skip packets before startPts (pre-keyframe frames)
        if (!started) {
            if (pktPts != AV_NOPTS_VALUE && pktPts < startPts) {
                av_packet_unref(pkt);
                continue;
            }
            ptsDelta = (pktPts != AV_NOPTS_VALUE) ? pktPts : 0;
            started = true;
        }

        // Stop once we've passed endFrame
        if (pktPts != AV_NOPTS_VALUE && pktPts >= endPts) {
            av_packet_unref(pkt);
            break;
        }

        // Adjust timestamps to start from 0
        pkt->stream_index = 0;
        if (pkt->pts != AV_NOPTS_VALUE) pkt->pts -= ptsDelta;
        if (pkt->dts != AV_NOPTS_VALUE) pkt->dts -= ptsDelta;
        pkt->pos = -1;
        // the muxer may have changed the stream time base in avformat_write_header()
        // (Matroska forces 1/1000): rescale, or all timestamps are misread (-> wrong fps)
        av_packet_rescale_ts(pkt, inVidStream->time_base, outVidStream->time_base);

        av_interleaved_write_frame(outFmt, pkt);
        av_packet_unref(pkt);
    }

    av_write_trailer(outFmt);
    av_packet_free(&pkt);
    if (!(outFmt->oformat->flags & AVFMT_NOFILE)) avio_closep(&outFmt->pb);
    avformat_free_context(outFmt);
    avformat_close_input(&inFmt);
    return true;
}

void SegmentationRoom::startSegmentation() {
    if (inputVideoPath.empty() || promptstr.empty()) return;

    // Apply threshold from slider
    samBackend->scoreThreshold = thresholdParam->value;

    // Capture start/end frame range at the moment segmentation is triggered
    clippedVideoPath = "";
    if (prelay && isvideo(inputVideoPath)) {
        segmentedStartFrame = (int)prelay->startframe->value;
        segmentedEndFrame   = (int)prelay->endframe->value;
    } else {
        segmentedStartFrame = 0;
        segmentedEndFrame   = 0;
    }

    progressStatus = "Starting ComfyUI server...";
    progressPercent = 0.0f;

    // Launch segmentation in a thread so ComfyUI startup doesn't block the UI
    std::thread segThread([this]() {
        // If the user set a sub-range, extract a clip so SAM3 only sees those frames
        std::string videoToSegment = this->inputVideoPath;
        if (isvideo(this->inputVideoPath) && this->prelay) {
            int sf = this->segmentedStartFrame;
            int ef = this->segmentedEndFrame;
            int nf = this->prelay->numf;
            if (sf > 0 || ef < nf - 1) {
                // Always remux to .mkv regardless of the source's own extension -
                // extractVideoClip() stream-copies (no re-encode), and FFmpeg's
                // filename-based muxer guess fails on some input containers/extensions
                // that aren't valid *output* format names (only demuxers exist for
                // them). Matroska accepts almost any codec as a stream copy and its
                // muxer is essentially always compiled in, so it's a safe universal
                // choice for this throwaway intermediate file.
                std::string clipPath = mainprogram->temppath + "/sam_input_clip.mkv";
                this->progressStatus = "Extracting video clip (frames " + std::to_string(sf)
                                       + "-" + std::to_string(ef) + ")...";
                if (extractVideoClip(this->inputVideoPath, sf, ef, clipPath)) {
                    this->clippedVideoPath = clipPath;
                    videoToSegment = clipPath;
                } else {
                    this->progressStatus = "Clip extraction failed, using full video";
                }
            }
        }

        // Start ComfyUI server if not already running
        if (!startComfyUIServer([this](const std::string& status) {
            this->progressStatus = status;
        })) {
            this->progressStatus = "Failed to start ComfyUI server";
            return;
        }

        // Initialize backend connection if needed
        if (!samBackend->isProcessing()) {
            samBackend->initialize("127.0.0.1", ComfyUILocation::serverPort());
        }

        // Wait for ComfyUI to be reachable. 60s was too tight on slower
        // hardware — ComfyUI's cold start loads PyTorch, imports every
        // custom node, initializes its SQLite DB, and can hit the network
        // for ComfyUI-Manager's cache updates, all of which can comfortably
        // exceed a minute on modest machines.
        this->progressStatus = "Connecting to ComfyUI server...";
        bool connected = false;
        const int maxWaitSeconds = 300;
        for (int retry = 0; retry < maxWaitSeconds; retry++) {
            // Try a simple HTTP GET to check if server is up
            std::string testResult = samBackend->testConnection();
            if (!testResult.empty()) {
                connected = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
            this->progressStatus = "Waiting for ComfyUI server... (" + std::to_string(retry + 1) + "s)";
        }

        if (!connected) {
            this->progressStatus = "ComfyUI server not responding after " + std::to_string(maxWaitSeconds) + "s";
            return;
        }

        this->progressStatus = "Starting segmentation...";
        this->progressPercent = 0.0f;

        if (isvideo(this->inputVideoPath)) {
            samBackend->segmentVideo(videoToSegment, this->promptstr);
        } else {
            samBackend->segmentFrame(this->inputVideoPath, this->promptstr);
        }
    });
    segThread.detach();
}

void SegmentationRoom::toggleInvert() {
    inverted = !inverted;
    samBackend->setInverted(inverted);
    samBackend->composeMaskedOutput();
    // Textures will be uploaded on next frame via hasNewResults()
}

void SegmentationRoom::startExport(const std::string& outputPath) {
    if (exporting.load()) return;
    if (outputPath.empty()) return;

    std::string outPath = outputPath;
    if (isimage(inputVideoPath)) {
        // Image input: export as PNG
        std::string ext = fs::path(outPath).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".png") {
            // Strip existing extension if any, add .png
            if (!ext.empty()) outPath = outPath.substr(0, outPath.size() - ext.size());
            outPath += ".png";
        }
    } else {
        // Video input: export as HAP Alpha .mov
        if (outPath.size() < 4 || outPath.substr(outPath.size() - 4) != ".mov") {
            outPath += ".mov";
        }
    }
    this->exportedpath = outPath;
    exportCancelled.store(false);
    exporting.store(true);
    if (exportThread && exportThread->joinable()) {
        exportThread->join();
    }
    // Use the clipped video if segmentation was done on a sub-range; otherwise the full input
    std::string vidToExport = (!clippedVideoPath.empty() && fs::exists(clippedVideoPath))
                              ? clippedVideoPath : inputVideoPath;

    // trackScrubLay's loopbox (a dummy layer decoding the exact tracked video, separate
    // from prelay's INPUT-box one) can be moved after segmentation finishes to pick a
    // narrower loop just for export. Its frame numbering already matches masksBin/
    // vidToExport directly (no rebasing - see setupTrackScrubLayer), so use it as-is.
    int exportStartFrame = -1;
    int exportEndFrame = -1;
    if (trackScrubLay && samBackend->hasPropagation()) {
        int maxIdx = samBackend->getPropagationFrameCount() - 1;
        int relStart = std::clamp((int)trackScrubLay->startframe->value, 0, std::max(maxIdx, 0));
        int relEnd   = std::clamp((int)trackScrubLay->endframe->value, 0, std::max(maxIdx, 0));
        if (relStart > 0 || relEnd < maxIdx) {
            exportStartFrame = relStart;
            exportEndFrame = relEnd;
        }
    }

    exportThread = std::make_unique<std::thread>(&SegmentationRoom::exportThreadFunc,
                                                  this, vidToExport, outPath, exportStartFrame, exportEndFrame);
}

void SegmentationRoom::exportThreadFunc(std::string videoPath, std::string outputPath, int exportStartFrame, int exportEndFrame) {
    // Image input: save masked pixel data directly as RGBA PNG
    if (isimage(videoPath)) {
        progressStatus = "Exporting masked image...";
        progressPercent = 0.0f;

        const auto& pixelData = samBackend->getMaskedPixelData();
        int pixW = samBackend->getMaskedPixelWidth();
        int pixH = samBackend->getMaskedPixelHeight();
        if (pixelData.empty() || pixW <= 0 || pixH <= 0) {
            progressStatus = "No masked data to export";
            exporting.store(false);
            return;
        }

        // maskedPixelData is already top-down here, not bottom-up: SAMSegmentation::
        // composeMaskedOutputInternal() flips the (already-once-flipped) inputImageData a second
        // time before building it, so by this point it's back to the original top-down
        // orientation loadImageRGBA() produced. Flipping again here would be a third flip and
        // exactly what was making the exported PNG come out upside-down - save it as-is.
        bool success = ImageLoader::saveImagePNG(outputPath, pixelData.data(), pixW, pixH);

        if (exportCancelled.load()) {
            progressStatus = "Export cancelled";
            try { fs::remove(outputPath); } catch (...) {}
        } else if (success) {
            progressStatus = "Export complete: " + fs::path(outputPath).filename().string();
            exportFinishedSuccess.store(true);
        } else {
            progressStatus = "PNG export failed";
        }

        exporting.store(false);
        return;
    }

    // Video input: export frames then encode to HAP Alpha
    progressStatus = "Exporting masked frames...";

    // Create temp directory for frames
    std::string tempDir = mainprogram->temppath + "/sam_export_frames";
    fs::create_directories(tempDir);

    // Export masked frames as RGBA PNGs (optionally restricted to the loopbox's loop range)
    bool success = samBackend->exportMaskedFrames(videoPath, tempDir,
        [this](float progress) {
            if (exportCancelled.load()) return;
            progressPercent = progress * 50.0f;  // First 50% for frame export
            progressStatus = "Exporting frames... " + std::to_string((int)(progress * 100.0f)) + "%";
        }, exportStartFrame, exportEndFrame);

    if (exportCancelled.load()) {
        progressStatus = "Export cancelled";
        try { fs::remove_all(tempDir); } catch (...) {}
        exporting.store(false);
        return;
    }

    if (!success) {
        progressStatus = "Frame export failed";
        exporting.store(false);
        return;
    }

    progressStatus = "Encoding HAP Alpha video...";

    // Determine FPS (use video FPS if available, fallback to 24)
    float fps = 24.0f;
    // Get video info for FPS. Prefer the original input over a (remuxed) clip, whose
    // timestamps are less trustworthy; ignore implausible rates.
    std::vector<std::string> fpsSources = { inputVideoPath, videoPath };
    for (const auto& src : fpsSources) {
        AVFormatContext* fmtCtx = nullptr;
        float found = 0.0f;
        if (avformat_open_input(&fmtCtx, src.c_str(), nullptr, nullptr) >= 0) {
            if (avformat_find_stream_info(fmtCtx, nullptr) >= 0) {
                for (unsigned i = 0; i < fmtCtx->nb_streams; i++) {
                    if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
                        AVRational fr = fmtCtx->streams[i]->avg_frame_rate;
                        if (fr.num <= 0 || fr.den <= 0) fr = fmtCtx->streams[i]->r_frame_rate;
                        if (fr.num > 0 && fr.den > 0) found = (float)fr.num / (float)fr.den;
                        break;
                    }
                }
            }
            avformat_close_input(&fmtCtx);
        }
        if (found >= 5.0f && found <= 120.0f) {
            fps = found;
            break;
        }
    }

    if (exportCancelled.load()) {
        progressStatus = "Export cancelled";
        try { fs::remove_all(tempDir); } catch (...) {}
        exporting.store(false);
        return;
    }

    // Encode to HAP Alpha
    success = hapAlphaEncodeFrames(tempDir, outputPath, fps,
        [this](float progress) {
            if (exportCancelled.load()) return;
            progressPercent = 50.0f + progress * 50.0f;  // Last 50% for encoding
            progressStatus = "Encoding HAP Alpha... " + std::to_string((int)(50.0f + progress * 50.0f)) + "%";
        });


    // Cleanup temp frames
    try {
        fs::remove_all(tempDir);
    } catch (...) {}

    if (exportCancelled.load()) {
        progressStatus = "Export cancelled";
        // Remove partial output file
        try { fs::remove(outputPath); } catch (...) {}
    } else if (success) {
        progressStatus = "Export complete: " + fs::path(outputPath).filename().string();
        exportFinishedSuccess.store(true);
    } else {
        progressStatus = "Encoding failed";
    }

    exporting.store(false);
}
