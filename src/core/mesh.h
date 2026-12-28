/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_MESH_H
#define ATH_MESH_H

#include "graph.h"
#include "image.h"

#include <stddef.h>
typedef struct {
    double x, y, z;
} V3;

typedef struct {
    int v[3];
} Tri;

typedef struct {
    int nv, nf;
    V3 *v;
    Tri *f;
} Mesh;

typedef enum {
    MESH_CUBE, MESH_TETRA, MESH_OCTA, MESH_ICOSA, MESH_SPHERE, MESH_CYLINDER, MESH_TORUS,
    MESH_PRIM_COUNT
} MeshPrim;

typedef struct {
    int v, e, f;
    int components;
    int euler;
    int boundary_edges;
    int nonmanifold_edges;
    int max_degree;
    bool closed;
    bool orientable;
    int genus;
    double area;
    double volume;
} MeshInfo;

typedef struct {
    double yaw, pitch, zoom;
    bool persp;
} MeshCam;

typedef enum { MSTYLE_WIRE, MSTYLE_FLAT, MSTYLE_BOTH, MSTYLE_COUNT } MeshStyle;

typedef struct {
    uint32_t base;
    const int *face_color;
    const uint32_t *palette;
    int npalette;
    int hot_face;
    int pick[2];
    const int *path;
    int npath;
} MeshPaint;

typedef struct Bvh Bvh;

extern const char *const mesh_prim_names[MESH_PRIM_COUNT];

Mesh *mesh_primitive(MeshPrim prim);
Mesh *mesh_clone(const Mesh *m);
void mesh_free(Mesh *m);
Mesh *mesh_load(const char *path, char *err, size_t errn);
bool mesh_valid(const Mesh *m);
void mesh_weld(Mesh *m, double eps);
void mesh_normalize(Mesh *m);
void mesh_flip(Mesh *m);
void mesh_scale(Mesh *m, double factor);
void mesh_translate(Mesh *m, V3 delta);
void mesh_rotate(Mesh *m, V3 axis, double degrees);
Mesh *mesh_subdivide(const Mesh *m);

bool mesh_analyze(const Mesh *m, MeshInfo *info);
bool mesh_edge_graph(const Mesh *m, Graph *g);
bool mesh_dual_graph(const Mesh *m, Graph *g);
int mesh_color_faces(const Mesh *m, int *color);

Bvh *bvh_build(const Mesh *m);
void bvh_free(Bvh *b);
bool bvh_ray(const Bvh *b, const Mesh *m, V3 origin, V3 dir, double *t, int *face);
void bvh_stats(const Bvh *b, int *nodes, int *leaves, int *depth);

void mesh_project(const MeshCam *cam, int w, int h, V3 p, double *sx, double *sy, double *depth);
void mesh_pick_ray(const MeshCam *cam, int w, int h, double sx, double sy, V3 *origin, V3 *dir);
void mesh_render(const Mesh *m, const MeshCam *cam, MeshStyle style, const MeshPaint *paint,
                 Image *dst);

#endif
