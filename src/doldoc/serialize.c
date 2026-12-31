/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

const char *doldoc_text(const DolDoc *d, size_t *len)
{
    if (len)
        *len = d->source_len;
    return d->source;
}

static Bin *find_bin(const DolDoc *d, uint32_t num)
{
    for (int i = 0; i < d->nbins; i++)
        if (d->bins[i].num == num)
            return &d->bins[i];
    return NULL;
}

const unsigned char *doldoc_bin(const DolDoc *d, uint32_t num, size_t *size)
{
    const Bin *b = find_bin(d, num);
    if (b && size)
        *size = b->size;
    return b ? b->data : NULL;
}

int doldoc_bin_count(const DolDoc *d)
{
    return d->nbins;
}

bool doldoc_bin_at(const DolDoc *d, int index, DolDocBin *out)
{
    if (index < 0 || index >= d->nbins)
        return false;
    *out = (DolDocBin){d->bins[index].num, d->bins[index].data, d->bins[index].size};
    return true;
}

bool doldoc_bin_set(DolDoc *d, uint32_t num, const void *data, size_t size)
{
    if (size > UINT32_MAX || (size && !data))
        return false;
    unsigned char *copy = (unsigned char *)doldoc_int_copy(data, size);
    if (!copy)
        return false;
    Bin *b = find_bin(d, num);
    if (!b) {
        Bin *grown = realloc(d->bins, (size_t)(d->nbins + 1) * sizeof *grown);
        if (!grown) {
            free(copy);
            return false;
        }
        d->bins = grown;
        b = &d->bins[d->nbins++];
        *b = (Bin){num, 0, 1, NULL, 0};
    }
    doldoc_int_clear_runs(d);
    free(b->data);
    b->data = copy;
    b->size = size;
    d->bins_changed = true;
    doldoc_int_relayout(d);
    return true;
}

static void put32(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

static bool put_record(FILE *out, const Bin *b)
{
    unsigned char head[16];
    if (b->size > UINT32_MAX)
        return false;
    put32(head, b->num);
    put32(head + 4, b->flags);
    put32(head + 8, (uint32_t)b->size);
    put32(head + 12, b->use_cnt);
    return fwrite(head, sizeof head, 1, out) == 1 && fwrite(b->data, 1, b->size, out) == b->size;
}

bool doldoc_write(FILE *out, const char *text, size_t len, const DolDocBin *bins, int count)
{
    if (fwrite(text, 1, len, out) != len)
        return false;
    if (count && fputc(0, out) == EOF)
        return false;
    for (int i = 0; i < count; i++) {
        Bin b = {bins[i].num, 0, 1, (unsigned char *)bins[i].data, bins[i].size};
        if (!put_record(out, &b))
            return false;
    }
    return true;
}

static void put_quoted(FILE *out, const char *s, bool brackets)
{
    fputs(brackets ? "\"[" : "\"", out);
    for (; *s; s++) {
        if (*s == '\n') {
            fputs("\\n", out);
            continue;
        }
        if (*s == '"' || *s == '\\')
            fputc('\\', out);
        else if (*s == '$')
            fputc('$', out);
        fputc(*s, out);
    }
    fputs(brackets ? "]\"" : "\"", out);
}

static bool value_changed(const Entry *e)
{
    return e->value && e->value0 && strcmp(e->value, e->value0);
}

static size_t skip_spaces(const char *s, size_t i, size_t n)
{
    while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
        i++;
    return i;
}

static size_t skip_word(const char *s, size_t i, size_t n)
{
    while (i < n && ((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z') ||
                     (s[i] >= '0' && s[i] <= '9') || s[i] == '_'))
        i++;
    return i;
}

static void put_command(FILE *out, const DolDoc *d, const Entry *e)
{
    const char *s = d->source;
    bool closed = e->end - e->start >= 2 && s[e->end - 1] == '$';
    size_t end = e->end - closed;
    size_t i = skip_word(s, skip_spaces(s, e->start + 1, end), end);
    fwrite(s + e->start, 1, i - e->start, out);
    for (;;) {
        size_t sign = skip_spaces(s, i, end);
        if (sign >= end || (s[sign] != '+' && s[sign] != '-'))
            break;
        size_t name = skip_spaces(s, sign + 1, end), stop = skip_word(s, name, end);
        if (stop == name)
            break;
        if (stop - name != 1 || s[name] != 'C')
            fwrite(s + i, 1, stop - i, out);
        i = stop;
    }
    bool on = e->flags & BIT(AF_C);
    if (on != (bool)(doldoc_int_default_flags(e->cmd) & BIT(AF_C)))
        fputs(on ? "+C" : "-C", out);
    bool list = e->cmd == C_LS;
    if (value_changed(e) && e->tag_end) {
        fwrite(s + i, 1, e->tag_at - i, out);
        put_quoted(out, e->value, list);
        i = e->tag_end;
        fwrite(s + i, 1, end - i, out);
    } else {
        fwrite(s + i, 1, end - i, out);
        if (value_changed(e)) {
            fputs(",T=", out);
            put_quoted(out, e->value, list);
        }
    }
    if (closed)
        fputc('$', out);
}

static bool put_document(const DolDoc *d, FILE *out)
{
    size_t done = 0;
    for (int i = 0; i < d->nwidgets; i++) {
        const Entry *e = &d->entries[d->widgets[i]];
        if (!value_changed(e) && !((e->flags ^ e->flags0) & BIT(AF_C)))
            continue;
        fwrite(d->source + done, 1, e->start - done, out);
        put_command(out, d, e);
        done = e->end;
    }
    fwrite(d->source + done, 1, d->source_len - done, out);
    if (!d->bins_changed) {
        fwrite(d->tail, 1, d->tail_len, out);
        return !ferror(out);
    }
    fputc(0, out);
    for (int i = 0; i < d->nbins; i++)
        if (!put_record(out, &d->bins[i]))
            return false;
    if (d->junk_at && d->junk_at < d->tail_len)
        fwrite(d->tail + d->junk_at, 1, d->tail_len - d->junk_at, out);
    return !ferror(out);
}

unsigned char *doldoc_serialize(const DolDoc *d, size_t *len)
{
    char *data = NULL;
    size_t size = 0;
    FILE *out = open_memstream(&data, &size);
    if (!out)
        return NULL;
    bool ok = put_document(d, out);
    if (fclose(out) != 0 || !ok) {
        free(data);
        return NULL;
    }
    if (len)
        *len = size;
    return (unsigned char *)data;
}

bool doldoc_save(const DolDoc *d, FILE *out)
{
    size_t len = 0;
    unsigned char *data = doldoc_serialize(d, &len);
    bool ok = data && fwrite(data, 1, len, out) == len;
    free(data);
    return ok;
}
