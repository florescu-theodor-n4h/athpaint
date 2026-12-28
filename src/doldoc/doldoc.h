/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DOLDOC_H
#define DOLDOC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DOLDOC_CHAR_W 6
#define DOLDOC_LINE_H 11

typedef struct {
    int w, h;
    uint32_t *px;
} DolDocImage;

typedef struct {
    uint32_t num;
    const unsigned char *data;
    size_t size;
} DolDocBin;

typedef enum { DOLDOC_HIT_NONE, DOLDOC_HIT_LINK, DOLDOC_HIT_TREE } DolDocHit;

typedef struct DolDoc DolDoc;

typedef bool (*DolDocPictureFn)(void *ud, const char *name, const unsigned char *bin,
                                size_t size, DolDocImage *out);

DolDoc *doldoc_parse(const void *src, size_t len);
void doldoc_free(DolDoc *doc);
void doldoc_set_picture_loader(DolDoc *doc, DolDocPictureFn load, void *ud);

void doldoc_layout(DolDoc *doc, int width);
int doldoc_height(const DolDoc *doc);
void doldoc_render(const DolDoc *doc, DolDocImage *out, int x, int y, int w, int h, int scroll);

DolDocHit doldoc_at(const DolDoc *doc, int x, int y, const char **target);
DolDocHit doldoc_click(DolDoc *doc, int x, int y, const char **target);
int doldoc_anchor_y(const DolDoc *doc, const char *anchor);
int doldoc_find_y(const DolDoc *doc, const char *text);

const char *doldoc_text(const DolDoc *doc, size_t *len);
const unsigned char *doldoc_bin(const DolDoc *doc, uint32_t num, size_t *size);
bool doldoc_write(FILE *out, const char *text, size_t len, const DolDocBin *bins, int count);

int doldoc_utf8_next(const char **p);
int doldoc_utf8_count(const char *s);
void doldoc_glyph(int codepoint, unsigned char columns[5]);
void doldoc_draw_text(DolDocImage *out, int x, int y, const char *text, int scale,
                      uint32_t color);

#ifdef __cplusplus
}
#endif

#endif
