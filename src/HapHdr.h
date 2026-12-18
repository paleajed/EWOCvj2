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

// Peak brightness in nits as the file states it (MaxCLL, else the mastering display's maximum),
// 0 when it says nothing
float hdr_frame_peak(const AVFrame *frame);
float hdr_stream_peak(const AVCodecParameters *par);

// PQ or HLG source without alpha (Hap HDR has none): transcode it to Hap HDR
bool hap_wants_hdr(const AVCodecParameters *source);

// Any Hap stream, including the ones FFmpeg has no codec id for (Hap R, Hap HDR)
bool is_hap_stream(const AVCodecParameters *par);

class HapHdrEncoder {
public:
    ~HapHdrEncoder();

    // Describes the output video stream.  `dest` is told to accept the HapH tag.  The peak brightness
    // of `sourcepath` is written into it, so that playback tone maps like the original.
    static bool setup_stream(AVFormatContext *dest, AVStream *stream, const AVCodecParameters *source,
                             const char *sourcepath);

    // One decoded picture to one Hap frame.  `pkt` gets data, size and the key flag; timestamps
    // and stream index are the caller's.  `threads` share the block compression.
    bool encode(const AVFrame *frame, const AVCodecParameters *source, int threads, AVPacket *pkt);

    // Recordings of the HDR pipeline.  The stream holds linear light in BT.709 primaries (what the program works in).
    static bool setup_recording_stream(AVFormatContext *dest, AVStream *stream, int width, int height);

    // One picture of the HDR pipeline to one Hap frame: `rgba` is w x h half floats RGBA, rows as they come
    // from glReadPixels, in the working space (sRGB curve continued above 1.0).  1.0 there is `white` nits,
    // which is stored as white / 203 (the unit of the file).  Alpha is not stored: the colours are multiplied by it.
    bool encode_half(const uint16_t *rgba, int w, int h, float white, int threads, AVPacket *pkt);

private:
    bool finish(AVPacket *pkt);     // blocks -> Snappy -> packet
    std::vector<float> linlut;      // half float bits -> linear light in file units
    std::vector<float> codelut;     // ... in BC6H endpoint space
    float lutwhite = -1.0f;
    SwsContext *sws = nullptr;
    int sws_w = 0, sws_h = 0, sws_format = -1, trc = -1;
    std::vector<uint16_t> rgb;      // R'G'B' 16 bit, as decoded
    std::vector<float> lut;         // code value -> BC6H endpoint space
    std::vector<uint8_t> blocks;
    std::vector<char> packed;
};

#endif
