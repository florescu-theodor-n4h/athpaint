/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "mesh.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static double signed_volume(const Mesh *m)
{
    double total = 0;
    for (int i = 0; i < m->nf; i++) {
        V3 a = m->v[m->f[i].v[0]], b = m->v[m->f[i].v[1]], c = m->v[m->f[i].v[2]];
        total += (a.x * (b.y * c.z - b.z * c.y) - a.y * (b.x * c.z - b.z * c.x) +
                  a.z * (b.x * c.y - b.y * c.x)) / 6;
    }
    return total;
}

static void test_primitives(void)
{
    static const int counts[MESH_PRIM_COUNT][2] = {{8, 12}, {4, 4}, {6, 8}, {12, 20}, {0, 0}, {0, 0}, {0, 0}};
    for (int p = 0; p < MESH_PRIM_COUNT; p++) {
        Mesh *m = mesh_primitive((MeshPrim)p);
        CHECK(m && mesh_valid(m));
        if (!m)
            continue;
        MeshInfo in;
        CHECK(mesh_analyze(m, &in));
        CHECK(in.closed && in.orientable && in.nonmanifold_edges == 0 && in.components == 1);
        CHECK(in.euler == (p == MESH_TORUS ? 0 : 2));
        CHECK(in.genus == (p == MESH_TORUS ? 1 : 0));
        CHECK(signed_volume(m) > 0 && in.volume > 0 && in.area > 0);
        if (counts[p][0])
            CHECK(m->nv == counts[p][0] && m->nf == counts[p][1]);
        double before = signed_volume(m);
        mesh_flip(m);
        MeshInfo flipped;
        CHECK(mesh_analyze(m, &flipped) && flipped.orientable && flipped.euler == in.euler);
        CHECK(fabs(signed_volume(m) + before) < 1e-9);
        mesh_free(m);
    }
    Mesh *cube = mesh_primitive(MESH_CUBE);
    MeshInfo in;
    mesh_analyze(cube, &in);
    CHECK(fabs(in.volume - 8) < 1e-9 && fabs(in.area - 24) < 1e-9 && in.max_degree == 6);
    CHECK(!strcmp(mesh_prim_names[MESH_TORUS], "Torus"));
    mesh_free(cube);
}

static void test_transforms(void)
{
    Mesh *m = mesh_primitive(MESH_SPHERE), *finer;
    MeshInfo a, b;
    mesh_analyze(m, &a);
    finer = mesh_subdivide(m);
    CHECK(finer && finer->nf == m->nf * 4 && mesh_analyze(finer, &b) && b.euler == 2 && b.closed);
    mesh_translate(m, (V3){3, 0, 0});
    mesh_scale(m, 2);
    mesh_normalize(m);
    double far = 0, sum = 0;
    for (int i = 0; i < m->nv; i++) {
        far = fmax(far, sqrt(m->v[i].x * m->v[i].x + m->v[i].y * m->v[i].y + m->v[i].z * m->v[i].z));
        sum += m->v[i].x;
    }
    CHECK(fabs(far - 1) < 1e-9 && fabs(sum) < 1e-6);
    Mesh *cube = mesh_primitive(MESH_CUBE);
    V3 before = cube->v[1];
    mesh_rotate(cube, (V3){0, 0, 1}, 90);
    V3 turned = cube->v[1];
    CHECK(fabs(turned.x - before.x) > 0.5 || fabs(turned.y - before.y) > 0.5);
    CHECK(fabs(sqrt(turned.x * turned.x + turned.y * turned.y + turned.z * turned.z) -
               sqrt(before.x * before.x + before.y * before.y + before.z * before.z)) < 1e-9);
    mesh_rotate(cube, (V3){0, 0, 0}, 33);
    CHECK(cube->v[1].x == turned.x && cube->v[1].y == turned.y);
    Mesh *copy = mesh_clone(cube);
    CHECK(copy && copy != cube && !memcmp(copy->f, cube->f, (size_t)cube->nf * sizeof(Tri)));
    mesh_free(copy);
    mesh_free(cube);
    mesh_free(finer);
    mesh_free(m);

    Mesh *dup = calloc(1, sizeof *dup);
    dup->nv = 6;
    dup->nf = 2;
    dup->v = calloc(6, sizeof *dup->v);
    dup->f = calloc(2, sizeof *dup->f);
    V3 pts[6] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    memcpy(dup->v, pts, sizeof pts);
    dup->f[0] = (Tri){{0, 1, 2}};
    dup->f[1] = (Tri){{3, 4, 5}};
    mesh_weld(dup, 1e-6);
    CHECK(dup->nv == 4 && dup->nf == 2 && mesh_valid(dup));
    mesh_free(dup);
}

static Mesh *strip(int columns, bool twist)
{
    Mesh *m = calloc(1, sizeof *m);
    m->nv = columns * 2;
    m->nf = columns * 2;
    m->v = calloc((size_t)m->nv, sizeof *m->v);
    m->f = calloc((size_t)m->nf, sizeof *m->f);
    for (int i = 0; i < columns; i++) {
        m->v[2 * i] = (V3){cos(i * 6.2831853 / columns), sin(i * 6.2831853 / columns), 1};
        m->v[2 * i + 1] = (V3){cos(i * 6.2831853 / columns), sin(i * 6.2831853 / columns), -1};
    }
    for (int i = 0; i < columns; i++) {
        int t0 = 2 * i, b0 = 2 * i + 1, t1 = 2 * ((i + 1) % columns), b1 = 2 * ((i + 1) % columns) + 1;
        if (i == columns - 1 && twist) {
            int tmp = t1;
            t1 = b1;
            b1 = tmp;
        }
        m->f[2 * i] = (Tri){{t0, b0, b1}};
        m->f[2 * i + 1] = (Tri){{t0, b1, t1}};
    }
    return m;
}

static void test_topology(void)
{
    Mesh *band = strip(6, false), *moebius = strip(6, true);
    MeshInfo in;
    CHECK(mesh_analyze(band, &in) && in.orientable && !in.closed && in.boundary_edges == 12);
    CHECK(in.euler == 0 && in.genus == -1);
    CHECK(mesh_analyze(moebius, &in) && !in.orientable && in.boundary_edges == 12);
    mesh_free(band);
    mesh_free(moebius);

    Mesh *a = mesh_primitive(MESH_CUBE), *b = mesh_primitive(MESH_CUBE);
    mesh_translate(b, (V3){5, 0, 0});
    Mesh *two = calloc(1, sizeof *two);
    two->nv = 16;
    two->nf = 24;
    two->v = calloc(16, sizeof *two->v);
    two->f = calloc(24, sizeof *two->f);
    memcpy(two->v, a->v, 8 * sizeof *a->v);
    memcpy(two->v + 8, b->v, 8 * sizeof *b->v);
    memcpy(two->f, a->f, 12 * sizeof *a->f);
    for (int i = 0; i < 12; i++)
        for (int k = 0; k < 3; k++)
            two->f[12 + i].v[k] = b->f[i].v[k] + 8;
    CHECK(mesh_analyze(two, &in) && in.components == 2 && in.euler == 4 && in.genus == 0);
    mesh_free(two);
    mesh_free(a);
    mesh_free(b);
}

static void test_graphs(void)
{
    Mesh *cube = mesh_primitive(MESH_CUBE);
    MeshInfo in;
    mesh_analyze(cube, &in);
    Graph edges, dual;
    graph_init(&edges, false);
    graph_init(&dual, false);
    CHECK(mesh_edge_graph(cube, &edges) && edges.n == 8 && edges.m == in.e);
    CHECK(mesh_dual_graph(cube, &dual) && dual.n == 12 && dual.m == 18);
    double dist[8];
    int parent[8];
    graph_dijkstra(&edges, 0, dist, parent);
    CHECK(fabs(dist[7] - (2 + 2 * sqrt(2.0))) < 1e-9);
    int color[12];
    int used = mesh_color_faces(cube, color);
    CHECK(used >= 2 && used <= 4);
    for (int i = 0; i < dual.m; i++)
        CHECK(color[dual.edges[i].a] != color[dual.edges[i].b]);
    graph_free(&edges);
    graph_free(&dual);
    mesh_free(cube);
}

static void test_files(void)
{
    FILE *f = fopen("t_mesh.obj", "w");
    fputs("# quad and a triangle\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nusemtl x\n"
          "f 1 2 3 4\nf -4 -3 -2/1/1\nf 1//1 2//1 3//1\n",
          f);
    fclose(f);
    char err[96] = {0};
    Mesh *m = mesh_load("t_mesh.obj", err, sizeof err);
    CHECK(m && m->nv == 4 && m->nf == 4);
    mesh_free(m);

    f = fopen("t_bad.obj", "w");
    fputs("v 0 0 0\nv 1 0 0\nf 1 2 99\n", f);
    fclose(f);
    CHECK(mesh_load("t_bad.obj", err, sizeof err) == NULL && err[0]);
    f = fopen("t_bad.obj", "w");
    fputs("garbage garbage\n\x01\x02", f);
    fclose(f);
    err[0] = 0;
    CHECK(mesh_load("t_bad.obj", err, sizeof err) == NULL && err[0]);
    err[0] = 0;
    CHECK(mesh_load("missing.obj", err, sizeof err) == NULL && err[0]);
    err[0] = 0;
    CHECK(mesh_load("t_mesh.obj.txt", err, sizeof err) == NULL && err[0]);
    CHECK(mesh_load("t_bad.obj", NULL, 0) == NULL);

    f = fopen("t_mesh.stl", "w");
    fputs("solid x\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 1 0 0\n"
          "   vertex 0 1 0\n  endloop\n endfacet\n facet normal 0 0 1\n  outer loop\n"
          "   vertex 1 0 0\n   vertex 1 1 0\n   vertex 0 1 0\n  endloop\n endfacet\nendsolid\n",
          f);
    fclose(f);
    m = mesh_load("t_mesh.stl", err, sizeof err);
    CHECK(m && m->nv == 4 && m->nf == 2);
    mesh_free(m);

    unsigned char bin[84 + 100] = {0};
    memcpy(bin, "solid binary header", 19);
    bin[80] = 2;
    float tri[2][9] = {{0, 0, 0, 1, 0, 0, 0, 1, 0}, {1, 0, 0, 1, 1, 0, 0, 1, 0}};
    for (int i = 0; i < 2; i++)
        memcpy(bin + 84 + i * 50 + 12, tri[i], sizeof tri[i]);
    f = fopen("t_bin.stl", "wb");
    fwrite(bin, 1, sizeof bin, f);
    fclose(f);
    m = mesh_load("t_bin.stl", err, sizeof err);
    CHECK(m && m->nv == 4 && m->nf == 2);
    mesh_free(m);
    remove("t_mesh.obj");
    remove("t_bad.obj");
    remove("t_mesh.stl");
    remove("t_bin.stl");
}

static bool brute(const Mesh *m, V3 o, V3 d, double *t, int *face)
{
    double best = INFINITY;
    for (int f = 0; f < m->nf; f++) {
        V3 a = m->v[m->f[f].v[0]], b = m->v[m->f[f].v[1]], c = m->v[m->f[f].v[2]];
        V3 e1 = {b.x - a.x, b.y - a.y, b.z - a.z}, e2 = {c.x - a.x, c.y - a.y, c.z - a.z};
        V3 p = {d.y * e2.z - d.z * e2.y, d.z * e2.x - d.x * e2.z, d.x * e2.y - d.y * e2.x};
        double det = e1.x * p.x + e1.y * p.y + e1.z * p.z;
        if (fabs(det) < 1e-14)
            continue;
        V3 s = {o.x - a.x, o.y - a.y, o.z - a.z};
        double u = (s.x * p.x + s.y * p.y + s.z * p.z) / det;
        V3 q = {s.y * e1.z - s.z * e1.y, s.z * e1.x - s.x * e1.z, s.x * e1.y - s.y * e1.x};
        double v = (d.x * q.x + d.y * q.y + d.z * q.z) / det;
        double hit = (e2.x * q.x + e2.y * q.y + e2.z * q.z) / det;
        if (u >= 0 && v >= 0 && u + v <= 1 && hit >= 0 && hit < best) {
            best = hit;
            *face = f;
        }
    }
    *t = best;
    return best < INFINITY;
}

static void test_bvh_and_camera(void)
{
    Mesh *m = mesh_primitive(MESH_SPHERE);
    Bvh *bvh = bvh_build(m);
    CHECK(bvh != NULL);
    int nodes, leaves, depth;
    bvh_stats(bvh, &nodes, &leaves, &depth);
    CHECK(nodes >= 1 && leaves >= 1 && leaves <= nodes && depth >= 2);
    double t;
    int face;
    CHECK(bvh_ray(bvh, m, (V3){0.01, 0.02, -5}, (V3){0, 0, 1}, &t, &face) && t > 3.9 && t < 4.1);
    CHECK(!bvh_ray(bvh, m, (V3){0, 5, -5}, (V3){0, 0, 1}, &t, &face));
    uint32_t seed = 7;
    for (int i = 0; i < 200; i++) {
        double r[6];
        for (int k = 0; k < 6; k++) {
            seed = seed * 1664525u + 1013904223u;
            r[k] = ((seed >> 8) & 0xffff) / 65535.0 * 2 - 1;
        }
        V3 o = {r[0] * 3, r[1] * 3, -4}, d = {r[2] * 0.3, r[3] * 0.3, 1};
        double bt, tt;
        int bf, tf;
        bool a = bvh_ray(bvh, m, o, d, &bt, &bf), b = brute(m, o, d, &tt, &tf);
        CHECK(a == b);
        if (a && b)
            CHECK(fabs(bt - tt) < 1e-9);
    }
    for (int persp = 0; persp < 2; persp++) {
        MeshCam cam = {35, -20, 1.3, persp != 0};
        for (int i = 0; i < m->nv; i += 7) {
            double sx, sy, depth;
            mesh_project(&cam, 200, 150, m->v[i], &sx, &sy, &depth);
            V3 o, d;
            mesh_pick_ray(&cam, 200, 150, sx, sy, &o, &d);
            V3 w = {m->v[i].x - o.x, m->v[i].y - o.y, m->v[i].z - o.z};
            double along = w.x * d.x + w.y * d.y + w.z * d.z;
            V3 off = {w.x - along * d.x, w.y - along * d.y, w.z - along * d.z};
            CHECK(sqrt(off.x * off.x + off.y * off.y + off.z * off.z) < 1e-6);
        }
    }
    bvh_free(bvh);
    mesh_free(m);

    Mesh *same = calloc(1, sizeof *same);
    same->nv = 3;
    same->nf = 10;
    same->v = calloc(3, sizeof *same->v);
    same->f = calloc(10, sizeof *same->f);
    for (int i = 0; i < 10; i++)
        same->f[i] = (Tri){{0, 1, 2}};
    Bvh *flat = bvh_build(same);
    CHECK(flat != NULL);
    bvh_free(flat);
    mesh_free(same);
}

static int opaque(const Image *img)
{
    int n = 0;
    for (int i = 0; i < img->w * img->h; i++)
        n += (img->px[i] >> 24) == 0xff;
    return n;
}

static void test_render(void)
{
    Mesh *cube = mesh_primitive(MESH_CUBE);
    Image *img = img_new(64, 64, 0xffffffffu);
    MeshCam cam = {30, 20, 1, false};
    mesh_render(cube, &cam, MSTYLE_FLAT, NULL, img);
    int flat = opaque(img);
    CHECK((img->px[32 * 64 + 32] >> 24) == 0xff && (img->px[0] >> 24) == 0);
    mesh_render(cube, &cam, MSTYLE_WIRE, NULL, img);
    int wire = opaque(img);
    CHECK(wire > 0 && wire < flat);
    mesh_render(cube, &cam, MSTYLE_BOTH, NULL, img);
    CHECK(opaque(img) >= flat);

    int colors[12], path[3] = {0, 1, 3};
    for (int i = 0; i < 12; i++)
        colors[i] = i % 3;
    static const uint32_t palette[3] = {0xffff0000u, 0xff00ff00u, 0xff0000ffu};
    MeshPaint paint = {.base = 0xff808080u, .face_color = colors, .palette = palette,
                       .npalette = 3, .hot_face = 2, .pick = {0, 5}, .path = path, .npath = 3};
    cam.persp = true;
    mesh_render(cube, &cam, MSTYLE_BOTH, &paint, img);
    CHECK(opaque(img) > 100);
    paint.pick[0] = 9999;
    paint.path = (const int[]){-3, 77};
    paint.npath = 2;
    mesh_render(cube, &cam, MSTYLE_FLAT, &paint, img);

    cube->v[0].x = NAN;
    cam.zoom = INFINITY;
    mesh_render(cube, &cam, MSTYLE_BOTH, NULL, img);
    Mesh empty = {0};
    mesh_render(&empty, &cam, MSTYLE_FLAT, NULL, img);
    CHECK(opaque(img) == 0);
    Image *tiny = img_new(1, 1, 0);
    cam.zoom = 1;
    cube->v[0].x = -1;
    mesh_render(cube, &cam, MSTYLE_BOTH, NULL, tiny);
    img_free(tiny);
    img_free(img);
    mesh_free(cube);
}

int main(void)
{
    test_primitives();
    test_transforms();
    test_topology();
    test_graphs();
    test_files();
    test_bvh_and_camera();
    test_render();
    return CHECK_RESULT();
}
