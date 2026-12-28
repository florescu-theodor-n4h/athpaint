/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "gif.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    int w, h, frames;
    unsigned char palette[768];
    unsigned char *index[GIF_MAX_FRAMES];
    int delay[GIF_MAX_FRAMES];
    bool looping, trailer;
} Decoded;

static unsigned char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char *buf = malloc(1 << 22);
    *n = buf ? fread(buf, 1, 1 << 22, f) : 0;
    fclose(f);
    return buf;
}

static bool lzw(const unsigned char *data, size_t len, int min, unsigned char *out, size_t want)
{
    int clear = 1 << min, eoi = clear + 1, next = eoi + 1, width = min + 1, prev = -1;
    static unsigned short prefix[4096];
    static unsigned char suffix[4096], stack[4097];
    uint32_t bits = 0;
    int nbits = 0;
    size_t at = 0, pos = 0;
    unsigned char first = 0;
    for (;;) {
        while (nbits < width) {
            if (pos >= len)
                return false;
            bits |= (uint32_t)data[pos++] << nbits;
            nbits += 8;
        }
        int code = (int)(bits & ((1u << width) - 1));
        bits >>= width;
        nbits -= width;
        if (code == clear) {
            next = eoi + 1;
            width = min + 1;
            prev = -1;
            continue;
        }
        if (code == eoi)
            break;
        int cur = code, top = 0;
        if (prev < 0) {
            if (code >= clear || at >= want)
                return false;
            out[at++] = (unsigned char)code;
            first = (unsigned char)code;
            prev = code;
            continue;
        }
        if (code > next)
            return false;
        if (code == next) {
            stack[top++] = first;
            cur = prev;
        }
        while (cur >= clear) {
            stack[top++] = suffix[cur];
            cur = prefix[cur];
        }
        stack[top++] = (unsigned char)cur;
        first = (unsigned char)cur;
        while (top) {
            if (at >= want)
                return false;
            out[at++] = stack[--top];
        }
        if (next < 4096) {
            prefix[next] = (unsigned short)prev;
            suffix[next] = first;
            next++;
            if (next == (1 << width) && width < 12)
                width++;
        }
        prev = code;
    }
    return at == want;
}

static bool decode(const unsigned char *d, size_t n, Decoded *out)
{
    memset(out, 0, sizeof *out);
    if (n < 13 || memcmp(d, "GIF89a", 6))
        return false;
    out->w = d[6] | d[7] << 8;
    out->h = d[8] | d[9] << 8;
    size_t p = 13;
    if (d[10] & 0x80) {
        size_t table = 3u << ((d[10] & 7) + 1);
        memcpy(out->palette, d + p, table);
        p += table;
    }
    int delay = 0;
    while (p < n) {
        if (d[p] == 0x3b) {
            out->trailer = p == n - 1;
            return true;
        }
        if (d[p] == 0x21) {
            int label = d[p + 1];
            p += 2;
            if (label == 0xf9) {
                delay = d[p + 2] | d[p + 3] << 8;
                if (d[p + 1] != 0x09 && (d[p + 1] & 0x01) == 0)
                    return false;
            }
            if (label == 0xff && !memcmp(d + p + 1, "NETSCAPE2.0", 11))
                out->looping = true;
            while (d[p]) {
                p += (size_t)d[p] + 1;
            }
            p++;
            continue;
        }
        if (d[p] != 0x2c || out->frames >= GIF_MAX_FRAMES)
            return false;
        int fw = d[p + 5] | d[p + 6] << 8, fh = d[p + 7] | d[p + 8] << 8;
        if (fw != out->w || fh != out->h || (d[p + 9] & 0x80))
            return false;
        int min = d[p + 10];
        p += 11;
        unsigned char *packed = malloc(n);
        size_t plen = 0;
        while (d[p]) {
            memcpy(packed + plen, d + p + 1, d[p]);
            plen += d[p];
            p += (size_t)d[p] + 1;
        }
        p++;
        unsigned char *pixels = malloc((size_t)fw * (size_t)fh);
        bool ok = packed && pixels && lzw(packed, plen, min, pixels, (size_t)fw * (size_t)fh);
        free(packed);
        if (!ok) {
            free(pixels);
            return false;
        }
        out->delay[out->frames] = delay;
        out->index[out->frames++] = pixels;
    }
    return false;
}

static void release(Decoded *dec)
{
    for (int i = 0; i < dec->frames; i++)
        free(dec->index[i]);
}

static int diff(const Decoded *dec, int frame, int x, int y, uint32_t want)
{
    int idx = dec->index[frame][y * dec->w + x];
    int worst = 0;
    for (int c = 0; c < 3; c++) {
        int got = dec->palette[idx * 3 + c], exp = (int)(want >> (16 - 8 * c) & 255);
        worst = abs(got - exp) > worst ? abs(got - exp) : worst;
    }
    return worst;
}

static bool write_and_decode(const Image *const *frames, int n, int delay, Decoded *dec)
{
    static int serial;
    char name[32], err[96];
    snprintf(name, sizeof name, "t%d.gif", serial++);
    if (!gif_save(name, frames, n, delay, err, sizeof err))
        return false;
    size_t len;
    unsigned char *bytes = slurp(name, &len);
    bool ok = bytes && decode(bytes, len, dec);
    free(bytes);
    if (!getenv("KEEP_GIF"))
        remove(name);
    return ok;
}

static void test_flat_frames(void)
{
    Image *a = img_new(20, 10, 0xffff0000u), *b = img_new(20, 10, 0xff00ff00u),
          *c = img_new(20, 10, 0xff0000ffu);
    const Image *frames[3] = {a, b, c};
    Decoded dec;
    CHECK(write_and_decode(frames, 3, 10, &dec));
    CHECK(dec.w == 20 && dec.h == 10 && dec.frames == 3 && dec.looping && dec.trailer);
    CHECK(dec.delay[0] == 10 && dec.delay[2] == 10);
    CHECK(diff(&dec, 0, 5, 5, 0xffff0000u) == 0 && diff(&dec, 1, 0, 0, 0xff00ff00u) == 0);
    CHECK(diff(&dec, 2, 19, 9, 0xff0000ffu) == 0);
    release(&dec);
    img_free(a);
    img_free(b);
    img_free(c);
}

static void test_many_colors_and_transparency(void)
{
    Image *g = img_new(64, 64, 0);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            img_set(g, x, y,
                    0xff000000u | (uint32_t)(x * 4) << 16 | (uint32_t)(y * 4) << 8 |
                        (uint32_t)((x + y) * 2));
    const Image *frames[1] = {g};
    Decoded dec;
    CHECK(write_and_decode(frames, 1, 5, &dec));
    int worst = 0;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int d = diff(&dec, 0, x, y, g->px[y * 64 + x]);
            worst = d > worst ? d : worst;
        }
    CHECK(worst <= 40);
    release(&dec);

    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 32; x++)
            img_set(g, x, y, 0x00123456u);
    img_set(g, 40, 3, 0x7f00ff00u);
    CHECK(write_and_decode(frames, 1, 5, &dec));
    for (int y = 0; y < 64; y += 7)
        for (int x = 0; x < 64; x += 5) {
            bool clear = (g->px[y * 64 + x] >> 24) < 128;
            CHECK((dec.index[0][y * 64 + x] == 0) == clear);
        }
    release(&dec);
    img_free(g);
}

static void test_noise_resets_table(void)
{
    Image *n = img_new(300, 200, 0);
    uint32_t seed = 99;
    for (int i = 0; i < 300 * 200; i++) {
        seed = seed * 1664525u + 1013904223u;
        n->px[i] = 0xff000000u | (seed >> 8);
    }
    const Image *frames[1] = {n};
    Decoded dec;
    CHECK(write_and_decode(frames, 1, 4, &dec));
    int worst = 0;
    for (int i = 0; i < 300 * 200; i += 13) {
        int d = diff(&dec, 0, i % 300, i / 300, n->px[i]);
        worst = d > worst ? d : worst;
    }
    CHECK(worst <= 80);
    release(&dec);
    Image *one = img_new(1, 1, 0xff102030u);
    frames[0] = one;
    CHECK(write_and_decode(frames, 1, 4, &dec) && dec.w == 1 && diff(&dec, 0, 0, 0, 0xff102030u) == 0);
    release(&dec);
    img_free(n);
    img_free(one);
}

static void test_errors(void)
{
    char err[96] = {0};
    Image *a = img_new(4, 4, 0xff000000u), *b = img_new(5, 4, 0xff000000u);
    const Image *mixed[2] = {a, b};
    CHECK(!gif_save("t.gif", mixed, 2, 5, err, sizeof err) && err[0]);
    err[0] = 0;
    CHECK(!gif_save("t.gif", mixed, 0, 5, err, sizeof err) && err[0]);
    const Image *many[GIF_MAX_FRAMES + 1];
    for (int i = 0; i <= GIF_MAX_FRAMES; i++)
        many[i] = a;
    err[0] = 0;
    CHECK(!gif_save("t.gif", many, GIF_MAX_FRAMES + 1, 5, err, sizeof err) && err[0]);
    err[0] = 0;
    CHECK(!gif_save("no_such_dir/x.gif", many, 1, 5, err, sizeof err) && err[0]);
    CHECK(!gif_save("no_such_dir/x.gif", many, 1, 5, NULL, 0));
    FILE *f = fopen("t.gif", "rb");
    CHECK(f == NULL);
    if (f)
        fclose(f);
    img_free(a);
    img_free(b);
}

int main(void)
{
    test_flat_frames();
    test_many_colors_and_transparency();
    test_noise_resets_table();
    test_errors();
    return CHECK_RESULT();
}
