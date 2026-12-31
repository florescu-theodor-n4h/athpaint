/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "doldoc_sprite.h"

#include <stdlib.h>
#include <string.h>

#define SPRITE_LIMIT (64u << 20)

static const unsigned char heads[DOLDOC_SPT_COUNT] = {
    1, 2, 3, 5, 17, 1, 1, 9, 9, 13, 17, 5, 17, 25, 13,
    25, 29, 5, 5, 5, 5, 9, 9, 17, 9, 21, 17, 9, 9, 9,
};

static const uint32_t palette[16] = {
    0xff000000, 0xff0000aa, 0xff00aa00, 0xff00aaaa, 0xffaa0000, 0xffaa00aa, 0xffaa5500,
    0xffaaaaaa, 0xff555555, 0xff5555ff, 0xff55ff55, 0xff55ffff, 0xffff5555, 0xffff55ff,
    0xffffff55, 0xffffffff,
};

uint32_t doldoc_color(int index)
{
    return index >= 0 && index < 16 ? palette[index] : 0;
}

int doldoc_color_nearest(uint32_t argb)
{
    int best = 0;
    long nearest = -1;
    for (int i = 0; i < 16; i++) {
        long sum = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            long d = (long)(argb >> shift & 255) - (long)(palette[i] >> shift & 255);
            sum += d * d;
        }
        if (nearest < 0 || sum < nearest) {
            nearest = sum;
            best = i;
        }
    }
    return best;
}

static uint32_t get32(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int32_t int_at(const unsigned char *p)
{
    uint32_t v = get32(p);
    int32_t out;
    memcpy(&out, &v, sizeof out);
    return out;
}

static double double_at(const unsigned char *p)
{
    uint64_t v = get32(p) | (uint64_t)get32(p + 4) << 32;
    double out;
    memcpy(&out, &v, sizeof out);
    return out > -1e9 && out < 1e9 ? out : 0;
}

static bool is_text(int type)
{
    return type >= DOLDOC_SPT_TEXT && type <= DOLDOC_SPT_TEXT_DIAMOND;
}

static bool is_spline(int type)
{
    return type >= DOLDOC_SPT_BSPLINE2 && type <= DOLDOC_SPT_BSPLINE3_CLOSED;
}

static bool payload_size(const DolDocElem *e, uint64_t *size)
{
    uint64_t count = e->count < 0 ? 0 : (uint64_t)e->count;
    uint64_t tris = e->tri_count < 0 ? 0 : (uint64_t)e->tri_count;
    if (e->count < 0 || e->tri_count < 0 || count > SPRITE_LIMIT || tris > SPRITE_LIMIT)
        return false;
    *size = 0;
    if (e->type == DOLDOC_SPT_POLYLINE)
        *size = count * 8;
    else if (is_spline(e->type))
        *size = count * 12;
    else if (e->type == DOLDOC_SPT_POLYPT)
        *size = (count * 3 + 7) / 8;
    else if (e->type == DOLDOC_SPT_MESH || e->type == DOLDOC_SPT_SHIFTABLE_MESH)
        *size = count * 12 + tris * 16;
    else if (e->type == DOLDOC_SPT_BITMAP) {
        if (e->width < 0 || e->height < 0 || e->width > 1 << 20 || e->height > 1 << 20)
            return false;
        *size = (((uint64_t)e->width + 7) & ~(uint64_t)7) * (uint64_t)e->height;
    }
    return *size <= SPRITE_LIMIT;
}

static void decode_head(const unsigned char *p, DolDocElem *e)
{
    int t = e->type;
    if (t == DOLDOC_SPT_COLOR) {
        e->color = p[1];
    } else if (t == DOLDOC_SPT_DITHER_COLOR) {
        e->color = p[1] | p[2] << 8;
    } else if (t == DOLDOC_SPT_THICK) {
        e->thick = int_at(p + 1);
    } else if (t == DOLDOC_SPT_MESH) {
        e->count = int_at(p + 1);
        e->tri_count = int_at(p + 5);
    } else if (t == DOLDOC_SPT_SHIFTABLE_MESH) {
        e->x1 = int_at(p + 1);
        e->y1 = int_at(p + 5);
        e->z = int_at(p + 9);
        e->count = int_at(p + 13);
        e->tri_count = int_at(p + 17);
    } else if (t == DOLDOC_SPT_POLYLINE || is_spline(t)) {
        e->count = int_at(p + 1);
    } else if (t == DOLDOC_SPT_POLYPT) {
        e->count = int_at(p + 1);
        e->x1 = int_at(p + 5);
        e->y1 = int_at(p + 9);
    } else if (heads[t] >= 9) {
        e->x1 = int_at(p + 1);
        e->y1 = int_at(p + 5);
        if (t == DOLDOC_SPT_CIRCLE) {
            e->radius = int_at(p + 9);
        } else if (t == DOLDOC_SPT_BITMAP || t == DOLDOC_SPT_ELLIPSE ||
                   t == DOLDOC_SPT_POLYGON) {
            e->width = int_at(p + 9);
            e->height = int_at(p + 13);
            if (t != DOLDOC_SPT_BITMAP)
                e->angle = double_at(p + 17);
            if (t == DOLDOC_SPT_POLYGON)
                e->sides = int_at(p + 25);
        } else if (heads[t] >= 17) {
            e->x2 = int_at(p + 9);
            e->y2 = int_at(p + 13);
            if (t == DOLDOC_SPT_ROTATED_RECT)
                e->angle = double_at(p + 17);
        }
    }
}

int doldoc_sprite_next(const void *sprite, size_t size, size_t *offset, DolDocElem *e)
{
    if (!sprite || *offset >= size)
        return -1;
    const unsigned char *p = (const unsigned char *)sprite + *offset;
    size_t left = size - *offset;
    memset(e, 0, sizeof *e);
    e->type = p[0] & 0x7f;
    e->selected = p[0] & 0x80;
    if (e->type >= DOLDOC_SPT_COUNT || heads[e->type] > left)
        return -1;
    if (e->type == DOLDOC_SPT_END)
        return 0;
    decode_head(p, e);
    size_t head = heads[e->type];
    uint64_t payload = 0;
    if (is_text(e->type)) {
        const unsigned char *zero = memchr(p + head, 0, left - head);
        if (!zero)
            return -1;
        e->data = p + head;
        e->data_size = (size_t)(zero - e->data);
        payload = (uint64_t)e->data_size + 1;
    } else {
        if (!payload_size(e, &payload) || payload > left - head)
            return -1;
        e->data = p + head;
        e->data_size = (size_t)payload;
    }
    *offset += head + (size_t)payload;
    return 1;
}

size_t doldoc_sprite_size(const void *sprite, size_t size)
{
    size_t offset = 0;
    DolDocElem e;
    int status;
    while ((status = doldoc_sprite_next(sprite, size, &offset, &e)) == 1)
        ;
    return status == 0 ? offset + 1 : 0;
}

bool doldoc_elem_point(const DolDocElem *e, int index, DolDocVec3 *out)
{
    if (index < 0 || index >= e->count)
        return false;
    if (e->type == DOLDOC_SPT_POLYLINE) {
        const unsigned char *p = e->data + (size_t)index * 8;
        *out = (DolDocVec3){int_at(p), int_at(p + 4), 0};
        return true;
    }
    if (!is_spline(e->type) && e->type != DOLDOC_SPT_MESH &&
        e->type != DOLDOC_SPT_SHIFTABLE_MESH)
        return false;
    const unsigned char *p = e->data + (size_t)index * 12;
    *out = (DolDocVec3){int_at(p), int_at(p + 4), int_at(p + 8)};
    return true;
}

bool doldoc_elem_triangle(const DolDocElem *e, int index, DolDocTri *out)
{
    if ((e->type != DOLDOC_SPT_MESH && e->type != DOLDOC_SPT_SHIFTABLE_MESH) || index < 0 ||
        index >= e->tri_count)
        return false;
    const unsigned char *p = e->data + (size_t)e->count * 12 + (size_t)index * 16;
    out->color = int_at(p);
    for (int i = 0; i < 3; i++)
        out->v[i] = int_at(p + 4 + 4 * i);
    return true;
}

bool doldoc_elem_mesh(const DolDocElem *e, DolDocMesh *m)
{
    memset(m, 0, sizeof *m);
    if (e->type != DOLDOC_SPT_MESH && e->type != DOLDOC_SPT_SHIFTABLE_MESH)
        return false;
    m->shiftable = e->type == DOLDOC_SPT_SHIFTABLE_MESH;
    m->x = e->x1;
    m->y = e->y1;
    m->z = e->z;
    m->vertices = calloc((size_t)e->count + 1, sizeof *m->vertices);
    m->tris = calloc((size_t)e->tri_count + 1, sizeof *m->tris);
    if (!m->vertices || !m->tris) {
        doldoc_mesh_free(m);
        return false;
    }
    m->vertex_count = e->count;
    m->tri_count = e->tri_count;
    for (int i = 0; i < e->count; i++)
        doldoc_elem_point(e, i, &m->vertices[i]);
    for (int i = 0; i < e->tri_count; i++)
        doldoc_elem_triangle(e, i, &m->tris[i]);
    return true;
}

void doldoc_mesh_free(DolDocMesh *m)
{
    free(m->vertices);
    free(m->tris);
    memset(m, 0, sizeof *m);
}

static unsigned char *grow(DolDocSprite *s, size_t n)
{
    if (s->failed || n > SPRITE_LIMIT - s->size) {
        s->failed = true;
        return NULL;
    }
    if (s->size + n > s->cap) {
        size_t cap = s->cap ? s->cap : 256;
        while (cap < s->size + n)
            cap *= 2;
        unsigned char *data = realloc(s->data, cap);
        if (!data) {
            s->failed = true;
            return NULL;
        }
        s->data = data;
        s->cap = cap;
    }
    unsigned char *at = s->data + s->size;
    memset(at, 0, n);
    s->size += n;
    return at;
}

static void put32(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

static void put_int(unsigned char *p, int32_t v)
{
    put32(p, (uint32_t)v);
}

static void put_double(unsigned char *p, double d)
{
    uint64_t v;
    memcpy(&v, &d, sizeof v);
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

static void encode_head(unsigned char *p, const DolDocElem *e)
{
    int t = e->type;
    p[0] = (unsigned char)(t | (e->selected ? 0x80 : 0));
    if (t == DOLDOC_SPT_COLOR) {
        p[1] = (unsigned char)e->color;
    } else if (t == DOLDOC_SPT_DITHER_COLOR) {
        p[1] = (unsigned char)e->color;
        p[2] = (unsigned char)(e->color >> 8);
    } else if (t == DOLDOC_SPT_THICK) {
        put_int(p + 1, e->thick);
    } else if (t == DOLDOC_SPT_MESH) {
        put_int(p + 1, e->count);
        put_int(p + 5, e->tri_count);
    } else if (t == DOLDOC_SPT_SHIFTABLE_MESH) {
        put_int(p + 1, e->x1);
        put_int(p + 5, e->y1);
        put_int(p + 9, e->z);
        put_int(p + 13, e->count);
        put_int(p + 17, e->tri_count);
    } else if (t == DOLDOC_SPT_POLYLINE || is_spline(t)) {
        put_int(p + 1, e->count);
    } else if (t == DOLDOC_SPT_POLYPT) {
        put_int(p + 1, e->count);
        put_int(p + 5, e->x1);
        put_int(p + 9, e->y1);
    } else if (heads[t] >= 9) {
        put_int(p + 1, e->x1);
        put_int(p + 5, e->y1);
        if (t == DOLDOC_SPT_CIRCLE) {
            put_int(p + 9, e->radius);
        } else if (t == DOLDOC_SPT_BITMAP || t == DOLDOC_SPT_ELLIPSE ||
                   t == DOLDOC_SPT_POLYGON) {
            put_int(p + 9, e->width);
            put_int(p + 13, e->height);
            if (t != DOLDOC_SPT_BITMAP)
                put_double(p + 17, e->angle);
            if (t == DOLDOC_SPT_POLYGON)
                put_int(p + 25, e->sides);
        } else if (heads[t] >= 17) {
            put_int(p + 9, e->x2);
            put_int(p + 13, e->y2);
            if (t == DOLDOC_SPT_ROTATED_RECT)
                put_double(p + 17, e->angle);
        }
    }
}

bool doldoc_sprite_add(DolDocSprite *s, const DolDocElem *e)
{
    uint64_t payload = 0;
    if (e->type == DOLDOC_SPT_END || e->type >= DOLDOC_SPT_COUNT)
        return false;
    if (is_text(e->type)) {
        if (e->data_size >= SPRITE_LIMIT || (e->data_size && !e->data) ||
            (e->data_size && memchr(e->data, 0, e->data_size)))
            return false;
        payload = (uint64_t)e->data_size + 1;
    } else if (!payload_size(e, &payload) || (payload && (!e->data || e->data_size < payload))) {
        return false;
    }
    unsigned char *p = grow(s, heads[e->type] + (size_t)payload);
    if (!p)
        return false;
    encode_head(p, e);
    size_t copy = is_text(e->type) ? e->data_size : (size_t)payload;
    if (copy)
        memcpy(p + heads[e->type], e->data, copy);
    return true;
}

bool doldoc_sprite_add_points(DolDocSprite *s, int type, const DolDocVec3 *points, int count)
{
    bool flat = type == DOLDOC_SPT_POLYLINE;
    if ((!flat && !is_spline(type)) || count < 1 || count > 1 << 20)
        return false;
    size_t each = flat ? 8 : 12;
    unsigned char *p = grow(s, 5 + (size_t)count * each);
    if (!p)
        return false;
    p[0] = (unsigned char)type;
    put_int(p + 1, count);
    for (int i = 0; i < count; i++) {
        unsigned char *q = p + 5 + (size_t)i * each;
        put_int(q, points[i].x);
        put_int(q + 4, points[i].y);
        if (!flat)
            put_int(q + 8, points[i].z);
    }
    return true;
}

bool doldoc_sprite_add_mesh(DolDocSprite *s, const DolDocMesh *m)
{
    if (m->vertex_count < 0 || m->tri_count < 0 || m->vertex_count > 1 << 20 ||
        m->tri_count > 1 << 20)
        return false;
    for (int i = 0; i < m->tri_count; i++)
        for (int k = 0; k < 3; k++)
            if (m->tris[i].v[k] < 0 || m->tris[i].v[k] >= m->vertex_count)
                return false;
    DolDocElem e = {.type = m->shiftable ? DOLDOC_SPT_SHIFTABLE_MESH : DOLDOC_SPT_MESH,
                    .x1 = m->x, .y1 = m->y, .z = m->z, .count = m->vertex_count,
                    .tri_count = m->tri_count};
    size_t head = heads[e.type];
    unsigned char *p = grow(s, head + (size_t)e.count * 12 + (size_t)e.tri_count * 16);
    if (!p)
        return false;
    encode_head(p, &e);
    p += head;
    for (int i = 0; i < e.count; i++, p += 12) {
        put_int(p, m->vertices[i].x);
        put_int(p + 4, m->vertices[i].y);
        put_int(p + 8, m->vertices[i].z);
    }
    for (int i = 0; i < e.tri_count; i++, p += 16) {
        put_int(p, m->tris[i].color);
        for (int k = 0; k < 3; k++)
            put_int(p + 4 + 4 * k, m->tris[i].v[k]);
    }
    return true;
}

bool doldoc_sprite_add_image(DolDocSprite *s, int x, int y, const DolDocImage *image)
{
    if (image->w < 1 || image->h < 1 || image->w > 16384 || image->h > 16384)
        return false;
    size_t stride = ((size_t)image->w + 7) & ~(size_t)7;
    DolDocElem e = {.type = DOLDOC_SPT_BITMAP, .x1 = x, .y1 = y, .width = image->w,
                    .height = image->h};
    unsigned char *p = grow(s, heads[e.type] + stride * (size_t)image->h);
    if (!p)
        return false;
    encode_head(p, &e);
    p += heads[e.type];
    memset(p, DOLDOC_TRANSPARENT, stride * (size_t)image->h);
    for (int j = 0; j < image->h; j++)
        for (int i = 0; i < image->w; i++) {
            uint32_t c = image->px[(size_t)j * (size_t)image->w + (size_t)i];
            if (c >> 24 >= 128)
                p[(size_t)j * stride + (size_t)i] = (unsigned char)doldoc_color_nearest(c);
        }
    return true;
}

bool doldoc_sprite_finish(DolDocSprite *s)
{
    return grow(s, 1) != NULL;
}

void doldoc_sprite_free(DolDocSprite *s)
{
    free(s->data);
    memset(s, 0, sizeof *s);
}
