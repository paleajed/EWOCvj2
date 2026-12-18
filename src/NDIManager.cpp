#include <cstddef>
#include "NDIManager.h"
#include <iostream>
#include <chrono>
#include <algorithm>
#include <sstream>
#include <cstring>
#include <cmath>

#include "program.h"

// ============================================================================
// NDITexture Implementation
// ============================================================================

NDITexture::NDITexture()
        : texture_id_(0), owns_texture_(true), pbo_upload_(0), pbo_download_(0),
          upload_pbo_index_(0), width_(0), height_(0), format_(GL_RGBA), internal_format_(GL_RGBA8) {
    upload_pbos_[0] = 0;
    upload_pbos_[1] = 0;
    upload_pbo_sizes_[0] = 0;
    upload_pbo_sizes_[1] = 0;
}

NDITexture::~NDITexture() {
    cleanup();
}

bool NDITexture::uploadFrame(const NDIlib_video_frame_v2_t& frame) {
    if (!frame.p_data || frame.xres <= 0 || frame.yres <= 0) {
        std::cerr << "Invalid NDI frame: p_data=" << frame.p_data
                  << " xres=" << frame.xres << " yres=" << frame.yres << std::endl;
        return false;
    }

    // All supported formats are 4 bytes per pixel; the X formats just ignore the 4th byte.
    // Everything is uploaded as GL_RGBA bytes; blue-first formats get their red and blue swapped
    // by the texture swizzle instead of GL_BGRA (rejected by ANGLE's Metal backend)
    bool blue_first = false;
    switch (frame.FourCC) {
        case NDIlib_FourCC_video_type_RGBA:
        case NDIlib_FourCC_video_type_RGBX:
            break;
        case NDIlib_FourCC_video_type_BGRA:
        case NDIlib_FourCC_video_type_BGRX:
            blue_first = true;
            break;
        case NDIlib_FourCC_video_type_UYVY:
        case NDIlib_FourCC_video_type_UYVA: {
            // Fallback only: receivers ask the SDK for RGBX/RGBA (see NDISource::connect()).
            // Convert UYVY to RGBA on the CPU (BT.601, integer math), then upload the converted frame
            size_t rgba_size = (size_t)frame.xres * frame.yres * 4;
            if (convert_buffer_.size() != rgba_size) convert_buffer_.resize(rgba_size);
            const uint8_t* src = frame.p_data;
            uint8_t* dst = convert_buffer_.data();
            auto clamp255 = [](int v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); };
            for (int row = 0; row < frame.yres; row++) {
                const uint8_t* s = src + (size_t)row * frame.line_stride_in_bytes;
                uint8_t* d = dst + (size_t)row * frame.xres * 4;
                for (int x = 0; x + 1 < frame.xres; x += 2, s += 4, d += 8) {
                    int u = s[0] - 128, y0 = s[1], v = s[2] - 128, y1 = s[3];
                    // 16.16 fixed point: 1.402, 0.344, 0.714, 1.772
                    int rv = (91881 * v) >> 16;
                    int guv = (22544 * u + 46793 * v) >> 16;
                    int bu = (116130 * u) >> 16;
                    d[0] = clamp255(y0 + rv);
                    d[1] = clamp255(y0 - guv);
                    d[2] = clamp255(y0 + bu);
                    d[3] = 255;
                    d[4] = clamp255(y1 + rv);
                    d[5] = clamp255(y1 - guv);
                    d[6] = clamp255(y1 + bu);
                    d[7] = 255;
                }
            }
            NDIlib_video_frame_v2_t rgba_frame = frame;
            rgba_frame.FourCC = NDIlib_FourCC_video_type_RGBA;
            rgba_frame.line_stride_in_bytes = frame.xres * 4;
            rgba_frame.p_data = convert_buffer_.data();
            return uploadFrame(rgba_frame);
        }
        default:
            std::cerr << "Unknown NDI format: " << frame.FourCC << ", assuming RGBA" << std::endl;
            break;
    }

    // Validate line stride: rows may be padded, the padding is skipped with GL_UNPACK_ROW_LENGTH
    int min_stride = frame.xres * 4;
    if (frame.line_stride_in_bytes < min_stride || frame.line_stride_in_bytes % 4 != 0) {
        std::cerr << "Invalid NDI frame stride: " << frame.line_stride_in_bytes
                  << " (expected at least " << min_stride << " for FourCC " << frame.FourCC << ")" << std::endl;
        return false;
    }

    // Create texture if it doesn't exist or dimensions changed
    if (texture_id_ == 0 || !owns_texture_ || width_ != frame.xres || height_ != frame.yres) {
        std::cerr << "Creating texture: " << frame.xres << "x" << frame.yres
                  << " (FourCC: " << frame.FourCC << ")" << std::endl;
        if (!createTexture(frame.xres, frame.yres)) {
            std::cerr << "Failed to create texture!" << std::endl;
            return false;
        }
    }

    size_t frame_data_size = (size_t)frame.line_stride_in_bytes * frame.yres;

    if (upload_pbos_[0] == 0) {
        glGenBuffers(2, upload_pbos_);
        upload_pbo_sizes_[0] = 0;
        upload_pbo_sizes_[1] = 0;
        upload_pbo_index_ = 0;
    }

    // Copy this frame into a PBO and upload from it right away (no frame of latency).
    // The two PBOs are used in turn and mapped with INVALIDATE, so the driver never has to wait
    // for the GPU to finish reading the previous upload before we can write.
    int idx = upload_pbo_index_;
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, upload_pbos_[idx]);
    if (upload_pbo_sizes_[idx] != frame_data_size) {
        glBufferData(GL_PIXEL_UNPACK_BUFFER, frame_data_size, nullptr, GL_STREAM_DRAW);
        upload_pbo_sizes_[idx] = frame_data_size;
    }
    void* ptr = glMapBufferRange(GL_PIXEL_UNPACK_BUFFER, 0, frame_data_size,
                                 GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
    if (!ptr) {
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        return false;
    }
    memcpy(ptr, frame.p_data, frame_data_size);
    glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);

    glBindTexture(GL_TEXTURE_2D, texture_id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, blue_first ? GL_BLUE : GL_RED);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, blue_first ? GL_RED : GL_BLUE);
    bool padded = (frame.line_stride_in_bytes != min_stride);
    if (padded) glPixelStorei(GL_UNPACK_ROW_LENGTH, frame.line_stride_in_bytes / 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    if (padded) glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    upload_pbo_index_ = idx ^ 1;

    return true;
}

bool NDITexture::createTexture(int width, int height, GLenum format) {
    cleanup();

    width_ = width;
    height_ = height;
    format_ = format;

    // Determine internal format
    switch (format) {
        case GL_RGB:
            internal_format_ = GL_RGB8;
            break;
        case GL_RGBA:
            internal_format_ = GL_RGBA8;
            break;
#ifndef USE_GLES
        case GL_BGR:
            internal_format_ = GL_RGB8;
            break;
#endif
        case GL_BGRA_COMPAT:
            internal_format_ = GL_RGBA8;
            break;
        default:
            internal_format_ = GL_RGBA8;
            format_ = GL_RGBA;
    }

    // Create OpenGL texture
    glGenTextures(1, &texture_id_);
    owns_texture_ = true;
    glBindTexture(GL_TEXTURE_2D, texture_id_);

    glTexImage2D(GL_TEXTURE_2D, 0, internal_format_, width_, height_, 0, format_, GL_UNSIGNED_BYTE, nullptr);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0);

    return NDIUtils::checkGLError("createTexture");
}

bool NDITexture::setFromExistingTexture(GLuint texture_id, int width, int height, GLenum format) {
    // Only delete a texture we created ourselves: a previously wrapped texture belongs to the caller
    if (texture_id_ != 0 && texture_id_ != texture_id && owns_texture_) {
        glDeleteTextures(1, &texture_id_);
    }

    // Set the new texture properties; it is borrowed, cleanup() won't delete it
    texture_id_ = texture_id;
    owns_texture_ = false;
    width_ = width;
    height_ = height;
    format_ = format;

    return texture_id != 0;
}

void NDITexture::bind(GLenum texture_unit) const {
    glActiveTexture(texture_unit);
    glBindTexture(GL_TEXTURE_2D, texture_id_);
}

void NDITexture::unbind() const {
    glBindTexture(GL_TEXTURE_2D, 0);
}

void NDITexture::cleanup() {
    if (texture_id_ != 0) {
        if (owns_texture_) glDeleteTextures(1, &texture_id_);
        texture_id_ = 0;
    }
    owns_texture_ = true;

    if (upload_pbos_[0] != 0) {
        glDeleteBuffers(2, upload_pbos_);
        upload_pbos_[0] = 0;
        upload_pbos_[1] = 0;
        upload_pbo_sizes_[0] = 0;
        upload_pbo_sizes_[1] = 0;
        upload_pbo_index_ = 0;
    }

    if (pbo_upload_ != 0) {
        glDeleteBuffers(1, &pbo_upload_);
        pbo_upload_ = 0;
    }

    if (pbo_download_ != 0) {
        glDeleteBuffers(1, &pbo_download_);
        pbo_download_ = 0;
    }
}

bool NDITexture::setupDownloadPBOs() {
    if (!isValid()) return false;

    int frame_size = width_ * height_ * 4; // RGBA

    glGenBuffers(2, download_pbos_.pbo);

    for (int i = 0; i < 2; i++) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, download_pbos_.pbo[i]);
        glBufferData(GL_PIXEL_PACK_BUFFER, frame_size, nullptr, GL_STREAM_READ);
        download_pbos_.fence[i] = nullptr;
        download_pbos_.ready[i] = false;
    }

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    download_pbos_.current_index = 0;

    return NDIUtils::checkGLError("setupDownloadPBOs");
}

bool NDITexture::startAsyncDownload() {
    if (!isValid()) return false;

    int index = download_pbos_.current_index;

    // Check if previous transfer for this buffer is complete
    if (download_pbos_.fence[index]) {
        GLint result;
        glGetSynciv(download_pbos_.fence[index], GL_SYNC_STATUS, sizeof(result), nullptr, &result);
        if (result != GL_SIGNALED) {
            return false; // Previous transfer still in progress
        }
        glDeleteSync(download_pbos_.fence[index]);
        download_pbos_.fence[index] = nullptr;
    }

    // Start async download
    glBindBuffer(GL_PIXEL_PACK_BUFFER, download_pbos_.pbo[index]);
#ifdef USE_GLES
    // ES 3.1: glGetTexImage unavailable — use FBO + glReadPixels with PBO bound (still async)
    GLuint readFbo;
    glGenFramebuffers(1, &readFbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_id_, 0);
    glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &readFbo);
#else
    glBindTexture(GL_TEXTURE_2D, texture_id_);
    // This call returns immediately with PBO bound
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
#endif

    // Create fence to track completion
    download_pbos_.fence[index] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    download_pbos_.ready[index] = false;

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    // Switch to other buffer for next frame
    download_pbos_.current_index = (index + 1) % 2;

    return NDIUtils::checkGLError("startAsyncDownload");
}

bool NDITexture::getDownloadedData(std::vector<uint8_t>& data) {
    int prev_index = (download_pbos_.current_index + 1) % 2; // Previous buffer

    if (!download_pbos_.fence[prev_index]) {
        return false; // No transfer started
    }

    // Check if transfer is complete
    GLint result;
    glGetSynciv(download_pbos_.fence[prev_index], GL_SYNC_STATUS, sizeof(result), nullptr, &result);
    if (result != GL_SIGNALED) {
        return false; // Transfer not complete yet
    }

    // Transfer is complete, map buffer and copy data
    glBindBuffer(GL_PIXEL_PACK_BUFFER, download_pbos_.pbo[prev_index]);

    void* mapped_data = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, width_ * height_ * 4, GL_MAP_READ_BIT);
    if (mapped_data) {
        int frame_size = width_ * height_ * 4;
        data.resize(frame_size);
        memcpy(data.data(), mapped_data, frame_size);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);

        // Cleanup fence
        glDeleteSync(download_pbos_.fence[prev_index]);
        download_pbos_.fence[prev_index] = nullptr;
        download_pbos_.ready[prev_index] = true;

        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        return true;
    }

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return false;
}

void NDITexture::cleanupDownloadPBOs() {
    for (int i = 0; i < 2; i++) {
        if (download_pbos_.fence[i]) {
            glDeleteSync(download_pbos_.fence[i]);
            download_pbos_.fence[i] = nullptr;
        }
    }
    glDeleteBuffers(2, download_pbos_.pbo);
}




// ============================================================================
// NDISource Implementation
// ============================================================================

NDISource::NDISource(const std::string& source_name)
        : source_name_(source_name), ndi_recv_(nullptr), connected_(false), running_(false),
          has_new_frame_(false), remote_disconnected_(false), connection_established_(false), no_connection_count_(0), frame_valid_(false), buffer_size_(3), low_latency_mode_(false) {

    source_info_.name = source_name;
    memset(&ndi_source_, 0, sizeof(ndi_source_));
    memset(&current_frame_, 0, sizeof(current_frame_));
}

NDISource::~NDISource() {
    // Auto-release reference on destruction (optional)
    // Uncomment if you want automatic reference management
    // releaseReference();

    disconnect();
}

bool NDISource::connect() {
    if (connected_) {
        return true;
    }

    cleanup();

    // Connect with the name AND the address the finder already knows: a receiver that only has a name has to
    // resolve it first with its own discovery, which takes seconds (receivers that get the whole source from the
    // finder, like Resolume, connect at once)
    std::string url;
    for (const NDISourceInfo& info : NDIManager::getInstance().discoverSources()) {
        if (info.name == source_name_) {
            url = info.url;
            break;
        }
    }
    ndi_source_.p_ndi_name = source_name_.c_str();
    ndi_source_.p_url_address = url.empty() ? nullptr : url.c_str();

    // Create receiver
    NDIlib_recv_create_v3_t recv_desc = {};
    recv_desc.source_to_connect_to = ndi_source_;
    recv_desc.bandwidth = NDIlib_recv_bandwidth_highest;
    recv_desc.allow_video_fields = false;
    // Let the SDK deliver BGRX (or BGRA when the source has alpha): its optimized conversion then
    // runs on the receiver thread, instead of our per-pixel UYVY conversion on the render thread.
    // Not RGBX_RGBA: despite its name that mode delivers BGRX for opaque sources (see the SDK header),
    // mixing byte orders depending on alpha
    recv_desc.color_format = NDIlib_recv_color_format_BGRX_BGRA;

    ndi_recv_ = NDIlib_recv_create_v3(&recv_desc);
    if (!ndi_recv_) {
        std::cerr << "Failed to create NDI receiver" << std::endl;
        cleanup();
        return false;
    }

    connected_ = true;
    running_ = true;
    receiver_thread_ = std::thread(&NDISource::receiverLoop, this);

    std::cout << "Connected to NDI source: " << source_name_ << std::endl;

    if (connection_callback_) {
        connection_callback_(true);
    }

    return true;
}

void NDISource::disconnect() {
    if (!connected_) {
        return;
    }

    // Set connected to false FIRST to prevent getLatestFrame() from proceeding
    connected_ = false;
    // Clear the new frame flag immediately to prevent any frame access
    has_new_frame_ = false;
    running_ = false;

    if (receiver_thread_.joinable()) {
        receiver_thread_.join();
    }

    cleanup();

    if (connection_callback_) {
        connection_callback_(false);
    }
}

bool NDISource::getLatestFrame(NDITexture& texture) {
    if (!connected_ || !has_new_frame_) {
        return false;
    }

    NDIlib_video_frame_v2_t frame;
    {
        std::lock_guard<std::mutex> lock(frame_mutex_);

        // Double-check everything under mutex lock to prevent race condition
        // connected_ could have been set to false while we were waiting for the lock
        if (!connected_ || !frame_valid_ || current_frame_.p_data == nullptr) {
            return false;
        }

        // Take the frame over, so the receiver thread can store the next one while we upload this one
        frame = current_frame_;
        memset(&current_frame_, 0, sizeof(current_frame_));
        frame_valid_ = false;
        has_new_frame_ = false;
    }

    // ndi_recv_ stays valid here: it is only destroyed by disconnect(), on this (the render) thread
    bool success = texture.uploadFrame(frame);
    NDIlib_recv_free_video_v2(ndi_recv_, &frame);

    if (success && frame_callback_) {
        frame_callback_(texture);
    }
    return success;
}

void NDISource::receiverLoop() {
    while (running_) {
        NDIlib_video_frame_v2_t video_frame = {};

        switch (NDIlib_recv_capture_v2(ndi_recv_, &video_frame, nullptr, nullptr, 16)) {
            case NDIlib_frame_type_video:
            {
                connection_established_ = true;
                no_connection_count_ = 0;
                std::lock_guard<std::mutex> lock(frame_mutex_);

                // Free previous frame if exists
                if (frame_valid_) {
                    NDIlib_recv_free_video_v2(ndi_recv_, &current_frame_);
                }

                // Store new frame
                current_frame_ = video_frame;
                frame_valid_ = true;
                has_new_frame_ = true;

                // Don't free here - we'll free when we get the next frame
            }
                break;

            case NDIlib_frame_type_error:
                // Connection lost - sender quit or network dropped
                if (connection_established_) {
                    remote_disconnected_ = true;
                    running_ = false;
                }
                break;

            case NDIlib_frame_type_none:
                // Timeout - require sustained loss of connection before declaring disconnect
                if (connection_established_) {
                    if (NDIlib_recv_get_no_connections(ndi_recv_) == 0) {
                        if (++no_connection_count_ >= 30) {
                            remote_disconnected_ = true;
                            running_ = false;
                        }
                    } else {
                        no_connection_count_ = 0;
                    }
                }
                break;

            case NDIlib_frame_type_status_change:
                if (NDIlib_recv_get_no_connections(ndi_recv_) > 0) {
                    connection_established_ = true;
                }
                break;

            default:
                // Other frame types (audio, metadata) - ignore for now
                break;
        }
    }
}


void NDISource::setLowLatencyMode(bool enabled) {
    low_latency_mode_ = enabled;
    // Note: This will take effect on next connection
}

void NDISource::setFrameCallback(std::function<void(const NDITexture&)> callback) {
    frame_callback_ = callback;
}

void NDISource::setConnectionCallback(std::function<void(bool)> callback) {
    connection_callback_ = callback;
}

void NDISource::releaseReference() {
    NDIManager& manager = NDIManager::getInstance();

    // Check current ref count before decrementing
    int current_refs = manager.getSourceRefCount(source_name_);

    if (current_refs <= 1) {
        // This is the last reference, disconnect before removing
        std::cout << "Last reference being released, disconnecting source: " << source_name_ << std::endl;
        disconnect();
    }

    // Now decrement ref count and potentially remove the source
    manager.removeSource(source_name_);
}

int NDISource::getCurrentRefCount() const {
    NDIManager& manager = NDIManager::getInstance();
    return manager.getSourceRefCount(source_name_);
}

void NDISource::cleanup() {
    if (frame_valid_ && ndi_recv_) {
        std::lock_guard<std::mutex> lock(frame_mutex_);
        NDIlib_recv_free_video_v2(ndi_recv_, &current_frame_);
        frame_valid_ = false;
        // Clear the frame data pointer to catch any use-after-free bugs
        memset(&current_frame_, 0, sizeof(current_frame_));
    }

    if (ndi_recv_) {
        NDIlib_recv_destroy(ndi_recv_);
        ndi_recv_ = nullptr;
    }
}






// ============================================================================
// NDIOutput Implementation
// ============================================================================

NDIOutput::NDIOutput(const std::string& output_name, int width, int height, double fps)
        : output_name_(output_name), width_(width), height_(height), fps_(fps),
          ndi_send_(nullptr), streaming_(false), frame_counter_(0),
          send_buffer_index_(0), async_frame_pending_(false),
          use_gpu_conversion_(true),  // UYVY: half the readback, and the SDK doesn't have to convert RGB on the CPU
          last_send_time_(std::chrono::steady_clock::now()) {

    setTargetFrameRate(fps);
    yuv_converter_ = std::make_unique<NDIYUVConverter>();
}

NDIOutput::~NDIOutput() {
    stopStream();
    cleanupPBODownloader();
}

bool NDIOutput::startStream() {
    if (streaming_) {
        return true;
    }

    cleanup();

    if (!initializeSender()) {
        cleanup();
        return false;
    }

    streaming_ = true;
    frame_counter_ = 0;
    last_send_time_ = std::chrono::steady_clock::now() - target_interval_;

    return true;
}

void NDIOutput::stopStream() {
    if (!streaming_) {
        return;
    }

    streaming_ = false;
    cleanup();
}

bool NDIOutput::wantsFrame() const {
    if (!streaming_ || pbo_downloader_.pending_count >= 3) {
        return false;
    }
    return std::chrono::steady_clock::now() - last_send_time_ >= target_interval_;
}

void NDIOutput::pump() {
    if (streaming_) {
        processCompletedDownloads();
    }
}

bool NDIOutput::sendFrame(const NDITexture& texture) {
    if (!streaming_ || !texture.isValid()) {
        return false;
    }

    // Send the newest download that finished since the last call (non-blocking)
    processCompletedDownloads();

    // Time-based frame rate limiting at the target NDI frame rate (per output)
    if (!wantsFrame()) {
        return true;  // Not due yet: success, nothing new started
    }

    // Initialize GPU converter if needed (only once)
    if (use_gpu_conversion_ && !yuv_converter_->isInitialized()) {
        if (!yuv_converter_->initialize()) {
            std::cerr << "Failed to initialize GPU UYVY converter, falling back to RGBA" << std::endl;
            use_gpu_conversion_ = false;
        }
    }

    // HDR: NDI is sent as SDR, tone mapped instead of clipped
    const NDITexture* src = &texture;
    NDITexture sdrtexture;
    if (const SdrCopy *sdr = to_sdr(texture.getTextureID())) {
        sdrtexture.setFromExistingTexture(sdr->tex, texture.getWidth(), texture.getHeight());
        src = &sdrtexture;
    }
    if (use_gpu_conversion_) {
        // Fast GPU conversion (typically <1ms)
        if (!yuv_converter_->convertToUYVY(*src, uyvy_texture_)) {
            return false;
        }
        src = &uyvy_texture_;
    }

    // (Re)create the download PBOs when the image size or format changed
    if (pbo_downloader_.pbo[0] == 0 || pbo_downloader_.width != src->getWidth() ||
        pbo_downloader_.height != src->getHeight() || pbo_downloader_.uyvy != use_gpu_conversion_) {
        cleanupPBODownloader();
        if (!setupPBODownloader(src->getWidth(), src->getHeight(), use_gpu_conversion_)) {
            return false;
        }
    }

    if (startAsyncTextureDownload(*src)) {
        // Keep a steady rate: advance by one interval, unless we fell more than an interval behind
        auto now = std::chrono::steady_clock::now();
        last_send_time_ += target_interval_;
        if (now - last_send_time_ > target_interval_) {
            last_send_time_ = now;
        }
    }

    return true;
}

bool NDIOutput::sendFrame(const NDIlib_video_frame_v2_t& frame) {
    if (!streaming_ || !ndi_send_) {
        return false;
    }

    std::lock_guard<std::mutex> lock(send_mutex_);

    // Make sure the SDK is done with our last async buffer before mixing in a synchronous send
    if (async_frame_pending_) {
        NDIlib_send_send_video_async_v2(ndi_send_, nullptr);
        async_frame_pending_ = false;
    }

    // Send frame to NDI
    NDIlib_send_send_video_v2(ndi_send_, &frame);

    frame_counter_++;

    return true;
}

void NDIOutput::setQuality(int quality) {
    // Quality settings would be implemented here
    // NDI doesn't have direct quality settings like this
}

void NDIOutput::setFormat(const std::string& format) {
    // Format settings would be implemented here
}

void NDIOutput::setMetadata(const std::map<std::string, std::string>& metadata) {
    // Metadata settings would be implemented here
}

bool NDIOutput::initializeSender() {
    // Create sender
    NDIlib_send_create_t send_desc = {};
    send_desc.p_ndi_name = output_name_.c_str();
    this->name = output_name_;
    // We pace frames ourselves (target_interval_): with clock_video the send call would sleep
    // until the next frame slot, on the render thread
    send_desc.clock_video = false;
    send_desc.clock_audio = false;

    ndi_send_ = NDIlib_send_create(&send_desc);
    if (!ndi_send_) {
        std::cerr << "Failed to create NDI sender" << std::endl;
        return false;
    }

    std::cout << "NDI sender created: " << output_name_ << std::endl;
    return true;
}

void NDIOutput::flushAsyncSend() {
    // Wait until the SDK no longer uses the buffer of the last async send
    std::lock_guard<std::mutex> lock(send_mutex_);
    if (ndi_send_ && async_frame_pending_) {
        NDIlib_send_send_video_async_v2(ndi_send_, nullptr);
    }
    async_frame_pending_ = false;
}

void NDIOutput::cleanup() {
    if (ndi_send_) {
        flushAsyncSend();
        NDIlib_send_destroy(ndi_send_);
        ndi_send_ = nullptr;
        mainprogram->takennumbers.erase(this->number);
    }
}

bool NDIOutput::setupPBODownloader(int width, int height, bool uyvy) {
    size_t frame_size = (size_t)width * height * 4;  // RGBA texels (UYVY: 2 pixels per texel)

    glGenBuffers(3, pbo_downloader_.pbo);

    for (int i = 0; i < 3; i++) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo_downloader_.pbo[i]);
        glBufferData(GL_PIXEL_PACK_BUFFER, frame_size, nullptr, GL_STREAM_READ);
        pbo_downloader_.fence[i] = nullptr;
        pbo_downloader_.seq[i] = 0;
    }

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    pbo_downloader_.width = width;
    pbo_downloader_.height = height;
    pbo_downloader_.uyvy = uyvy;
    pbo_downloader_.write_index = 0;
    pbo_downloader_.pending_count = 0;

    if (!pbo_downloader_.readfbo) {
        glGenFramebuffers(1, &pbo_downloader_.readfbo);
    }
    pbo_downloader_.attached_tex = 0;
    pbo_downloader_.attached_ok = false;

    return NDIUtils::checkGLError("setupPBODownloader");
}

bool NDIOutput::startAsyncTextureDownload(const NDITexture& texture) {
    if (!texture.isValid()) return false;

    int index = pbo_downloader_.write_index;
    if (pbo_downloader_.pending_count >= 3 || pbo_downloader_.fence[index]) {
        return false;
    }

    // Bindings are restored afterwards: the render code around us relies on them
    GLint saved_draw_fbo, saved_read_fbo;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &saved_draw_fbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved_read_fbo);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, pbo_downloader_.readfbo);
    // Always re-attach: a deleted and recreated texture can get the same id
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture.getTextureID(), 0);

    // Setup: error/completeness checks only when a different texture (or size) gets attached,
    // glGetError and glCheckFramebufferStatus can force a driver sync and stay out of the per-frame path
    if (texture.getTextureID() != pbo_downloader_.attached_tex ||
        texture.getWidth() != pbo_downloader_.attached_w || texture.getHeight() != pbo_downloader_.attached_h) {
        pbo_downloader_.attached_tex = texture.getTextureID();
        pbo_downloader_.attached_w = texture.getWidth();
        pbo_downloader_.attached_h = texture.getHeight();
        GLenum fbo_status = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);
        pbo_downloader_.attached_ok = (fbo_status == GL_FRAMEBUFFER_COMPLETE);
        if (!pbo_downloader_.attached_ok) {
            std::cerr << "NDI readback FBO not complete: 0x" << std::hex << fbo_status << std::dec
                      << " texid=" << texture.getTextureID() << std::endl;
        }
        NDIUtils::checkGLError("NDI readback attach");
    }
    if (!pbo_downloader_.attached_ok) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved_draw_fbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, saved_read_fbo);
        return false;
    }

    // Unbind the draw FBO to avoid feedback-loop detection on Linux when
    // the same texture is attached as both the draw target and our read source.
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo_downloader_.pbo[index]);
    glReadPixels(0, 0, pbo_downloader_.width, pbo_downloader_.height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved_draw_fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, saved_read_fbo);

    pbo_downloader_.fence[index] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    pbo_downloader_.seq[index] = pbo_downloader_.next_seq++;

    pbo_downloader_.write_index = (index + 1) % 3;
    pbo_downloader_.pending_count++;

    return true;
}

void NDIOutput::releaseDownload(int index) {
    if (pbo_downloader_.fence[index]) {
        glDeleteSync(pbo_downloader_.fence[index]);
        pbo_downloader_.fence[index] = nullptr;
        pbo_downloader_.pending_count--;
    }
}

bool NDIOutput::processCompletedDownloads() {
    // Find the finished downloads; only the newest one is sent, older ones are dropped
    // (the GPU finishes them in order, so everything older than a finished one is finished too)
    int newest = -1;
    bool done[3] = {false, false, false};
    for (int i = 0; i < 3; i++) {
        if (!pbo_downloader_.fence[i]) continue;
        GLint result = GL_UNSIGNALED;
        glGetSynciv(pbo_downloader_.fence[i], GL_SYNC_STATUS, sizeof(result), nullptr, &result);
        if (result == GL_SIGNALED) {
            done[i] = true;
            if (newest == -1 || pbo_downloader_.seq[i] > pbo_downloader_.seq[newest]) newest = i;
        }
    }
    if (newest == -1) return false;

    bool sent = sendDownloadedFrame(newest);
    for (int i = 0; i < 3; i++) {
        if (done[i]) releaseDownload(i);
    }
    return sent;
}

bool NDIOutput::sendDownloadedFrame(int index) {
    if (!ndi_send_) return false;

    int w = pbo_downloader_.width;
    int h = pbo_downloader_.height;
    size_t frame_size = (size_t)w * h * 4;

    glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo_downloader_.pbo[index]);
    void* mapped_data = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, frame_size, GL_MAP_READ_BIT);
    if (!mapped_data) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        return false;
    }

    // The only CPU copy: straight from the PBO into the buffer handed to the SDK.
    // The SDK may still be using the other buffer (previous async send), never this one.
    std::vector<uint8_t>& buffer = send_buffers_[send_buffer_index_];
    if (buffer.size() != frame_size) buffer.resize(frame_size);
    memcpy(buffer.data(), mapped_data, frame_size);
    if (!pbo_downloader_.uyvy) {
        // RGBX has no alpha either: lay the image over black (the UYVY path does this in its shader)
        uint8_t* p = buffer.data();
        for (size_t i = 0; i < frame_size; i += 4) {
            unsigned a = p[i + 3];
            if (a != 255) {
                p[i] = (uint8_t)((p[i] * a + 127) / 255);
                p[i + 1] = (uint8_t)((p[i + 1] * a + 127) / 255);
                p[i + 2] = (uint8_t)((p[i + 2] * a + 127) / 255);
            }
        }
    }
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    NDIlib_video_frame_v2_t ndi_frame = {};
    ndi_frame.xres = pbo_downloader_.uyvy ? w * 2 : w;
    ndi_frame.yres = h;
    if (std::abs(target_fps_ - 29.97) < 0.01) {
        ndi_frame.frame_rate_N = 30000;
        ndi_frame.frame_rate_D = 1001;
    } else if (std::abs(target_fps_ - 59.94) < 0.01) {
        ndi_frame.frame_rate_N = 60000;
        ndi_frame.frame_rate_D = 1001;
    } else {
        ndi_frame.frame_rate_N = (int)std::lround(target_fps_ * 1000.0);
        ndi_frame.frame_rate_D = 1000;
    }
    ndi_frame.picture_aspect_ratio = (float)ndi_frame.xres / (float)ndi_frame.yres;
    ndi_frame.frame_format_type = NDIlib_frame_format_type_progressive;
    ndi_frame.timecode = NDIlib_send_timecode_synthesize;
    ndi_frame.p_data = buffer.data();
    ndi_frame.line_stride_in_bytes = w * 4;
    // RGBX: the FBO alpha is meaningless, receivers treat the frame as opaque (no alpha plane to encode)
    ndi_frame.FourCC = pbo_downloader_.uyvy ? NDIlib_FourCC_video_type_UYVY : NDIlib_FourCC_video_type_RGBX;
    ndi_frame.p_metadata = nullptr;

    {
        std::lock_guard<std::mutex> lock(send_mutex_);
        // Returns immediately: compression and sending happen on the SDK's threads
        NDIlib_send_send_video_async_v2(ndi_send_, &ndi_frame);
        async_frame_pending_ = true;
        frame_counter_++;
    }
    send_buffer_index_ ^= 1;

    // Frame rate statistics
    frame_stats_.frames_sent++;
    auto now = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(now - frame_stats_.stats_start_time).count();
    if (elapsed >= 1.0) {
        frame_stats_.actual_fps = frame_stats_.frames_sent / elapsed;
        frame_stats_.frames_sent = 0;
        frame_stats_.stats_start_time = now;
    }

    return true;
}

void NDIOutput::cleanupPBODownloader() {
    for (int i = 0; i < 3; i++) {
        if (pbo_downloader_.fence[i]) {
            glDeleteSync(pbo_downloader_.fence[i]);
            pbo_downloader_.fence[i] = nullptr;
        }
    }
    if (pbo_downloader_.pbo[0]) {
        glDeleteBuffers(3, pbo_downloader_.pbo);
        for (int i = 0; i < 3; i++) pbo_downloader_.pbo[i] = 0;
    }
    pbo_downloader_.pending_count = 0;
    pbo_downloader_.write_index = 0;
    if (pbo_downloader_.readfbo) {
        glDeleteFramebuffers(1, &pbo_downloader_.readfbo);
        pbo_downloader_.readfbo = 0;
    }
    pbo_downloader_.attached_tex = 0;
    pbo_downloader_.attached_ok = false;
}



// ============================================================================
// NDIManager Implementation
// ============================================================================

NDIManager::NDIManager()
        : initialized_(false), ndi_find_(nullptr), discovery_running_(false),
          discovery_interval_(5), global_low_latency_(false) {
}

NDIManager::~NDIManager() {
    std::cout << "NDIManager destructor called" << std::endl;
    shutdown();
}

NDIManager& NDIManager::getInstance() {
    static NDIManager instance;
    return instance;
}

bool NDIManager::initialize() {
    if (initialized_) {
        return true;
    }

    // Initialize NDI
    if (!NDIlib_initialize()) {
        std::cerr << "Failed to initialize NDI SDK" << std::endl;
        return false;
    }

    // Create finder
    NDIlib_find_create_t find_desc = {};
    find_desc.show_local_sources = true;
    find_desc.p_groups = nullptr;

    ndi_find_ = NDIlib_find_create_v2(&find_desc);
    if (!ndi_find_) {
        std::cerr << "Failed to create NDI finder" << std::endl;
        NDIlib_destroy();
        return false;
    }

    initialized_ = true;
    std::cout << "NDI SDK initialized successfully" << std::endl;
    std::cout << "NDI SDK Version: " << getVersionString() << std::endl;

    return true;
}

void NDIManager::setGlobalGPUConversion(bool enabled) {
    std::lock_guard<std::mutex> lock(outputs_mutex_);
    for (auto& pair : outputs_) {
        pair.second->setGPUConversion(enabled);
    }
}

void NDIManager::shutdown() {
    if (!initialized_) {
        return;
    }

    std::cout << "NDI shutdown: Cleaning up all streams..." << std::endl;

    // Stop source discovery first
    stopSourceDiscovery();

    // Clean up all sources - disconnect and clear references
    {
        std::lock_guard<std::mutex> sources_lock(sources_mutex_);
        std::lock_guard<std::mutex> ref_lock(ref_count_mutex_);

        std::cout << "Disconnecting " << sources_.size() << " NDI sources..." << std::endl;

        for (auto& pair : sources_) {
            const std::string& name = pair.first;
            auto& source = pair.second;

            if (source && source->isConnected()) {
                std::cout << "  Disconnecting source: " << name << std::endl;
                source->disconnect();
            }
        }

        sources_.clear();
        source_ref_counts_.clear();
        std::cout << "All NDI sources cleaned up" << std::endl;
    }

    // Clean up all outputs - stop streaming
    {
        std::lock_guard<std::mutex> outputs_lock(outputs_mutex_);

        std::cout << "Stopping " << outputs_.size() << " NDI outputs..." << std::endl;

        for (auto& pair : outputs_) {
            const std::string& name = pair.first;
            auto& output = pair.second;

            if (output && output->isStreaming()) {
                std::cout << "  Stopping output: " << name << std::endl;
                output->stopStream();
            }
        }

        outputs_.clear();
        std::cout << "All NDI outputs cleaned up" << std::endl;
    }

    // Clean up finder
    if (ndi_find_) {
        std::cout << "Destroying NDI finder..." << std::endl;
        NDIlib_find_destroy(ndi_find_);
        ndi_find_ = nullptr;
    }

    // Shutdown NDI SDK
    std::cout << "Shutting down NDI SDK..." << std::endl;
    NDIlib_destroy();

    initialized_ = false;
    std::cout << "NDI shutdown complete - all streams cleaned up" << std::endl;
}

std::vector<NDISourceInfo> NDIManager::discoverSources() {
    std::vector<NDISourceInfo> sources;

    if (!initialized_ || !ndi_find_) {
        std::cout << "NDI not initialized for discovery" << std::endl;
        return sources;
    }

    std::cout << "Getting current NDI sources..." << std::endl;

    // Get sources immediately without waiting
    uint32_t num_sources = 0;
    const NDIlib_source_t* ndi_sources = NDIlib_find_get_current_sources(ndi_find_, &num_sources);

    std::cout << "Found " << num_sources << " sources" << std::endl;

    for (uint32_t i = 0; i < num_sources; i++) {
        NDISourceInfo source_info;
        source_info.name = ndi_sources[i].p_ndi_name ? ndi_sources[i].p_ndi_name : "";
        source_info.url = ndi_sources[i].p_url_address ? ndi_sources[i].p_url_address : "";
        source_info.ip_address = source_info.url; // Simplified
        source_info.is_available = true;

        sources.push_back(source_info);

        std::cout << "  [" << i << "] " << source_info.name;
        if (!source_info.url.empty()) {
            std::cout << " (" << source_info.url << ")";
        }
        std::cout << std::endl;
    }

    return sources;
}

std::shared_ptr<NDISource> NDIManager::createSource(const std::string& source_name) {
    std::lock_guard<std::mutex> lock(sources_mutex_);

    auto it = sources_.find(source_name);
    if (it != sources_.end()) {
        // Increment reference count for existing source
        {
            std::lock_guard<std::mutex> ref_lock(ref_count_mutex_);
            source_ref_counts_[source_name]++;
            std::cout << "Returning existing source '" << source_name
                      << "' (ref count: " << source_ref_counts_[source_name] << ")" << std::endl;
        }
        return it->second;
    }

    // Create new source
    auto source = std::make_shared<NDISource>(source_name);
    source->setLowLatencyMode(global_low_latency_);
    sources_[source_name] = source;

    // Initialize reference count
    {
        std::lock_guard<std::mutex> ref_lock(ref_count_mutex_);
        source_ref_counts_[source_name] = 1;
        std::cout << "Created new source '" << source_name
                  << "' (ref count: 1)" << std::endl;
    }

    return source;
}

void NDIManager::startSourceDiscovery(std::function<void(const std::vector<NDISourceInfo>&)> callback) {
    if (discovery_running_) {
        return;
    }

    discovery_callback_ = callback;
    discovery_running_ = true;
    discovery_thread_ = std::thread(&NDIManager::discoveryLoop, this);
}

void NDIManager::stopSourceDiscovery() {
    if (!discovery_running_) {
        return;
    }

    discovery_running_ = false;
    if (discovery_thread_.joinable()) {
        discovery_thread_.join();
    }
}

void NDIManager::discoveryLoop() {
    while (discovery_running_) {
        auto sources = discoverSources();

        if (discovery_callback_) {
            discovery_callback_(sources);
        }

        // Wait before next discovery
        std::this_thread::sleep_for(std::chrono::seconds(discovery_interval_));
    }
}

void NDIManager::removeSource(const std::string& source_name) {
    std::lock_guard<std::mutex> lock(sources_mutex_);

    {
        std::lock_guard<std::mutex> ref_lock(ref_count_mutex_);
        auto ref_it = source_ref_counts_.find(source_name);
        if (ref_it != source_ref_counts_.end()) {
            ref_it->second--;
            std::cout << "Decremented ref count for '" << source_name
                      << "' (new count: " << ref_it->second << ")" << std::endl;

            // Only remove if no more references
            if (ref_it->second <= 0) {
                std::cout << "Removing source '" << source_name << "' (no more references)" << std::endl;
                sources_.erase(source_name);
                source_ref_counts_.erase(ref_it);
            }
            return;
        }
    }

    // Fallback: remove immediately if no ref count tracking
    std::cout << "Removing source '" << source_name << "' (no ref count found)" << std::endl;
    sources_.erase(source_name);
}

std::shared_ptr<NDISource> NDIManager::getSource(const std::string& source_name) {
    std::lock_guard<std::mutex> lock(sources_mutex_);
    auto it = sources_.find(source_name);
    return (it != sources_.end()) ? it->second : nullptr;
}

std::vector<std::shared_ptr<NDISource>> NDIManager::getActiveSources() {
    std::lock_guard<std::mutex> lock(sources_mutex_);
    std::vector<std::shared_ptr<NDISource>> active_sources;

    for (const auto& pair : sources_) {
        if (pair.second->isConnected()) {
            active_sources.push_back(pair.second);
        }
    }

    return active_sources;
}

std::shared_ptr<NDIOutput> NDIManager::createOutput(const std::string& output_name,
                                                    int width, int height, double fps) {
    std::lock_guard<std::mutex> lock(outputs_mutex_);

    auto it = outputs_.find(output_name);
    if (it != outputs_.end()) {
        return it->second;
    }

    auto output = std::make_shared<NDIOutput>(output_name, width, height, fps);
    outputs_[output_name] = output;

    return output;
}

void NDIManager::removeOutput(const std::string& output_name) {
    std::lock_guard<std::mutex> lock(outputs_mutex_);
    outputs_.erase(output_name);
}

std::shared_ptr<NDIOutput> NDIManager::getOutput(const std::string& output_name) {
    std::lock_guard<std::mutex> lock(outputs_mutex_);
    auto it = outputs_.find(output_name);
    return (it != outputs_.end()) ? it->second : nullptr;
}

std::vector<std::shared_ptr<NDIOutput>> NDIManager::getActiveOutputs() {
    std::lock_guard<std::mutex> lock(outputs_mutex_);
    std::vector<std::shared_ptr<NDIOutput>> active_outputs;

    for (const auto& pair : outputs_) {
        if (pair.second->isStreaming()) {
            active_outputs.push_back(pair.second);
        }
    }

    return active_outputs;
}

void NDIManager::setGlobalLowLatencyMode(bool enabled) {
    global_low_latency_ = enabled;

    // Apply to existing sources
    std::lock_guard<std::mutex> lock(sources_mutex_);
    for (auto& pair : sources_) {
        pair.second->setLowLatencyMode(enabled);
    }
}

void NDIManager::setDiscoveryInterval(int seconds) {
    discovery_interval_ = std::max(1, seconds);
}

void NDIManager::setNetworkInterface(const std::string& interface_name) {
    network_interface_ = interface_name;
}

void NDIManager::setMulticastGroup(const std::string& group) {
    multicast_group_ = group;
}

std::vector<std::string> NDIManager::getSupportedFormats() {
    return {"RGBA", "RGBX", "BGRA", "BGRX", "UYVY", "YV12", "NV12", "I420"};
}

void NDIManager::cleanupInactiveSources() {
    std::lock_guard<std::mutex> lock(sources_mutex_);
    auto it = sources_.begin();
    while (it != sources_.end()) {
        if (!it->second->isConnected()) {
            it = sources_.erase(it);
        } else {
            ++it;
        }
    }
}

void NDIManager::cleanupInactiveOutputs() {
    std::lock_guard<std::mutex> lock(outputs_mutex_);
    auto it = outputs_.begin();
    while (it != outputs_.end()) {
        if (!it->second->isStreaming()) {
            it = outputs_.erase(it);
        } else {
            ++it;
        }
    }
}

void NDIManager::printSourceUsage() const {
    std::cout << "\n=== NDI Source Usage ===" << std::endl;

    std::lock_guard<std::mutex> ref_lock(ref_count_mutex_);
    std::lock_guard<std::mutex> sources_lock(sources_mutex_);

    if (source_ref_counts_.empty()) {
        std::cout << "No sources currently tracked" << std::endl;
        return;
    }

    for (const auto& pair : source_ref_counts_) {
        const std::string& name = pair.first;
        int ref_count = pair.second;

        auto source_it = sources_.find(name);
        bool connected = (source_it != sources_.end()) ? source_it->second->isConnected() : false;

        std::cout << "  '" << name << "': " << ref_count << " reference(s)";
        if (connected) {
            std::cout << " [CONNECTED]";
        } else {
            std::cout << " [disconnected]";
        }
        std::cout << std::endl;
    }

    std::cout << "Total unique sources: " << source_ref_counts_.size() << std::endl;
    std::cout << "=========================\n" << std::endl;
}

void NDIManager::disconnectAllSources() {
    std::lock_guard<std::mutex> sources_lock(sources_mutex_);
    std::lock_guard<std::mutex> ref_lock(ref_count_mutex_);

    std::cout << "Disconnecting all " << sources_.size() << " NDI sources..." << std::endl;

    for (auto& pair : sources_) {
        const std::string& name = pair.first;
        auto& source = pair.second;

        if (source && source->isConnected()) {
            std::cout << "  Disconnecting: " << name << std::endl;
            source->disconnect();
        }
    }

    std::cout << "All sources disconnected" << std::endl;
}

void NDIManager::stopAllOutputs() {
    std::lock_guard<std::mutex> lock(outputs_mutex_);

    std::cout << "Stopping all " << outputs_.size() << " NDI outputs..." << std::endl;

    for (auto& pair : outputs_) {
        const std::string& name = pair.first;
        auto& output = pair.second;

        if (output && output->isStreaming()) {
            std::cout << "  Stopping: " << name << std::endl;
            output->stopStream();
        }
    }

    std::cout << "All outputs stopped" << std::endl;
}

std::string NDIManager::getVersionString() {
    return std::string("NDI SDK ") + NDIlib_version();
}

const NDIlib_source_t* NDIManager::getCurrentSources(uint32_t& num_sources) const {
    if (!initialized_ || !ndi_find_) {
        num_sources = 0;
        return nullptr;
    }

    return NDIlib_find_get_current_sources(ndi_find_, &num_sources);
}

int NDIManager::getSourceRefCount(const std::string& source_name) const {
    std::lock_guard<std::mutex> lock(ref_count_mutex_);
    auto it = source_ref_counts_.find(source_name);
    return (it != source_ref_counts_.end()) ? it->second : 0;
}

std::map<std::string, int> NDIManager::getAllSourceRefCounts() const {
    std::lock_guard<std::mutex> lock(ref_count_mutex_);
    return source_ref_counts_;
}


// ============================================================================
// Utility Functions Implementation
// ============================================================================

namespace NDIUtils {

    bool checkGLError(const std::string& operation) {
        GLenum error = glGetError();
        if (error != GL_NO_ERROR) {
            std::cerr << "OpenGL error in " << operation << ": " << getGLErrorString(error) << std::endl;
            return false;
        }
        return true;
    }

    std::string getGLErrorString(GLenum error) {
        switch (error) {
            case GL_NO_ERROR: return "No error";
            case GL_INVALID_ENUM: return "Invalid enum";
            case GL_INVALID_VALUE: return "Invalid value";
            case GL_INVALID_OPERATION: return "Invalid operation";
            case GL_OUT_OF_MEMORY: return "Out of memory";
            case GL_STACK_OVERFLOW: return "Stack overflow";
            case GL_STACK_UNDERFLOW: return "Stack underflow";
            default: return "Unknown error";
        }
    }

    std::string ndiFormatToString(NDIlib_FourCC_video_type_e format) {
        switch (format) {
            case NDIlib_FourCC_video_type_RGBA: return "RGBA";
            case NDIlib_FourCC_video_type_RGBX: return "RGBX";
            case NDIlib_FourCC_video_type_BGRA: return "BGRA";
            case NDIlib_FourCC_video_type_BGRX: return "BGRX";
            case NDIlib_FourCC_video_type_UYVY: return "UYVY";
            case NDIlib_FourCC_video_type_YV12: return "YV12";
            case NDIlib_FourCC_video_type_NV12: return "NV12";
            case NDIlib_FourCC_video_type_I420: return "I420";
            default: return "Unknown";
        }
    }

    std::vector<std::string> getNetworkInterfaces() {
        // Platform-specific implementation would go here
        return {"eth0", "wlan0", "lo"};
    }

    bool isValidIPAddress(const std::string& ip) {
        // Simple IP validation
        std::istringstream iss(ip);
        std::string token;
        int count = 0;

        while (std::getline(iss, token, '.') && count < 4) {
            try {
                int num = std::stoi(token);
                if (num < 0 || num > 255) return false;
                count++;
            } catch (...) {
                return false;
            }
        }

        return count == 4;
    }

}



// ============================================================================
// NDIYUVConverter Implementation
// ============================================================================

const char* UYVY_VERTEX_SHADER = R"(
layout (location = 0) in vec2 a_position;
layout (location = 1) in vec2 a_texCoord;

out vec2 v_texCoord;

void main() {
    gl_Position = vec4(a_position, 0.0, 1.0);
    v_texCoord = a_texCoord;
}
)";

// Optimized UYVY Fragment Shader - reduce precision for better performance
const char* UYVY_FRAGMENT_SHADER = R"(
uniform sampler2D u_texture;
uniform highp vec2 u_texel_size;

in highp vec2 v_texCoord;
out vec4 fragColor;

// Optimized RGB to YUV conversion matrix (BT.709)
// Using mediump precision for better GPU performance
// GLSL mat3 is column-major, so we need to transpose
const mediump mat3 rgb_to_yuv = mat3(
    0.2126, -0.1146,  0.5,       // Column 1 (R coefficients)
    0.7152, -0.3854, -0.4542,    // Column 2 (G coefficients)
    0.0722,  0.5,    -0.0458     // Column 3 (B coefficients)
);

void main() {
    // Calculate pixel coordinates more efficiently
    // highp: with mediump (fp16 on GLES) pixel indices above 2048 are no longer exact
    highp vec2 pixel_pos = v_texCoord / u_texel_size;
    highp float pixel_pair = floor(pixel_pos.x * 0.5);

    // Sample coordinates: the centers of the pair's two texels (texel edges would blend neighbours)
    highp vec2 coord1 = vec2((pixel_pair * 2.0 + 0.5) * u_texel_size.x, v_texCoord.y);
    highp vec2 coord2 = vec2((pixel_pair * 2.0 + 1.5) * u_texel_size.x, v_texCoord.y);

    // Sample both pixels
    // UYVY has no alpha: lay the image over black, so transparent (e.g. masked out) areas go to black
    mediump vec4 px1 = texture(u_texture, coord1);
    mediump vec4 px2 = texture(u_texture, coord2);
    mediump vec3 rgb1 = px1.rgb * px1.a;
    mediump vec3 rgb2 = px2.rgb * px2.a;

    // Convert to YUV (fast path)
    mediump vec3 yuv1 = rgb_to_yuv * rgb1;
    mediump vec3 yuv2 = rgb_to_yuv * rgb2;

    // Fast video range scaling
    mediump float y1 = yuv1.x * 0.859375 + 0.0625;
    mediump float y2 = yuv2.x * 0.859375 + 0.0625;
    mediump float u = (yuv1.y + yuv2.y) * 0.4375 + 0.5;
    mediump float v = (yuv1.z + yuv2.z) * 0.4375 + 0.5;

    // Output UYVY
    fragColor = vec4(u, y1, v, y2);
}
)";

NDIYUVConverter::NDIYUVConverter()
        : shader_program_(0), vertex_shader_(0), fragment_shader_(0),
          vao_(0), vbo_(0), framebuffer_(0), initialized_(false),
          u_texture_location_(-1), u_texel_size_location_(-1) {
}

NDIYUVConverter::~NDIYUVConverter() {
    cleanup();
}

bool NDIYUVConverter::initialize() {
    if (initialized_) {
        return true;
    }

    // Create and compile vertex shader
    vertex_shader_ = glCreateShader(GL_VERTEX_SHADER);
    if (!compileShader(vertex_shader_, UYVY_VERTEX_SHADER)) {
        std::cerr << "Failed to compile vertex shader" << std::endl;
        cleanup();
        return false;
    }

    // Create and compile fragment shader
    fragment_shader_ = glCreateShader(GL_FRAGMENT_SHADER);
    if (!compileShader(fragment_shader_, UYVY_FRAGMENT_SHADER)) {
        std::cerr << "Failed to compile fragment shader" << std::endl;
        cleanup();
        return false;
    }

    // Create and link shader program
    shader_program_ = glCreateProgram();
    glAttachShader(shader_program_, vertex_shader_);
    glAttachShader(shader_program_, fragment_shader_);

    if (!linkProgram()) {
        std::cerr << "Failed to link shader program" << std::endl;
        cleanup();
        return false;
    }

    // Get uniform locations
    u_texture_location_ = glGetUniformLocation(shader_program_, "u_texture");
    u_texel_size_location_ = glGetUniformLocation(shader_program_, "u_texel_size");

    if (u_texture_location_ == -1 || u_texel_size_location_ == -1) {
        std::cerr << "Failed to get uniform locations" << std::endl;
        cleanup();
        return false;
    }

    // The input texture is always bound to unit 0 (see convertToUYVY())
    GLint prev_program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
    glUseProgram(shader_program_);
    glUniform1i(u_texture_location_, 0);
    glUseProgram(prev_program);

    // Setup geometry for full-screen quad
    setupQuadGeometry();

    // Create framebuffer for render-to-texture
    glGenFramebuffers(1, &framebuffer_);

    initialized_ = NDIUtils::checkGLError("NDIYUVConverter::initialize");

    if (initialized_) {
        std::cout << "NDI GPU UYVY converter initialized successfully" << std::endl;
    }

    return initialized_;
}

bool NDIYUVConverter::compileShader(GLuint shader, const char* source) {
#ifdef USE_GLES
    static const char* glslVersion = "#version 300 es\nprecision mediump float;\n";
#else
    static const char* glslVersion = "#version 330 core\n";
#endif
    const char* sources[2] = { glslVersion, source };
    glShaderSource(shader, 2, sources, nullptr);
    glCompileShader(shader);

    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (!success) {
        GLchar info_log[512];
        glGetShaderInfoLog(shader, 512, nullptr, info_log);
        std::cerr << "Shader compilation error: " << info_log << std::endl;
        return false;
    }

    return true;
}

bool NDIYUVConverter::linkProgram() {
    glLinkProgram(shader_program_);

    GLint success;
    glGetProgramiv(shader_program_, GL_LINK_STATUS, &success);

    if (!success) {
        GLchar info_log[512];
        glGetProgramInfoLog(shader_program_, 512, nullptr, info_log);
        std::cerr << "Shader program linking error: " << info_log << std::endl;
        return false;
    }

    return true;
}

void NDIYUVConverter::setupQuadGeometry() {
    // Full-screen quad vertices
    float quad_vertices[] = {
            // Position   // TexCoord
            -1.0f, -1.0f,  0.0f, 0.0f,  // Bottom-left
            1.0f, -1.0f,  1.0f, 0.0f,  // Bottom-right
            1.0f,  1.0f,  1.0f, 1.0f,  // Top-right
            -1.0f,  1.0f,  0.0f, 1.0f   // Top-left
    };

    unsigned int indices[] = {
            0, 1, 2,  // First triangle
            2, 3, 0   // Second triangle
    };

    GLuint ebo;
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo);

    glBindVertexArray(vao_);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_vertices), quad_vertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    // Position attribute
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // Texture coordinate attribute
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
}

// Optimized convertToUYVY with minimal state changes
bool NDIYUVConverter::convertToUYVY(const NDITexture& rgba_texture, NDITexture& uyvy_texture) {
    if (!initialized_ || !rgba_texture.isValid()) {
        return false;
    }

    int width = rgba_texture.getWidth();
    int height = rgba_texture.getHeight();
    int uyvy_width = width / 2;

    // Create UYVY texture if needed
    if (!uyvy_texture.isValid() ||
        uyvy_texture.getWidth() != uyvy_width ||
        uyvy_texture.getHeight() != height) {

        if (!uyvy_texture.createTexture(uyvy_width, height, GL_RGBA)) {
            return false;
        }
    }

    // Save the state we change, the render code around us relies on it
    GLint draw_framebuffer, read_framebuffer;
    GLint viewport[4];
    GLint active_texture, unit0_texture, vertex_array;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_framebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_framebuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_CURRENT_PROGRAM, (GLint*)&previous_program_);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active_texture);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertex_array);
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depth = glIsEnabled(GL_DEPTH_TEST);

    // Setup render target
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           uyvy_texture.getTextureID(), 0);

    glViewport(0, 0, uyvy_width, height);
    glUseProgram(shader_program_);
    // Plain overwrite of every output texel
    if (blend) glDisable(GL_BLEND);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    if (depth) glDisable(GL_DEPTH_TEST);

    // Bind input texture to unit 0, which u_texture samples (set at init)
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &unit0_texture);
    glBindTexture(GL_TEXTURE_2D, rgba_texture.getTextureID());

    // Set texel size
    glUniform2f(u_texel_size_location_, 1.0f / width, 1.0f / height);

    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    // Restore state
    glBindVertexArray(vertex_array);
    glBindTexture(GL_TEXTURE_2D, unit0_texture);
    glActiveTexture(active_texture);
    if (blend) glEnable(GL_BLEND);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (depth) glEnable(GL_DEPTH_TEST);
    glUseProgram(previous_program_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw_framebuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read_framebuffer);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

    return true; // Skip error checking in hot path
}

void NDIYUVConverter::cleanup() {
    if (framebuffer_) {
        glDeleteFramebuffers(1, &framebuffer_);
        framebuffer_ = 0;
    }

    if (vao_) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }

    if (vbo_) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }

    if (shader_program_) {
        glDeleteProgram(shader_program_);
        shader_program_ = 0;
    }

    if (vertex_shader_) {
        glDeleteShader(vertex_shader_);
        vertex_shader_ = 0;
    }

    if (fragment_shader_) {
        glDeleteShader(fragment_shader_);
        fragment_shader_ = 0;
    }

    initialized_ = false;
}
