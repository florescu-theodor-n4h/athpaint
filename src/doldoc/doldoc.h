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

typedef enum {
    DOLDOC_HIT_NONE,
    DOLDOC_HIT_LINK,
    DOLDOC_HIT_TREE,
    DOLDOC_HIT_CHECK,
    DOLDOC_HIT_LIST,
    DOLDOC_HIT_DATA,
    DOLDOC_HIT_BUTTON,
    DOLDOC_HIT_MACRO
} DolDocHit;

typedef enum {
    DOLDOC_WIDGET_DATA,
    DOLDOC_WIDGET_CHECK,
    DOLDOC_WIDGET_LIST,
    DOLDOC_WIDGET_BUTTON,
    DOLDOC_WIDGET_MENU,
    DOLDOC_WIDGET_MACRO,
    DOLDOC_WIDGET_TREE,
    DOLDOC_WIDGET_SPRITE
} DolDocWidgetKind;

typedef struct {
    DolDocWidgetKind kind;
    const char *name;
    const char *value;
    const char *macro;
    const char *exp;
    long number;
    bool visible;
    int x, y, w, h;
} DolDocWidget;

enum {
    DOLDOC_KEY_BACKSPACE = 8,
    DOLDOC_KEY_TAB = 9,
    DOLDOC_KEY_ENTER = 10,
    DOLDOC_KEY_ESCAPE = 27,
    DOLDOC_KEY_DELETE = 127,
    DOLDOC_KEY_LEFT = 0x110000,
    DOLDOC_KEY_RIGHT,
    DOLDOC_KEY_UP,
    DOLDOC_KEY_DOWN,
    DOLDOC_KEY_HOME,
    DOLDOC_KEY_END,
    DOLDOC_KEY_BACKTAB
};

typedef enum {
    DOLDOC_RUN_NONE,
    DOLDOC_RUN_OK,
    DOLDOC_RUN_FAILED,
    DOLDOC_RUN_UNAVAILABLE
} DolDocRun;

typedef struct DolDoc DolDoc;

typedef DolDocRun (*DolDocMacroFn)(void *ud, DolDoc *doc, int widget, const char *code);

typedef struct {
    void *ud;
    void *(*compile)(void *ud, const char *source, char *error, size_t size);
    bool (*eval)(void *ud, void *program, DolDoc *doc, char *error, size_t size);
    void (*release)(void *ud, void *program);
} DolDocCompiler;

typedef bool (*DolDocPictureFn)(void *ud, const char *name, const unsigned char *bin,
                                size_t size, DolDocImage *out);

DolDoc *doldoc_parse(const void *src, size_t len);
void doldoc_free(DolDoc *doc);
void doldoc_set_picture_loader(DolDoc *doc, DolDocPictureFn load, void *ud);

void doldoc_set_cell(DolDoc *doc, int char_w, int line_h);
void doldoc_layout(DolDoc *doc, int width);
int doldoc_height(const DolDoc *doc);
void doldoc_render(const DolDoc *doc, DolDocImage *out, int x, int y, int w, int h, int scroll);

DolDocHit doldoc_at(const DolDoc *doc, int x, int y, const char **target);
DolDocHit doldoc_click(DolDoc *doc, int x, int y, const char **target);
int doldoc_anchor_y(const DolDoc *doc, const char *anchor);
int doldoc_find_y(const DolDoc *doc, const char *text);

int doldoc_widget_count(const DolDoc *doc);
bool doldoc_widget(const DolDoc *doc, int index, DolDocWidget *out);
int doldoc_widget_find(const DolDoc *doc, const char *name);
int doldoc_widget_at(const DolDoc *doc, int x, int y);
bool doldoc_set_value(DolDoc *doc, int index, const char *value);
bool doldoc_define(DolDoc *doc, const char *name, const char *const *items, int count);
int doldoc_list_count(const DolDoc *doc, int index);
const char *doldoc_list_item(const DolDoc *doc, int index, int item);

bool doldoc_focus(DolDoc *doc, int index);
int doldoc_focused(const DolDoc *doc);
DolDocHit doldoc_key(DolDoc *doc, int key, const char **target);

void doldoc_set_macro_handler(DolDoc *doc, DolDocMacroFn run, void *ud);
void doldoc_set_compiler(DolDoc *doc, const DolDocCompiler *compiler);
DolDocRun doldoc_run_macro(DolDoc *doc, int widget);
const char *doldoc_error(const DolDoc *doc);
void doldoc_set_error(DolDoc *doc, const char *message);

const char *doldoc_text(const DolDoc *doc, size_t *len);
const unsigned char *doldoc_bin(const DolDoc *doc, uint32_t num, size_t *size);
int doldoc_bin_count(const DolDoc *doc);
bool doldoc_bin_at(const DolDoc *doc, int index, DolDocBin *out);
bool doldoc_bin_set(DolDoc *doc, uint32_t num, const void *data, size_t size);
unsigned char *doldoc_serialize(const DolDoc *doc, size_t *len);
bool doldoc_save(const DolDoc *doc, FILE *out);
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
