// Hardware video decoding through FFmpeg's hwaccels: D3D11VA / DXVA2 (Windows), VideoToolbox
// (macOS), VAAPI / NVDEC (Linux).  Covers what the GPU's video block supports of H.264, HEVC, VP9,
// AV1, MPEG-2, VC-1, ...; everything else keeps decoding on the CPU.
#ifndef HWDECODE_H
#define HWDECODE_H

extern "C" {
#include <libavcodec/avcodec.h>
}

// Call between avcodec_parameters_to_context() and avcodec_open2().  Returns false when there is
// nothing to use for this codec; the context then decodes in software as before.  Streams the
// hardware turns out not to handle (profile, size, bit depth) fall back to software by themselves.
bool hw_decode_attach(AVCodecContext *ctx, const AVCodec *codec);

// If `frame` is in GPU memory, replace it by a copy in system memory (NV12, P010, ...) with the
// same timestamps and colour properties.  Software frames are left alone.  False if the copy
// failed; `frame` is then unchanged.
bool hw_decode_download(AVFrame *frame);

#endif
