/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

static void fill(DolDocImage *out, int x, int y, int w, int h, uint32_t color)
{
    int x1 = x + w > out->w ? out->w : x + w, y1 = y + h > out->h ? out->h : y + h;
    for (int j = y < 0 ? 0 : y; j < y1; j++)
        for (int i = x < 0 ? 0 : x; i < x1; i++)
            out->px[(size_t)j * (size_t)out->w + (size_t)i] = color;
}

static void glyphs(DolDocImage *out, int x, int y, const char *text, int scale, int advance,
                   uint32_t color)
{
    int cx = x, cp;
    while ((cp = doldoc_utf8_next(&text)) != 0) {
        if (cp == '\n') {
            cx = x;
            y += 8 * scale;
            continue;
        }
        unsigned char g[5];
        doldoc_glyph(cp, g);
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 8; j++)
                if (g[i] >> j & 1)
                    fill(out, cx + i * scale, y + j * scale, scale, scale, color);
        cx += advance;
    }
}

void doldoc_draw_text(DolDocImage *out, int x, int y, const char *text, int scale,
                      uint32_t color)
{
    glyphs(out, x, y, text, scale, 6 * scale, color);
}

static void draw_picture(DolDocImage *page, const Run *r, int top)
{
    for (int j = 0; j < r->h; j++) {
        if (top + j < 0 || top + j >= page->h)
            continue;
        size_t row = (size_t)((long long)j * r->picture.h / r->h) * (size_t)r->picture.w;
        for (int i = 0; i < r->w && r->x + i < page->w; i++) {
            uint32_t c = r->picture.px[row + (size_t)((long long)i * r->picture.w / r->w)];
            if (c >> 24)
                page->px[(size_t)(top + j) * (size_t)page->w + (size_t)(r->x + i)] =
                    c | 0xff000000u;
        }
    }
}

static void draw_text_run(const DolDoc *d, DolDocImage *page, const Run *r, int top)
{
    if (!r->text)
        return;
    if (r->bg != doldoc_color(15))
        fill(page, r->x, top, r->w, r->h, r->bg);
    glyphs(page, r->x + (d->char_w - 6) / 2 + r->sx, top + (d->line_h > 8) + r->sy, r->text, 1,
           d->char_w, r->fg);
    if (r->underline)
        fill(page, r->x, top + r->h - 1, r->w, 1, r->fg);
    if (r->border) {
        fill(page, r->x - 2, top - 1, r->w + 4, 1, r->fg);
        fill(page, r->x - 2, top + r->h, r->w + 4, 1, r->fg);
        fill(page, r->x - 2, top - 1, 1, r->h + 2, r->fg);
        fill(page, r->x + r->w + 1, top - 1, 1, r->h + 2, r->fg);
    }
}

void doldoc_render(const DolDoc *d, DolDocImage *out, int x, int y, int w, int h, int scroll)
{
    if (w < 1 || h < 1)
        return;
    DolDocImage page = {w, h, malloc((size_t)w * (size_t)h * sizeof *page.px)};
    if (!page.px)
        return;
    fill(&page, 0, 0, w, h, doldoc_color(15));
    for (int i = 0; i < d->nruns; i++) {
        const Run *r = &d->runs[i];
        int top = r->y - scroll;
        if (top + r->h < -8 || top >= h + 8)
            continue;
        if (r->kind == RUN_PICTURE) {
            draw_picture(&page, r, top);
        } else if (r->kind == RUN_SPRITE) {
            const Entry *e = &d->entries[r->entry];
            size_t size = 0;
            const unsigned char *bin = doldoc_bin(d, (uint32_t)e->bin, &size);
            if (bin)
                doldoc_sprite_draw(&page, r->ox, r->oy - scroll, bin, size, r->fg);
        } else {
            draw_text_run(d, &page, r, top);
        }
    }
    for (int j = 0; j < h; j++) {
        if (y + j < 0 || y + j >= out->h || x < 0 || x >= out->w)
            continue;
        int n = x + w > out->w ? out->w - x : w;
        memcpy(out->px + (size_t)(y + j) * (size_t)out->w + (size_t)x,
               page.px + (size_t)j * (size_t)w, (size_t)n * sizeof *page.px);
    }
    free(page.px);
}

static const Run *run_at(const DolDoc *d, int x, int y)
{
    for (int i = d->nruns - 1; i >= 0; i--) {
        const Run *r = &d->runs[i];
        if (r->hit != DOLDOC_HIT_NONE && x >= r->x && x < r->x + r->w && y >= r->y &&
            y < r->y + r->h)
            return r;
    }
    return NULL;
}

static const char *entry_target(const Entry *e, DolDocHit hit)
{
    if (hit == DOLDOC_HIT_LINK)
        return e->aux ? e->aux : e->tag;
    if (hit == DOLDOC_HIT_MACRO)
        return e->lm;
    return hit == DOLDOC_HIT_BUTTON ? e->exp : NULL;
}

DolDocHit doldoc_at(const DolDoc *d, int x, int y, const char **target)
{
    const Run *r = run_at(d, x, y);
    if (target)
        *target = r ? entry_target(&d->entries[r->entry], r->hit) : NULL;
    return r ? r->hit : DOLDOC_HIT_NONE;
}

int doldoc_widget_at(const DolDoc *d, int x, int y)
{
    const Run *r = run_at(d, x, y);
    return r ? d->entries[r->entry].widget : -1;
}

DolDocHit doldoc_click(DolDoc *d, int x, int y, const char **target)
{
    const Run *r = run_at(d, x, y);
    DolDocHit hit = doldoc_at(d, x, y, target);
    int widget = r ? d->entries[r->entry].widget : -1;
    if (widget >= 0 && hit != DOLDOC_HIT_LINK)
        return doldoc_int_activate(d, widget, target);
    if (d->focus >= 0) {
        d->focus = -1;
        doldoc_int_relayout(d);
    }
    return hit;
}

int doldoc_anchor_y(const DolDoc *d, const char *anchor)
{
    for (int i = 0; i < d->count; i++) {
        const Entry *e = &d->entries[i];
        const char *name = e->aux ? e->aux : e->tag;
        if (e->cmd == C_AN && name && !strcmp(name, anchor))
            return e->y;
    }
    return -1;
}

int doldoc_find_y(const DolDoc *d, const char *text)
{
    for (int i = 0; i < d->nruns; i++)
        if (d->runs[i].text && strstr(d->runs[i].text, text))
            return d->runs[i].y;
    return -1;
}
