/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "png_mini.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    const unsigned char *in;
    size_t len, pos;
    unsigned bits, count;
    unsigned char *out;
    size_t size, at;
    bool bad;
} Stream;

typedef struct {
    short count[16], symbol[288];
} Huffman;

static unsigned take(Stream *s, unsigned n)
{
    unsigned value = s->bits;
    while (s->count < n) {
        if (s->pos >= s->len) {
            s->bad = true;
            return 0;
        }
        value |= (unsigned)s->in[s->pos++] << s->count;
        s->count += 8;
    }
    s->bits = value >> n;
    s->count -= n;
    return value & ((1u << n) - 1);
}

static void build(Huffman *h, const unsigned char *lengths, int n)
{
    short offset[16] = {0};
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++)
        h->count[lengths[i]]++;
    for (int i = 1; i < 15; i++)
        offset[i + 1] = (short)(offset[i] + h->count[i]);
    for (int i = 0; i < n; i++)
        if (lengths[i])
            h->symbol[offset[lengths[i]]++] = (short)i;
}

static int decode(Stream *s, const Huffman *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16 && !s->bad; len++) {
        code |= (int)take(s, 1);
        int count = h->count[len];
        if (code - first < count)
            return h->symbol[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    s->bad = true;
    return -1;
}

static void codes(Stream *s, const Huffman *lit, const Huffman *dist)
{
    static const short length_base[29] = {3,  4,  5,  6,  7,  8,  9,  10,  11,  13,
                                          15, 17, 19, 23, 27, 31, 35, 43,  51,  59,
                                          67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const unsigned short dist_base[30] = {
        1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
        33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                         6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    while (!s->bad) {
        int symbol = decode(s, lit);
        if (symbol == 256)
            return;
        if (symbol < 256) {
            if (s->at >= s->size)
                s->bad = true;
            else
                s->out[s->at++] = (unsigned char)symbol;
            continue;
        }
        symbol -= 257;
        if (symbol >= 29) {
            s->bad = true;
            return;
        }
        size_t length = (size_t)length_base[symbol] + take(s, (unsigned)length_extra[symbol]);
        int code = decode(s, dist);
        if (code < 0 || code >= 30) {
            s->bad = true;
            return;
        }
        size_t back = (size_t)dist_base[code] + take(s, (unsigned)dist_extra[code]);
        if (back > s->at || length > s->size - s->at) {
            s->bad = true;
            return;
        }
        for (; length; length--, s->at++)
            s->out[s->at] = s->out[s->at - back];
    }
}

static void stored(Stream *s)
{
    s->bits = s->count = 0;
    if (s->len - s->pos < 4) {
        s->bad = true;
        return;
    }
    size_t n = s->in[s->pos] | (size_t)s->in[s->pos + 1] << 8;
    s->pos += 4;
    if (n > s->len - s->pos || n > s->size - s->at) {
        s->bad = true;
        return;
    }
    memcpy(s->out + s->at, s->in + s->pos, n);
    s->pos += n;
    s->at += n;
}

static void fixed(Stream *s)
{
    Huffman lit, dist;
    unsigned char lengths[288];
    for (int i = 0; i < 288; i++)
        lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    build(&lit, lengths, 288);
    memset(lengths, 5, 30);
    build(&dist, lengths, 30);
    codes(s, &lit, &dist);
}

static void dynamic(Stream *s)
{
    static const unsigned char order[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                            11, 4,  12, 3, 13, 2, 14, 1, 15};
    int nlit = (int)take(s, 5) + 257, ndist = (int)take(s, 5) + 1, ncode = (int)take(s, 4) + 4;
    unsigned char lengths[320] = {0}, small[19] = {0};
    if (nlit > 286 || ndist > 30) {
        s->bad = true;
        return;
    }
    for (int i = 0; i < ncode; i++)
        small[order[i]] = (unsigned char)take(s, 3);
    Huffman code, lit, dist;
    build(&code, small, 19);
    for (int i = 0; i < nlit + ndist && !s->bad;) {
        int symbol = decode(s, &code);
        if (symbol < 16) {
            lengths[i++] = (unsigned char)(symbol < 0 ? 0 : symbol);
            continue;
        }
        unsigned char value = symbol == 16 && i ? lengths[i - 1] : 0;
        int repeat = symbol == 16 ? 3 + (int)take(s, 2)
                     : symbol == 17 ? 3 + (int)take(s, 3)
                                    : 11 + (int)take(s, 7);
        if ((symbol == 16 && !i) || i + repeat > nlit + ndist) {
            s->bad = true;
            return;
        }
        while (repeat--)
            lengths[i++] = value;
    }
    build(&lit, lengths, nlit);
    build(&dist, lengths + nlit, ndist);
    codes(s, &lit, &dist);
}

static bool inflate(const unsigned char *in, size_t len, unsigned char *out, size_t size)
{
    if (len < 2)
        return false;
    Stream s = {.in = in, .len = len, .pos = 2, .out = out, .size = size};
    unsigned last = 0;
    while (!last && !s.bad) {
        last = take(&s, 1);
        unsigned type = take(&s, 2);
        if (type == 0)
            stored(&s);
        else if (type == 1)
            fixed(&s);
        else if (type == 2)
            dynamic(&s);
        else
            s.bad = true;
    }
    return !s.bad && s.at == size;
}

static uint32_t be32(const unsigned char *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

static bool unfilter(unsigned char *raw, size_t row, int rows, size_t step)
{
    for (int y = 0; y < rows; y++) {
        unsigned char *line = raw + (size_t)y * (row + 1), filter = line[0];
        unsigned char *prior = y ? line - row : NULL;
        line++;
        if (filter > 4)
            return false;
        for (size_t i = 0; i < row; i++) {
            int a = i >= step ? line[i - step] : 0;
            int b = prior ? prior[i] : 0;
            int c = prior && i >= step ? prior[i - step] : 0;
            int add = filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2
                      : filter == 4 ? paeth(a, b, c) : 0;
            line[i] = (unsigned char)(line[i] + add);
        }
    }
    return true;
}

typedef struct {
    int w, h, depth, type, channels;
    unsigned char palette[256][4];
    int colors;
} Header;

static unsigned sample(const unsigned char *line, size_t index, int depth)
{
    if (depth == 16)
        return line[index * 2];
    if (depth == 8)
        return line[index];
    size_t bit = index * (size_t)depth;
    return line[bit / 8] >> (8 - depth - (int)(bit % 8)) & ((1u << depth) - 1);
}

static uint32_t pixel(const Header *h, const unsigned char *line, int x)
{
    unsigned v[4] = {0, 0, 0, 255};
    for (int c = 0; c < h->channels; c++)
        v[c] = sample(line, (size_t)x * (size_t)h->channels + (size_t)c, h->depth);
    if (h->type == 3) {
        const unsigned char *p = h->palette[v[0] < (unsigned)h->colors ? v[0] : 0];
        return (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
    }
    if (h->type == 0 || h->type == 4) {
        unsigned grey = h->depth < 8 ? v[0] * 255 / ((1u << h->depth) - 1) : v[0];
        unsigned alpha = h->type == 4 ? v[1] : 255;
        return alpha << 24 | grey << 16 | grey << 8 | grey;
    }
    unsigned alpha = h->type == 6 ? v[3] : 255;
    return alpha << 24 | v[0] << 16 | v[1] << 8 | v[2];
}

static bool read_header(Header *h, const unsigned char *p)
{
    static const int channels[7] = {1, 0, 3, 1, 2, 0, 4};
    uint32_t w = be32(p), hh = be32(p + 4);
    h->depth = p[8];
    h->type = p[9];
    if (!w || !hh || w > IMG_MAX_SIDE || hh > IMG_MAX_SIDE || h->type > 6 || !channels[h->type] ||
        p[10] || p[11] || p[12])
        return false;
    if (h->depth != 1 && h->depth != 2 && h->depth != 4 && h->depth != 8 && h->depth != 16)
        return false;
    h->w = (int)w;
    h->h = (int)hh;
    h->channels = channels[h->type];
    return h->depth >= 8 || h->type == 0 || h->type == 3;
}

Image *png_mini_decode(const unsigned char *data, size_t len)
{
    if (len < 8 || memcmp(data, "\x89PNG\r\n\x1a\n", 8))
        return NULL;
    Header h = {0};
    unsigned char *packed = NULL;
    size_t used = 0, at = 8;
    bool ok = true;
    while (ok && len - at >= 12) {
        uint32_t size = be32(data + at);
        const unsigned char *type = data + at + 4, *body = data + at + 8;
        if (size > len - at - 12)
            break;
        if (!memcmp(type, "IHDR", 4) && size == 13) {
            ok = read_header(&h, body);
        } else if (!memcmp(type, "PLTE", 4) && size <= 768) {
            h.colors = (int)size / 3;
            for (int i = 0; i < h.colors; i++) {
                memcpy(h.palette[i], body + i * 3, 3);
                h.palette[i][3] = 255;
            }
        } else if (!memcmp(type, "tRNS", 4) && h.type == 3) {
            for (uint32_t i = 0; i < size && i < 256; i++)
                h.palette[i][3] = body[i];
        } else if (!memcmp(type, "IDAT", 4)) {
            unsigned char *grown = realloc(packed, used + size + 1);
            ok = grown != NULL;
            if (ok) {
                packed = grown;
                memcpy(packed + used, body, size);
                used += size;
            }
        } else if (!memcmp(type, "IEND", 4)) {
            break;
        }
        at += 12 + (size_t)size;
    }
    Image *img = NULL;
    if (ok && h.w && packed) {
        size_t row = ((size_t)h.w * (size_t)h.channels * (size_t)h.depth + 7) / 8;
        size_t step = ((size_t)h.channels * (size_t)h.depth + 7) / 8;
        size_t total = (row + 1) * (size_t)h.h;
        unsigned char *raw = malloc(total);
        if (raw && inflate(packed, used, raw, total) && unfilter(raw, row, h.h, step))
            img = img_new(h.w, h.h, 0);
        for (int y = 0; img && y < h.h; y++)
            for (int x = 0; x < h.w; x++)
                img->px[(size_t)y * (size_t)h.w + (size_t)x] =
                    pixel(&h, raw + (size_t)y * (row + 1) + 1, x);
        free(raw);
    }
    free(packed);
    return img;
}

static void put32(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (24 - 8 * i));
}

static unsigned char *chunk(unsigned char *p, const char *type, const unsigned char *body,
                            size_t size)
{
    put32(p, (uint32_t)size);
    memcpy(p + 4, type, 4);
    if (size)
        memmove(p + 8, body, size);
    uint32_t crc = 0xffffffffu;
    for (size_t i = 4; i < size + 8; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = crc >> 1 ^ (0xedb88320u & (0u - (crc & 1)));
    }
    put32(p + 8 + size, ~crc);
    return p + 12 + size;
}

bool png_mini_encode(const Image *img, unsigned char **out, size_t *len)
{
    size_t row = (size_t)img->w * 4 + 1, total = row * (size_t)img->h;
    size_t blocks = (total + 65534) / 65535;
    size_t zlib = 2 + total + blocks * 5 + 4;
    unsigned char *raw = malloc(total), *packed = malloc(zlib);
    unsigned char *file = malloc(8 + 25 + 12 + zlib + 12);
    if (!raw || !packed || !file) {
        free(raw);
        free(packed);
        free(file);
        return false;
    }
    for (int y = 0; y < img->h; y++) {
        unsigned char *line = raw + (size_t)y * row;
        *line++ = 0;
        for (int x = 0; x < img->w; x++, line += 4) {
            uint32_t c = img->px[(size_t)y * (size_t)img->w + (size_t)x];
            line[0] = (unsigned char)(c >> 16);
            line[1] = (unsigned char)(c >> 8);
            line[2] = (unsigned char)c;
            line[3] = (unsigned char)(c >> 24);
        }
    }
    unsigned char *p = packed;
    *p++ = 0x78;
    *p++ = 0x01;
    for (size_t at = 0; at < total; at += 65535) {
        size_t n = total - at > 65535 ? 65535 : total - at;
        *p++ = at + n == total;
        *p++ = (unsigned char)n;
        *p++ = (unsigned char)(n >> 8);
        *p++ = (unsigned char)~n;
        *p++ = (unsigned char)(~n >> 8);
        memcpy(p, raw + at, n);
        p += n;
    }
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < total; i++) {
        a = (a + raw[i]) % 65521;
        b = (b + a) % 65521;
    }
    put32(p, b << 16 | a);
    unsigned char head[13] = {0};
    put32(head, (uint32_t)img->w);
    put32(head + 4, (uint32_t)img->h);
    head[8] = 8;
    head[9] = 6;
    memcpy(file, "\x89PNG\r\n\x1a\n", 8);
    unsigned char *end = chunk(file + 8, "IHDR", head, sizeof head);
    end = chunk(end, "IDAT", packed, zlib);
    end = chunk(end, "IEND", NULL, 0);
    free(raw);
    free(packed);
    *out = file;
    *len = (size_t)(end - file);
    return true;
}
