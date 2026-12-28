/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "l10n.h"
#include "font.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *code;
    const char *const *lines;
    int n;
} CatalogSrc;

#include "catalogs_gen.h"

#define CATALOG_COUNT ((int)(sizeof catalogs / sizeof catalogs[0]))

typedef struct {
    const char *id;
    const char *str;
} Entry;

static Entry *entries;
static int nentries;
static char *storage;
static int current;
static unsigned generation = 1;

static int cmp_entry(const void *a, const void *b)
{
    return strcmp(((const Entry *)a)->id, ((const Entry *)b)->id);
}

static void unescape(char *s)
{
    char *w = s;
    for (const char *r = s; *r; r++) {
        if (*r == '\\' && r[1]) {
            r++;
            *w++ = *r == 'n' ? '\n' : *r == 't' ? '\t' : *r;
        } else {
            *w++ = *r;
        }
    }
    *w = 0;
}

static void unload(void)
{
    free(entries);
    free(storage);
    entries = NULL;
    storage = NULL;
    nentries = 0;
}

static bool load(int index)
{
    unload();
    size_t len = 1;
    for (int i = 0; i < catalogs[index].n; i++)
        len += strlen(catalogs[index].lines[i]) + 1;
    char *copy = malloc(len);
    Entry *list = malloc(((size_t)catalogs[index].n + 1) * sizeof *list);
    if (!copy || !list) {
        free(copy);
        free(list);
        return false;
    }
    char *w = copy;
    for (int i = 0; i < catalogs[index].n; i++) {
        size_t n = strlen(catalogs[index].lines[i]);
        memcpy(w, catalogs[index].lines[i], n);
        w += n;
        *w++ = '\n';
    }
    *w = 0;
    int n = 0;
    for (char *line = copy; *line;) {
        char *end = strchr(line, '\n');
        if (end)
            *end = 0;
        char *tab = strchr(line, '\t');
        if (tab && line[0] != '#' && line[0] != '@') {
            *tab = 0;
            unescape(line);
            unescape(tab + 1);
            list[n++] = (Entry){line, tab + 1};
        }
        if (!end)
            break;
        line = end + 1;
    }
    qsort(list, (size_t)n, sizeof *list, cmp_entry);
    entries = list;
    nentries = n;
    storage = copy;
    return true;
}

bool l10n_set(const char *code)
{
    if (!code)
        return false;
    for (int i = 0; i < CATALOG_COUNT; i++) {
        size_t n = strlen(catalogs[i].code);
        bool same = true;
        for (size_t k = 0; k < n && same; k++)
            same = tolower((unsigned char)code[k]) == catalogs[i].code[k];
        if (same && !isalpha((unsigned char)code[n])) {
            if (!load(i))
                return false;
            current = i;
            generation++;
            return true;
        }
    }
    return false;
}

void l10n_init_from_env(void)
{
    static const char *const vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (size_t i = 0; i < sizeof vars / sizeof vars[0]; i++) {
        const char *value = getenv(vars[i]);
        if (value && *value) {
            if (l10n_set(value))
                return;
            break;
        }
    }
    l10n_set("en");
}

const char *l10n_code(void)
{
    return catalogs[current].code;
}

int l10n_index(void)
{
    return current;
}

int l10n_count(void)
{
    return CATALOG_COUNT;
}

const char *l10n_lang_code(int i)
{
    return i >= 0 && i < CATALOG_COUNT ? catalogs[i].code : "";
}

const char *l10n_lang_name(int i)
{
    static char name[CATALOG_COUNT][48];
    if (i < 0 || i >= CATALOG_COUNT)
        return "";
    if (!name[i][0]) {
        snprintf(name[i], sizeof name[i], "%s", catalogs[i].code);
        for (int k = 0; k < catalogs[i].n; k++)
            if (!strncmp(catalogs[i].lines[k], "@name\t", 6)) {
                snprintf(name[i], sizeof name[i], "%s", catalogs[i].lines[k] + 6);
                break;
            }
    }
    return name[i];
}

static const Entry *find(const char *msgid)
{
    if (!nentries)
        return NULL;
    Entry key = {msgid, NULL};
    return bsearch(&key, entries, (size_t)nentries, sizeof *entries, cmp_entry);
}

const char *l10n_tr(const char *msgid)
{
    const Entry *e = find(msgid);
    return e && e->str[0] ? e->str : msgid;
}

bool l10n_has(const char *msgid)
{
    const Entry *e = find(msgid);
    return (e && e->str[0]) || current == 0;
}

unsigned l10n_generation(void)
{
    return generation;
}

static char reduce(int cp)
{
    switch (cp) {
    case 0x102: return 'A';
    case 0x103: return 'a';
    case 0x15e:
    case 0x218: return 'S';
    case 0x15f:
    case 0x219: return 's';
    case 0x162:
    case 0x21a: return 'T';
    case 0x163:
    case 0x21b: return 't';
    default: return '?';
    }
}

void l10n_latin1(const char *utf8, char *out, size_t n)
{
    size_t w = 0;
    int cp;
    while (w + 1 < n && (cp = utf8_next(&utf8)) != 0)
        out[w++] = cp < 256 ? (char)cp : reduce(cp);
    if (n)
        out[w] = 0;
}
