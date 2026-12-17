#include "HwDecode.h"

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
}

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>

namespace {

#if defined(_WIN32)
const AVHWDeviceType device_types[] = {AV_HWDEVICE_TYPE_D3D11VA, AV_HWDEVICE_TYPE_DXVA2};
#elif defined(__APPLE__)
const AVHWDeviceType device_types[] = {AV_HWDEVICE_TYPE_VIDEOTOOLBOX};
#else
const AVHWDeviceType device_types[] = {AV_HWDEVICE_TYPE_VAAPI, AV_HWDEVICE_TYPE_CUDA};
#endif
const int num_types = sizeof(device_types) / sizeof(device_types[0]);

// set when frames can't be copied back: files opened from then on decode in software
std::atomic<bool> download_broken{false};

// one device per type for the whole program, created when first asked for
AVBufferRef *shared_device(int index) {
    static AVBufferRef *devices[num_types] = {};
    static std::once_flag once[num_types];
    std::call_once(once[index], [index] {
        if (av_hwdevice_ctx_create(&devices[index], device_types[index], nullptr, nullptr, 0) < 0) {
            devices[index] = nullptr;
        }
    });
    return devices[index];
}

// ctx->opaque holds the hardware pixel format chosen by hw_decode_attach()
AVPixelFormat pick_format(AVCodecContext *ctx, const AVPixelFormat *formats) {
    const AVPixelFormat wanted = (AVPixelFormat)(intptr_t)ctx->opaque;
    for (const AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; f++) {
        if (*f == wanted) return *f;
    }
    // the hardware can't take this stream: the software format of the list
    return avcodec_default_get_format(ctx, formats);
}

struct FrameFree {
    void operator()(AVFrame *f) const { av_frame_free(&f); }
};

}   // namespace

bool hw_decode_attach(AVCodecContext *ctx, const AVCodec *codec) {
    if (!ctx || !codec || download_broken) return false;
    for (int t = 0; t < num_types; t++) {
        for (int i = 0;; i++) {
            const AVCodecHWConfig *config = avcodec_get_hw_config(codec, i);
            if (!config) break;
            if (!(config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) ||
                config->device_type != device_types[t]) {
                continue;
            }
            AVBufferRef *device = shared_device(t);
            if (!device) break;
            ctx->hw_device_ctx = av_buffer_ref(device);
            if (!ctx->hw_device_ctx) return false;
            ctx->opaque = (void*)(intptr_t)config->pix_fmt;
            ctx->get_format = pick_format;
            ctx->extra_hw_frames = 2;   // the surface a caller still holds while decoding on
            return true;
        }
    }
    return false;
}

bool hw_decode_download(AVFrame *frame) {
    if (!frame->hw_frames_ctx) return true;
    const AVPixelFormat format = ((AVHWFramesContext*)frame->hw_frames_ctx->data)->sw_format;

    // Buffers are reused once nobody else holds them: allocating a 4K picture for every frame
    // costs more than copying it.  Per decode thread.
    static thread_local std::unique_ptr<AVFrame, FrameFree> pool[3];
    static thread_local std::unique_ptr<AVFrame, FrameFree> spare;
    AVFrame *dst = nullptr;
    for (auto &slot : pool) {
        if (!slot) slot.reset(av_frame_alloc());
        if (!slot) return false;
        if (!slot->buf[0] || av_frame_is_writable(slot.get()) > 0) {
            dst = slot.get();
            break;
        }
    }
    if (!dst) {
        if (!spare) spare.reset(av_frame_alloc());
        if (!spare) return false;
        av_frame_unref(spare.get());
        dst = spare.get();
    }
    if (dst->buf[0] && (dst->format != format || dst->width != frame->width || dst->height != frame->height)) {
        av_frame_unref(dst);
    }
    if (!dst->buf[0]) {
        dst->format = format;
        dst->width = frame->width;
        dst->height = frame->height;
        if (av_frame_get_buffer(dst, 0) < 0) {
            av_frame_unref(dst);
            return false;
        }
    }

    if (av_hwframe_transfer_data(dst, frame, 0) < 0) {
        if (!download_broken.exchange(true)) {
            printf("Hardware decoding: can't copy %s frames back, using software for new files\n",
                   av_get_pix_fmt_name(format));
        }
        return false;
    }
    // copy_props() appends side data and metadata, so start from a clean slate
    while (dst->nb_side_data) av_frame_remove_side_data(dst, dst->side_data[0]->type);
    av_dict_free(&dst->metadata);
    if (av_frame_copy_props(dst, frame) < 0) return false;

    av_frame_unref(frame);
    return av_frame_ref(frame, dst) >= 0;
}
