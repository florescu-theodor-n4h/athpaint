/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "doldoc.h"

#include <stdlib.h>
#include <string.h>

#define MARGIN 6
#define TREE_DEPTH 32
#define COLORS 16

enum {
    AF_T, AF_LEN, AF_A, AF_D, AF_HTML, AF_LE, AF_LM, AF_RE, AF_RM, AF_BI, AF_BP, AF_RT, AF_SX,
    AF_SY, AF_SCX, AF_U, AF_LC, AF_LIS, AF_RC, AF_RIS, AF_LX, AF_CX, AF_RX, AF_TY, AF_CY, AF_BY,
    AF_HL, AF_WW, AF_BK, AF_IV, AF_SEL, AF_UL, AF_TC, AF_PRY, AF_MRX, AF_WR, AF_L, AF_X, AF_Q,
    AF_FST, AF_B, AF_S, AF_BD, AF_C, AF_CA, AF_RD, AF_UD, AF_P, AF_M, AF_TRM, AF_Z, AF_H, AF_TR,
    AF_LS, AF_SK, AF_PU, AF_SIF, AF_FS, AF_NC, AF_DD, AF_DL, AF_DRT, AF_COUNT
};

typedef enum { RUN_TEXT, RUN_LINK, RUN_TREE, RUN_PICTURE } RunKind;

typedef struct {
    RunKind kind;
    int x, y, w, h;
    char *text;
    char *target;
    uint32_t fg, bg;
    bool underline;
    int entry;
    DolDocImage picture;
} Run;

typedef struct {
    int cmd;
    char *tag;
    char *aux;
    long num[2];
    long bin;
    uint64_t flags;
    bool open;
    int y;
} Entry;

typedef struct {
    uint32_t num;
    unsigned char *data;
    size_t size;
} Bin;

struct DolDoc {
    Entry *entries;
    int count, cap;
    Run *runs;
    int nruns, runs_cap;
    int height;
    char *source;
    size_t source_len;
    Bin *bins;
    int nbins;
    DolDocPictureFn load;
    void *ud;
};

static const char *const flag_names[AF_COUNT] = {
    "T",  "LEN", "A",   "D",   "HTML", "LE", "LM", "RE", "RM", "BI", "BP", "RT", "SX",
    "SY", "SCX", "U",   "LC",  "LIS",  "RC", "RIS", "LX", "CX", "RX", "TY", "CY", "BY",
    "HL", "WW",  "BK",  "IV",  "SEL",  "UL", "TC", "PRY", "MRX", "WR", "L", "X", "Q",
    "FST", "B",  "S",   "BD",  "C",    "CA", "RD", "UD", "P",  "M",  "TRM", "Z", "H",
    "TR", "LS",  "SK",  "PU",  "SIF",  "FS", "NC", "DD", "DL", "DRT",
};

#define BIT(f) ((uint64_t)1 << (f))
#define ARG_FLAGS ((BIT(AF_U + 1)) - 1)

enum {
    C_TX, C_CR, C_SR, C_TB, C_PB, C_CU, C_MK, C_PT, C_CL, C_PL, C_LM, C_RM, C_HD, C_FO, C_ID,
    C_FG, C_BG, C_FD, C_BD, C_WW, C_HL, C_BK, C_IV, C_UL, C_SX, C_SY, C_CM, C_AN, C_LK, C_BT,
    C_DA, C_CB, C_LS, C_MA, C_MU, C_HX, C_TR, C_SP, C_IB, C_IS, C_SO, C_HC, C_ER, C_BM, C_COUNT
};

static const char *const cmd_names[C_COUNT] = {
    "TX", "CR", "SR", "TB", "PB", "CU", "MK", "PT", "CL", "PL", "LM", "RM", "HD", "FO", "ID",
    "FG", "BG", "FD", "BD", "WW", "HL", "BK", "IV", "UL", "SX", "SY", "CM", "AN", "LK", "BT",
    "DA", "CB", "LS", "MA", "MU", "HX", "TR", "SP", "IB", "IS", "SO", "HC", "ER", "BM",
};

static const char *const color_names[COLORS] = {
    "BLACK",  "BLUE",   "GREEN",   "CYAN",    "RED",   "PURPLE",   "BROWN",  "LTGRAY",
    "DKGRAY", "LTBLUE", "LTGREEN", "LTCYAN",  "LTRED", "LTPURPLE", "YELLOW", "WHITE",
};

static const uint32_t colors[COLORS] = {
    0xff000000, 0xff0000aa, 0xff00aa00, 0xff00aaaa, 0xffaa0000, 0xffaa00aa, 0xffaa5500,
    0xffaaaaaa, 0xff555555, 0xff5555ff, 0xff55ff55, 0xff55ffff, 0xffff5555, 0xffff55ff,
    0xffffff55, 0xffffffff,
};

static int lookup(const char *const *names, int n, const char *s)
{
    for (int i = 0; i < n; i++)
        if (!strcmp(names[i], s))
            return i;
    return -1;
}

static char *copy(const char *s, size_t n)
{
    char *out = malloc(n + 1);
    if (out) {
        memcpy(out, s, n);
        out[n] = 0;
    }
    return out;
}

static bool is_word(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static void skip_blank(const char **p, const char *end)
{
    while (*p < end && (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r'))
        (*p)++;
}

static bool word(const char **p, const char *end, char *out, size_t n)
{
    skip_blank(p, end);
    size_t len = 0;
    while (*p < end && is_word(**p)) {
        if (len + 1 < n)
            out[len++] = **p;
        (*p)++;
    }
    out[len] = 0;
    return len > 0;
}

static char *string_value(const char **p, const char *end)
{
    char *out = malloc((size_t)(end - *p) + 1);
    if (!out)
        return NULL;
    size_t len = 0;
    (*p)++;
    while (*p < end && **p != '"') {
        char c = *(*p)++;
        if (c == '\\' && *p < end) {
            c = *(*p)++;
            c = c == 'n' ? '\n' : c == 't' ? ' ' : c;
        } else if (c == '$' && *p < end && **p == '$') {
            (*p)++;
        }
        out[len++] = c;
    }
    if (*p < end)
        (*p)++;
    out[len] = 0;
    return out;
}

static long number_value(const char **p, const char *end, long fallback)
{
    skip_blank(p, end);
    int sign = 1;
    while (*p < end && (**p == '-' || **p == '+')) {
        if (**p == '-')
            sign = -sign;
        (*p)++;
    }
    skip_blank(p, end);
    if (*p >= end || !is_word(**p))
        return fallback;
    if (**p >= '0' && **p <= '9') {
        char *stop;
        long v = strtol(*p, &stop, 0);
        *p = stop;
        if (v > 100000)
            v = 100000;
        return sign * v;
    }
    char name[24];
    word(p, end, name, sizeof name);
    int c = lookup(color_names, COLORS, name);
    return c < 0 ? fallback : c;
}

static Entry *add_entry(DolDoc *d, int cmd)
{
    if (d->count == d->cap) {
        int cap = d->cap ? d->cap * 2 : 64;
        Entry *grown = realloc(d->entries, (size_t)cap * sizeof *grown);
        if (!grown)
            return NULL;
        d->entries = grown;
        d->cap = cap;
    }
    Entry *e = &d->entries[d->count++];
    memset(e, 0, sizeof *e);
    e->cmd = cmd;
    return e;
}

static uint64_t default_flags(int cmd)
{
    switch (cmd) {
    case C_CM:
        return BIT(AF_LE) | BIT(AF_RE);
    case C_LK:
        return BIT(AF_L) | BIT(AF_UL) | BIT(AF_T);
    case C_TR:
        return BIT(AF_TR) | BIT(AF_C) | BIT(AF_CA) | BIT(AF_UL) | BIT(AF_T);
    case C_MA:
    case C_MU:
        return BIT(AF_X) | BIT(AF_UL) | BIT(AF_T);
    case C_TX:
    case C_AN:
    case C_BT:
    case C_CB:
    case C_DA:
    case C_SP:
    case C_IB:
    case C_BM:
        return BIT(AF_T);
    default:
        return 0;
    }
}

static bool takes_number(int cmd)
{
    return (cmd >= C_PL && cmd <= C_SY);
}

static void parse_command(DolDoc *d, const char *p, const char *end)
{
    char name[24];
    if (!word(&p, end, name, sizeof name))
        return;
    int color = lookup(color_names, COLORS, name);
    int cmd = color >= 0 ? C_FG : lookup(cmd_names, C_COUNT, name);
    if (cmd < 0)
        return;
    Entry *e = add_entry(d, cmd);
    if (!e)
        return;
    e->flags = default_flags(cmd);
    e->num[0] = color;
    skip_blank(&p, end);
    while (p < end && (*p == '+' || *p == '-')) {
        bool on = *p++ == '+';
        if (!word(&p, end, name, sizeof name))
            break;
        int f = lookup(flag_names, AF_COUNT, name);
        if (f >= 0)
            e->flags = on ? e->flags | BIT(f) : e->flags & ~BIT(f);
        skip_blank(&p, end);
    }
    if (takes_number(cmd)) {
        while (p < end && (*p == ',' || *p == ' '))
            p++;
        e->num[0] = number_value(&p, end, color >= 0 ? color : -1);
        if (cmd == C_ID && e->num[0] == -1 && !(p > end - 3 && p[-1] == '1'))
            e->num[0] = 0;
        return;
    }
    uint64_t done = 0;
    for (;;) {
        while (p < end && (*p == ',' || *p == ' ' || *p == '\n'))
            p++;
        if (p >= end)
            break;
        const char *mark = p;
        int f = -1;
        if (*p != '"' && word(&p, end, name, sizeof name)) {
            f = lookup(flag_names, AF_COUNT, name);
            skip_blank(&p, end);
            if (f >= 0 && p < end && *p == '=') {
                p++;
            } else {
                p = mark;
                f = -1;
            }
        }
        if (f < 0) {
            uint64_t pending = e->flags & ARG_FLAGS & ~done;
            for (f = 0; f <= AF_U && !(pending & BIT(f)); f++)
                ;
            if (f > AF_U)
                break;
        }
        skip_blank(&p, end);
        if (p >= end)
            break;
        done |= BIT(f);
        e->flags |= BIT(f);
        if (*p == '"') {
            char *value = string_value(&p, end);
            if (f == AF_T) {
                free(e->tag);
                e->tag = value;
            } else if (f == AF_A) {
                free(e->aux);
                e->aux = value;
            } else {
                free(value);
            }
        } else {
            const char *before = p;
            long v = number_value(&p, end, 0);
            if (f == AF_BI)
                e->bin = v;
            if (f == AF_LE)
                e->num[0] = v;
            else if (f == AF_RE)
                e->num[1] = v;
            if (p == before)
                break;
        }
    }
}

static void add_text(DolDoc *d, const char *s, size_t n)
{
    if (!n)
        return;
    Entry *e = add_entry(d, C_TX);
    if (e) {
        e->flags = BIT(AF_T);
        e->tag = copy(s, n);
    }
}

static uint32_t get32(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void parse_bins(DolDoc *d, const unsigned char *p, const unsigned char *end)
{
    while (end - p >= 16) {
        uint32_t num = get32(p), size = get32(p + 8);
        p += 16;
        if (size > (size_t)(end - p))
            return;
        Bin *grown = realloc(d->bins, (size_t)(d->nbins + 1) * sizeof *grown);
        if (!grown)
            return;
        d->bins = grown;
        unsigned char *data = malloc(size ? size : 1);
        if (!data)
            return;
        memcpy(data, p, size);
        d->bins[d->nbins++] = (Bin){num, data, size};
        p += size;
    }
}

DolDoc *doldoc_parse(const void *data, size_t len)
{
    DolDoc *d = calloc(1, sizeof *d);
    if (!d)
        return NULL;
    const char *src = data;
    const char *zero = memchr(src, 0, len);
    const char *end = zero ? zero : src + len;
    d->source_len = (size_t)(end - src);
    d->source = copy(src, d->source_len);
    if (!d->source) {
        free(d);
        return NULL;
    }
    if (zero)
        parse_bins(d, (const unsigned char *)zero + 1, (const unsigned char *)src + len);
    const char *p = src, *start = src;
    while (p < end) {
        unsigned char c = (unsigned char)*p;
        if (c >= 32 && c != '$') {
            p++;
            continue;
        }
        add_text(d, start, (size_t)(p - start));
        if (c == '$' && p + 1 < end && p[1] == '$') {
            add_text(d, "$", 1);
            p += 2;
        } else if (c == '$') {
            const char *q = p + 1;
            bool quoted = false;
            while (q < end && (quoted || *q != '$')) {
                if (quoted && *q == '\\' && q + 1 < end)
                    q++;
                else if (*q == '"')
                    quoted = !quoted;
                else if (*q == '$' && q + 1 < end)
                    q++;
                q++;
            }
            parse_command(d, p + 1, q);
            p = q < end ? q + 1 : end;
        } else {
            if (c == '\n')
                add_entry(d, C_CR);
            else if (c == '\t')
                add_entry(d, C_TB);
            p++;
        }
        start = p;
    }
    add_text(d, start, (size_t)(end - start));
    return d;
}

static void clear_runs(DolDoc *d)
{
    for (int i = 0; i < d->nruns; i++) {
        free(d->runs[i].text);
        free(d->runs[i].target);
        free(d->runs[i].picture.px);
    }
    d->nruns = 0;
}

void doldoc_free(DolDoc *d)
{
    if (!d)
        return;
    clear_runs(d);
    for (int i = 0; i < d->count; i++) {
        free(d->entries[i].tag);
        free(d->entries[i].aux);
    }
    for (int i = 0; i < d->nbins; i++)
        free(d->bins[i].data);
    free(d->bins);
    free(d->source);
    free(d->entries);
    free(d->runs);
    free(d);
}

void doldoc_set_picture_loader(DolDoc *d, DolDocPictureFn load, void *ud)
{
    d->load = load;
    d->ud = ud;
}

const char *doldoc_text(const DolDoc *d, size_t *len)
{
    if (len)
        *len = d->source_len;
    return d->source;
}

const unsigned char *doldoc_bin(const DolDoc *d, uint32_t num, size_t *size)
{
    for (int i = 0; i < d->nbins; i++)
        if (d->bins[i].num == num) {
            if (size)
                *size = d->bins[i].size;
            return d->bins[i].data;
        }
    return NULL;
}

static void put32(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

bool doldoc_write(FILE *out, const char *text, size_t len, const DolDocBin *bins, int count)
{
    if (fwrite(text, 1, len, out) != len)
        return false;
    if (count && fputc(0, out) == EOF)
        return false;
    for (int i = 0; i < count; i++) {
        unsigned char head[16];
        if (bins[i].size > UINT32_MAX)
            return false;
        put32(head, bins[i].num);
        put32(head + 4, 0);
        put32(head + 8, (uint32_t)bins[i].size);
        put32(head + 12, 1);
        if (fwrite(head, sizeof head, 1, out) != 1 ||
            fwrite(bins[i].data, 1, bins[i].size, out) != bins[i].size)
            return false;
    }
    return true;
}

typedef struct {
    DolDoc *doc;
    int cols, col, y, indent, left, right;
    bool wrap, underline, invert, wrapped;
    uint32_t fg, bg;
    struct {
        int level;
        bool entered;
    } trees[TREE_DEPTH];
    int ntrees;
} Layout;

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
    l->y += DOLDOC_LINE_H;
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

static void put_piece(Layout *l, const char *s, size_t n, RunKind kind, const char *target,
                      int entry, bool underline)
{
    Run *r = add_run(l->doc);
    if (!r)
        return;
    r->text = copy(s, n);
    r->target = target ? copy(target, strlen(target)) : NULL;
    r->kind = kind;
    r->entry = entry;
    r->x = MARGIN + l->col * DOLDOC_CHAR_W;
    r->y = l->y;
    r->w = (r->text ? doldoc_utf8_count(r->text) : 0) * DOLDOC_CHAR_W;
    r->h = DOLDOC_LINE_H;
    r->fg = l->invert ? l->bg : l->fg;
    r->bg = l->invert ? l->fg : l->bg;
    r->underline = underline || l->underline;
    l->col += r->w / DOLDOC_CHAR_W;
}

static void put_text(Layout *l, const char *s, RunKind kind, const char *target, int entry,
                     uint64_t flags)
{
    bool underline = flags & BIT(AF_UL);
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
        char *piece = copy(s, n);
        if (!piece)
            return;
        int chars = doldoc_utf8_count(piece);
        free(piece);
        if (l->col == 0)
            l->col = line_start(l);
        int limit = l->cols - l->right;
        if (l->wrap && l->col + chars > limit && l->col > line_start(l)) {
            new_line(l);
            l->wrapped = true;
            s += spaces;
            continue;
        }
        if (l->wrap && l->col + chars > limit && limit > l->col) {
            chars = limit - l->col;
            n = bytes_for(s, chars);
        }
        put_piece(l, s, n, kind, target, entry, underline);
        s += n;
    }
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

static void put_tree(Layout *l, Entry *e, int index)
{
    while (l->ntrees && l->trees[l->ntrees - 1].level >= l->indent)
        l->ntrees--;
    const char *tag = e->tag ? e->tag : "";
    size_t n = strlen(tag) + 4;
    char *label = malloc(n);
    if (!label)
        return;
    memcpy(label, e->open ? "-] " : "+] ", 3);
    memcpy(label + 3, tag, n - 3);
    uint32_t fg = l->fg;
    l->fg = colors[5];
    put_text(l, label, RUN_TREE, NULL, index, e->flags);
    l->fg = fg;
    free(label);
    if (!e->open && l->ntrees < TREE_DEPTH) {
        l->trees[l->ntrees].level = l->indent;
        l->trees[l->ntrees].entered = false;
        l->ntrees++;
    }
}

static void put_picture(Layout *l, const Entry *e, int index)
{
    DolDoc *d = l->doc;
    const char *name = e->tag ? e->tag : "";
    size_t size = 0;
    const unsigned char *bin = e->bin > 0 ? doldoc_bin(d, (uint32_t)e->bin, &size) : NULL;
    DolDocImage img = {0, 0, NULL};
    if (!d->load || !d->load(d->ud, name, bin, size, &img) || img.w < 1 || img.h < 1) {
        free(img.px);
        put_text(l, "[picture]", RUN_TEXT, NULL, index, e->flags);
        return;
    }
    if (l->col)
        new_line(l);
    int width = l->cols * DOLDOC_CHAR_W;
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
    r->x = MARGIN + (e->flags & BIT(AF_CX) ? (width - w) / 2 : line_start(l) * DOLDOC_CHAR_W);
    r->y = l->y;
    r->w = w;
    r->h = h > 0 ? h : 1;
    l->y += r->h + 2;
}

static void set_color(uint32_t *slot, long value, uint32_t fallback)
{
    *slot = value >= 0 && value < COLORS ? colors[value] : fallback;
}

void doldoc_layout(DolDoc *d, int width)
{
    clear_runs(d);
    Layout l = {.doc = d, .y = 2, .wrap = true, .fg = colors[0], .bg = colors[15]};
    l.cols = (width - 2 * MARGIN) / DOLDOC_CHAR_W;
    if (l.cols < 16)
        l.cols = 16;
    uint32_t dft_fg = colors[0], dft_bg = colors[15];
    for (int i = 0; i < d->count; i++) {
        Entry *e = &d->entries[i];
        long v = e->num[0];
        switch (e->cmd) {
        case C_ID:
            indent_by(&l, v);
            continue;
        case C_FG:
            set_color(&l.fg, v, dft_fg);
            continue;
        case C_BG:
            set_color(&l.bg, v, dft_bg);
            continue;
        case C_FD:
            set_color(&dft_fg, v, colors[0]);
            l.fg = dft_fg;
            continue;
        case C_BD:
            set_color(&dft_bg, v, colors[15]);
            l.bg = dft_bg;
            continue;
        case C_LM:
            l.left = v > 0 ? (int)v : 0;
            continue;
        case C_RM:
            l.right = v > 0 ? (int)v : 0;
            continue;
        case C_WW:
            l.wrap = v != 0;
            continue;
        case C_UL:
            l.underline = v > 0;
            continue;
        case C_IV:
            l.invert = v > 0;
            continue;
        default:
            break;
        }
        if (hidden(&l)) {
            e->y = l.y;
            continue;
        }
        bool wrapped = l.wrapped;
        l.wrapped = false;
        switch (e->cmd) {
        case C_CR:
            if (!(wrapped && l.col == 0))
                new_line(&l);
            break;
        case C_TB:
            l.col = (l.col / 8 + 1) * 8;
            break;
        case C_PB:
            if (l.col)
                new_line(&l);
            new_line(&l);
            break;
        case C_CL:
            clear_runs(d);
            l.col = 0;
            l.y = 2;
            break;
        case C_TX:
            if (e->tag)
                put_text(&l, e->tag, RUN_TEXT, NULL, i, e->flags);
            break;
        case C_LK: {
            const char *tag = e->tag ? e->tag : e->aux;
            if (!tag)
                break;
            uint32_t fg = l.fg;
            l.fg = colors[4];
            put_text(&l, tag, RUN_LINK, e->aux ? e->aux : tag, i, e->flags);
            l.fg = fg;
            break;
        }
        case C_TR:
            put_tree(&l, e, i);
            break;
        case C_MA:
        case C_MU:
        case C_BT:
        case C_CB:
            if (e->tag)
                put_text(&l, e->tag, RUN_TEXT, NULL, i, e->flags);
            break;
        case C_SP:
        case C_IB:
            put_text(&l, "[sprite]", RUN_TEXT, NULL, i, 0);
            break;
        case C_BM:
            put_picture(&l, e, i);
            break;
        case C_AN:
            e->y = l.y;
            break;
        case C_CM: {
            int base = e->flags & BIT(AF_LX) ? 0
                       : e->flags & BIT(AF_CX) ? l.cols / 2
                       : e->flags & BIT(AF_RX) ? l.cols
                                               : l.col;
            long col = base + v;
            l.col = col < 0 ? 0 : col > l.cols ? l.cols : (int)col;
            long y = l.y + e->num[1] * DOLDOC_LINE_H;
            l.y = y < 0 ? 0 : y > 1 << 24 ? 1 << 24 : (int)y;
            break;
        }
        default:
            break;
        }
    }
    d->height = l.y + DOLDOC_LINE_H * 2;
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

int doldoc_height(const DolDoc *d)
{
    return d->height;
}

static void fill(DolDocImage *out, int x, int y, int w, int h, uint32_t color)
{
    int x1 = x + w > out->w ? out->w : x + w, y1 = y + h > out->h ? out->h : y + h;
    for (int j = y < 0 ? 0 : y; j < y1; j++)
        for (int i = x < 0 ? 0 : x; i < x1; i++)
            out->px[(size_t)j * (size_t)out->w + (size_t)i] = color;
}

void doldoc_draw_text(DolDocImage *out, int x, int y, const char *text, int scale,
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
        cx += 6 * scale;
    }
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

void doldoc_render(const DolDoc *d, DolDocImage *out, int x, int y, int w, int h, int scroll)
{
    if (w < 1 || h < 1)
        return;
    DolDocImage page = {w, h, malloc((size_t)w * (size_t)h * sizeof *page.px)};
    if (!page.px)
        return;
    fill(&page, 0, 0, w, h, colors[15]);
    for (int i = 0; i < d->nruns; i++) {
        const Run *r = &d->runs[i];
        int top = r->y - scroll;
        if (top + r->h < 0 || top >= h)
            continue;
        if (r->kind == RUN_PICTURE) {
            draw_picture(&page, r, top);
            continue;
        }
        if (!r->text)
            continue;
        if (r->bg != colors[15])
            fill(&page, r->x, top, r->w, r->h, r->bg);
        doldoc_draw_text(&page, r->x, top + 1, r->text, 1, r->fg);
        if (r->underline)
            fill(&page, r->x, top + r->h - 1, r->w, 1, r->fg);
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
    for (int i = 0; i < d->nruns; i++) {
        const Run *r = &d->runs[i];
        if ((r->kind == RUN_LINK || r->kind == RUN_TREE) && x >= r->x && x < r->x + r->w &&
            y >= r->y && y < r->y + r->h)
            return r;
    }
    return NULL;
}

DolDocHit doldoc_at(const DolDoc *d, int x, int y, const char **target)
{
    const Run *r = run_at(d, x, y);
    if (target)
        *target = r ? r->target : NULL;
    return !r ? DOLDOC_HIT_NONE : r->kind == RUN_TREE ? DOLDOC_HIT_TREE : DOLDOC_HIT_LINK;
}

DolDocHit doldoc_click(DolDoc *d, int x, int y, const char **target)
{
    const Run *r = run_at(d, x, y);
    DolDocHit hit = doldoc_at(d, x, y, target);
    if (hit == DOLDOC_HIT_TREE)
        d->entries[r->entry].open = !d->entries[r->entry].open;
    return hit;
}
