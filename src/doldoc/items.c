/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "layout.h"

#include <stdlib.h>
#include <string.h>

DolDocHit doldoc_int_hit(const Entry *e)
{
    switch (e->cmd) {
    case C_LK:
        return DOLDOC_HIT_LINK;
    case C_TR:
        return DOLDOC_HIT_TREE;
    case C_CB:
        return DOLDOC_HIT_CHECK;
    case C_LS:
        return DOLDOC_HIT_LIST;
    case C_DA:
        return DOLDOC_HIT_DATA;
    case C_MA:
    case C_MU:
    case C_BT:
        return e->lm ? DOLDOC_HIT_MACRO : DOLDOC_HIT_BUTTON;
    case C_SP:
    case C_IB:
        if (e->lm)
            return DOLDOC_HIT_MACRO;
        if (e->exp)
            return DOLDOC_HIT_BUTTON;
        break;
    default:
        break;
    }
    return e->flags & BIT(AF_L) && e->aux ? DOLDOC_HIT_LINK : DOLDOC_HIT_NONE;
}

static void colored(Layout *l, int color, const char *s, uint64_t flags)
{
    uint32_t fg = l->fg;
    l->fg = doldoc_color(color);
    doldoc_int_put_text(l, s, flags);
    l->fg = fg;
}

static void put_tree(Layout *l, const Entry *e)
{
    while (l->ntrees && l->trees[l->ntrees - 1].level >= l->indent)
        l->ntrees--;
    bool open = !(e->flags & BIT(AF_C));
    const char *tag = e->tag ? e->tag : "";
    size_t n = strlen(tag) + 4;
    char *label = malloc(n);
    if (!label)
        return;
    memcpy(label, open ? "-] " : "+] ", 3);
    memcpy(label + 3, tag, n - 3);
    colored(l, 5, label, e->flags);
    free(label);
    if (!open && l->ntrees < TREE_DEPTH) {
        l->trees[l->ntrees].level = l->indent;
        l->trees[l->ntrees].entered = false;
        l->ntrees++;
    }
}

static const char *literal(const char *s, char *out, size_t *n)
{
    size_t len = 0;
    while (*s && (*s != '%' || s[1] == '%')) {
        if (*s == '%')
            s++;
        out[len++] = *s++;
    }
    out[len] = 0;
    *n = len;
    return s;
}

static void put_value(Layout *l, const char *value, uint64_t flags, bool focused)
{
    if (!focused) {
        doldoc_int_put_text(l, value, flags);
        return;
    }
    const char *p = value;
    for (int i = 0; i < l->doc->caret && doldoc_utf8_next(&p); i++)
        ;
    const char *next = p;
    if (*next)
        doldoc_utf8_next(&next);
    char *before = doldoc_int_copy(value, (size_t)(p - value));
    char *under = doldoc_int_copy(*p ? p : "_", *p ? (size_t)(next - p) : 1);
    if (before && under) {
        doldoc_int_put_text(l, before, flags);
        l->invert = !l->invert;
        doldoc_int_put_text(l, under, flags);
        l->invert = !l->invert;
        doldoc_int_put_text(l, next, flags);
    }
    free(before);
    free(under);
}

static void put_data(Layout *l, const Entry *e, bool focused)
{
    const char *format = e->aux ? e->aux : "";
    char *part = malloc(strlen(format) + 1);
    if (!part)
        return;
    size_t n = 0;
    const char *rest = literal(format, part, &n);
    doldoc_int_put_text(l, part, e->flags);
    int width = 0;
    bool left = false;
    if (*rest == '%') {
        for (rest++; *rest && strchr("-+ 0#,", *rest); rest++)
            left |= *rest == '-';
        for (; *rest >= '0' && *rest <= '9'; rest++)
            width = width < 200 ? width * 10 + *rest - '0' : width;
        rest += strspn(rest, ".0123456789hlz*");
        if (*rest)
            rest++;
    }
    const char *value = e->value ? e->value : "";
    int pad = width - doldoc_utf8_count(value);
    pad = pad < 0 ? 0 : pad > 200 ? 200 : pad;
    char spaces[201];
    memset(spaces, ' ', (size_t)pad);
    spaces[pad] = 0;
    if (!left)
        doldoc_int_put_text(l, spaces, e->flags);
    put_value(l, value, e->flags, focused);
    if (left)
        doldoc_int_put_text(l, spaces, e->flags);
    if (e->flags & BIT(AF_TRM))
        doldoc_int_put_text(l, "_", e->flags);
    literal(rest, part, &n);
    doldoc_int_put_text(l, part, e->flags);
    free(part);
}

static void put_boxed(Layout *l, const char *prefix, const char *s, const char *suffix,
                      uint64_t flags)
{
    size_t a = strlen(prefix), b = strlen(s), c = strlen(suffix);
    char *label = malloc(a + b + c + 1);
    if (!label)
        return;
    memcpy(label, prefix, a);
    memcpy(label + a, s, b);
    memcpy(label + a + b, suffix, c + 1);
    doldoc_int_put_text(l, label, flags);
    free(label);
}

static void put_sprite_entry(Layout *l, const Entry *e)
{
    if (e->tag && *e->tag) {
        int color = e->exp ? -1 : e->flags & BIT(AF_L) ? 4 : e->lm ? 9 : 10;
        if (color < 0)
            doldoc_int_put_text(l, e->tag, e->flags);
        else
            colored(l, color, e->tag, e->flags);
    }
    if (e->cmd == C_SP)
        doldoc_int_put_sprite(l, e);
}

void doldoc_int_put_item(Layout *l, Entry *e, int index)
{
    l->entry = index;
    l->hit = doldoc_int_hit(e);
    l->target = l->hit == DOLDOC_HIT_LINK ? (e->aux ? e->aux : e->tag)
                : l->hit == DOLDOC_HIT_MACRO ? e->lm
                : l->hit == DOLDOC_HIT_BUTTON ? e->exp
                                              : NULL;
    bool focused = e->widget >= 0 && e->widget == l->doc->focus;
    bool mark = focused && e->cmd != C_DA && e->cmd != C_TR;
    l->invert ^= mark;
    const char *tag = e->tag ? e->tag : "";
    switch (e->cmd) {
    case C_LK: {
        const char *label = e->tag ? e->tag : e->aux;
        if (label)
            colored(l, 4, label, e->flags);
        break;
    }
    case C_TR:
        put_tree(l, e);
        break;
    case C_MA:
        colored(l, 9, tag, e->flags);
        break;
    case C_MU:
        doldoc_int_put_text(l, tag, e->flags);
        break;
    case C_BT:
        l->border = e->flags & BIT(AF_B);
        doldoc_int_put_text(l, tag, e->flags);
        l->border = false;
        break;
    case C_CB:
        put_boxed(l, e->flags & BIT(AF_C) ? "[X] " : "[ ] ", tag, "", e->flags);
        break;
    case C_LS: {
        uint32_t fg = l->fg;
        l->fg = doldoc_color(5);
        put_boxed(l, "[", e->value ? e->value : "", "]", e->flags);
        l->fg = fg;
        break;
    }
    case C_DA:
        put_data(l, e, focused);
        break;
    default:
        put_sprite_entry(l, e);
        break;
    }
    l->invert ^= mark;
}

static bool in_list(const char *word, size_t n, const char *list)
{
    for (const char *p = list; (p = strstr(p, " ")) != NULL;) {
        p++;
        if (!strncmp(p, word, n) && p[n] == ' ')
            return true;
    }
    return false;
}

static bool identifier(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static size_t span(Layout *l, const char *s, int *color)
{
    static const char keywords[] =
        " if else for while do switch case break return goto class union extern public static "
        "sizeof start end try catch throw default asm lock interrupt ";
    static const char types[] = " U0 I8 U8 I16 U16 I32 U32 I64 U64 F64 Bool ";
    size_t n = 1;
    *color = -1;
    if (l->comment || (s[0] == '/' && s[1] == '*')) {
        const char *close = strstr(l->comment ? s : s + 2, "*/");
        l->comment = !close;
        *color = 2;
        return close ? (size_t)(close - s) + 2 : strlen(s);
    }
    if (s[0] == '/' && s[1] == '/') {
        *color = 2;
        return strcspn(s, "\n");
    }
    if (*s == '"' || *s == '\'') {
        while (s[n] && s[n] != *s && s[n] != '\n')
            n += s[n] == '\\' && s[n + 1] ? 2 : 1;
        *color = 6;
        return s[n] == *s ? n + 1 : n;
    }
    if (identifier(*s)) {
        while (identifier(s[n]))
            n++;
        *color = in_list(s, n, keywords) ? 1 : in_list(s, n, types) ? 9 : -1;
        return n;
    }
    while (s[n] && !identifier(s[n]) && !strchr("/\"'", s[n]))
        n++;
    return n;
}

void doldoc_int_highlight(Layout *l, const char *s, uint64_t flags)
{
    while (*s) {
        int color;
        size_t n = span(l, s, &color);
        char *part = doldoc_int_copy(s, n);
        if (!part)
            return;
        if (color < 0)
            doldoc_int_put_text(l, part, flags);
        else
            colored(l, color, part, flags);
        free(part);
        s += n;
    }
}
