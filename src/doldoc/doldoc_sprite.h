/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DOLDOC_SPRITE_H
#define DOLDOC_SPRITE_H

#include "doldoc.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    DOLDOC_SPT_END,
    DOLDOC_SPT_COLOR,
    DOLDOC_SPT_DITHER_COLOR,
    DOLDOC_SPT_THICK,
    DOLDOC_SPT_PLANAR_SYMMETRY,
    DOLDOC_SPT_TRANSFORM_ON,
    DOLDOC_SPT_TRANSFORM_OFF,
    DOLDOC_SPT_SHIFT,
    DOLDOC_SPT_PT,
    DOLDOC_SPT_POLYPT,
    DOLDOC_SPT_LINE,
    DOLDOC_SPT_POLYLINE,
    DOLDOC_SPT_RECT,
    DOLDOC_SPT_ROTATED_RECT,
    DOLDOC_SPT_CIRCLE,
    DOLDOC_SPT_ELLIPSE,
    DOLDOC_SPT_POLYGON,
    DOLDOC_SPT_BSPLINE2,
    DOLDOC_SPT_BSPLINE2_CLOSED,
    DOLDOC_SPT_BSPLINE3,
    DOLDOC_SPT_BSPLINE3_CLOSED,
    DOLDOC_SPT_FLOOD_FILL,
    DOLDOC_SPT_FLOOD_FILL_NOT,
    DOLDOC_SPT_BITMAP,
    DOLDOC_SPT_MESH,
    DOLDOC_SPT_SHIFTABLE_MESH,
    DOLDOC_SPT_ARROW,
    DOLDOC_SPT_TEXT,
    DOLDOC_SPT_TEXT_BOX,
    DOLDOC_SPT_TEXT_DIAMOND,
    DOLDOC_SPT_COUNT
};

#define DOLDOC_TRANSPARENT 0xff

typedef struct {
    int32_t x, y, z;
} DolDocVec3;

typedef struct {
    int32_t color;
    int32_t v[3];
} DolDocTri;

typedef struct {
    uint8_t type;
    bool selected;
    int32_t x1, y1, x2, y2, z;
    int32_t width, height, radius, sides, thick;
    int32_t color;
    int32_t count, tri_count;
    double angle;
    const unsigned char *data;
    size_t data_size;
} DolDocElem;

typedef struct {
    bool shiftable;
    int32_t x, y, z;
    int vertex_count, tri_count;
    DolDocVec3 *vertices;
    DolDocTri *tris;
} DolDocMesh;

typedef struct {
    unsigned char *data;
    size_t size, cap;
    bool failed;
} DolDocSprite;

int doldoc_sprite_next(const void *sprite, size_t size, size_t *offset, DolDocElem *elem);
size_t doldoc_sprite_size(const void *sprite, size_t size);
bool doldoc_sprite_bounds(const void *sprite, size_t size, int *x, int *y, int *w, int *h);
bool doldoc_sprite_draw(DolDocImage *out, int x, int y, const void *sprite, size_t size,
                        uint32_t color);

bool doldoc_elem_point(const DolDocElem *elem, int index, DolDocVec3 *out);
bool doldoc_elem_triangle(const DolDocElem *elem, int index, DolDocTri *out);
bool doldoc_elem_mesh(const DolDocElem *elem, DolDocMesh *out);
void doldoc_mesh_free(DolDocMesh *mesh);

bool doldoc_sprite_add(DolDocSprite *sprite, const DolDocElem *elem);
bool doldoc_sprite_add_points(DolDocSprite *sprite, int type, const DolDocVec3 *points,
                              int count);
bool doldoc_sprite_add_mesh(DolDocSprite *sprite, const DolDocMesh *mesh);
bool doldoc_sprite_add_image(DolDocSprite *sprite, int x, int y, const DolDocImage *image);
bool doldoc_sprite_finish(DolDocSprite *sprite);
void doldoc_sprite_free(DolDocSprite *sprite);

uint32_t doldoc_color(int index);
int doldoc_color_nearest(uint32_t argb);

#ifdef __cplusplus
}
#endif

#endif
