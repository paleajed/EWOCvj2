#include "RawStream.h"
#include "HwDecode.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <vector>

namespace fs = std::filesystem;

namespace {

// An input positioned before its first packet, and the video stream in it
struct Input {
    AVFormatContext *ctx = nullptr;
    AVPacket *pkt = av_packet_alloc();
    int stream = -1;

    bool open(const std::string &path) {
        if (avformat_open_input(&ctx, path.c_str(), nullptr, nullptr) < 0) return false;
        if (avformat_find_stream_info(ctx, nullptr) < 0) return false;
        stream = av_find_best_stream(ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        return pkt && stream >= 0;
    }
    bool next() {
        while (av_read_frame(ctx, pkt) >= 0) {
            if (pkt->stream_index == stream) return true;
            av_packet_unref(pkt);
        }
        return false;
    }
    ~Input() {
        av_packet_free(&pkt);
        avformat_close_input(&ctx);
    }
};

// Decodes the whole file with each packet's number as its timestamp: the numbers come back in the
// order the pictures are shown.  Packets that yield no picture are left out.
bool display_order(const std::string &path, std::vector<int64_t> &order, int64_t &packets,
                   AVRational &rate) {
    Input in;
    if (!in.open(path)) return false;
    AVStream *st = in.ctx->streams[in.stream];
    const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec) return false;
    AVCodecContext *dec = avcodec_alloc_context3(codec);
    AVFrame *frame = av_frame_alloc();
    bool ok = dec && frame && avcodec_parameters_to_context(dec, st->codecpar) >= 0;
    if (ok) {
        dec->thread_count = 0;
        // only the order matters, not what the pictures look like
        dec->skip_loop_filter = AVDISCARD_ALL;
        hw_decode_attach(dec, codec);
        ok = avcodec_open2(dec, codec, nullptr) >= 0;
    }
    if (ok) {
        auto drain = [&]() {
            while (avcodec_receive_frame(dec, frame) >= 0) {
                if (frame->pts != AV_NOPTS_VALUE) order.push_back(frame->pts);
                av_frame_unref(frame);
            }
        };
        packets = 0;
        while (in.next()) {
            in.pkt->pts = in.pkt->dts = packets++;
            avcodec_send_packet(dec, in.pkt);
            av_packet_unref(in.pkt);
            drain();
        }
        avcodec_send_packet(dec, nullptr);
        drain();
        // the rate written in the stream itself, else what the demuxer worked out
        rate = dec->framerate;
        if (rate.num <= 0 || rate.den <= 0) rate = st->r_frame_rate;
        if (rate.num <= 0 || rate.den <= 0) rate = {25, 1};
    }
    av_frame_free(&frame);
    avcodec_free_context(&dec);
    return ok && !order.empty();
}

bool write_mp4(const std::string &src, const std::string &dst, const std::vector<int64_t> &order,
               int64_t packets, AVRational rate) {
    // shown[p]: position on screen of packet p, -1 when it has none
    std::vector<int64_t> shown(packets, -1);
    for (size_t i = 0; i < order.size(); i++) {
        if (order[i] >= 0 && order[i] < packets) shown[order[i]] = (int64_t)i;
    }
    // how far decoding has to run ahead of showing, so that no picture is due before it is decoded
    int64_t delay = 0, written = 0;
    for (int64_t p = 0; p < packets; p++) {
        if (shown[p] < 0) continue;
        delay = std::max(delay, written - shown[p]);
        written++;
    }

    Input in;
    if (!in.open(src)) return false;
    AVFormatContext *out = nullptr;
    if (avformat_alloc_output_context2(&out, nullptr, "mp4", dst.c_str()) < 0) return false;
    AVStream *ist = in.ctx->streams[in.stream];
    AVStream *ost = avformat_new_stream(out, nullptr);
    bool ok = ost && avcodec_parameters_copy(ost->codecpar, ist->codecpar) >= 0;
    if (ok) {
        ost->codecpar->codec_tag = 0;
        ost->time_base = av_inv_q(rate);
        ost->avg_frame_rate = rate;
        ok = avio_open(&out->pb, dst.c_str(), AVIO_FLAG_WRITE) >= 0 && avformat_write_header(out, nullptr) >= 0;
    }
    if (ok) {
        const AVRational tick = av_inv_q(rate);     // one frame
        int64_t p = 0, n = 0;
        while (ok && in.next()) {
            if (p < packets && shown[p] >= 0) {
                AVPacket *pkt = in.pkt;
                pkt->pts = av_rescale_q(shown[p], tick, ost->time_base);
                pkt->dts = av_rescale_q(n - delay, tick, ost->time_base);
                pkt->duration = av_rescale_q(1, tick, ost->time_base);
                pkt->stream_index = 0;
                pkt->pos = -1;
                ok = av_interleaved_write_frame(out, pkt) >= 0;
                n++;
            }
            av_packet_unref(in.pkt);
            p++;
        }
        ok = av_write_trailer(out) >= 0 && ok;
    }
    if (out->pb) avio_closep(&out->pb);
    avformat_free_context(out);
    return ok;
}

}   // namespace

bool raw_stream_needs_timing(const AVFormatContext *ctx) {
    if (!ctx || !ctx->iformat || !(ctx->iformat->flags & AVFMT_NOTIMESTAMPS)) return false;
    for (unsigned i = 0; i < ctx->nb_streams; i++) {
        const AVCodecID id = ctx->streams[i]->codecpar->codec_id;
        if (id == AV_CODEC_ID_HEVC || id == AV_CODEC_ID_H264 || id == AV_CODEC_ID_VVC ||
            id == AV_CODEC_ID_MPEG1VIDEO || id == AV_CODEC_ID_MPEG2VIDEO || id == AV_CODEC_ID_MPEG4) {
            return true;
        }
    }
    return false;
}

bool raw_stream_to_mp4(const std::string &src, std::string &dst) {
    // one at a time: layers, thumbnails and previews can ask for the same file together
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);

    const fs::path from(reinterpret_cast<const char8_t*>(src.c_str()));     // the app's paths are UTF-8
    fs::path to = from;
    to.replace_extension();
    to += "_indexed.mp4";
    dst = std::string(reinterpret_cast<const char*>(to.u8string().c_str()));

    std::error_code ec, ec2;
    const auto have = fs::last_write_time(to, ec);
    const auto want = fs::last_write_time(from, ec2);
    if (!ec && !ec2 && have >= want) return true;

    printf("adding timing to raw stream %s ...\n", src.c_str());
    std::vector<int64_t> order;
    int64_t packets = 0;
    AVRational rate = {25, 1};
    if (!display_order(src, order, packets, rate)) return false;

    // under a temporary name, so that a half written file is never taken for a finished one
    fs::path part = to;
    part += ".part";
    const std::string partname(reinterpret_cast<const char*>(part.u8string().c_str()));
    if (!write_mp4(src, partname, order, packets, rate)) {
        fs::remove(part, ec);
        printf("could not write %s (is the folder writable?)\n", dst.c_str());
        return false;
    }
    fs::rename(part, to, ec);
    if (ec) {
        fs::remove(part, ec);
        return false;
    }
    printf("wrote %s (%zu frames at %.3f fps)\n", dst.c_str(), order.size(), av_q2d(rate));
    return true;
}
