/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "layers.h"
#include "accel.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

const char *const blend_names[BLEND_COUNT] = {"Normal", "Multiply", "Screen", "Add", "Xor"};

static Layer *layer_alloc(Doc *doc, bool group, const char *name)
{
    Layer *l = calloc(1, sizeof *l);
    if (!l)
        return NULL;
    l->id = doc->next_id++;
    l->group = group;
    l->visible = true;
    l->opacity = 100;
    if (name && name[0])
        snprintf(l->name, sizeof l->name, "%s", name);
    else
        snprintf(l->name, sizeof l->name, "%s %d", group ? "Group" : "Layer", l->id);
    if (!group) {
        l->img = img_new(doc->w, doc->h, 0);
        if (!l->img) {
            free(l);
            doc->next_id--;
            return NULL;
        }
    }
    return l;
}

static void free_subtree(Layer *l)
{
    while (l->first) {
        Layer *kid = l->first;
        l->first = kid->next;
        free_subtree(kid);
    }
    img_free(l->img);
    free(l);
}

static Layer *prev_sibling(const Layer *l)
{
    Layer *p = l->parent->first;
    if (p == l)
        return NULL;
    while (p->next != l)
        p = p->next;
    return p;
}

static void unlink_layer(Layer *l)
{
    Layer **pp = &l->parent->first;
    while (*pp != l)
        pp = &(*pp)->next;
    *pp = l->next;
    l->next = NULL;
}

static void insert_after(Layer *parent, Layer *prev, Layer *l)
{
    l->parent = parent;
    if (prev) {
        l->next = prev->next;
        prev->next = l;
    } else {
        l->next = parent->first;
        parent->first = l;
    }
}

static void append(Layer *parent, Layer *l)
{
    Layer **pp = &parent->first;
    while (*pp)
        pp = &(*pp)->next;
    *pp = l;
    l->next = NULL;
    l->parent = parent;
}

static int height(const Layer *l)
{
    int h = 0;
    for (const Layer *k = l->first; k; k = k->next) {
        int kh = height(k) + 1;
        h = kh > h ? kh : h;
    }
    return h;
}

static int subtree_size(const Layer *l)
{
    int n = 1;
    for (const Layer *k = l->first; k; k = k->next)
        n += subtree_size(k);
    return n;
}

static int leaf_count(const Layer *l)
{
    int n = l->group ? 0 : 1;
    for (const Layer *k = l->first; k; k = k->next)
        n += leaf_count(k);
    return n;
}

Layer *layer_preorder_next(const Layer *l)
{
    if (l->first)
        return l->first;
    while (l) {
        if (l->next)
            return l->next;
        l = l->parent;
    }
    return NULL;
}

int layer_depth(const Layer *l)
{
    int d = 0;
    for (const Layer *p = l->parent; p && p->parent; p = p->parent)
        d++;
    return d;
}

bool layer_shown(const Layer *l)
{
    for (const Layer *p = l->parent; p && p->parent; p = p->parent)
        if (p->collapsed)
            return false;
    return true;
}

bool layer_contains(const Layer *ancestor, const Layer *l)
{
    for (; l; l = l->parent)
        if (l == ancestor)
            return true;
    return false;
}

Layer *layer_first_leaf(Layer *l)
{
    if (!l->group)
        return l;
    for (Layer *k = l->first; k; k = k->next) {
        Layer *r = layer_first_leaf(k);
        if (r)
            return r;
    }
    return NULL;
}

bool doc_init(Doc *doc, int w, int h, uint32_t bg)
{
    memset(doc, 0, sizeof *doc);
    doc->w = w;
    doc->h = h;
    doc->next_id = 1;
    doc->root = calloc(1, sizeof *doc->root);
    if (!doc->root)
        return false;
    snprintf(doc->root->name, sizeof doc->root->name, "root");
    doc->root->group = doc->root->visible = true;
    doc->root->opacity = 100;
    Layer *base = layer_alloc(doc, false, "Background");
    if (!base) {
        free(doc->root);
        memset(doc, 0, sizeof *doc);
        return false;
    }
    img_clear(base->img, bg);
    append(doc->root, base);
    doc->active = doc->leaf = base;
    return true;
}

void doc_free(Doc *doc)
{
    if (doc->root)
        free_subtree(doc->root);
    memset(doc, 0, sizeof *doc);
}

static Layer *clone_layer(const Layer *src, Doc *doc, bool keep_ids)
{
    Layer *l = calloc(1, sizeof *l);
    if (!l)
        return NULL;
    *l = *src;
    l->first = l->next = l->parent = NULL;
    l->img = NULL;
    if (!keep_ids)
        l->id = doc->next_id++;
    if (src->img && !(l->img = img_clone(src->img))) {
        free(l);
        return NULL;
    }
    Layer **tail = &l->first;
    for (const Layer *k = src->first; k; k = k->next) {
        Layer *copy = clone_layer(k, doc, keep_ids);
        if (!copy) {
            free_subtree(l);
            return NULL;
        }
        copy->parent = l;
        *tail = copy;
        tail = &copy->next;
    }
    return l;
}

Layer *doc_find(const Doc *doc, int id)
{
    for (Layer *l = doc->root; l; l = layer_preorder_next(l))
        if (l->id == id)
            return l;
    return NULL;
}

Doc *doc_clone(const Doc *doc)
{
    Doc *copy = calloc(1, sizeof *copy);
    if (!copy)
        return NULL;
    *copy = *doc;
    copy->root = clone_layer(doc->root, copy, true);
    if (!copy->root) {
        free(copy);
        return NULL;
    }
    copy->active = doc->active ? doc_find(copy, doc->active->id) : NULL;
    copy->leaf = doc->leaf ? doc_find(copy, doc->leaf->id) : NULL;
    return copy;
}

void doc_replace(Doc *dst, Doc *src)
{
    doc_free(dst);
    *dst = *src;
    free(src);
}

int doc_count(const Doc *doc, bool leaves_only)
{
    return leaves_only ? leaf_count(doc->root) : subtree_size(doc->root) - 1;
}

bool doc_is_base(const Doc *doc, const Layer *l)
{
    return layer_first_leaf(doc->root) == l;
}

void doc_select(Doc *doc, Layer *l)
{
    if (!l || l == doc->root)
        return;
    doc->active = l;
    if (!l->group)
        doc->leaf = l;
}

Layer *doc_add(Doc *doc, bool group, const char *name)
{
    if (doc_count(doc, false) >= DOC_MAX_NODES)
        return NULL;
    Layer *l = layer_alloc(doc, group, name);
    if (!l)
        return NULL;
    Layer *a = doc->active;
    if (a && a != doc->root && a->group)
        append(a, l);
    else if (a && a != doc->root)
        insert_after(a->parent, a, l);
    else
        append(doc->root, l);
    if (layer_depth(l) >= DOC_MAX_DEPTH) {
        unlink_layer(l);
        free_subtree(l);
        return NULL;
    }
    doc_select(doc, l);
    return l;
}

bool doc_delete(Doc *doc, Layer *l)
{
    if (!l || l == doc->root || leaf_count(doc->root) - leaf_count(l) < 1)
        return false;
    bool lost_active = layer_contains(l, doc->active), lost_leaf = layer_contains(l, doc->leaf);
    Layer *prev = prev_sibling(l);
    Layer *neighbor = prev ? prev : l->next ? l->next : l->parent;
    unlink_layer(l);
    free_subtree(l);
    if (neighbor == doc->root || !neighbor)
        neighbor = layer_first_leaf(doc->root);
    if (lost_active)
        doc->active = neighbor;
    if (lost_leaf) {
        Layer *leaf = neighbor && !neighbor->group ? neighbor : neighbor ? layer_first_leaf(neighbor) : NULL;
        doc->leaf = leaf ? leaf : layer_first_leaf(doc->root);
    }
    return true;
}

Layer *doc_duplicate(Doc *doc, Layer *l)
{
    if (!l || l == doc->root || doc_count(doc, false) + subtree_size(l) > DOC_MAX_NODES)
        return NULL;
    Layer *copy = clone_layer(l, doc, false);
    if (!copy)
        return NULL;
    size_t len = strlen(copy->name);
    if (len + 6 < sizeof copy->name)
        strcat(copy->name, " copy");
    insert_after(l->parent, l, copy);
    doc_select(doc, copy);
    if (copy->group) {
        Layer *leaf = layer_first_leaf(copy);
        if (leaf)
            doc->leaf = leaf;
    }
    return copy;
}

bool doc_move(Doc *doc, Layer *l, int delta)
{
    (void)doc;
    if (!l || !l->parent)
        return false;
    if (delta > 0) {
        Layer *n = l->next;
        if (!n)
            return false;
        Layer *parent = l->parent;
        unlink_layer(l);
        insert_after(parent, n, l);
        return true;
    }
    Layer *p = prev_sibling(l);
    if (!p)
        return false;
    Layer *pp = prev_sibling(p), *parent = l->parent;
    unlink_layer(l);
    insert_after(parent, pp, l);
    return true;
}

bool doc_indent(Doc *doc, Layer *l)
{
    (void)doc;
    if (!l || !l->parent)
        return false;
    Layer *p = prev_sibling(l);
    if (!p || !p->group || layer_depth(p) + 2 + height(l) > DOC_MAX_DEPTH)
        return false;
    unlink_layer(l);
    append(p, l);
    p->collapsed = false;
    return true;
}

bool doc_outdent(Doc *doc, Layer *l)
{
    (void)doc;
    if (!l || !l->parent || !l->parent->parent)
        return false;
    Layer *parent = l->parent;
    unlink_layer(l);
    insert_after(parent->parent, parent, l);
    return true;
}

bool doc_merge_down(Doc *doc, Layer *l)
{
    if (!l || l->group || !l->parent)
        return false;
    Layer *below = prev_sibling(l);
    if (!below || below->group)
        return false;
    if (l->visible)
        blend_into(below->img, l->img, l->opacity, l->blend);
    unlink_layer(l);
    free_subtree(l);
    doc_select(doc, below);
    return true;
}

static void render_node(const Doc *doc, const Layer *n, Image *dst)
{
    if (!n->group) {
        blend_into(dst, n->img, n->opacity, n->blend);
        return;
    }
    Image *tmp = img_new(doc->w, doc->h, 0);
    if (!tmp)
        return;
    for (const Layer *k = n->first; k; k = k->next)
        if (k->visible)
            render_node(doc, k, tmp);
    blend_into(dst, tmp, n->opacity, n->blend);
    img_free(tmp);
}

bool doc_render(const Doc *doc, Image *out)
{
    if (out->w != doc->w || out->h != doc->h)
        return false;
    img_clear(out, 0);
    for (const Layer *k = doc->root->first; k; k = k->next)
        if (k->visible)
            render_node(doc, k, out);
    return true;
}

bool doc_render_node(const Doc *doc, const Layer *l, Image *out)
{
    if (out->w != doc->w || out->h != doc->h)
        return false;
    img_clear(out, 0);
    render_node(doc, l, out);
    return true;
}

bool doc_flatten(Doc *doc)
{
    Image *flat = img_new(doc->w, doc->h, 0);
    if (!flat)
        return false;
    doc_render(doc, flat);
    Layer *merged = layer_alloc(doc, false, "Flattened");
    if (!merged) {
        img_free(flat);
        return false;
    }
    img_replace(merged->img, flat);
    while (doc->root->first) {
        Layer *k = doc->root->first;
        doc->root->first = k->next;
        free_subtree(k);
    }
    append(doc->root, merged);
    doc->active = doc->leaf = merged;
    return true;
}

static bool map_leaves(Doc *doc, DocMapLayer fn, void *ud)
{
    int n = leaf_count(doc->root);
    Layer **leaves = malloc((size_t)n * sizeof *leaves);
    Image **out = calloc((size_t)n, sizeof *out);
    bool ok = leaves && out;
    int k = 0;
    for (Layer *l = doc->root; ok && l; l = layer_preorder_next(l))
        if (!l->group)
            leaves[k++] = l;
    for (int i = 0; ok && i < n; i++) {
        out[i] = fn(leaves[i], leaves[i]->img, ud);
        ok = out[i] && out[i]->w == out[0]->w && out[i]->h == out[0]->h;
    }
    if (ok) {
        doc->w = out[0]->w;
        doc->h = out[0]->h;
        for (int i = 0; i < n; i++)
            img_replace(leaves[i]->img, out[i]);
    } else if (out) {
        for (int i = 0; i < n; i++)
            img_free(out[i]);
    }
    free(leaves);
    free(out);
    return ok;
}

typedef struct {
    DocMap fn;
    void *ud;
} PlainMap;

static Image *plain_adapter(const Layer *l, const Image *img, void *ud)
{
    (void)l;
    PlainMap *m = ud;
    return m->fn(img, m->ud);
}

bool doc_map(Doc *doc, DocMap fn, void *ud)
{
    PlainMap plain = {fn, ud};
    return map_leaves(doc, plain_adapter, &plain);
}

bool doc_map_layers(Doc *doc, DocMapLayer fn, void *ud)
{
    return map_leaves(doc, fn, ud);
}

typedef struct {
    const Doc *doc;
    int w, h;
    uint32_t bg;
} ResizeJob;

static Image *resize_one(const Layer *l, const Image *img, void *ud)
{
    ResizeJob *job = ud;
    return img_resized(img, job->w, job->h, doc_is_base(job->doc, l) ? job->bg : 0);
}

bool doc_resize(Doc *doc, int w, int h, uint32_t bg)
{
    ResizeJob job = {doc, w, h, bg};
    return map_leaves(doc, resize_one, &job);
}

void blend_into(Image *dst, const Image *src, int opacity, Blend mode)
{
    if (dst->w != src->w || dst->h != src->h)
        return;
    if (accel_blend(dst, src, opacity, (int)mode))
        return;
    size_t n = (size_t)dst->w * (size_t)dst->h;
    float op = opacity <= 0 ? 0.f : opacity >= 100 ? 1.f : (float)opacity / 100.f;
    for (size_t i = 0; i < n; i++) {
        uint32_t s = src->px[i];
        unsigned sa8 = s >> 24;
        if (!sa8 || op <= 0.f)
            continue;
        if (mode == BLEND_NORMAL && op >= 1.f && sa8 == 255) {
            dst->px[i] = s;
            continue;
        }
        uint32_t d = dst->px[i];
        float sa = (float)sa8 / 255.f * op, da = (float)(d >> 24) / 255.f;
        float ra = sa + da * (1.f - sa);
        if (ra <= 0.f)
            continue;
        uint32_t out = (uint32_t)lroundf(ra * 255.f) << 24;
        for (int sh = 16; sh >= 0; sh -= 8) {
            float cs = (float)(s >> sh & 255) / 255.f, cb = (float)(d >> sh & 255) / 255.f, b;
            switch (mode) {
            case BLEND_MULTIPLY:
                b = cb * cs;
                break;
            case BLEND_SCREEN:
                b = cb + cs - cb * cs;
                break;
            case BLEND_ADD:
                b = cb + cs > 1.f ? 1.f : cb + cs;
                break;
            case BLEND_XOR:
                b = (float)(lroundf(cb * 255.f) ^ lroundf(cs * 255.f)) / 255.f;
                break;
            default:
                b = cs;
                break;
            }
            float c = ((1.f - da) * sa * cs + da * sa * b + (1.f - sa) * da * cb) / ra;
            c = c < 0.f ? 0.f : c > 1.f ? 1.f : c;
            out |= (uint32_t)lroundf(c * 255.f) << sh;
        }
        dst->px[i] = out;
    }
}

static void put32(FILE *f, uint32_t v)
{
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 24)};
    fwrite(b, 1, 4, f);
}

static bool get32(FILE *f, uint32_t *v)
{
    unsigned char b[4];
    if (fread(b, 1, 4, f) != 4)
        return false;
    *v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    return true;
}

static void write_node(FILE *f, const Layer *l)
{
    size_t len = strlen(l->name);
    fputc((l->group ? 1 : 0) | (l->visible ? 2 : 0) | (l->collapsed ? 4 : 0) |
              (l->locked ? 8 : 0),
          f);
    fputc(l->opacity, f);
    fputc((int)l->blend, f);
    fputc((int)len, f);
    fwrite(l->name, 1, len, f);
    uint32_t kids = 0;
    for (const Layer *k = l->first; k; k = k->next)
        kids++;
    put32(f, kids);
    if (!l->group) {
        size_t n = (size_t)l->img->w * (size_t)l->img->h, i = 0;
        while (i < n) {
            size_t j = i + 1;
            while (j < n && l->img->px[j] == l->img->px[i])
                j++;
            put32(f, (uint32_t)(j - i));
            put32(f, l->img->px[i]);
            i = j;
        }
    }
    for (const Layer *k = l->first; k; k = k->next)
        write_node(f, k);
}

bool doc_save(const Doc *doc, const char *path)
{
    char temp[1024];
    int len = snprintf(temp, sizeof temp, "%s.tmp%ld", path, (long)getpid());
    if (len < 0 || (size_t)len >= sizeof temp)
        return false;
    FILE *f = fopen(temp, "wb");
    if (!f)
        return false;
    uint32_t active = 0, leaf = 0, index = 0;
    for (const Layer *l = doc->root; l; l = layer_preorder_next(l), index++) {
        if (l == doc->active)
            active = index;
        if (l == doc->leaf)
            leaf = index;
    }
    fwrite("ATHL\1", 1, 5, f);
    put32(f, (uint32_t)doc->w);
    put32(f, (uint32_t)doc->h);
    put32(f, index);
    put32(f, active);
    put32(f, leaf);
    write_node(f, doc->root);
    bool ok = !ferror(f);
    if (fclose(f) != 0)
        ok = false;
    if (ok && rename(temp, path) != 0)
        ok = false;
    if (!ok)
        remove(temp);
    return ok;
}

typedef struct {
    FILE *f;
    Doc *doc;
    int budget;
} Reader;

static Layer *read_node(Reader *r, int depth, bool is_root)
{
    if (depth > DOC_MAX_DEPTH + 1 || r->budget-- <= 0)
        return NULL;
    int flags = fgetc(r->f), opacity = fgetc(r->f), blend = fgetc(r->f), len = fgetc(r->f);
    if (flags == EOF || opacity == EOF || blend == EOF || len == EOF || len >= LAYER_NAME ||
        opacity > 100 || blend >= BLEND_COUNT || (is_root && !(flags & 1)))
        return NULL;
    char name[LAYER_NAME] = {0};
    uint32_t kids;
    if ((len && fread(name, 1, (size_t)len, r->f) != (size_t)len) || !get32(r->f, &kids) ||
        kids > DOC_MAX_NODES || ((flags & 1) == 0 && kids))
        return NULL;
    Layer *l = layer_alloc(r->doc, (flags & 1) != 0, name);
    if (!l)
        return NULL;
    snprintf(l->name, sizeof l->name, "%s", name);
    l->visible = (flags & 2) != 0;
    l->collapsed = (flags & 4) != 0;
    l->locked = (flags & 8) != 0;
    l->opacity = opacity;
    l->blend = (Blend)blend;
    if (!l->group) {
        size_t total = (size_t)r->doc->w * (size_t)r->doc->h, at = 0;
        while (at < total) {
            uint32_t run, color;
            if (!get32(r->f, &run) || !get32(r->f, &color) || run == 0 || run > total - at) {
                free_subtree(l);
                return NULL;
            }
            for (uint32_t k = 0; k < run; k++)
                l->img->px[at + k] = color;
            at += run;
        }
    }
    Layer **tail = &l->first;
    for (uint32_t k = 0; k < kids; k++) {
        Layer *kid = read_node(r, depth + 1, false);
        if (!kid) {
            free_subtree(l);
            return NULL;
        }
        kid->parent = l;
        *tail = kid;
        tail = &kid->next;
    }
    return l;
}

Doc *doc_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char magic[5];
    uint32_t w, h, count, active, leaf;
    Doc *doc = NULL;
    if (fread(magic, 1, 5, f) == 5 && !memcmp(magic, "ATHL\1", 5) && get32(f, &w) &&
        get32(f, &h) && get32(f, &count) && get32(f, &active) && get32(f, &leaf) && w >= 1 &&
        h >= 1 && w <= IMG_MAX_SIDE && h <= IMG_MAX_SIDE && count >= 2 && count <= DOC_MAX_NODES &&
        active < count && leaf < count) {
        doc = calloc(1, sizeof *doc);
        if (doc) {
            doc->w = (int)w;
            doc->h = (int)h;
            doc->next_id = 1;
            Reader r = {f, doc, (int)count};
            doc->root = read_node(&r, 0, true);
            if (doc->root) {
                doc->root->id = 0;
                doc->next_id = 1;
                uint32_t i = 0;
                for (Layer *l = doc->root; l; l = layer_preorder_next(l), i++)
                    if (i > 0)
                        l->id = (int)i;
                doc->next_id = (int)i;
                if (i != count || r.budget != 0) {
                    doc_free(doc);
                    free(doc);
                    doc = NULL;
                }
            } else {
                free(doc);
                doc = NULL;
            }
        }
    }
    if (doc) {
        uint32_t i = 0;
        for (Layer *l = doc->root; l; l = layer_preorder_next(l), i++) {
            if (i == active)
                doc->active = l;
            if (i == leaf && !l->group)
                doc->leaf = l;
        }
        if (!doc->active || !doc->leaf) {
            doc_free(doc);
            free(doc);
            doc = NULL;
        }
    }
    fclose(f);
    return doc;
}
