/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "io.h"
#include "png_mini.h"

#ifdef HAVE_LIBPNG
#include <png.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static bool has_ext(const char *path, const char *ext)
{
    size_t n = strlen(path), e = strlen(ext);
    return n >= e && strcasecmp(path + n - e, ext) == 0;
}

#ifdef HAVE_LIBPNG
static Image *finish_png(png_image *pi)
{
    pi->format = PNG_FORMAT_BGRA;
    Image *img = NULL;
    if (pi->width <= IMG_MAX_SIDE && pi->height <= IMG_MAX_SIDE)
        img = img_new((int)pi->width, (int)pi->height, 0);
    unsigned char *buf = img ? malloc(PNG_IMAGE_SIZE(*pi)) : NULL;
    if (!buf || !png_image_finish_read(pi, NULL, buf, 0, NULL)) {
        png_image_free(pi);
        free(buf);
        img_free(img);
        return NULL;
    }
    for (size_t i = 0; i < (size_t)img->w * (size_t)img->h; i++)
        img->px[i] = (uint32_t)buf[4 * i + 3] << 24 | (uint32_t)buf[4 * i + 2] << 16 |
                     (uint32_t)buf[4 * i + 1] << 8 | buf[4 * i];
    free(buf);
    return img;
}

static Image *load_png(const char *path)
{
    png_image pi = {.version = PNG_IMAGE_VERSION};
    if (!png_image_begin_read_from_file(&pi, path))
        return NULL;
    return finish_png(&pi);
}

Image *io_decode_png(const unsigned char *data, size_t len)
{
    png_image pi = {.version = PNG_IMAGE_VERSION};
    if (!png_image_begin_read_from_memory(&pi, data, len))
        return NULL;
    return finish_png(&pi);
}

#endif

static uint32_t over_white(uint32_t c)
{
    unsigned a = c >> 24;
    if (a == 255)
        return c;
    unsigned r = ((c >> 16 & 255) * a + 255 * (255 - a)) / 255;
    unsigned g = ((c >> 8 & 255) * a + 255 * (255 - a)) / 255;
    unsigned b = ((c & 255) * a + 255 * (255 - a)) / 255;
    return 0xff000000u | r << 16 | g << 8 | b;
}

static unsigned char *to_rgb(const Image *img)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    unsigned char *rgb = malloc(n * 3);
    if (rgb)
        for (size_t i = 0; i < n; i++) {
            uint32_t c = over_white(img->px[i]);
            rgb[3 * i] = c >> 16 & 255;
            rgb[3 * i + 1] = c >> 8 & 255;
            rgb[3 * i + 2] = c & 255;
        }
    return rgb;
}

#ifdef HAVE_LIBPNG
static unsigned char *to_rgba(const Image *img)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    unsigned char *rgba = malloc(n * 4);
    if (rgba)
        for (size_t i = 0; i < n; i++) {
            rgba[4 * i] = img->px[i] >> 16 & 255;
            rgba[4 * i + 1] = img->px[i] >> 8 & 255;
            rgba[4 * i + 2] = img->px[i] & 255;
            rgba[4 * i + 3] = img->px[i] >> 24;
        }
    return rgba;
}

bool io_encode_png(const Image *img, unsigned char **out, size_t *len)
{
    png_image pi = {.version = PNG_IMAGE_VERSION, .width = (png_uint_32)img->w,
                    .height = (png_uint_32)img->h, .format = PNG_FORMAT_RGBA};
    unsigned char *rgba = to_rgba(img);
    png_alloc_size_t size = 0;
    unsigned char *data = NULL;
    bool ok = rgba && png_image_write_get_memory_size(pi, size, 0, rgba, 0, NULL);
    if (ok) {
        data = malloc(size);
        ok = data && png_image_write_to_memory(&pi, data, &size, 0, rgba, 0, NULL);
    }
    free(rgba);
    if (!ok) {
        free(data);
        return false;
    }
    *out = data;
    *len = size;
    return true;
}
#else
static Image *load_png(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    Image *img = NULL;
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    unsigned char *data = size > 0 && size < 1L << 28 ? malloc((size_t)size) : NULL;
    if (data && fseek(f, 0, SEEK_SET) == 0 && fread(data, 1, (size_t)size, f) == (size_t)size)
        img = png_mini_decode(data, (size_t)size);
    free(data);
    fclose(f);
    return img;
}

Image *io_decode_png(const unsigned char *data, size_t len)
{
    return png_mini_decode(data, len);
}

bool io_encode_png(const Image *img, unsigned char **out, size_t *len)
{
    return png_mini_encode(img, out, len);
}
#endif

static bool save_png(const Image *img, const char *path)
{
    unsigned char *data;
    size_t len;
    if (!io_encode_png(img, &data, &len))
        return false;
    FILE *f = fopen(path, "wb");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f && fclose(f) != 0)
        ok = false;
    free(data);
    return ok;
}

static void put_le(unsigned char *p, uint32_t v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

static uint32_t get_le(const unsigned char *p, int bytes)
{
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++)
        v |= (uint32_t)p[i] << (8 * i);
    return v;
}

static bool save_bmp(const Image *img, const char *path)
{
    size_t row = ((size_t)img->w * 3 + 3) & ~(size_t)3;
    unsigned char head[54] = {'B', 'M'};
    put_le(head + 2, (uint32_t)(54 + row * (size_t)img->h), 4);
    put_le(head + 10, 54, 4);
    put_le(head + 14, 40, 4);
    put_le(head + 18, (uint32_t)img->w, 4);
    put_le(head + 22, (uint32_t)img->h, 4);
    put_le(head + 26, 1, 2);
    put_le(head + 28, 24, 2);
    unsigned char *line = calloc(row, 1);
    FILE *f = line ? fopen(path, "wb") : NULL;
    bool ok = f && fwrite(head, sizeof head, 1, f) == 1;
    for (int y = img->h - 1; ok && y >= 0; y--) {
        for (int x = 0; x < img->w; x++)
            put_le(line + 3 * x, over_white(img_get(img, x, y)), 3);
        ok = fwrite(line, row, 1, f) == 1;
    }
    if (f && fclose(f) != 0)
        ok = false;
    free(line);
    return ok;
}

static Image *load_bmp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char head[54];
    Image *img = NULL;
    if (fread(head, sizeof head, 1, f) == 1 && head[0] == 'B' && head[1] == 'M' &&
        get_le(head + 28, 2) == 24 && get_le(head + 30, 4) == 0) {
        int32_t w = (int32_t)get_le(head + 18, 4), h = (int32_t)get_le(head + 22, 4);
        bool top_down = h < 0;
        if (h < 0 && h >= -IMG_MAX_SIDE)
            h = -h;
        img = img_new(w, h, 0);
        size_t row = img ? ((size_t)w * 3 + 3) & ~(size_t)3 : 0;
        unsigned char *line = img ? malloc(row) : NULL;
        bool ok = line && fseek(f, (long)get_le(head + 10, 4), SEEK_SET) == 0;
        for (int i = 0; ok && i < h; i++) {
            ok = fread(line, row, 1, f) == 1;
            for (int x = 0; ok && x < w; x++)
                img_set(img, x, top_down ? i : h - 1 - i, 0xff000000u | get_le(line + 3 * x, 3));
        }
        free(line);
        if (!ok) {
            img_free(img);
            img = NULL;
        }
    }
    fclose(f);
    return img;
}

static bool save_ppm(const Image *img, const char *path)
{
    unsigned char *rgb = to_rgb(img);
    FILE *f = rgb ? fopen(path, "wb") : NULL;
    bool ok = f && fprintf(f, "P6\n%d %d\n255\n", img->w, img->h) > 0 &&
              fwrite(rgb, 3, (size_t)img->w * (size_t)img->h, f) ==
                  (size_t)img->w * (size_t)img->h;
    if (f && fclose(f) != 0)
        ok = false;
    free(rgb);
    return ok;
}

Image *io_load(const char *path)
{
    if (has_ext(path, ".bmp"))
        return load_bmp(path);
    return load_png(path);
}

bool io_save(const Image *img, const char *path)
{
    bool (*writer)(const Image *, const char *) = has_ext(path, ".bmp")   ? save_bmp
                                                  : has_ext(path, ".ppm") ? save_ppm
                                                  : has_ext(path, ".png") ? save_png
                                                                          : NULL;
    char temp[1024];
    int n = snprintf(temp, sizeof temp, "%s.tmp%ld", path, (long)getpid());
    if (!writer || n < 0 || (size_t)n >= sizeof temp)
        return false;
    bool ok = writer(img, temp) && rename(temp, path) == 0;
    if (!ok)
        remove(temp);
    return ok;
}

bool io_save_postscript(const Image *img, const char *path, double dpi)
{
    if (dpi < 1)
        return false;
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    double w = img->w * 72.0 / dpi, h = img->h * 72.0 / dpi;
    int bw = (int)w + 1, bh = (int)h + 1;
    fprintf(f, "%%!PS-Adobe-3.0 EPSF-3.0\n%%%%BoundingBox: 36 36 %d %d\n", 36 + bw, 36 + bh);
    fprintf(f, "gsave\n36 36 translate\n%.4f %.4f scale\n", w, h);
    fprintf(f, "/row %d string def\n", img->w * 3);
    fprintf(f, "%d %d 8 [%d 0 0 -%d 0 %d]\n", img->w, img->h, img->w, img->h, img->h);
    fprintf(f, "{ currentfile row readhexstring pop } false 3 colorimage\n");
    for (int y = 0; y < img->h; y++) {
        for (int x = 0; x < img->w; x++) {
            fprintf(f, "%06x", (unsigned)(over_white(img_get(img, x, y)) & 0xffffffu));
            if (x % 12 == 11)
                fputc('\n', f);
        }
        fputc('\n', f);
    }
    fprintf(f, "grestore\nshowpage\n%%%%EOF\n");
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}
