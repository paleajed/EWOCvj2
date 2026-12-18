// Raw video streams (.hevc, .h264, .m2v, ...) carry no timestamps, duration or frame count, and
// everything here that plays or scrubs a video goes by those.  Such a file is repackaged once into
// an MP4 next to it: the compressed pictures are copied as they are, only the timing is added.
#ifndef RAWSTREAM_H
#define RAWSTREAM_H

#include <string>

extern "C" {
#include <libavformat/avformat.h>
}


// An opened input that needs raw_stream_to_mp4().
bool raw_stream_needs_timing(const AVFormatContext *ctx);

// Sets `dst` to "<name>_indexed.mp4" beside `src`, writing it first unless an up to date one is
// there.  Blocks while it works: the file is decoded once to learn the order pictures show in.
bool raw_stream_to_mp4(const std::string &src, std::string &dst);

#endif
