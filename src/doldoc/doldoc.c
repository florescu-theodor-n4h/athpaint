/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

static const char *const flag_names[AF_COUNT] = {
    "T",  "LEN", "A",   "D",   "HTML", "LE", "LM", "RE", "RM", "BI", "BP", "RT", "SX",
    "SY", "SCX", "U",   "LC",  "LIS",  "RC", "RIS", "LX", "CX", "RX", "TY", "CY", "BY",
    "HL", "WW",  "BK",  "IV",  "SEL",  "UL", "TC", "PRY", "MRX", "WR", "L", "X", "Q",
    "FST", "B",  "S",   "BD",  "C",    "CA", "RD", "UD", "P",  "M",  "TRM", "Z", "H",
    "TR", "LS",  "SK",  "PU",  "SIF",  "FS", "NC", "DD", "DL", "DRT",
};

#define ARG_FLAGS ((BIT(AF_U + 1)) - 1)

static const char *const cmd_names[C_COUNT] = {
    "TX", "CR", "SR", "TB", "PB", "CU", "MK", "PT", "CL", "PL", "LM", "RM", "HD", "FO", "ID",
    "FG", "BG", "FD", "BD", "WW", "HL", "BK", "IV", "UL", "SX", "SY", "CM", "AN", "LK", "BT",
    "DA", "CB", "LS", "MA", "MU", "HX", "TR", "SP", "IB", "IS", "SO", "HC", "ER", "BM",
};

static const char *const color_names[COLORS] = {
    "BLACK",  "BLUE",   "GREEN",   "CYAN",    "RED",   "PURPLE",   "BROWN",  "LTGRAY",
    "DKGRAY", "LTBLUE", "LTGREEN", "LTCYAN",  "LTRED", "LTPURPLE", "YELLOW", "WHITE",
};

static int lookup(const char *const *names, int n, const char *s)
{
    for (int i = 0; i < n; i++)
        if (!strcmp(names[i], s))
            return i;
    return -1;
}

char *doldoc_int_copy(const char *s, size_t n)
{
    char *out = malloc(n + 1);
    if (out) {
        if (n)
            memcpy(out, s, n);
        out[n] = 0;
    }
    return out;
}

static char *copy_string(const char *s)
{
    return doldoc_int_copy(s, strlen(s));
}

static bool valid_utf8(const unsigned char *s)
{
    while (*s) {
        int n = *s < 0x80 ? 0 : (*s & 0xe0) == 0xc0 && *s >= 0xc2 ? 1
                : (*s & 0xf0) == 0xe0 ? 2 : (*s & 0xf8) == 0xf0 && *s <= 0xf4 ? 3 : -1;
        if (n < 0)
            return false;
        s++;
        while (n--)
            if ((*s++ & 0xc0) != 0x80)
                return false;
    }
    return true;
}

char *doldoc_int_utf8(const char *s)
{
    static const uint16_t high[128] = {
        0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb, 0x00e8,
        0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5, 0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2,
        0x00fb, 0x00f9, 0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192, 0x00e1,
        0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba, 0x00bf, 0x2310, 0x00ac, 0x00bd,
        0x00bc, 0x00a1, 0x00ab, 0x00bb, 0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562,
        0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510, 0x2514, 0x2534,
        0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f, 0x255a, 0x2554, 0x2569, 0x2566, 0x2560,
        0x2550, 0x256c, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b,
        0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580, 0x03b1, 0x00df, 0x0393,
        0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6,
        0x03b5, 0x2229, 0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248, 0x00b0,
        0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x00a0,
    };
    if (valid_utf8((const unsigned char *)s))
        return copy_string(s);
    char *out = malloc(strlen(s) * 3 + 1);
    if (!out)
        return NULL;
    size_t n = 0;
    for (; *s; s++) {
        unsigned c = (unsigned char)*s;
        if (c >= 128)
            c = high[c - 128];
        if (c < 0x80) {
            out[n++] = (char)c;
        } else if (c < 0x800) {
            out[n++] = (char)(0xc0 | c >> 6);
            out[n++] = (char)(0x80 | (c & 63));
        } else {
            out[n++] = (char)(0xe0 | c >> 12);
            out[n++] = (char)(0x80 | (c >> 6 & 63));
            out[n++] = (char)(0x80 | (c & 63));
        }
    }
    out[n] = 0;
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

static int hex_digit(char c)
{
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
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
            if (c == 'x' && end - *p >= 2 && hex_digit((*p)[0]) >= 0 && hex_digit((*p)[1]) >= 0) {
                c = (char)(hex_digit((*p)[0]) * 16 + hex_digit((*p)[1]));
                *p += 2;
            } else {
                c = c == 'n' ? '\n' : c == 't' ? ' ' : c == 'd' ? '$' : c;
            }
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
        int base = 10;
        if (end - *p > 2 && (*p)[0] == '0' && ((*p)[1] == 'x' || (*p)[1] == 'X')) {
            base = 16;
            *p += 2;
        }
        long v = 0;
        int digit;
        while (*p < end && (digit = hex_digit(**p)) >= 0 && digit < base) {
            v = v * base + digit;
            v = v > 100000 ? 100000 : v;
            (*p)++;
        }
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
    e->widget = -1;
    return e;
}

uint64_t doldoc_int_default_flags(int cmd)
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
    case C_BT:
        return BIT(AF_X) | BIT(AF_B) | BIT(AF_T);
    case C_CB:
        return BIT(AF_CA) | BIT(AF_T);
    case C_DA:
        return BIT(AF_TRM) | BIT(AF_T);
    case C_LS:
        return BIT(AF_LS) | BIT(AF_T);
    case C_TX:
    case C_AN:
    case C_SP:
    case C_IB:
    case C_BM:
        return BIT(AF_T);
    default:
        return 0;
    }
}

static void keep_string(char **slot, char *value)
{
    free(*slot);
    *slot = value;
}

static void parse_argument(Entry *e, int f, const char **p, const char *end, const char *base)
{
    if (**p == '"') {
        const char *at = *p;
        char *value = string_value(p, end);
        if (f == AF_T) {
            e->tag_at = (size_t)(at - base);
            e->tag_end = (size_t)(*p - base);
            keep_string(&e->tag, value);
        } else if (f == AF_A) {
            keep_string(&e->aux, value);
        } else if (f == AF_D) {
            keep_string(&e->define, value);
        } else if (f == AF_LM) {
            keep_string(&e->lm, value);
        } else {
            free(value);
        }
        return;
    }
    const char *before = *p, *stop = *p;
    while (stop < end && *stop != ',' && *stop != '\n')
        stop++;
    long v = number_value(p, end, 0);
    if (f == AF_LE && (e->cmd == C_BT || e->cmd == C_MU || e->cmd == C_SP || e->cmd == C_IB ||
                       e->cmd == C_MA))
        keep_string(&e->exp, doldoc_int_copy(before, (size_t)(stop - before)));
    if (f == AF_BI)
        e->bin = v;
    else if (f == AF_LEN)
        e->len = v < 0 ? 0 : v > 4096 ? 4096 : v;
    else if (f == AF_SX)
        e->sx = v < -7 ? -7 : v > 7 ? 7 : (int)v;
    else if (f == AF_SY)
        e->sy = v < -7 ? -7 : v > 7 ? 7 : (int)v;
    else if (f == AF_LE)
        e->num[0] = v;
    else if (f == AF_RE)
        e->num[1] = v;
    if (*p == before)
        while (*p < stop)
            (*p)++;
}

static void parse_command(DolDoc *d, const char *p, const char *end, size_t start, size_t stop)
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
    e->start = start;
    e->end = stop;
    e->flags = doldoc_int_default_flags(cmd);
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
    e->flags0 = e->flags;
    if (cmd >= C_PL && cmd <= C_SY) {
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
        e->flags0 |= BIT(f);
        parse_argument(e, f, &p, end, d->source);
    }
}

static void add_text(DolDoc *d, const char *s, size_t n)
{
    if (!n)
        return;
    Entry *e = add_entry(d, C_TX);
    if (e) {
        e->flags = e->flags0 = BIT(AF_T);
        e->tag = doldoc_int_copy(s, n);
    }
}

static char *data_name(const char *format)
{
    size_t n = strcspn(format, "%");
    while (n && (format[n - 1] == ' ' || format[n - 1] == ':' || format[n - 1] == '='))
        n--;
    while (n && *format == ' ') {
        format++;
        n--;
    }
    return doldoc_int_copy(format, n);
}

static bool is_widget(const Entry *e)
{
    switch (e->cmd) {
    case C_DA:
    case C_CB:
    case C_LS:
    case C_MA:
    case C_MU:
    case C_BT:
    case C_TR:
        return true;
    case C_SP:
    case C_IB:
        return e->lm || e->exp;
    default:
        return false;
    }
}

static void prepare_widgets(DolDoc *d)
{
    d->widgets = calloc((size_t)d->count + 1, sizeof *d->widgets);
    for (int i = 0; d->widgets && i < d->count; i++) {
        Entry *e = &d->entries[i];
        if (e->cmd == C_MA && !e->tag && e->lm)
            e->tag = copy_string(e->lm);
        if (!is_widget(e))
            continue;
        const char *tag = e->tag ? e->tag : "";
        if (e->cmd == C_DA)
            e->value = copy_string(tag);
        if (e->cmd == C_LS) {
            size_t n = strlen(tag);
            if (*tag == '[') {
                tag++;
                n--;
                n -= n && tag[n - 1] == ']';
            }
            e->value = doldoc_int_copy(tag, n);
        }
        if (e->value)
            e->value0 = copy_string(e->value);
        e->name = e->cmd == C_DA   ? data_name(e->aux ? e->aux : "")
                  : e->cmd == C_LS ? copy_string(e->define ? e->define : "")
                                   : copy_string(e->tag ? e->tag : "");
        e->widget = d->nwidgets;
        d->widgets[d->nwidgets++] = i;
    }
}

static void parse_text(DolDoc *d)
{
    const char *src = d->source, *end = src + d->source_len;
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
            const char *next = q < end ? q + 1 : end;
            parse_command(d, p + 1, q, (size_t)(p - src), (size_t)(next - src));
            p = next;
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
}

static uint32_t get32(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void parse_bins(DolDoc *d)
{
    if (!d->tail_len)
        return;
    const unsigned char *p = d->tail + 1, *end = d->tail + d->tail_len;
    while (end - p >= 16) {
        uint32_t size = get32(p + 8);
        if (size > (size_t)(end - p - 16))
            break;
        Bin *grown = realloc(d->bins, (size_t)(d->nbins + 1) * sizeof *grown);
        if (!grown)
            break;
        d->bins = grown;
        unsigned char *data = (unsigned char *)doldoc_int_copy((const char *)p + 16, size);
        if (!data)
            break;
        d->bins[d->nbins++] = (Bin){get32(p), get32(p + 4), get32(p + 12), data, size};
        p += 16 + (size_t)size;
    }
    d->junk_at = (size_t)(p - d->tail);
}

DolDoc *doldoc_parse(const void *data, size_t len)
{
    DolDoc *d = calloc(1, sizeof *d);
    if (!d)
        return NULL;
    const char *src = data ? data : "";
    len = data ? len : 0;
    const char *zero = memchr(src, 0, len);
    d->source_len = zero ? (size_t)(zero - src) : len;
    d->source = doldoc_int_copy(src, d->source_len);
    d->tail_len = len - d->source_len;
    d->tail = (unsigned char *)doldoc_int_copy(src + d->source_len, d->tail_len);
    d->char_w = DOLDOC_CHAR_W;
    d->line_h = DOLDOC_LINE_H;
    d->focus = -1;
    if (!d->source || !d->tail) {
        doldoc_free(d);
        return NULL;
    }
    parse_bins(d);
    parse_text(d);
    prepare_widgets(d);
    return d;
}

const Define *doldoc_int_define(const DolDoc *d, const char *name)
{
    for (int i = 0; name && i < d->ndefines; i++)
        if (!strcmp(d->defines[i].name, name))
            return &d->defines[i];
    return NULL;
}

static void free_define(Define *def)
{
    for (int i = 0; def->items && i < def->count; i++)
        free(def->items[i]);
    free(def->items);
    free(def->name);
}

bool doldoc_define(DolDoc *d, const char *name, const char *const *items, int count)
{
    if (count < 0 || count > 65536)
        return false;
    Define def = {copy_string(name), calloc((size_t)count + 1, sizeof *def.items), count};
    bool ok = def.name && def.items;
    for (int i = 0; ok && i < count; i++)
        ok = (def.items[i] = copy_string(items[i])) != NULL;
    Define *slot = (Define *)doldoc_int_define(d, name);
    if (ok && !slot) {
        Define *grown = realloc(d->defines, (size_t)(d->ndefines + 1) * sizeof *grown);
        if (grown) {
            d->defines = grown;
            slot = &d->defines[d->ndefines++];
            memset(slot, 0, sizeof *slot);
        }
        ok = grown != NULL;
    }
    if (!ok) {
        free_define(&def);
        return false;
    }
    free_define(slot);
    *slot = def;
    doldoc_int_relayout(d);
    return true;
}

void doldoc_int_clear_runs(DolDoc *d)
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
    doldoc_int_clear_runs(d);
    for (int i = 0; i < d->count; i++) {
        Entry *e = &d->entries[i];
        free(e->tag);
        free(e->aux);
        free(e->lm);
        free(e->define);
        free(e->exp);
        free(e->name);
        free(e->value);
        free(e->value0);
    }
    for (int i = 0; i < d->nbins; i++)
        free(d->bins[i].data);
    for (int i = 0; i < d->ndefines; i++)
        free_define(&d->defines[i]);
    free(d->defines);
    free(d->widgets);
    free(d->bins);
    free(d->source);
    free(d->tail);
    free(d->entries);
    free(d->runs);
    free(d);
}

void doldoc_set_picture_loader(DolDoc *d, DolDocPictureFn load, void *ud)
{
    d->load = load;
    d->ud = ud;
}
