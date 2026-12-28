/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_LAYERS_H
#define ATH_LAYERS_H

#include "image.h"

#define LAYER_NAME 32
#define DOC_MAX_NODES 4096
#define DOC_MAX_DEPTH 32

typedef enum { BLEND_NORMAL, BLEND_MULTIPLY, BLEND_SCREEN, BLEND_ADD, BLEND_XOR, BLEND_COUNT } Blend;

extern const char *const blend_names[BLEND_COUNT];

typedef struct Layer {
    int id;
    char name[LAYER_NAME];
    bool group, visible, collapsed, locked;
    int opacity;
    Blend blend;
    Image *img;
    struct Layer *parent, *first, *next;
} Layer;

typedef struct Doc {
    int w, h;
    Layer *root;
    Layer *active;
    Layer *leaf;
    int next_id;
} Doc;

typedef Image *(*DocMap)(const Image *src, void *ud);
typedef Image *(*DocMapLayer)(const Layer *l, const Image *src, void *ud);

bool doc_init(Doc *doc, int w, int h, uint32_t bg);
void doc_free(Doc *doc);
Doc *doc_clone(const Doc *doc);
void doc_replace(Doc *dst, Doc *src);
Layer *doc_find(const Doc *doc, int id);
Layer *layer_preorder_next(const Layer *l);
int layer_depth(const Layer *l);
bool layer_shown(const Layer *l);
bool layer_contains(const Layer *ancestor, const Layer *l);
Layer *layer_first_leaf(Layer *l);
int doc_count(const Doc *doc, bool leaves_only);
bool doc_is_base(const Doc *doc, const Layer *l);
void doc_select(Doc *doc, Layer *l);
Layer *doc_add(Doc *doc, bool group, const char *name);
bool doc_delete(Doc *doc, Layer *l);
Layer *doc_duplicate(Doc *doc, Layer *l);
bool doc_move(Doc *doc, Layer *l, int delta);
bool doc_indent(Doc *doc, Layer *l);
bool doc_outdent(Doc *doc, Layer *l);
bool doc_merge_down(Doc *doc, Layer *l);
bool doc_flatten(Doc *doc);
bool doc_map(Doc *doc, DocMap fn, void *ud);
bool doc_map_layers(Doc *doc, DocMapLayer fn, void *ud);
bool doc_resize(Doc *doc, int w, int h, uint32_t bg);
bool doc_render(const Doc *doc, Image *out);
bool doc_render_node(const Doc *doc, const Layer *l, Image *out);
bool doc_save(const Doc *doc, const char *path);
Doc *doc_load(const char *path);
void blend_into(Image *dst, const Image *src, int opacity, Blend mode);

#endif
