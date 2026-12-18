#include "HapHdr.h"
#include "snappy-c.h"

extern "C" {
#include <libavutil/pixdesc.h>
#include <libavutil/mastering_display_metadata.h>
}

#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>

namespace {

// ---- BC6H, unsigned ---------------------------------------------------------------------------
// Only mode 11 is written: one pair of 10 bit endpoints for the whole 4x4 block, 4 bit indices.
// All maths is in the space the decoder interpolates in: half float bits * 64 / 31, 0..65535,
// which is roughly logarithmic in light.

const int weights[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

int unquantize(int q) {
    if (q == 0) return 0;
    if (q == 1023) return 0xFFFF;
    return ((q << 16) + 0x8000) >> 10;
}

int quantize(float v) {
    return std::clamp((int)std::lround((v - 32.0f) / 64.0f), 0, 1023);
}

struct Block {
    int a[3], b[3];     // quantized endpoints
    int index[16];
    float error;
};

void choose_indices(const float px[16][3], Block &blk) {
    float e0[3], dir[3], len = 0.0f;
    for (int c = 0; c < 3; c++) {
        e0[c] = (float)unquantize(blk.a[c]);
        dir[c] = (float)unquantize(blk.b[c]) - e0[c];
        len += dir[c] * dir[c];
    }
    blk.error = 0.0f;
    for (int i = 0; i < 16; i++) {
        float t = 0.0f;
        if (len > 0.0f) {
            for (int c = 0; c < 3; c++) t += (px[i][c] - e0[c]) * dir[c];
            t = std::clamp(t / len, 0.0f, 1.0f) * 64.0f;
        }
        // the weights are very nearly even: the guess is at most one off
        int k = std::clamp((int)(t * 15.0f / 64.0f + 0.5f), 0, 15);
        if (k > 0 && std::fabs(weights[k - 1] - t) < std::fabs(weights[k] - t)) k--;
        else if (k < 15 && std::fabs(weights[k + 1] - t) < std::fabs(weights[k] - t)) k++;
        blk.index[i] = k;
        for (int c = 0; c < 3; c++) {
            const float d = e0[c] + dir[c] * (weights[k] / 64.0f) - px[i][c];
            blk.error += d * d;
        }
    }
}

struct BitWriter {
    uint64_t lo = 0, hi = 0;
    int pos = 0;
    void put(uint64_t value, int bits) {
        if (pos < 64) {
            lo |= value << pos;
            if (pos + bits > 64) hi |= value >> (64 - pos);
        } else {
            hi |= value << (pos - 64);
        }
        pos += bits;
    }
};

void encode_block(const float px[16][3], uint8_t *out) {
    // endpoints along the principal axis of the colours
    float mean[3] = {0, 0, 0};
    for (int i = 0; i < 16; i++) for (int c = 0; c < 3; c++) mean[c] += px[i][c];
    for (int c = 0; c < 3; c++) mean[c] /= 16.0f;
    float cov[6] = {0, 0, 0, 0, 0, 0};     // rr rg rb gg gb bb
    for (int i = 0; i < 16; i++) {
        const float r = px[i][0] - mean[0], g = px[i][1] - mean[1], b = px[i][2] - mean[2];
        cov[0] += r * r; cov[1] += r * g; cov[2] += r * b;
        cov[3] += g * g; cov[4] += g * b; cov[5] += b * b;
    }
    // power iteration, started on the channel that varies most
    float v[3] = {cov[0], cov[1], cov[2]};
    if (cov[3] > cov[0] && cov[3] >= cov[5]) { v[0] = cov[1]; v[1] = cov[3]; v[2] = cov[4]; }
    else if (cov[5] > cov[0] && cov[5] > cov[3]) { v[0] = cov[2]; v[1] = cov[4]; v[2] = cov[5]; }
    for (int it = 0; it < 4; it++) {
        const float x = cov[0] * v[0] + cov[1] * v[1] + cov[2] * v[2];
        const float y = cov[1] * v[0] + cov[3] * v[1] + cov[4] * v[2];
        const float z = cov[2] * v[0] + cov[4] * v[1] + cov[5] * v[2];
        const float m = std::max({std::fabs(x), std::fabs(y), std::fabs(z)});
        if (m <= 0.0f) break;
        v[0] = x / m; v[1] = y / m; v[2] = z / m;
    }
    const float len = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    float lo = 0.0f, hi = 0.0f;
    if (len > 0.0f) {
        for (int i = 0; i < 16; i++) {
            float t = 0.0f;
            for (int c = 0; c < 3; c++) t += (px[i][c] - mean[c]) * v[c];
            t /= len;
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
    }
    Block best;
    for (int c = 0; c < 3; c++) {
        best.a[c] = quantize(mean[c] + lo * v[c]);
        best.b[c] = quantize(mean[c] + hi * v[c]);
    }
    choose_indices(px, best);

    // least squares fit of the endpoints to the chosen indices, kept when it is better
    float aa = 0, ab = 0, bb = 0, ap[3] = {0, 0, 0}, bp[3] = {0, 0, 0};
    for (int i = 0; i < 16; i++) {
        const float w = weights[best.index[i]] / 64.0f, u = 1.0f - w;
        aa += u * u; ab += u * w; bb += w * w;
        for (int c = 0; c < 3; c++) { ap[c] += u * px[i][c]; bp[c] += w * px[i][c]; }
    }
    const float det = aa * bb - ab * ab;
    if (det > 1e-4f) {
        Block fit;
        for (int c = 0; c < 3; c++) {
            fit.a[c] = quantize((ap[c] * bb - bp[c] * ab) / det);
            fit.b[c] = quantize((bp[c] * aa - ap[c] * ab) / det);
        }
        choose_indices(px, fit);
        if (fit.error < best.error) best = fit;
    }

    // the first index is stored without its top bit: it has to be in the lower half
    if (best.index[0] > 7) {
        for (int c = 0; c < 3; c++) std::swap(best.a[c], best.b[c]);
        for (int &k : best.index) k = 15 - k;
    }

    BitWriter w;
    w.put(0x03, 5);
    for (int c = 0; c < 3; c++) w.put(best.a[c], 10);
    for (int c = 0; c < 3; c++) w.put(best.b[c], 10);
    w.put(best.index[0], 3);
    for (int i = 1; i < 16; i++) w.put(best.index[i], 4);
    for (int i = 0; i < 8; i++) {
        out[i] = (uint8_t)(w.lo >> (8 * i));
        out[8 + i] = (uint8_t)(w.hi >> (8 * i));
    }
}

// ---- transfer curves --------------------------------------------------------------------------

uint16_t to_half(float f) {
    // 0 <= f < 65504, the range needed here
    if (f < 6.103515625e-05f) return (uint16_t)std::lround(f * 16777216.0f);    // subnormal
    int exp;
    const float m = std::frexp(f, &exp);        // f = m * 2^exp, 0.5 <= m < 1
    return (uint16_t)(((exp + 14) << 10) + std::lround((m * 2.0f - 1.0f) * 1024.0f));
}

// the same curves as hdr_to_light() in mixer.cpp
double nits_of(double v, int trc) {
    if (trc == AVCOL_TRC_SMPTE2084) {
        const double m1 = 2610.0 / 16384.0, m2 = 2523.0 / 4096.0 * 128.0;
        const double c1 = 3424.0 / 4096.0, c2 = 2413.0 / 4096.0 * 32.0, c3 = 2392.0 / 4096.0 * 32.0;
        const double p = std::pow(v, 1.0 / m2);
        const double den = c2 - c3 * p;
        return 10000.0 * std::pow(den > 0.0 ? std::max(p - c1, 0.0) / den : 0.0, 1.0 / m1);
    }
    const double a = 0.17883277, b = 0.28466892, c = 0.55991073;
    const double e = v <= 0.5 ? v * v / 3.0 : (std::exp((v - c) / a) + b) / 12.0;
    return 1000.0 * std::pow(e, 1.2);
}

int sws_space(AVColorSpace space) {
    switch (space) {
        case AVCOL_SPC_BT709: return SWS_CS_ITU709;
        case AVCOL_SPC_SMPTE170M:
        case AVCOL_SPC_BT470BG: return SWS_CS_ITU601;
        default: return SWS_CS_BT2020;      // what HDR video is
    }
}

}   // namespace

bool hap_wants_hdr(const AVCodecParameters *source) {
    if (!source) return false;
    if (source->color_trc != AVCOL_TRC_SMPTE2084 && source->color_trc != AVCOL_TRC_ARIB_STD_B67) return false;
    const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get((AVPixelFormat)source->format);
    return !(desc && (desc->flags & AV_PIX_FMT_FLAG_ALPHA));
}

bool is_hap_stream(const AVCodecParameters *par) {
    return par && (par->codec_id == AV_CODEC_ID_HAP || par->codec_tag == MKTAG('H', 'a', 'p', '7') ||
                   par->codec_tag == MKTAG('H', 'a', 'p', 'H'));
}

static float peak_of(const AVContentLightMetadata *light, const AVMasteringDisplayMetadata *mastering) {
    if (light && light->MaxCLL > 0) return (float)light->MaxCLL;
    if (mastering && mastering->has_luminance) return (float)av_q2d(mastering->max_luminance);
    return 0.0f;
}

float hdr_frame_peak(const AVFrame *frame) {
    const AVFrameSideData *l = av_frame_get_side_data(frame, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL);
    const AVFrameSideData *m = av_frame_get_side_data(frame, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA);
    return peak_of(l ? (const AVContentLightMetadata*)l->data : nullptr,
                   m ? (const AVMasteringDisplayMetadata*)m->data : nullptr);
}

float hdr_stream_peak(const AVCodecParameters *par) {
    const AVPacketSideData *l = av_packet_side_data_get(par->coded_side_data, par->nb_coded_side_data,
                                                        AV_PKT_DATA_CONTENT_LIGHT_LEVEL);
    const AVPacketSideData *m = av_packet_side_data_get(par->coded_side_data, par->nb_coded_side_data,
                                                        AV_PKT_DATA_MASTERING_DISPLAY_METADATA);
    return peak_of(l ? (const AVContentLightMetadata*)l->data : nullptr,
                   m ? (const AVMasteringDisplayMetadata*)m->data : nullptr);
}

// The same for a file: from its container, else from its first picture (HEVC usually only says it there)
static float file_peak(const char *path) {
    float peak = 0.0f;
    AVFormatContext *fmt = nullptr;
    AVCodecContext *dec = nullptr;
    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    if (avformat_open_input(&fmt, path, nullptr, nullptr) >= 0 && avformat_find_stream_info(fmt, nullptr) >= 0) {
        const AVCodec *codec = nullptr;
        const int idx = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (idx >= 0) peak = hdr_stream_peak(fmt->streams[idx]->codecpar);
        if (idx >= 0 && peak <= 0.0f && codec) {
            dec = avcodec_alloc_context3(codec);
            if (avcodec_parameters_to_context(dec, fmt->streams[idx]->codecpar) >= 0 &&
                avcodec_open2(dec, codec, nullptr) >= 0) {
                bool got = false;
                for (int n = 0; !got && n < 500 && av_read_frame(fmt, pkt) >= 0; n++) {
                    if (pkt->stream_index == idx && avcodec_send_packet(dec, pkt) >= 0) {
                        got = avcodec_receive_frame(dec, frame) >= 0;
                    }
                    av_packet_unref(pkt);
                }
                if (got) peak = hdr_frame_peak(frame);
            }
        }
    }
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&dec);
    avformat_close_input(&fmt);
    return peak;
}

HapHdrEncoder::~HapHdrEncoder() {
    sws_freeContext(sws);
}

bool HapHdrEncoder::setup_stream(AVFormatContext *dest, AVStream *stream, const AVCodecParameters *source,
                                 const char *sourcepath) {
    if (!dest || !stream) return false;
    AVCodecParameters *par = stream->codecpar;
    par->codec_type = AVMEDIA_TYPE_VIDEO;
    par->codec_id = AV_CODEC_ID_HAP;
    par->codec_tag = MKTAG('H', 'a', 'p', 'H');
    par->width = source->width;         // the real size: blocks beyond it are never shown
    par->height = source->height;
    par->sample_aspect_ratio = source->sample_aspect_ratio;
    par->color_trc = AVCOL_TRC_LINEAR;
    par->color_primaries = source->color_primaries != AVCOL_PRI_UNSPECIFIED ? source->color_primaries
                                                                             : AVCOL_PRI_BT2020;
    par->color_space = AVCOL_SPC_RGB;
    par->color_range = AVCOL_RANGE_JPEG;
    // the muxer only knows 'Hap1' for this codec id
    dest->strict_std_compliance = FF_COMPLIANCE_UNOFFICIAL;
    // keep the peak brightness (HLG has a fixed one)
    const float peak = (sourcepath && source->color_trc != AVCOL_TRC_ARIB_STD_B67) ? file_peak(sourcepath) : 0.0f;
    if (peak > 0.0f) {
        size_t size = 0;
        AVContentLightMetadata *light = av_content_light_metadata_alloc(&size);
        if (light) {
            light->MaxCLL = (unsigned)std::lround(peak);
            if (!av_packet_side_data_add(&par->coded_side_data, &par->nb_coded_side_data,
                                         AV_PKT_DATA_CONTENT_LIGHT_LEVEL, light, size, 0)) {
                av_free(light);
            }
        }
    }
    return true;
}

bool HapHdrEncoder::encode(const AVFrame *frame, const AVCodecParameters *source, int threads, AVPacket *pkt) {
    // the output keeps the size it was set up with, whatever the source does midway
    const int w = source->width, h = source->height;
    if (w <= 0 || h <= 0) return false;

    int wanted = frame->color_trc != AVCOL_TRC_UNSPECIFIED ? frame->color_trc : source->color_trc;
    if (wanted != AVCOL_TRC_ARIB_STD_B67) wanted = AVCOL_TRC_SMPTE2084;
    if (wanted != trc) {
        trc = wanted;
        lut.resize(65536);
        for (int i = 0; i < 65536; i++) {
            const float linear = (float)(nits_of(i / 65535.0, trc) / 203.0);
            lut[i] = to_half(linear) * 64.0f / 31.0f;
        }
    }

    if (!sws || frame->width != sws_w || frame->height != sws_h || frame->format != sws_format) {
        sws_freeContext(sws);
        sws_w = frame->width;
        sws_h = frame->height;
        sws_format = frame->format;
        // Planar output: FFmpeg's packed RGB48 writer overflows on saturated colours when asked for
        // full chroma interpolation (channels drop to 0, the picture turns violet)
        sws = sws_getContext(sws_w, sws_h, (AVPixelFormat)sws_format, w, h, AV_PIX_FMT_GBRP16LE,
                             SWS_BILINEAR | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, nullptr, nullptr, nullptr);
        if (!sws) return false;
        const AVColorSpace space = frame->colorspace != AVCOL_SPC_UNSPECIFIED ? frame->colorspace : source->color_space;
        const AVColorRange range = frame->color_range != AVCOL_RANGE_UNSPECIFIED ? frame->color_range : source->color_range;
        int *inv_table = nullptr, *table = nullptr;
        int src_range = 0, dst_range = 0, brightness = 0, contrast = 0, saturation = 0;
        sws_getColorspaceDetails(sws, &inv_table, &src_range, &table, &dst_range, &brightness, &contrast, &saturation);
        sws_setColorspaceDetails(sws, sws_getCoefficients(sws_space(space)), range == AVCOL_RANGE_JPEG ? 1 : 0,
                                 table, 1, brightness, contrast, saturation);
    }

    // planes in FFmpeg's order: G, B, R.  Rows padded for the converter's vector writes.
    const size_t stride = (size_t)((w + 31) & ~31);
    const size_t plane = stride * h;
    rgb.resize(plane * 3 + 64);
    uint8_t *planes[4] = {(uint8_t*)rgb.data(), (uint8_t*)(rgb.data() + plane),
                          (uint8_t*)(rgb.data() + 2 * plane), nullptr};
    int strides[4] = {(int)stride * 2, (int)stride * 2, (int)stride * 2, 0};
    if (sws_scale(sws, frame->data, frame->linesize, 0, frame->height, planes, strides) <= 0) return false;

    const int bw = (w + 3) / 4, bh = (h + 3) / 4;
    blocks.resize((size_t)bw * bh * 16);
    auto rows = [&](int from, int to) {
        float px[16][3];
        for (int by = from; by < to; by++) {
            for (int bx = 0; bx < bw; bx++) {
                for (int y = 0; y < 4; y++) {
                    const size_t line = (size_t)std::min(by * 4 + y, h - 1) * stride;
                    for (int x = 0; x < 4; x++) {
                        const size_t i = line + std::min(bx * 4 + x, w - 1);
                        px[y * 4 + x][0] = lut[rgb[2 * plane + i]];     // R
                        px[y * 4 + x][1] = lut[rgb[i]];                 // G
                        px[y * 4 + x][2] = lut[rgb[plane + i]];         // B
                    }
                }
                encode_block(px, blocks.data() + ((size_t)by * bw + bx) * 16);
            }
        }
    };
    threads = std::clamp(threads, 1, bh);
    std::vector<std::thread> workers;
    for (int i = 1; i < threads; i++) workers.emplace_back(rows, bh * i / threads, bh * (i + 1) / threads);
    rows(0, bh / threads);
    for (auto &t : workers) t.join();
    return finish(pkt);
}

bool HapHdrEncoder::setup_recording_stream(AVFormatContext *dest, AVStream *stream, int width, int height) {
    if (!dest || !stream) return false;
    AVCodecParameters *par = stream->codecpar;
    par->codec_type = AVMEDIA_TYPE_VIDEO;
    par->codec_id = AV_CODEC_ID_HAP;
    par->codec_tag = MKTAG('H', 'a', 'p', 'H');
    par->width = width;
    par->height = height;
    par->color_trc = AVCOL_TRC_LINEAR;
    par->color_primaries = AVCOL_PRI_BT709;
    par->color_space = AVCOL_SPC_RGB;
    par->color_range = AVCOL_RANGE_JPEG;
    // the muxer only knows 'Hap1' for this codec id
    dest->strict_std_compliance = FF_COMPLIANCE_UNOFFICIAL;
    return true;
}

static float half_to_float(uint16_t h) {
    const int exp = (h >> 10) & 31, man = h & 1023;
    float v;
    if (exp == 0) v = std::ldexp((float)man, -24);
    else if (exp == 31) v = 65504.0f;           // infinity and NaN: as bright as it gets
    else v = std::ldexp((float)(man + 1024), exp - 25);
    return (h & 0x8000) ? -v : v;
}

bool HapHdrEncoder::encode_half(const uint16_t *rgba, int w, int h, float white, int threads, AVPacket *pkt) {
    if (w <= 0 || h <= 0 || !rgba) return false;
    if (white != lutwhite) {
        lutwhite = white;
        linlut.resize(65536);
        codelut.resize(65536);
        for (int i = 0; i < 65536; i++) {
            const float v = half_to_float((uint16_t)i);
            float lin = 0.0f;
            if (v > 0.0f) {
                const float c = std::min(v, 12.0f);
                lin = (c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f)) * white / 203.0f;
            }
            lin = std::min(lin, 60000.0f);
            linlut[i] = lin;
            codelut[i] = to_half(lin) * 64.0f / 31.0f;
        }
    }

    const int bw = (w + 3) / 4, bh = (h + 3) / 4;
    blocks.resize((size_t)bw * bh * 16);
    auto rows = [&](int from, int to) {
        float px[16][3];
        for (int by = from; by < to; by++) {
            for (int bx = 0; bx < bw; bx++) {
                for (int y = 0; y < 4; y++) {
                    const size_t line = (size_t)std::min(by * 4 + y, h - 1) * w;
                    for (int x = 0; x < 4; x++) {
                        const uint16_t *p = rgba + (line + std::min(bx * 4 + x, w - 1)) * 4;
                        if (p[3] == 0x3C00) {       // opaque
                            px[y * 4 + x][0] = codelut[p[0]];
                            px[y * 4 + x][1] = codelut[p[1]];
                            px[y * 4 + x][2] = codelut[p[2]];
                        } else {
                            const float a = std::clamp(half_to_float(p[3]), 0.0f, 1.0f);
                            for (int c = 0; c < 3; c++) px[y * 4 + x][c] = to_half(linlut[p[c]] * a) * 64.0f / 31.0f;
                        }
                    }
                }
                encode_block(px, blocks.data() + ((size_t)by * bw + bx) * 16);
            }
        }
    };
    threads = std::clamp(threads, 1, bh);
    std::vector<std::thread> workers;
    for (int i = 1; i < threads; i++) workers.emplace_back(rows, bh * i / threads, bh * (i + 1) / threads);
    rows(0, bh / threads);
    for (auto &t : workers) t.join();
    return finish(pkt);
}

bool HapHdrEncoder::finish(AVPacket *pkt) {
    // second stage: Snappy, unless that makes it bigger
    size_t packedsize = snappy_max_compressed_length(blocks.size());
    packed.resize(packedsize);
    const bool snappy = snappy_compress((const char*)blocks.data(), blocks.size(), packed.data(), &packedsize) == SNAPPY_OK
                        && packedsize < blocks.size();
    const size_t size = snappy ? packedsize : blocks.size();
    const char *data = snappy ? packed.data() : (const char*)blocks.data();

    // section header: 24 bit size and type, or zeros, type and a 32 bit size
    const int header = size >= (1u << 24) ? 8 : 4;
    if (av_new_packet(pkt, (int)(size + header)) < 0) return false;
    uint8_t *out = pkt->data;
    const uint32_t s = (uint32_t)size;
    if (header == 4) {
        out[0] = s & 0xFF; out[1] = (s >> 8) & 0xFF; out[2] = (s >> 16) & 0xFF;
    } else {
        out[0] = out[1] = out[2] = 0;
        out[4] = s & 0xFF; out[5] = (s >> 8) & 0xFF; out[6] = (s >> 16) & 0xFF; out[7] = (s >> 24) & 0xFF;
    }
    out[3] = snappy ? 0xB2 : 0xA2;      // BC6H unsigned
    memcpy(out + header, data, size);
    pkt->flags |= AV_PKT_FLAG_KEY;
    return true;
}
