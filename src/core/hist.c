/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "hist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HistNode *node_new(HistTree *t, HistKind kind, const char *label)
{
    HistNode *n = calloc(1, sizeof *n);
    if (!n)
        return NULL;
    n->id = t->next_id++;
    n->kind = kind;
    snprintf(n->label, sizeof n->label, "%s", label ? label : "");
    n->stamp = ++t->clock;
    return n;
}

static void node_release(HistNode *n)
{
    img_free(n->before);
    img_free(n->after);
    if (n->dbefore) {
        doc_free(n->dbefore);
        free(n->dbefore);
    }
    if (n->dafter) {
        doc_free(n->dafter);
        free(n->dafter);
    }
    free(n->kids);
    free(n);
}

static void free_tree(HistNode *n)
{
    for (int i = 0; i < n->nkids; i++)
        free_tree(n->kids[i]);
    node_release(n);
}

static size_t doc_bytes(const Doc *d)
{
    size_t total = 0;
    for (const Layer *l = d->root; l; l = layer_preorder_next(l))
        total += sizeof *l + (l->img ? (size_t)l->img->w * (size_t)l->img->h * 4 : 0);
    return total;
}

bool hist_init(HistTree *t, size_t limit)
{
    memset(t, 0, sizeof *t);
    t->limit = limit;
    t->next_id = 1;
    t->root = node_new(t, HK_ROOT, "Start");
    if (!t->root)
        return false;
    t->cur = t->root;
    t->count = 1;
    return true;
}

void hist_free(HistTree *t)
{
    if (t->root)
        free_tree(t->root);
    memset(t, 0, sizeof *t);
}

bool hist_reset(HistTree *t)
{
    size_t limit = t->limit;
    hist_free(t);
    return hist_init(t, limit);
}

static int kid_index(const HistNode *parent, const HistNode *kid)
{
    for (int i = 0; i < parent->nkids; i++)
        if (parent->kids[i] == kid)
            return i;
    return -1;
}

bool hist_on_path(const HistTree *t, const HistNode *n)
{
    for (const HistNode *p = t->cur; p; p = p->parent)
        if (p == n)
            return true;
    return false;
}

static void detach(HistTree *t, HistNode *n)
{
    HistNode *p = n->parent;
    int i = kid_index(p, n);
    memmove(p->kids + i, p->kids + i + 1, (size_t)(p->nkids - i - 1) * sizeof *p->kids);
    p->nkids--;
    if (p->last >= p->nkids)
        p->last = p->nkids ? p->nkids - 1 : 0;
    t->bytes -= n->bytes;
    t->count--;
}

static HistNode *find_victim(const HistTree *t)
{
    HistNode *victim = NULL;
    HistNode **stack = malloc(((size_t)t->count + 1) * sizeof *stack);
    if (!stack)
        return NULL;
    int n = 0;
    stack[n++] = t->root;
    while (n) {
        HistNode *cur = stack[--n];
        if (!cur->nkids && cur != t->root && !hist_on_path(t, cur) &&
            (!victim || cur->stamp < victim->stamp))
            victim = cur;
        for (int i = 0; i < cur->nkids; i++)
            stack[n++] = cur->kids[i];
    }
    free(stack);
    return victim;
}

static void drop_payload(HistNode *n)
{
    img_free(n->before);
    img_free(n->after);
    n->before = n->after = NULL;
    if (n->dbefore) {
        doc_free(n->dbefore);
        free(n->dbefore);
        n->dbefore = NULL;
    }
    if (n->dafter) {
        doc_free(n->dafter);
        free(n->dafter);
        n->dafter = NULL;
    }
}

static void prune(HistTree *t)
{
    while (t->bytes > t->limit) {
        HistNode *victim = find_victim(t);
        if (victim) {
            detach(t, victim);
            node_release(victim);
            continue;
        }
        HistNode *old = t->root;
        if (old->nkids != 1 || t->cur == old)
            return;
        HistNode *child = old->kids[0];
        t->bytes -= child->bytes;
        drop_payload(child);
        child->bytes = 0;
        child->kind = HK_ROOT;
        child->parent = NULL;
        old->nkids = 0;
        node_release(old);
        t->root = child;
        t->count--;
    }
}

static bool attach(HistTree *t, HistNode *n)
{
    HistNode *p = t->cur;
    if (p->nkids == p->capkids) {
        int cap = p->capkids ? p->capkids * 2 : 2;
        HistNode **kids = realloc(p->kids, (size_t)cap * sizeof *kids);
        if (!kids)
            return false;
        p->kids = kids;
        p->capkids = cap;
    }
    n->parent = p;
    p->kids[p->nkids] = n;
    p->last = p->nkids++;
    t->cur = n;
    t->bytes += n->bytes;
    t->count++;
    return true;
}

static Image *crop(const Image *src, Rect r)
{
    Image *out = img_new(r.w, r.h, 0);
    if (out)
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++)
                out->px[(size_t)y * (size_t)r.w + (size_t)x] = img_get(src, r.x + x, r.y + y);
    return out;
}

int hist_commit_pixels(HistTree *t, int layer_id, const Image *before, const Image *after,
                       const char *label)
{
    if (before->w != after->w || before->h != after->h)
        return -1;
    Rect r;
    if (!img_diff_bounds(before, after, &r))
        return 0;
    HistNode *n = node_new(t, HK_PIXELS, label);
    if (!n)
        return -1;
    n->layer = layer_id;
    n->rect = r;
    n->before = crop(before, r);
    n->after = crop(after, r);
    n->bytes = sizeof *n + 2 * (size_t)r.w * (size_t)r.h * 4;
    if (!n->before || !n->after || !attach(t, n)) {
        node_release(n);
        return -1;
    }
    prune(t);
    return 1;
}

int hist_commit_stack(HistTree *t, const Doc *before, const Doc *after, const char *label)
{
    HistNode *n = node_new(t, HK_STACK, label);
    if (!n)
        return -1;
    n->dbefore = doc_clone(before);
    n->dafter = doc_clone(after);
    if (n->dbefore && n->dafter)
        n->bytes = sizeof *n + doc_bytes(n->dbefore) + doc_bytes(n->dafter);
    if (!n->dbefore || !n->dafter || !attach(t, n)) {
        node_release(n);
        return -1;
    }
    prune(t);
    return 1;
}

static bool apply(HistNode *n, Doc *doc, bool forward)
{
    if (n->kind == HK_PIXELS) {
        Layer *l = doc_find(doc, n->layer);
        const Image *patch = forward ? n->after : n->before;
        if (!l || !l->img || l->group || n->rect.x + n->rect.w > l->img->w ||
            n->rect.y + n->rect.h > l->img->h)
            return false;
        img_blit(l->img, patch, n->rect.x, n->rect.y);
        return true;
    }
    Doc *copy = doc_clone(forward ? n->dafter : n->dbefore);
    if (!copy)
        return false;
    doc_replace(doc, copy);
    return true;
}

bool hist_undo(HistTree *t, Doc *doc)
{
    HistNode *n = t->cur;
    if (!n->parent || !apply(n, doc, false))
        return false;
    n->parent->last = kid_index(n->parent, n);
    t->cur = n->parent;
    t->cur->stamp = ++t->clock;
    return true;
}

static bool step_down(HistTree *t, HistNode *child, Doc *doc)
{
    if (!apply(child, doc, true))
        return false;
    t->cur->last = kid_index(t->cur, child);
    t->cur = child;
    child->stamp = ++t->clock;
    return true;
}

bool hist_redo(HistTree *t, Doc *doc)
{
    HistNode *n = t->cur;
    if (!n->nkids)
        return false;
    return step_down(t, n->kids[n->last], doc);
}

int hist_depth(const HistNode *n)
{
    int d = 0;
    for (; n->parent; n = n->parent)
        d++;
    return d;
}

HistNode *hist_lca(const HistNode *a, const HistNode *b)
{
    int da = hist_depth(a), db = hist_depth(b);
    while (da > db) {
        a = a->parent;
        da--;
    }
    while (db > da) {
        b = b->parent;
        db--;
    }
    while (a != b) {
        a = a->parent;
        b = b->parent;
    }
    return (HistNode *)a;
}

bool hist_goto(HistTree *t, HistNode *target, Doc *doc)
{
    if (!target)
        return false;
    HistNode *meet = hist_lca(t->cur, target);
    while (t->cur != meet)
        if (!hist_undo(t, doc))
            return false;
    int depth = hist_depth(target) - hist_depth(meet);
    HistNode **path = malloc(((size_t)depth + 1) * sizeof *path);
    if (!path)
        return false;
    int k = 0;
    for (HistNode *n = target; n != meet; n = n->parent)
        path[k++] = n;
    bool ok = true;
    while (k > 0 && ok)
        ok = step_down(t, path[--k], doc);
    free(path);
    return ok;
}

HistNode *hist_find(const HistTree *t, int id)
{
    HistNode **stack = malloc(((size_t)t->count + 1) * sizeof *stack);
    HistNode *found = NULL;
    if (!stack)
        return NULL;
    int n = 0;
    stack[n++] = t->root;
    while (n && !found) {
        HistNode *cur = stack[--n];
        if (cur->id == id)
            found = cur;
        for (int i = 0; i < cur->nkids; i++)
            stack[n++] = cur->kids[i];
    }
    free(stack);
    return found;
}

static int height_of(const HistNode *n)
{
    int h = 0;
    for (int i = 0; i < n->nkids; i++) {
        int k = height_of(n->kids[i]) + 1;
        h = k > h ? k : h;
    }
    return h;
}

int hist_height(const HistTree *t)
{
    return height_of(t->root);
}

static int leaves_of(const HistNode *n)
{
    if (!n->nkids)
        return 1;
    int total = 0;
    for (int i = 0; i < n->nkids; i++)
        total += leaves_of(n->kids[i]);
    return total;
}

int hist_leaves(const HistTree *t)
{
    return leaves_of(t->root);
}

int hist_rows(const HistTree *t, HistRow *rows, int max)
{
    typedef struct {
        HistNode *node;
        int depth;
    } Frame;
    Frame *stack = malloc(((size_t)t->count + 1) * sizeof *stack);
    if (!stack)
        return 0;
    int top = 0, count = 0;
    stack[top++] = (Frame){t->root, 0};
    while (top && count < max) {
        Frame f = stack[--top];
        rows[count++] = (HistRow){f.node, f.depth, f.node == t->cur, hist_on_path(t, f.node)};
        for (int i = f.node->nkids - 1; i >= 0; i--)
            stack[top++] = (Frame){f.node->kids[i], f.depth + 1};
    }
    free(stack);
    return count;
}
