/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

Entry *doldoc_int_widget(const DolDoc *d, int index)
{
    return index >= 0 && index < d->nwidgets ? &d->entries[d->widgets[index]] : NULL;
}

int doldoc_widget_count(const DolDoc *d)
{
    return d->nwidgets;
}

static DolDocWidgetKind kind_of(const Entry *e)
{
    switch (e->cmd) {
    case C_DA:
        return DOLDOC_WIDGET_DATA;
    case C_CB:
        return DOLDOC_WIDGET_CHECK;
    case C_LS:
        return DOLDOC_WIDGET_LIST;
    case C_BT:
        return DOLDOC_WIDGET_BUTTON;
    case C_MU:
        return DOLDOC_WIDGET_MENU;
    case C_MA:
        return DOLDOC_WIDGET_MACRO;
    case C_TR:
        return DOLDOC_WIDGET_TREE;
    default:
        return DOLDOC_WIDGET_SPRITE;
    }
}

bool doldoc_widget(const DolDoc *d, int index, DolDocWidget *out)
{
    const Entry *e = doldoc_int_widget(d, index);
    if (!e)
        return false;
    *out = (DolDocWidget){.kind = kind_of(e),
                          .name = e->name ? e->name : "",
                          .value = e->value ? e->value : "",
                          .macro = e->lm,
                          .exp = e->exp,
                          .number = e->num[0]};
    if (e->cmd == C_CB || e->cmd == C_TR)
        out->number = (e->flags & BIT(AF_C)) != 0;
    for (int i = 0; i < d->nruns; i++) {
        const Run *r = &d->runs[i];
        if (&d->entries[r->entry] != e || r->hit == DOLDOC_HIT_NONE)
            continue;
        out->visible = true;
        out->x = r->x;
        out->y = r->y;
        out->w = r->w;
        out->h = r->h;
        break;
    }
    return true;
}

int doldoc_widget_find(const DolDoc *d, const char *name)
{
    for (int i = 0; name && i < d->nwidgets; i++) {
        const Entry *e = doldoc_int_widget(d, i);
        if (e->name && !strcmp(e->name, name))
            return i;
    }
    return -1;
}

int doldoc_list_count(const DolDoc *d, int index)
{
    const Entry *e = doldoc_int_widget(d, index);
    const Define *def = e && e->cmd == C_LS ? doldoc_int_define(d, e->define) : NULL;
    return def ? def->count : 0;
}

const char *doldoc_list_item(const DolDoc *d, int index, int item)
{
    if (item < 0 || item >= doldoc_list_count(d, index))
        return NULL;
    return doldoc_int_define(d, doldoc_int_widget(d, index)->define)->items[item];
}

static bool store(Entry *e, const char *value, size_t len)
{
    char *copy = doldoc_int_copy(value, len);
    if (!copy)
        return false;
    free(e->value);
    e->value = copy;
    return true;
}

static void set_checked(Entry *e, bool on)
{
    e->flags = on ? e->flags | BIT(AF_C) : e->flags & ~BIT(AF_C);
}

bool doldoc_set_value(DolDoc *d, int index, const char *value)
{
    Entry *e = doldoc_int_widget(d, index);
    if (!e || !value)
        return false;
    if (e->cmd == C_CB || e->cmd == C_TR) {
        set_checked(e, strcmp(value, "0") && *value);
    } else if (e->cmd == C_DA || e->cmd == C_LS) {
        long most = e->len > 0 ? e->len : DEFAULT_LEN;
        const char *end = value;
        for (long n = 0; n < most && doldoc_utf8_next(&end); n++)
            ;
        if (!store(e, value, (size_t)(end - value)))
            return false;
        if (index == d->focus)
            d->caret = doldoc_utf8_count(e->value);
    } else {
        return false;
    }
    doldoc_int_relayout(d);
    return true;
}

bool doldoc_focus(DolDoc *d, int index)
{
    if (index < -1 || index >= d->nwidgets)
        return false;
    const Entry *e = doldoc_int_widget(d, index);
    d->focus = index;
    d->caret = e && e->value ? doldoc_utf8_count(e->value) : 0;
    doldoc_int_relayout(d);
    return true;
}

int doldoc_focused(const DolDoc *d)
{
    return d->focus;
}

static void step_list(DolDoc *d, int widget, int by)
{
    int count = doldoc_list_count(d, widget);
    if (!count)
        return;
    const char *now = doldoc_int_widget(d, widget)->value;
    int at = by > 0 ? -1 : 0;
    for (int i = 0; now && i < count; i++)
        if (!strcmp(doldoc_list_item(d, widget, i), now))
            at = i;
    doldoc_set_value(d, widget, doldoc_list_item(d, widget, (at + by + count) % count));
}

DolDocHit doldoc_int_activate(DolDoc *d, int widget, const char **target)
{
    Entry *e = doldoc_int_widget(d, widget);
    if (target)
        *target = NULL;
    if (!e)
        return DOLDOC_HIT_NONE;
    DolDocHit hit = doldoc_int_hit(e);
    if (e->cmd == C_CB || e->cmd == C_TR)
        set_checked(e, !(e->flags & BIT(AF_C)));
    doldoc_focus(d, widget);
    if (e->cmd == C_LS)
        step_list(d, widget, 1);
    if (target)
        *target = hit == DOLDOC_HIT_MACRO ? e->lm : hit == DOLDOC_HIT_BUTTON ? e->exp : NULL;
    return hit;
}

static size_t offset_of(const char *s, int chars)
{
    const char *p = s;
    while (chars-- > 0 && doldoc_utf8_next(&p))
        ;
    return (size_t)(p - s);
}

static size_t encode(int cp, char out[4])
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xc0 | cp >> 6);
        out[1] = (char)(0x80 | (cp & 63));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xe0 | cp >> 12);
        out[1] = (char)(0x80 | (cp >> 6 & 63));
        out[2] = (char)(0x80 | (cp & 63));
        return 3;
    }
    out[0] = (char)(0xf0 | cp >> 18);
    out[1] = (char)(0x80 | (cp >> 12 & 63));
    out[2] = (char)(0x80 | (cp >> 6 & 63));
    out[3] = (char)(0x80 | (cp & 63));
    return 4;
}

static bool splice(Entry *e, size_t at, size_t removed, const char *add, size_t added)
{
    const char *old = e->value ? e->value : "";
    size_t len = strlen(old);
    char *out = malloc(len - removed + added + 1);
    if (!out)
        return false;
    memcpy(out, old, at);
    memcpy(out + at, add, added);
    memcpy(out + at + added, old + at + removed, len - at - removed + 1);
    free(e->value);
    e->value = out;
    return true;
}

static bool edit_data(DolDoc *d, Entry *e, int key)
{
    const char *value = e->value ? e->value : "";
    int count = doldoc_utf8_count(value);
    int caret = d->caret < 0 ? 0 : d->caret > count ? count : d->caret;
    size_t at = offset_of(value, caret);
    if (key == DOLDOC_KEY_LEFT) {
        caret -= caret > 0;
    } else if (key == DOLDOC_KEY_RIGHT) {
        caret += caret < count;
    } else if (key == DOLDOC_KEY_HOME) {
        caret = 0;
    } else if (key == DOLDOC_KEY_END) {
        caret = count;
    } else if (key == DOLDOC_KEY_BACKSPACE && caret) {
        size_t from = offset_of(value, caret - 1);
        if (splice(e, from, at - from, "", 0))
            caret--;
    } else if (key == DOLDOC_KEY_DELETE && caret < count) {
        splice(e, at, offset_of(value, caret + 1) - at, "", 0);
    } else if (key >= 32 && key < 0x110000 && key != DOLDOC_KEY_DELETE) {
        char bytes[4];
        long most = e->len > 0 ? e->len : DEFAULT_LEN;
        if (count < most && splice(e, at, 0, bytes, encode(key, bytes)))
            caret++;
    } else if (key != DOLDOC_KEY_BACKSPACE && key != DOLDOC_KEY_DELETE) {
        return false;
    }
    d->caret = caret;
    doldoc_int_relayout(d);
    return true;
}

static bool shown(const DolDoc *d, int widget)
{
    DolDocWidget w;
    return doldoc_widget(d, widget, &w) && w.visible;
}

static DolDocHit move_focus(DolDoc *d, int by)
{
    int at = d->focus;
    for (int i = 0; i < d->nwidgets; i++) {
        at = at < 0 ? (by > 0 ? 0 : d->nwidgets - 1) : (at + by + d->nwidgets) % d->nwidgets;
        if (shown(d, at)) {
            doldoc_focus(d, at);
            return doldoc_int_hit(doldoc_int_widget(d, at));
        }
    }
    return DOLDOC_HIT_NONE;
}

DolDocHit doldoc_key(DolDoc *d, int key, const char **target)
{
    if (target)
        *target = NULL;
    if (key == DOLDOC_KEY_TAB || key == DOLDOC_KEY_BACKTAB)
        return move_focus(d, key == DOLDOC_KEY_TAB ? 1 : -1);
    Entry *e = doldoc_int_widget(d, d->focus);
    if (!e)
        return DOLDOC_HIT_NONE;
    DolDocHit hit = doldoc_int_hit(e);
    if (key == DOLDOC_KEY_ESCAPE) {
        doldoc_focus(d, -1);
        return hit;
    }
    if (e->cmd == C_DA && key != DOLDOC_KEY_ENTER)
        return edit_data(d, e, key) ? hit : DOLDOC_HIT_NONE;
    if (e->cmd == C_LS && (key == DOLDOC_KEY_UP || key == DOLDOC_KEY_DOWN)) {
        step_list(d, d->focus, key == DOLDOC_KEY_UP ? -1 : 1);
        return hit;
    }
    if (key == DOLDOC_KEY_ENTER || key == ' ')
        return e->cmd == C_DA ? move_focus(d, 1) : doldoc_int_activate(d, d->focus, target);
    return DOLDOC_HIT_NONE;
}

void doldoc_set_macro_handler(DolDoc *d, DolDocMacroFn run, void *ud)
{
    d->macro = run;
    d->macro_ud = ud;
}

void doldoc_set_compiler(DolDoc *d, const DolDocCompiler *compiler)
{
    d->compiler = compiler ? *compiler : (DolDocCompiler){0};
}

const char *doldoc_error(const DolDoc *d)
{
    return d->error;
}

void doldoc_set_error(DolDoc *d, const char *message)
{
    size_t n = message ? strlen(message) : 0;
    if (n >= sizeof d->error)
        n = sizeof d->error - 1;
    if (n)
        memcpy(d->error, message, n);
    d->error[n] = 0;
}

DolDocRun doldoc_run_macro(DolDoc *d, int widget)
{
    const Entry *e = doldoc_int_widget(d, widget);
    if (!e || !e->lm)
        return DOLDOC_RUN_NONE;
    doldoc_set_error(d, "");
    if (!strncmp(e->lm, "lua:", 4)) {
        if (!d->macro) {
            doldoc_set_error(d, "no Lua host");
            return DOLDOC_RUN_UNAVAILABLE;
        }
        return d->macro(d->macro_ud, d, widget, e->lm + 4);
    }
    const DolDocCompiler *c = &d->compiler;
    if (!c->compile || !c->eval) {
        doldoc_set_error(d, "HolyC compiler runtime not available");
        return DOLDOC_RUN_UNAVAILABLE;
    }
    char error[sizeof d->error] = {0};
    void *program = c->compile(c->ud, e->lm, error, sizeof error);
    bool ok = program && c->eval(c->ud, program, d, error, sizeof error);
    if (program && c->release)
        c->release(c->ud, program);
    if (!ok)
        doldoc_set_error(d, error);
    return ok ? DOLDOC_RUN_OK : DOLDOC_RUN_FAILED;
}
