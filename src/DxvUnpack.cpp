/*
 * DXV unpacking, ported from FFmpeg (libavcodec/dxv.c, libavcodec/lzf.c)
 *
 * Resolume DXV decoder
 * Copyright (C) 2015 Vittorio Giovara <vittorio.giovara@gmail.com>
 * Copyright (C) 2018 Paul B Mahol
 *
 * lzf decompression algorithm
 * Copyright (c) 2015 Luca Barbato
 *
 * The original code is free software; you can redistribute it and/or modify it under the terms of
 * the GNU Lesser General Public License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.  It is distributed WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE.  See the GNU Lesser General Public License for more details.
 */
#include "DxvUnpack.h"

#include <algorithm>
#include <cstring>

namespace {

const size_t PAD = 64;      // the decompressors may write a few bytes past a texture before noticing

inline uint32_t rl16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
inline uint32_t rl32(const uint8_t *p) { return rl16(p) | (rl16(p + 2) << 16); }
inline void wl16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void wl32(uint8_t *p, uint32_t v) { wl16(p, v); wl16(p + 2, v >> 16); }

// same overrun behaviour as FFmpeg's GetByteContext: short reads return 0 and go to the end
struct Bytes {
    const uint8_t *start, *p, *end;
    Bytes(const uint8_t *data, size_t size) : start(data), p(data), end(data + size) {}
    size_t left() const { return (size_t)(end - p); }
    size_t tell() const { return (size_t)(p - start); }
    uint32_t byte() { if (left() < 1) return 0; return *p++; }
    uint32_t peek() const { return left() < 1 ? 0 : *p; }
    uint32_t le16() { if (left() < 2) { p = end; return 0; } uint32_t v = rl16(p); p += 2; return v; }
    uint32_t le32() { if (left() < 4) { p = end; return 0; } uint32_t v = rl32(p); p += 4; return v; }
    size_t read(uint8_t *dst, size_t n) { n = std::min(n, left()); memcpy(dst, p, n); p += n; return n; }
    void skip(size_t n) { p += std::min(n, left()); }
    void seek(size_t pos) { p = start + std::min(pos, (size_t)(end - start)); }
};

// ---- DXT1 / DXT5 ----------------------------------------------------------------------------

/* This scheme addresses already decoded elements depending on 2-bit status:
 *   0 -> copy new element
 *   1 -> copy one element from position -x
 *   2 -> copy one element from position -(get_byte() + 2) * x
 *   3 -> copy one element from position -(get_16le() + 0x102) * x
 * x is always 2 for dxt1 and 4 for dxt5. */
struct Ops {
    uint32_t value = 0, op = 0;
    int state = 0;
    int64_t idx = 0;

    bool refill(Bytes &b) {
        if (state == 0) {
            if (b.left() < 4) return false;
            value = b.le32();
            state = 16;
        }
        op = value & 0x3;
        value >>= 2;
        state--;
        return true;
    }

    bool checkpoint(Bytes &b, int x, int64_t pos) {
        if (!refill(b)) return false;
        switch (op) {
            case 1: idx = x; break;
            case 2: idx = (int64_t)(b.byte() + 2) * x; if (idx > pos) return false; break;
            case 3: idx = (int64_t)(b.le16() + 0x102) * x; if (idx > pos) return false; break;
            default: break;
        }
        return true;
    }
};

bool unpack_dxt1(Bytes &b, uint8_t *tex, size_t tex_size) {
    const int64_t n = (int64_t)(tex_size / 4);
    if (n < 2) return false;
    int64_t pos = 2;
    Ops o;

    auto from_back = [&]() {
        if (o.idx <= 0 || o.idx > pos) return false;
        wl32(tex + 4 * pos, rl32(tex + 4 * (pos - o.idx)));
        pos++;
        return true;
    };
    auto literal_or_back = [&]() {
        if (!o.checkpoint(b, 2, pos)) return false;
        if (o.op) return from_back();
        wl32(tex + 4 * pos, b.le32());
        pos++;
        return true;
    };

    wl32(tex, b.le32());
    wl32(tex + 4, b.le32());

    while (pos + 2 <= n) {
        if (!o.checkpoint(b, 2, pos)) return false;
        if (o.op) {
            if (!from_back() || !from_back()) return false;
        } else {
            if (!literal_or_back() || !literal_or_back()) return false;
        }
    }
    return true;
}

bool unpack_dxt5(Bytes &b, uint8_t *tex, size_t tex_size) {
    const int64_t n = (int64_t)(tex_size / 4);
    if (n < 4) return false;
    int64_t pos = 4;
    int64_t run = 0;
    Ops o;

    auto copy_back = [&](int64_t back) {
        wl32(tex + 4 * pos, rl32(tex + 4 * (pos - back)));
        pos++;
    };
    auto valid_back = [&]() {
        return o.idx > 0 && o.idx <= pos && (pos - o.idx) + 2 <= n;
    };

    for (int i = 0; i < 4; i++) wl32(tex + 4 * i, b.le32());

    while (pos + 2 <= n) {
        if (run) {
            run--;
            copy_back(4);
            copy_back(4);
        } else {
            if (b.left() < 1) return false;
            if (o.state == 0) {
                o.value = b.le32();
                o.state = 16;
            }
            o.op = o.value & 0x3;
            o.value >>= 2;
            o.state--;

            if (o.op == 0) {
                /* Long copy */
                int64_t check = (int64_t)b.byte() + 1;
                if (check == 256) {
                    uint32_t probe;
                    do {
                        probe = b.le16();
                        check += probe;
                    } while (probe == 0xFFFF);
                }
                while (check && pos + 4 <= n) {
                    for (int i = 0; i < 4; i++) copy_back(4);
                    check--;
                }
                continue;   /* restart (or exit) the loop */
            } else if (o.op == 1) {
                /* Load new run value */
                run = b.byte();
                if (run == 255) {
                    uint32_t probe;
                    do {
                        probe = b.le16();
                        run += probe;
                    } while (probe == 0xFFFF);
                }
                copy_back(4);
                copy_back(4);
            } else if (o.op == 2) {
                /* Copy two dwords from a previous index */
                o.idx = 8 + 4 * (int64_t)b.le16();
                if (!valid_back()) return false;
                copy_back(o.idx);
                copy_back(o.idx);
            } else {
                /* Copy two dwords from input */
                for (int i = 0; i < 2; i++) {
                    wl32(tex + 4 * pos, b.le32());
                    pos++;
                }
            }
        }

        if (!o.checkpoint(b, 4, pos)) return false;
        if (pos + 2 > n) return false;

        if (o.op) {
            if (!valid_back()) return false;
            copy_back(o.idx);
            copy_back(o.idx);
        } else {
            for (int i = 0; i < 2; i++) {
                if (!o.checkpoint(b, 4, pos)) return false;
                if (o.op) {
                    if (o.idx <= 0 || o.idx > pos) return false;
                    copy_back(o.idx);
                } else {
                    wl32(tex + 4 * pos, b.le32());
                    pos++;
                }
            }
        }
    }
    return true;
}

// ---- old DXV: LZF ----------------------------------------------------------------------------

bool unpack_lzf(Bytes &b, uint8_t *dst, size_t capacity) {
    size_t len = 0;
    while (b.left() > 2) {
        uint32_t s = b.byte();
        if (s < 32) {
            s++;
            if (s > capacity - len || b.read(dst + len, s) != s) return false;
            len += s;
        } else {
            size_t l = 2 + (s >> 5);
            size_t off = ((s & 0x1f) << 8) + 1;
            if (l == 7 + 2) l += b.byte();
            off += b.byte();
            if (off > len || l > capacity - len) return false;
            for (size_t i = 0; i < l; i++, len++) dst[len] = dst[len - off];    // may overlap
        }
    }
    return true;
}

// ---- DXV3 high quality (YCG6 / YG10) ---------------------------------------------------------

struct OpcodeEntry {
    int16_t next;
    uint8_t val1;
    uint8_t val2;
};

bool fill_ltable(Bytes &b, uint32_t *table, int &nb_elements) {
    unsigned half = 512, bits = 1023, left = 1024;
    int counter = 0, rshift = 10, lshift = 30;

    uint32_t mask = b.le32() >> 2;
    while (left) {
        if (counter >= 256) return false;
        unsigned value = bits & mask;
        if (value > left) return false;
        left -= value;
        mask >>= rshift;
        lshift -= rshift;
        table[counter++] = value;
        if (lshift < 16) {
            if (b.left() == 0 || lshift < 0) return false;
            mask += b.le16() << lshift;
            lshift += 16;
        }
        if (left < half) {
            half >>= 1;
            bits >>= 1;
            rshift--;
        }
    }

    while (counter > 0 && !table[counter - 1]) counter--;
    if (counter <= 0) return false;
    nb_elements = counter;
    if (counter < 256) memset(&table[counter], 0, 4 * (256 - counter));

    if (lshift >= 16) b.seek(b.tell() >= 2 ? b.tell() - 2 : 0);
    return true;
}

bool fill_optable(const uint32_t *table0, OpcodeEntry *table1, int nb_elements) {
    uint32_t table2[256] = { 0 };
    unsigned x = 0;
    int k = 0;

    table2[0] = table0[0];
    for (int i = 0; i < nb_elements - 1; i++) table2[i + 1] = table0[i + 1] + table2[i];

    if (!table2[0]) {
        do {
            k++;
        } while (k < 255 && !table2[k]);
    }

    uint32_t j = 2;
    for (int i = 1024; i > 0; i--) {
        for (table1[x].val1 = (uint8_t)k; k < 256 && j > table2[k]; k++) {}
        x = (x - 383) & 0x3FF;
        j++;
    }

    memcpy(table2, table0, 4 * nb_elements);

    for (int i = 0; i < 1024; i++) {
        int val0 = table1[i].val1;
        uint32_t val1 = table2[val0];
        table2[val0]++;
        if (!val1) return false;
        unsigned high = 0;
        while (val1 >> (high + 1)) high++;
        if (high > 10) return false;
        table1[i].val2 = (uint8_t)(10 - high);
        table1[i].next = (int16_t)((int)(val1 << table1[i].val2) - 1024);
    }
    return true;
}

bool get_opcodes(Bytes &b, const uint32_t *table, uint8_t *dst, size_t op_size, int nb_elements) {
    OpcodeEntry optable[1024];
    if (!fill_optable(table, optable, nb_elements)) return false;

    // the stream is read backwards from its end; src is taken before the size field is consumed
    // (as in FFmpeg)
    const uint8_t *src = b.p;
    int64_t size_in_bits = b.le32();
    int64_t end = ((size_in_bits + 7) >> 3) - 4;
    if (end <= 0 || end > 0x7FFFFFFF || (int64_t)b.left() < end) return false;
    const uint32_t endoffset = (uint32_t)end;

    uint32_t offset = endoffset;
    uint32_t next = rl32(src + endoffset);
    int rshift = (int)((((size_in_bits & 0xFF) - 1) & 7) + 15);
    int lshift = 32 - rshift;
    int idx = (next >> rshift) & 0x3FF;
    for (size_t i = 0; i < op_size; i++) {
        dst[i] = optable[idx].val1;
        int val = optable[idx].val2;
        int sum = val + lshift;
        uint32_t x = (next << lshift) >> 1 >> (31 - val);
        uint32_t newoffset = offset - (sum >> 3);
        lshift = sum & 7;
        idx = (int)x + optable[idx].next;
        offset = newoffset;
        if (offset > endoffset || idx < 0 || idx > 1023) return false;
        next = rl32(src + offset);
    }

    b.skip((size_t)end);
    return true;
}

// returns the number of bytes used, or -1
int64_t unpack_opcodes(Bytes &b, uint8_t *dst, size_t op_size) {
    size_t pos = b.tell();
    int flag = b.peek();

    if ((flag & 3) == 0) {
        b.skip(1);
        if (b.read(dst, op_size) != op_size) return -1;
    } else if ((flag & 3) == 1) {
        b.skip(1);
        memset(dst, (int)b.byte(), op_size);
    } else {
        uint32_t table[256];
        int elements = 0;
        if (!fill_ltable(b, table, elements)) return -1;
        if (!get_opcodes(b, table, dst, op_size, elements)) return -1;
    }
    return (int64_t)(b.tell() - pos);
}

inline uint32_t h16(const uint8_t *p) { return (0x9E3779B1u * rl16(p)) >> 24; }
inline uint32_t h24(const uint8_t *p) { return (0x9E3779B1u * (rl32(p) & 0xFFFFFFu)) >> 24; }

// state of one opcode stream (writes 8-byte texture blocks)
struct Cgo {
    const uint8_t *ops = nullptr;
    size_t op_size = 0;
    size_t oi = 0;
    int64_t state = 0;
    uint8_t *tab0[256] = { nullptr };    // blocks seen before, by hash of their first 2 bytes
    uint8_t *tab1[256] = { nullptr };    // ... and by hash of bytes 2..4
};

// one block; offset is the distance to the other plane's block (8 for two interleaved planes)
bool cgo(Bytes &b, const uint8_t *tex, size_t tex_size, Cgo &c, uint8_t *&dst, int offset) {
    const int64_t stride = 8 + offset;
    uint8_t *t0, *t1, *t3;

    auto copy_previous = [&]() {
        wl32(dst, rl32(dst - stride));
        wl32(dst + 4, rl32(dst + 4 - stride));
    };
    // a block `n` strides back, n read from the stream
    auto back = [&](uint8_t *&ptr) {
        int64_t v = stride * ((int64_t)b.le16() + 1);
        if (v > dst - tex) return false;
        ptr = dst - v;
        return true;
    };
    auto lookup = [&](uint8_t *(&tab)[256], uint8_t *&ptr) {
        ptr = tab[b.byte()];
        return ptr != nullptr;
    };
    auto note0 = [&]() { c.tab0[h16(dst)] = dst; };
    auto note1 = [&]() { c.tab1[h24(dst + 2)] = dst + 2; };
    auto put3 = [&](uint8_t *to, const uint8_t *from) { wl16(to, rl16(from)); to[2] = from[2]; };

    if (c.state <= 0) {
        if (c.oi >= c.op_size) return false;
        int opcode = c.ops[c.oi++];
        switch (opcode) {
            case 0: {
                int64_t v = b.byte();
                if (v == 255) {
                    uint32_t probe;
                    do {
                        if (b.left() == 0) return false;
                        probe = b.le16();
                        v += probe;
                    } while (probe == 0xFFFF);
                }
                copy_previous();
                c.state = v + 3;    // this block is one of the v + 4
                break;
            }
            case 1:
                copy_previous();
                break;
            case 2: {
                if (!back(t0)) return false;
                uint32_t v = rl32(t0);
                wl32(dst, v);
                wl32(dst + 4, rl32(t0 + 4));
                c.tab0[(0x9E3779B1u * (v & 0xFFFF)) >> 24] = dst;
                note1();
                break;
            }
            case 3:
                wl32(dst, b.le32());
                wl32(dst + 4, b.le32());
                note0();
                note1();
                break;
            case 4:
                if (!lookup(c.tab1, t3)) return false;
                wl16(dst, b.le16());
                put3(dst + 2, t3);
                wl16(dst + 5, b.le16());
                dst[7] = (uint8_t)b.byte();
                note0();
                break;
            case 5:
                if (!lookup(c.tab1, t3)) return false;
                wl16(dst, b.le16());
                wl16(dst + 2, b.le16());
                dst[4] = (uint8_t)b.byte();
                put3(dst + 5, t3);
                note0();
                note1();
                break;
            case 6:
                if (!lookup(c.tab1, t0) || !lookup(c.tab1, t1)) return false;
                wl16(dst, b.le16());
                put3(dst + 2, t0);
                put3(dst + 5, t1);
                note0();
                break;
            case 7:
                if (!back(t0)) return false;
                wl16(dst, b.le16());
                wl16(dst + 2, rl16(t0 + 2));
                wl32(dst + 4, rl32(t0 + 4));
                note0();
                note1();
                break;
            case 8:
                if (!lookup(c.tab0, t1)) return false;
                wl16(dst, rl16(t1));
                wl16(dst + 2, b.le16());
                wl32(dst + 4, b.le32());
                note1();
                break;
            case 9:
                if (!lookup(c.tab0, t1) || !lookup(c.tab1, t3)) return false;
                wl16(dst, rl16(t1));
                put3(dst + 2, t3);
                wl16(dst + 5, b.le16());
                dst[7] = (uint8_t)b.byte();
                note1();
                break;
            case 10:
                if (!lookup(c.tab0, t1) || !lookup(c.tab1, t3)) return false;
                wl16(dst, rl16(t1));
                wl16(dst + 2, b.le16());
                dst[4] = (uint8_t)b.byte();
                put3(dst + 5, t3);
                note1();
                break;
            case 11:
                if (!lookup(c.tab0, t0) || !lookup(c.tab1, t3) || !lookup(c.tab1, t1)) return false;
                wl16(dst, rl16(t0));
                put3(dst + 2, t3);
                put3(dst + 5, t1);
                break;
            case 12:
                if (!lookup(c.tab0, t1) || !back(t0)) return false;
                wl16(dst, rl16(t1));
                wl16(dst + 2, rl16(t0 + 2));
                wl32(dst + 4, rl32(t0 + 4));
                note1();
                break;
            case 13:
                wl16(dst, rl16(dst - stride));
                wl16(dst + 2, b.le16());
                wl32(dst + 4, b.le32());
                note1();
                break;
            case 14:
                if (!lookup(c.tab1, t3)) return false;
                wl16(dst, rl16(dst - stride));
                put3(dst + 2, t3);
                wl16(dst + 5, b.le16());
                dst[7] = (uint8_t)b.byte();
                note1();
                break;
            case 15:
                if (!lookup(c.tab1, t3)) return false;
                wl16(dst, rl16(dst - stride));
                wl16(dst + 2, b.le16());
                dst[4] = (uint8_t)b.byte();
                put3(dst + 5, t3);
                note1();
                break;
            case 16:
                if (!lookup(c.tab1, t3) || !lookup(c.tab1, t1)) return false;
                wl16(dst, rl16(dst - stride));
                put3(dst + 2, t3);
                put3(dst + 5, t1);
                break;
            case 17:
                if (!back(t0)) return false;
                wl16(dst, rl16(dst - stride));
                wl16(dst + 2, rl16(t0 + 2));
                wl32(dst + 4, rl32(t0 + 4));
                note1();
                break;
            default:
                break;
        }
    } else {
        copy_previous();
        c.state--;
    }

    if ((size_t)(dst - tex) + 8 > tex_size) return false;
    dst += 8;
    return true;
}

// two interleaved planes (Co/Cg, or Y/alpha)
bool unpack_cocg(Bytes &b, uint8_t *tex, size_t tex_size, uint8_t *ops0, size_t max0,
                 uint8_t *ops1, size_t max1) {
    size_t op_offset = b.le32();
    size_t op_size0 = b.le32();
    size_t op_size1 = b.le32();
    size_t data_start = b.tell();

    if (op_offset < 12 || op_offset - 12 > b.left() || tex_size < 16) return false;
    b.skip(op_offset - 12);
    if (op_size0 > max0) return false;
    int64_t skip0 = unpack_opcodes(b, ops0, op_size0);
    if (skip0 < 0 || op_size1 > max1) return false;
    int64_t skip1 = unpack_opcodes(b, ops1, op_size1);
    if (skip1 < 0) return false;
    b.seek(data_start);

    for (int i = 0; i < 4; i++) wl32(tex + 4 * i, b.le32());

    Cgo c0, c1;
    c0.ops = ops0;
    c0.op_size = op_size0;
    c1.ops = ops1;
    c1.op_size = op_size1;
    c0.tab0[h16(tex)] = tex;
    c0.tab1[h24(tex + 2)] = tex + 2;
    c1.tab0[h16(tex + 8)] = tex + 8;
    c1.tab1[h24(tex + 10)] = tex + 10;

    uint8_t *dst = tex + 16;
    while (dst + 10 < tex + tex_size) {
        if (!cgo(b, tex, tex_size, c0, dst, 8) || !cgo(b, tex, tex_size, c1, dst, 8)) return false;
    }

    b.seek(data_start - 12 + op_offset + (size_t)skip0 + (size_t)skip1);
    return true;
}

// a single plane (Y)
bool unpack_yo(Bytes &b, uint8_t *tex, size_t tex_size, uint8_t *ops, size_t max_ops) {
    size_t op_offset = b.le32();
    size_t op_size = b.le32();
    size_t data_start = b.tell();

    if (op_offset < 8 || op_offset - 8 > b.left() || tex_size < 8) return false;
    b.skip(op_offset - 8);
    if (op_size > max_ops) return false;
    int64_t skip = unpack_opcodes(b, ops, op_size);
    if (skip < 0) return false;
    b.seek(data_start);

    wl32(tex, b.le32());
    wl32(tex + 4, b.le32());

    Cgo c;
    c.ops = ops;
    c.op_size = op_size;
    c.tab0[h16(tex)] = tex;
    c.tab1[h24(tex + 2)] = tex + 2;

    uint8_t *dst = tex + 8;
    while (dst < tex + tex_size) {
        if (!cgo(b, tex, tex_size, c, dst, 0)) return false;
    }

    b.seek(data_start + op_offset + (size_t)skip - 8);
    return true;
}

constexpr uint32_t betag(char a, char b, char c, char d) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | (uint32_t)d;
}

}   // namespace

bool dxv_unpack(const uint8_t *data, size_t size, int width, int height, DxvFrame &out) {
    if (!data || size < 12 || width <= 0 || height <= 0 || width > 16384 || height > 16384) return false;

    Bytes b(data, size);
    const int cw = (width + 15) & ~15;
    const int ch = (height + 3) & ~3;
    if (ch / 2 / 4 < 1) return false;

    bool raw = false, lzf = false;
    size_t payload = 0;
    uint32_t tag = b.le32();
    if (tag == betag('D', 'X', 'T', '1')) out.kind = DxvFrame::DXT1;
    else if (tag == betag('D', 'X', 'T', '5')) out.kind = DxvFrame::DXT5;
    else if (tag == betag('Y', 'C', 'G', '6')) out.kind = DxvFrame::YCG6;
    else if (tag == betag('Y', 'G', '1', '0')) out.kind = DxvFrame::YG10;
    else {
        // the old format has no real header, just size and type
        payload = tag & 0x00FFFFFF;
        uint32_t old_type = tag >> 24;
        if (!old_type) return false;
        raw = (old_type & 0x80) != 0;
        lzf = !raw;
        if (old_type & 0x40) out.kind = DxvFrame::DXT5;
        else if ((old_type & 0x20) || (int)(old_type & 0x0F) - 1 == 1) out.kind = DxvFrame::DXT1;
        else return false;
    }

    if (!raw && !lzf) {     // new header, 12 bytes
        b.byte();           // major version
        b.byte();           // minor version
        raw = b.byte() != 0;    // the encoder stores the texture as is when packing doesn't help
        b.byte();           // unknown
        payload = b.le32();
    }
    if (payload != b.left()) return false;

    const bool hq = (out.kind == DxvFrame::YCG6 || out.kind == DxvFrame::YG10);
    const size_t blocks = (size_t)(cw / 4) * (ch / 4);
    out.width = width;
    out.height = height;
    out.codedWidth = cw;
    out.codedHeight = ch;
    out.texSize = blocks * ((out.kind == DxvFrame::DXT1 || out.kind == DxvFrame::YCG6) ? 8 : 16);
    out.tex.resize(out.texSize + PAD);

    if (!hq) {
        out.ctexSize = 0;
        uint8_t *tex = out.tex.data();
        if (raw) return b.read(tex, out.texSize) == out.texSize;
        if (lzf) return unpack_lzf(b, tex, out.texSize);
        if (out.kind == DxvFrame::DXT1) return unpack_dxt1(b, tex, out.texSize);
        return unpack_dxt5(b, tex, out.texSize);
    }

    if (raw) return false;      // unknown layout for the chroma part: leave it to FFmpeg

    // chroma texture: half size, so its block rows may need rounding up
    const size_t climit = (size_t)(cw / 2 / 4) * (ch / 2) / 4 * 16;
    out.ctexSize = (size_t)(cw / 2 / 4) * ((ch / 2 + 3) / 4) * 16;
    out.ctex.resize(out.ctexSize + PAD);

    static thread_local std::vector<uint8_t> ops[4];
    const size_t opmax[4] = { (size_t)cw * ch / 16, (size_t)cw * ch / 32, (size_t)cw * ch / 32, (size_t)cw * ch / 16 };
    for (int i = 0; i < 4; i++) ops[i].resize(opmax[i] + PAD);

    if (out.kind == DxvFrame::YCG6) {
        return unpack_yo(b, out.tex.data(), out.texSize, ops[0].data(), opmax[0]) &&
               unpack_cocg(b, out.ctex.data(), climit, ops[1].data(), opmax[1], ops[2].data(), opmax[2]);
    }
    return unpack_cocg(b, out.tex.data(), out.texSize, ops[0].data(), opmax[0], ops[3].data(), opmax[3]) &&
           unpack_cocg(b, out.ctex.data(), climit, ops[1].data(), opmax[1], ops[2].data(), opmax[2]);
}
