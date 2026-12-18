// DxvUnpack - first stage of DXV (Resolume) decoding: the packet is unpacked into the GPU
// block-compressed textures it was made from, without decoding those textures on the CPU.
// yuv_to_texture() in program.cpp does the rest on the GPU.
//
// Ported from FFmpeg's libavcodec/dxv.c and lzf.c (see DxvUnpack.cpp for the notices).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Also carries the Hap variants that need a shader (filled by Layer::get_hap_frame()).
struct DxvFrame {
    enum Kind {
        DXT1,   // tex: BC1 RGB
        DXT5,   // tex: BC3 RGBA, colour premultiplied by alpha
        YCG6,   // tex: BC4 luma;              ctex: BC5 Co/Cg at half size
        YG10,   // tex: BC5 luma/alpha;        ctex: BC5 Co/Cg at half size
        HAPQ,   // tex: BC3 scaled YCoCg
        HAPQA,  // tex: BC3 scaled YCoCg;      ctex: BC4 alpha
        HAPA,   // tex: BC4 alpha only
        BC7,    // tex: BC7 RGBA (Hap R)
        BC6U,   // tex: BC6H unsigned float (Hap HDR)
        BC6S    // tex: BC6H signed float (Hap HDR)
    };
    bool hdrMap = false;    // BC6*: linear light made from HDR video (HapHdr.h), tone map it
    bool wideGamut = false; // ... which is in BT.2020 primaries
    float peak = 1000.0f;   // ... and reaches this many nits
    Kind kind = DXT1;
    int width = 0;          // picture size
    int height = 0;
    int codedWidth = 0;     // size of the textures (width aligned to 16, height to 4)
    int codedHeight = 0;
    std::vector<uint8_t> tex;
    std::vector<uint8_t> ctex;
    size_t texSize = 0;     // bytes of tex / ctex that make up the texture (the vectors are padded)
    size_t ctexSize = 0;
};

// Unpacks one video packet.  `data` must be followed by at least 8 readable bytes (FFmpeg packets
// are padded).  Returns false for data that can't be handled; FFmpeg's own decoder can then try.
bool dxv_unpack(const uint8_t *data, size_t size, int width, int height, DxvFrame &out);
