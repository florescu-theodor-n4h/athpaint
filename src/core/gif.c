/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "gif.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_COLORS 255
#define TABLE_SIZE 8209

typedef struct {
    uint64_t count, r, g, b;
    int child[8];
    int next;
    int level;
    bool leaf;
    int index;
} ONode;

typedef struct {
    ONode *nodes;
    int n, cap;
    int leaves;
    int head[9];
} Octree;

static int node_new(Octree *t, int level)
{
    if (t->n == t->cap) {
        int cap = t->cap ? t->cap * 2 : 1024;
        ONode *grown = realloc(t->nodes, (size_t)cap * sizeof *grown);
        if (!grown)
            return -1;
        t->nodes = grown;
        t->cap = cap;
    }
    ONode *node = &t->nodes[t->n];
    memset(node, 0, sizeof *node);
    node->level = level;
    node->leaf = level == 8;
    node->index = -1;
    if (level < 8) {
        node->next = t->head[level];
        t->head[level] = t->n;
    } else {
        t->leaves++;
    }
    return t->n++;
}

static bool reduce(Octree *t)
{
    int level = 7;
    while (level >= 1 && t->head[level] == 0)
        level--;
    if (level < 1)
        return false;
    int id = t->head[level];
    t->head[level] = t->nodes[id].next;
    ONode *node = &t->nodes[id];
    int merged = 0;
    for (int i = 0; i < 8; i++)
        if (node->child[i]) {
            ONode *kid = &t->nodes[node->child[i]];
            node->count += kid->count;
            node->r += kid->r;
            node->g += kid->g;
            node->b += kid->b;
            node->child[i] = 0;
            merged++;
        }
    node->leaf = true;
    t->leaves += 1 - merged;
    return true;
}

static bool octree_add(Octree *t, uint32_t c)
{
    unsigned r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    int id = 0;
    for (int level = 0; level < 8 && !t->nodes[id].leaf; level++) {
        int shift = 7 - level;
        int slot = (int)(((r >> shift & 1) << 2) | ((g >> shift & 1) << 1) | (b >> shift & 1));
        int next = t->nodes[id].child[slot];
        if (!next) {
            next = node_new(t, level + 1);
            if (next < 0)
                return false;
            t->nodes[id].child[slot] = next;
        }
        id = next;
    }
    ONode *leaf = &t->nodes[id];
    leaf->count++;
    leaf->r += r;
    leaf->g += g;
    leaf->b += b;
    while (t->leaves > MAX_COLORS && reduce(t))
        ;
    return true;
}

static int octree_lookup(const Octree *t, uint32_t c)
{
    unsigned r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    int id = 0;
    for (int level = 0; level < 8 && !t->nodes[id].leaf; level++) {
        int shift = 7 - level;
        int slot = (int)(((r >> shift & 1) << 2) | ((g >> shift & 1) << 1) | (b >> shift & 1));
        id = t->nodes[id].child[slot];
        if (!id)
            return 1;
    }
    return t->nodes[id].index;
}

static int assign_palette(Octree *t, unsigned char *palette, int id, int next)
{
    ONode *node = &t->nodes[id];
    if (node->leaf) {
        if (node->count == 0)
            node->index = 1;
        else {
            node->index = next++;
            palette[node->index * 3] = (unsigned char)(node->r / node->count);
            palette[node->index * 3 + 1] = (unsigned char)(node->g / node->count);
            palette[node->index * 3 + 2] = (unsigned char)(node->b / node->count);
        }
        return next;
    }
    for (int i = 0; i < 8; i++)
        if (node->child[i])
            next = assign_palette(t, palette, node->child[i], next);
    return next;
}

typedef struct {
    FILE *f;
    unsigned char block[255];
    int len;
    uint32_t bits;
    int nbits;
} BitWriter;

static void flush_block(BitWriter *w)
{
    if (w->len) {
        fputc(w->len, w->f);
        fwrite(w->block, 1, (size_t)w->len, w->f);
        w->len = 0;
    }
}

static void put_code(BitWriter *w, int code, int width)
{
    w->bits |= (uint32_t)code << w->nbits;
    w->nbits += width;
    while (w->nbits >= 8) {
        w->block[w->len++] = (unsigned char)(w->bits & 255);
        w->bits >>= 8;
        w->nbits -= 8;
        if (w->len == 255)
            flush_block(w);
    }
}

static void put_le16(FILE *f, int v)
{
    fputc(v & 255, f);
    fputc(v >> 8 & 255, f);
}

static bool write_frame(FILE *f, const unsigned char *indices, int w, int h, int delay)
{
    static const unsigned char gce[] = {0x21, 0xf9, 4, 0x09};
    fwrite(gce, 1, sizeof gce, f);
    put_le16(f, delay);
    fputc(0, f);
    fputc(0, f);
    fputc(0x2c, f);
    put_le16(f, 0);
    put_le16(f, 0);
    put_le16(f, w);
    put_le16(f, h);
    fputc(0, f);
    fputc(8, f);

    int *keys = malloc(TABLE_SIZE * sizeof *keys);
    int *codes = malloc(TABLE_SIZE * sizeof *codes);
    if (!keys || !codes) {
        free(keys);
        free(codes);
        return false;
    }
    BitWriter bw = {.f = f};
    int width = 9, next = 258;
    for (int i = 0; i < TABLE_SIZE; i++)
        keys[i] = -1;
    put_code(&bw, 256, width);
    size_t total = (size_t)w * (size_t)h;
    int prefix = indices[0];
    for (size_t i = 1; i < total; i++) {
        int c = indices[i], key = prefix << 8 | c;
        unsigned slot = (unsigned)key * 2654435761u % TABLE_SIZE;
        while (keys[slot] != -1 && keys[slot] != key)
            slot = (slot + 1) % TABLE_SIZE;
        if (keys[slot] == key) {
            prefix = codes[slot];
            continue;
        }
        put_code(&bw, prefix, width);
        keys[slot] = key;
        codes[slot] = next++;
        if (next > (1 << width) && width < 12)
            width++;
        if (next == 4096) {
            put_code(&bw, 256, width);
            for (int k = 0; k < TABLE_SIZE; k++)
                keys[k] = -1;
            next = 258;
            width = 9;
        }
        prefix = c;
    }
    put_code(&bw, prefix, width);
    next++;
    if (next > (1 << width) && width < 12)
        width++;
    put_code(&bw, 257, width);
    if (bw.nbits > 0)
        put_code(&bw, 0, 8 - bw.nbits);
    flush_block(&bw);
    fputc(0, f);
    free(keys);
    free(codes);
    return true;
}

static bool fail(char *err, size_t errn, const char *message)
{
    if (err && errn)
        snprintf(err, errn, "%s", message);
    return false;
}

bool gif_save(const char *path, const Image *const *frames, int nframes, int delay_cs, char *err,
              size_t errn)
{
    if (nframes < 1 || nframes > GIF_MAX_FRAMES)
        return fail(err, errn, "frame count out of range");
    int w = frames[0]->w, h = frames[0]->h;
    for (int i = 0; i < nframes; i++)
        if (frames[i]->w != w || frames[i]->h != h)
            return fail(err, errn, "frames differ in size");
    if (w < 1 || h < 1 || w > IMG_MAX_SIDE || h > IMG_MAX_SIDE)
        return fail(err, errn, "bad image size");
    if (delay_cs < 2)
        delay_cs = 2;
    if (delay_cs > 65535)
        delay_cs = 65535;

    Octree tree = {0};
    unsigned char palette[768] = {0};
    unsigned char *indices = malloc((size_t)w * (size_t)h);
    bool ok = indices && node_new(&tree, 0) == 0;
    for (int i = 0; ok && i < nframes; i++)
        for (size_t k = 0; ok && k < (size_t)w * (size_t)h; k++)
            if ((frames[i]->px[k] >> 24) >= 128)
                ok = octree_add(&tree, frames[i]->px[k]);
    if (!ok) {
        free(indices);
        free(tree.nodes);
        return fail(err, errn, "out of memory");
    }
    assign_palette(&tree, palette, 0, 1);

    char temp[1024];
    int len = snprintf(temp, sizeof temp, "%s.tmp%ld", path, (long)getpid());
    FILE *f = len > 0 && (size_t)len < sizeof temp ? fopen(temp, "wb") : NULL;
    if (!f) {
        free(indices);
        free(tree.nodes);
        return fail(err, errn, "cannot create file");
    }
    fwrite("GIF89a", 1, 6, f);
    put_le16(f, w);
    put_le16(f, h);
    fputc(0xf7, f);
    fputc(0, f);
    fputc(0, f);
    fwrite(palette, 1, sizeof palette, f);
    static const unsigned char loop[] = {0x21, 0xff, 11, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E',
                                         '2', '.', '0', 3, 1, 0, 0, 0};
    fwrite(loop, 1, sizeof loop, f);
    for (int i = 0; ok && i < nframes; i++) {
        for (size_t k = 0; k < (size_t)w * (size_t)h; k++)
            indices[k] = (frames[i]->px[k] >> 24) >= 128
                             ? (unsigned char)octree_lookup(&tree, frames[i]->px[k])
                             : 0;
        ok = write_frame(f, indices, w, h, delay_cs);
    }
    fputc(0x3b, f);
    if (ferror(f))
        ok = false;
    if (fclose(f) != 0)
        ok = false;
    free(indices);
    free(tree.nodes);
    if (ok && rename(temp, path) != 0)
        ok = false;
    if (!ok) {
        remove(temp);
        return fail(err, errn, "cannot write file");
    }
    return true;
}
