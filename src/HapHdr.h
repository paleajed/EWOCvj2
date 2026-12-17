// Writing Hap HDR ('HapH', BC6H) from HDR (PQ / HLG) video: FFmpeg's hap encoder can't.
//
// What is stored: linear light with 1.0 at SDR reference white (203 nits), in the source's own
// primaries.  Streams are tagged "linear" transfer, which is how playback knows to show them with
// the same HDR -> SDR curve as the original video.
#ifndef HAPHDR_H
#define HAPHDR_H

#include <cstdint>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

// PQ or HLG source without alpha (Hap HDR has none): transcode it to Hap HDR
bool hap_wants_hdr(const AVCodecParameters *source);

// Any Hap stream, including the ones FFmpeg has no codec id for (Hap R, Hap HDR)
bool is_hap_stream(const AVCodecParameters *par);

class HapHdrEncoder {
public:
    ~HapHdrEncoder();

    // Describes the output video stream.  `dest` is told to accept the HapH tag.
    static bool setup_stream(AVFormatContext *dest, AVStream *stream, const AVCodecParameters *source);

    // One decoded picture to one Hap frame.  `pkt` gets data, size and the key flag; timestamps
    // and stream index are the caller's.  `threads` share the block compression.
    bool encode(const AVFrame *frame, const AVCodecParameters *source, int threads, AVPacket *pkt);

private:
    SwsContext *sws = nullptr;
    int sws_w = 0, sws_h = 0, sws_format = -1, trc = -1;
    std::vector<uint16_t> rgb;      // R'G'B' 16 bit, as decoded
    std::vector<float> lut;         // code value -> BC6H endpoint space
    std::vector<uint8_t> blocks;
    std::vector<char> packed;
};

#endif
