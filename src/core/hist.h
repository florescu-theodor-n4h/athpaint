/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_HIST_H
#define ATH_HIST_H

#include "layers.h"

#include <stddef.h>
#define HIST_LABEL 24

typedef enum { HK_ROOT, HK_PIXELS, HK_STACK } HistKind;

typedef struct HistNode {
    int id;
    HistKind kind;
    char label[HIST_LABEL];
    struct HistNode *parent, **kids;
    int nkids, capkids, last;
    int layer;
    Rect rect;
    Image *before, *after;
    Doc *dbefore, *dafter;
    size_t bytes;
    unsigned long stamp;
} HistNode;

typedef struct {
    HistNode *root, *cur;
    int next_id, count;
    size_t bytes, limit;
    unsigned long clock;
} HistTree;

typedef struct {
    HistNode *node;
    int depth;
    bool current, on_path;
} HistRow;

bool hist_init(HistTree *t, size_t limit);
void hist_free(HistTree *t);
bool hist_reset(HistTree *t);
int hist_commit_pixels(HistTree *t, int layer_id, const Image *before, const Image *after,
                       const char *label);
int hist_commit_stack(HistTree *t, const Doc *before, const Doc *after, const char *label);
bool hist_undo(HistTree *t, Doc *doc);
bool hist_redo(HistTree *t, Doc *doc);
bool hist_goto(HistTree *t, HistNode *target, Doc *doc);
HistNode *hist_find(const HistTree *t, int id);
HistNode *hist_lca(const HistNode *a, const HistNode *b);
int hist_depth(const HistNode *n);
int hist_height(const HistTree *t);
int hist_leaves(const HistTree *t);
bool hist_on_path(const HistTree *t, const HistNode *n);
int hist_rows(const HistTree *t, HistRow *rows, int max);

#endif
