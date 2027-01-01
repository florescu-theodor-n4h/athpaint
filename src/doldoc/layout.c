/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "layout.h"

#include <stdlib.h>
#include <string.h>

static Run *add_run(DolDoc *d)
{
    if (d->nruns == d->runs_cap) {
        int cap = d->runs_cap ? d->runs_cap * 2 : 128;
        Run *grown = realloc(d->runs, (size_t)cap * sizeof *grown);
        if (!grown)
            return NULL;
        d->runs = grown;
        d->runs_cap = cap;
    }
    Run *r = &d->runs[d->nruns++];
    memset(r, 0, sizeof *r);
    return r;
}

static void new_line(Layout *l)
{
    l->y += l->doc->line_h;
    l->col = 0;
}

static int line_start(const Layout *l)
{
    int at = l->indent + l->left;
    return at < 0 ? 0 : at > l->cols - 8 ? l->cols - 8 : at;
}

static size_t bytes_for(const char *s, int chars)
{
    const char *p = s;
    while (chars-- > 0 && doldoc_utf8_next(&p))
        ;
    return (size_t)(p - s);
}

static void put_piece(Layout *l, const char *s, size_t n)
{
    Run *r = add_run(l->doc);
    if (!r)
        return;
    r->text = doldoc_int_copy(s, n);
    r->target = l->target ? doldoc_int_copy(l->target, strlen(l->target)) : NULL;
    r->kind = RUN_TEXT;
    r->hit = l->hit;
    r->entry = l->entry;
    r->x = MARGIN + l->col * l->doc->char_w;
    r->y = l->y;
    r->w = (r->text ? doldoc_utf8_count(r->text) : 0) * l->doc->char_w;
    r->h = l->doc->line_h;
    r->sx = l->sx;
    r->sy = l->sy;
    r->fg = l->invert ? l->bg : l->fg;
    r->bg = l->invert ? l->fg : l->bg;
    r->underline = l->line_under || l->underline;
    r->border = l->border;
    l->col += r->w / l->doc->char_w;
}

static void put_wrapped(Layout *l, const char *s, uint64_t flags)
{
    l->line_under = flags & BIT(AF_UL);
    int total = doldoc_utf8_count(s);
    if (flags & BIT(AF_CX))
        l->col = l->cols > total ? (l->cols - total) / 2 : 0;
    else if (flags & BIT(AF_RX))
        l->col = l->cols > total ? l->cols - total : 0;
    while (*s) {
        if (*s == '\n') {
            new_line(l);
            s++;
            continue;
        }
        size_t spaces = strspn(s, " ");
        size_t n = spaces + strcspn(s + spaces, " \n");
        int chars = 0;
        for (const char *p = s; p < s + n && doldoc_utf8_next(&p);)
            chars++;
        if (l->col == 0)
            l->col = line_start(l);
        int limit = l->cols - l->right;
        if (l->wrap && l->col + chars > limit && l->col > line_start(l)) {
            new_line(l);
            l->wrapped = true;
            s += spaces;
            continue;
        }
        if (l->wrap && l->col + chars > limit && limit > l->col)
            n = bytes_for(s, limit - l->col);
        put_piece(l, s, n);
        s += n;
    }
}

void doldoc_int_put_text(Layout *l, const char *s, uint64_t flags)
{
    char *utf = doldoc_int_utf8(s);
    if (utf)
        put_wrapped(l, utf, flags);
    free(utf);
}

static bool hidden(const Layout *l)
{
    for (int i = 0; i < l->ntrees; i++)
        if (l->indent > l->trees[i].level)
            return true;
    return false;
}

static void indent_by(Layout *l, long by)
{
    long at = l->indent + by;
    l->indent = at < -10000 ? -10000 : at > 10000 ? 10000 : (int)at;
    while (l->ntrees) {
        if (l->indent > l->trees[l->ntrees - 1].level) {
            l->trees[l->ntrees - 1].entered = true;
            break;
        }
        if (!l->trees[l->ntrees - 1].entered)
            break;
        l->ntrees--;
    }
}

static void set_color(uint32_t *slot, long value, uint32_t fallback)
{
    *slot = value >= 0 && value < COLORS ? doldoc_color((int)value) : fallback;
}

static void move_cursor(Layout *l, const Entry *e)
{
    int base = e->flags & BIT(AF_LX) ? 0
               : e->flags & BIT(AF_CX) ? l->cols / 2
               : e->flags & BIT(AF_RX) ? l->cols
                                       : l->col;
    long col = base + e->num[0];
    l->col = col < 0 ? 0 : col > l->cols ? l->cols : (int)col;
    long from = l->y;
    if (e->flags & BIT(AF_PRY)) {
        int rows = e->flags & BIT(AF_CY)   ? l->page_len / 2
                   : e->flags & BIT(AF_BY) ? l->page_len - 1
                                           : 0;
        if (e->flags & (BIT(AF_TY) | BIT(AF_CY) | BIT(AF_BY)))
            from = l->page_top + (long)rows * l->doc->line_h;
    }
    long y = from + e->num[1] * l->doc->line_h;
    l->y = y < 0 ? 0 : y > 1 << 24 ? 1 << 24 : (int)y;
}

static int clamped(long v, int most)
{
    return v < 0 ? 0 : v > most ? most : (int)v;
}

static bool setting(Layout *l, const Entry *e)
{
    long v = e->num[0];
    switch (e->cmd) {
    case C_ID:
        indent_by(l, v);
        return true;
    case C_FG:
        set_color(&l->fg, v, l->dft_fg);
        return true;
    case C_BG:
        set_color(&l->bg, v, l->dft_bg);
        return true;
    case C_FD:
        set_color(&l->dft_fg, v, doldoc_color(0));
        l->fg = l->dft_fg;
        return true;
    case C_BD:
        set_color(&l->dft_bg, v, doldoc_color(15));
        l->bg = l->dft_bg;
        return true;
    case C_LM:
        l->left = clamped(v, 10000);
        return true;
    case C_RM:
        l->right = clamped(v, 10000);
        return true;
    case C_WW:
        l->wrap = v != 0;
        return true;
    case C_UL:
        l->underline = v > 0;
        return true;
    case C_IV:
        l->invert = v > 0;
        return true;
    case C_HL:
        l->highlight = v > 0;
        l->comment = false;
        return true;
    case C_SX:
        l->sx = v < -7 || v > 7 ? 0 : (int)v;
        return true;
    case C_SY:
        l->sy = v < -7 || v > 7 ? 0 : (int)v;
        return true;
    case C_PL:
        l->page_len = v > 0 ? clamped(v, 10000) : 66;
        return true;
    case C_FO:
        l->footer = clamped(v, 1000);
        return true;
    default:
        return false;
    }
}

static void place(Layout *l, Entry *e, int index)
{
    DolDoc *d = l->doc;
    switch (e->cmd) {
    case C_TB:
        l->col = (l->col / 8 + 1) * 8;
        break;
    case C_HD:
        if (!l->col && l->y == l->page_top)
            l->y += clamped(e->num[0], 1000) * d->line_h;
        l->header = clamped(e->num[0], 1000);
        break;
    case C_PB:
        if (l->col)
            new_line(l);
        l->y += l->footer * d->line_h;
        new_line(l);
        l->page_top = l->y;
        l->y += l->header * d->line_h;
        break;
    case C_CL:
        doldoc_int_clear_runs(d);
        l->col = 0;
        l->y = 2;
        break;
    case C_TX:
        if (!e->tag)
            break;
        if (l->highlight)
            doldoc_int_highlight(l, e->tag, e->flags);
        else
            doldoc_int_put_text(l, e->tag, e->flags);
        break;
    case C_AN:
        e->y = l->y;
        break;
    case C_CM:
        move_cursor(l, e);
        break;
    case C_LK:
    case C_TR:
    case C_MA:
    case C_MU:
    case C_BT:
    case C_CB:
    case C_LS:
    case C_DA:
    case C_SP:
    case C_IB:
        doldoc_int_put_item(l, e, index);
        break;
    case C_BM:
        doldoc_int_put_picture(l, e, index);
        break;
    default:
        break;
    }
}

void doldoc_layout(DolDoc *d, int width)
{
    doldoc_int_clear_runs(d);
    d->width = width;
    Layout l = {.doc = d, .y = 2, .page_top = 2, .page_len = 66, .wrap = true,
                .fg = doldoc_color(0), .bg = doldoc_color(15), .dft_fg = doldoc_color(0),
                .dft_bg = doldoc_color(15)};
    l.cols = (width - 2 * MARGIN) / d->char_w;
    if (l.cols < 16)
        l.cols = 16;
    for (int i = 0; i < d->count; i++) {
        Entry *e = &d->entries[i];
        l.entry = i;
        l.hit = DOLDOC_HIT_NONE;
        l.target = NULL;
        if (setting(&l, e))
            continue;
        if (hidden(&l)) {
            e->y = l.y;
            continue;
        }
        bool wrapped = l.wrapped;
        l.wrapped = false;
        if (e->cmd == C_CR) {
            if (!(wrapped && l.col == 0))
                new_line(&l);
            continue;
        }
        place(&l, e, i);
    }
    d->height = l.y + d->line_h * (2 + l.footer);
    if (l.bottom > d->height)
        d->height = l.bottom;
}

void doldoc_int_relayout(DolDoc *d)
{
    if (d->width)
        doldoc_layout(d, d->width);
}

void doldoc_set_cell(DolDoc *d, int char_w, int line_h)
{
    d->char_w = char_w < 6 ? 6 : char_w > 32 ? 32 : char_w;
    d->line_h = line_h < 8 ? 8 : line_h > 64 ? 64 : line_h;
    doldoc_int_relayout(d);
}

int doldoc_height(const DolDoc *d)
{
    return d->height;
}

void doldoc_int_put_sprite(Layout *l, const Entry *e)
{
    DolDoc *d = l->doc;
    size_t size = 0;
    const unsigned char *bin = e->bin > 0 ? doldoc_bin(d, (uint32_t)e->bin, &size) : NULL;
    int x, y, w, h;
    if (!bin || !doldoc_sprite_bounds(bin, size, &x, &y, &w, &h)) {
        if (!e->tag || !*e->tag)
            doldoc_int_put_text(l, "[sprite]", 0);
        return;
    }
    if (!l->col)
        l->col = line_start(l);
    Run *r = add_run(d);
    if (!r)
        return;
    r->kind = RUN_SPRITE;
    r->hit = l->hit;
    r->entry = l->entry;
    r->target = l->target ? doldoc_int_copy(l->target, strlen(l->target)) : NULL;
    r->ox = MARGIN + l->col * d->char_w;
    r->oy = l->y;
    r->x = r->ox + x;
    r->y = r->oy + y;
    r->w = w;
    r->h = h;
    r->fg = l->fg;
    if (r->y + r->h > l->bottom)
        l->bottom = r->y + r->h;
}

void doldoc_int_put_picture(Layout *l, const Entry *e, int index)
{
    DolDoc *d = l->doc;
    const char *name = e->tag ? e->tag : "";
    size_t size = 0;
    const unsigned char *bin = e->bin > 0 ? doldoc_bin(d, (uint32_t)e->bin, &size) : NULL;
    DolDocImage img = {0, 0, NULL};
    if (!d->load || !d->load(d->ud, name, bin, size, &img) || img.w < 1 || img.h < 1) {
        free(img.px);
        doldoc_int_put_text(l, "[picture]", e->flags);
        return;
    }
    if (l->col)
        new_line(l);
    int width = l->cols * d->char_w;
    int w = img.w > width ? width : img.w;
    int h = (int)((long long)img.h * w / img.w);
    Run *r = add_run(d);
    if (!r) {
        free(img.px);
        return;
    }
    r->kind = RUN_PICTURE;
    r->entry = index;
    r->picture = img;
    r->x = MARGIN + (e->flags & BIT(AF_CX) ? (width - w) / 2 : line_start(l) * d->char_w);
    r->y = l->y;
    r->w = w;
    r->h = h > 0 ? h : 1;
    l->y += r->h + 2;
}
