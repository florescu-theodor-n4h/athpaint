/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DOLDOC_LAYOUT_H
#define DOLDOC_LAYOUT_H

#include "internal.h"

typedef struct {
    DolDoc *doc;
    int cols, col, y, indent, left, right;
    bool wrap, underline, invert, wrapped, highlight, comment, line_under, border;
    uint32_t fg, bg, dft_fg, dft_bg;
    struct {
        int level;
        bool entered;
    } trees[TREE_DEPTH];
    int ntrees;
    DolDocHit hit;
    const char *target;
    int entry, sx, sy;
    int header, footer, page_len, page_top, bottom;
} Layout;

void doldoc_int_put_text(Layout *l, const char *s, uint64_t flags);
void doldoc_int_highlight(Layout *l, const char *s, uint64_t flags);
void doldoc_int_put_item(Layout *l, Entry *e, int index);
void doldoc_int_put_sprite(Layout *l, const Entry *e);
void doldoc_int_put_picture(Layout *l, const Entry *e, int index);

#endif
