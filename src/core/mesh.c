/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "mesh.h"

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_ELEMS 500000
#define MAX_FILE (64u << 20)
#define PI 3.14159265358979323846

const char *const mesh_prim_names[MESH_PRIM_COUNT] = {
    "Cube", "Tetra", "Octa", "Icosa", "Sphere", "Cylinder", "Torus",
};

static V3 v3(double x, double y, double z)
{
    return (V3){x, y, z};
}

static V3 sub(V3 a, V3 b)
{
    return v3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static V3 cross(V3 a, V3 b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static double dot(V3 a, V3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static double length(V3 a)
{
    return sqrt(dot(a, a));
}

static Mesh *mesh_alloc(int nv, int nf)
{
    Mesh *m = calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->v = calloc((size_t)(nv > 0 ? nv : 1), sizeof *m->v);
    m->f = calloc((size_t)(nf > 0 ? nf : 1), sizeof *m->f);
    if (!m->v || !m->f) {
        mesh_free(m);
        return NULL;
    }
    m->nv = nv;
    m->nf = nf;
    return m;
}

void mesh_free(Mesh *m)
{
    if (m) {
        free(m->v);
        free(m->f);
        free(m);
    }
}

Mesh *mesh_clone(const Mesh *m)
{
    Mesh *c = mesh_alloc(m->nv, m->nf);
    if (c) {
        memcpy(c->v, m->v, (size_t)m->nv * sizeof *m->v);
        memcpy(c->f, m->f, (size_t)m->nf * sizeof *m->f);
    }
    return c;
}

bool mesh_valid(const Mesh *m)
{
    if (!m || !m->v || !m->f || m->nv < 1 || m->nf < 1)
        return false;
    for (int i = 0; i < m->nf; i++)
        for (int k = 0; k < 3; k++)
            if (m->f[i].v[k] < 0 || m->f[i].v[k] >= m->nv)
                return false;
    return true;
}

static void fix_convex(Mesh *m)
{
    for (int i = 0; i < m->nf; i++) {
        V3 a = m->v[m->f[i].v[0]], b = m->v[m->f[i].v[1]], c = m->v[m->f[i].v[2]];
        V3 normal = cross(sub(b, a), sub(c, a));
        V3 centre = v3((a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3);
        if (dot(normal, centre) < 0) {
            int t = m->f[i].v[1];
            m->f[i].v[1] = m->f[i].v[2];
            m->f[i].v[2] = t;
        }
    }
}

static void scale_to_unit(Mesh *m)
{
    double far = 0;
    for (int i = 0; i < m->nv; i++)
        far = fmax(far, length(m->v[i]));
    if (far > 0)
        for (int i = 0; i < m->nv; i++)
            m->v[i] = v3(m->v[i].x / far, m->v[i].y / far, m->v[i].z / far);
}

static Mesh *from_quads(const double (*verts)[3], int nv, const int (*quads)[4], int nq)
{
    Mesh *m = mesh_alloc(nv, nq * 2);
    if (!m)
        return NULL;
    for (int i = 0; i < nv; i++)
        m->v[i] = v3(verts[i][0], verts[i][1], verts[i][2]);
    for (int i = 0; i < nq; i++) {
        m->f[2 * i] = (Tri){{quads[i][0], quads[i][1], quads[i][2]}};
        m->f[2 * i + 1] = (Tri){{quads[i][0], quads[i][2], quads[i][3]}};
    }
    fix_convex(m);
    return m;
}

static Mesh *make_cube(void)
{
    static const double verts[8][3] = {{-1, -1, -1}, {1, -1, -1}, {-1, 1, -1}, {1, 1, -1},
                                       {-1, -1, 1},  {1, -1, 1},  {-1, 1, 1},  {1, 1, 1}};
    static const int quads[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4},
                                    {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    return from_quads(verts, 8, quads, 6);
}

static Mesh *from_tris(const double (*verts)[3], int nv, const int (*tris)[3], int nt)
{
    Mesh *m = mesh_alloc(nv, nt);
    if (!m)
        return NULL;
    for (int i = 0; i < nv; i++)
        m->v[i] = v3(verts[i][0], verts[i][1], verts[i][2]);
    for (int i = 0; i < nt; i++)
        m->f[i] = (Tri){{tris[i][0], tris[i][1], tris[i][2]}};
    scale_to_unit(m);
    fix_convex(m);
    return m;
}

static Mesh *make_tetra(void)
{
    static const double verts[4][3] = {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}};
    static const int tris[4][3] = {{0, 1, 2}, {0, 1, 3}, {0, 2, 3}, {1, 2, 3}};
    return from_tris(verts, 4, tris, 4);
}

static Mesh *make_octa(void)
{
    static const double verts[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                                       {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const int tris[8][3] = {{0, 2, 4}, {0, 2, 5}, {0, 3, 4}, {0, 3, 5},
                                   {1, 2, 4}, {1, 2, 5}, {1, 3, 4}, {1, 3, 5}};
    return from_tris(verts, 6, tris, 8);
}

static Mesh *make_icosa(void)
{
    const double t = (1 + sqrt(5.0)) / 2;
    const double verts[12][3] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0},
                                 {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t},
                                 {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    static const int tris[20][3] = {
        {0, 11, 5}, {0, 5, 1},  {0, 1, 7},  {0, 7, 10}, {0, 10, 11}, {1, 5, 9},  {5, 11, 4},
        {11, 10, 2}, {10, 7, 6}, {7, 1, 8},  {3, 9, 4},  {3, 4, 2},   {3, 2, 6},  {3, 6, 8},
        {3, 8, 9},  {4, 9, 5},  {2, 4, 11}, {6, 2, 10}, {8, 6, 7},   {9, 8, 1},
    };
    return from_tris(verts, 12, tris, 20);
}

static Mesh *make_sphere(void)
{
    const int seg = 16, rings = 10;
    int nv = 2 + (rings - 1) * seg, nf = 2 * seg + (rings - 2) * seg * 2;
    Mesh *m = mesh_alloc(nv, nf);
    if (!m)
        return NULL;
    m->v[0] = v3(0, 1, 0);
    m->v[nv - 1] = v3(0, -1, 0);
    for (int r = 1; r < rings; r++)
        for (int s = 0; s < seg; s++) {
            double phi = PI * r / rings, theta = 2 * PI * s / seg;
            m->v[1 + (r - 1) * seg + s] =
                v3(sin(phi) * cos(theta), cos(phi), sin(phi) * sin(theta));
        }
    int f = 0;
    for (int s = 0; s < seg; s++) {
        int a = 1 + s, b = 1 + (s + 1) % seg;
        m->f[f++] = (Tri){{0, a, b}};
        int la = 1 + (rings - 2) * seg + s, lb = 1 + (rings - 2) * seg + (s + 1) % seg;
        m->f[f++] = (Tri){{nv - 1, lb, la}};
    }
    for (int r = 0; r < rings - 2; r++)
        for (int s = 0; s < seg; s++) {
            int a = 1 + r * seg + s, b = 1 + r * seg + (s + 1) % seg;
            int c = 1 + (r + 1) * seg + s, d = 1 + (r + 1) * seg + (s + 1) % seg;
            m->f[f++] = (Tri){{a, c, d}};
            m->f[f++] = (Tri){{a, d, b}};
        }
    fix_convex(m);
    return m;
}

static Mesh *make_cylinder(void)
{
    const int seg = 16;
    Mesh *m = mesh_alloc(2 * seg + 2, seg * 4);
    if (!m)
        return NULL;
    for (int s = 0; s < seg; s++) {
        double a = 2 * PI * s / seg;
        m->v[s] = v3(cos(a), -1, sin(a));
        m->v[seg + s] = v3(cos(a), 1, sin(a));
    }
    m->v[2 * seg] = v3(0, -1, 0);
    m->v[2 * seg + 1] = v3(0, 1, 0);
    int f = 0;
    for (int s = 0; s < seg; s++) {
        int n = (s + 1) % seg;
        m->f[f++] = (Tri){{s, n, seg + n}};
        m->f[f++] = (Tri){{s, seg + n, seg + s}};
        m->f[f++] = (Tri){{2 * seg, n, s}};
        m->f[f++] = (Tri){{2 * seg + 1, seg + s, seg + n}};
    }
    fix_convex(m);
    return m;
}

static Mesh *make_torus(void)
{
    const int big = 16, small = 10;
    const double R = 1.0, r = 0.4;
    Mesh *m = mesh_alloc(big * small, big * small * 2);
    if (!m)
        return NULL;
    for (int i = 0; i < big; i++)
        for (int j = 0; j < small; j++) {
            double u = 2 * PI * i / big, v = 2 * PI * j / small;
            m->v[i * small + j] =
                v3((R + r * cos(v)) * cos(u), r * sin(v), (R + r * cos(v)) * sin(u));
        }
    int f = 0;
    for (int i = 0; i < big; i++)
        for (int j = 0; j < small; j++) {
            int i2 = (i + 1) % big, j2 = (j + 1) % small;
            int a = i * small + j, b = i2 * small + j, c = i2 * small + j2, d = i * small + j2;
            m->f[f++] = (Tri){{a, b, c}};
            m->f[f++] = (Tri){{a, c, d}};
        }
    double volume = 0;
    for (int i = 0; i < m->nf; i++)
        volume += dot(m->v[m->f[i].v[0]], cross(m->v[m->f[i].v[1]], m->v[m->f[i].v[2]]));
    if (volume < 0)
        mesh_flip(m);
    return m;
}

Mesh *mesh_primitive(MeshPrim prim)
{
    switch (prim) {
    case MESH_CUBE:
        return make_cube();
    case MESH_TETRA:
        return make_tetra();
    case MESH_OCTA:
        return make_octa();
    case MESH_ICOSA:
        return make_icosa();
    case MESH_SPHERE:
        return make_sphere();
    case MESH_CYLINDER:
        return make_cylinder();
    case MESH_TORUS:
        return make_torus();
    default:
        return NULL;
    }
}

void mesh_flip(Mesh *m)
{
    for (int i = 0; i < m->nf; i++) {
        int t = m->f[i].v[1];
        m->f[i].v[1] = m->f[i].v[2];
        m->f[i].v[2] = t;
    }
}

void mesh_scale(Mesh *m, double factor)
{
    for (int i = 0; i < m->nv; i++)
        m->v[i] = v3(m->v[i].x * factor, m->v[i].y * factor, m->v[i].z * factor);
}

void mesh_translate(Mesh *m, V3 d)
{
    for (int i = 0; i < m->nv; i++)
        m->v[i] = v3(m->v[i].x + d.x, m->v[i].y + d.y, m->v[i].z + d.z);
}

void mesh_rotate(Mesh *m, V3 axis, double degrees)
{
    double len = length(axis);
    if (!(len > 0))
        return;
    V3 k = v3(axis.x / len, axis.y / len, axis.z / len);
    double a = degrees * PI / 180, c = cos(a), s = sin(a);
    for (int i = 0; i < m->nv; i++) {
        V3 p = m->v[i], kp = cross(k, p);
        double kd = dot(k, p) * (1 - c);
        m->v[i] = v3(p.x * c + kp.x * s + k.x * kd, p.y * c + kp.y * s + k.y * kd,
                     p.z * c + kp.z * s + k.z * kd);
    }
}

void mesh_normalize(Mesh *m)
{
    V3 lo = m->v[0], hi = m->v[0];
    for (int i = 1; i < m->nv; i++) {
        lo = v3(fmin(lo.x, m->v[i].x), fmin(lo.y, m->v[i].y), fmin(lo.z, m->v[i].z));
        hi = v3(fmax(hi.x, m->v[i].x), fmax(hi.y, m->v[i].y), fmax(hi.z, m->v[i].z));
    }
    mesh_translate(m, v3(-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -(lo.z + hi.z) / 2));
    scale_to_unit(m);
}

typedef struct {
    int64_t k[3];
    int idx;
} Quant;

static int cmp_quant(const void *a, const void *b)
{
    const Quant *x = a, *y = b;
    for (int i = 0; i < 3; i++)
        if (x->k[i] != y->k[i])
            return x->k[i] < y->k[i] ? -1 : 1;
    return x->idx - y->idx;
}

static void compact(Mesh *m)
{
    int *remap = malloc((size_t)m->nv * sizeof *remap);
    if (!remap)
        return;
    for (int i = 0; i < m->nv; i++)
        remap[i] = -1;
    int used = 0;
    for (int i = 0; i < m->nf; i++)
        for (int k = 0; k < 3; k++)
            if (remap[m->f[i].v[k]] < 0)
                remap[m->f[i].v[k]] = used++;
    V3 *nv = malloc((size_t)(used ? used : 1) * sizeof *nv);
    if (nv) {
        for (int i = 0; i < m->nv; i++)
            if (remap[i] >= 0)
                nv[remap[i]] = m->v[i];
        for (int i = 0; i < m->nf; i++)
            for (int k = 0; k < 3; k++)
                m->f[i].v[k] = remap[m->f[i].v[k]];
        free(m->v);
        m->v = nv;
        m->nv = used;
    }
    free(remap);
}

void mesh_weld(Mesh *m, double eps)
{
    if (!(eps > 0))
        eps = 1e-12;
    Quant *q = malloc((size_t)m->nv * sizeof *q);
    int *map = malloc((size_t)m->nv * sizeof *map);
    if (!q || !map) {
        free(q);
        free(map);
        return;
    }
    for (int i = 0; i < m->nv; i++) {
        q[i].idx = i;
        q[i].k[0] = (int64_t)floor(m->v[i].x / eps);
        q[i].k[1] = (int64_t)floor(m->v[i].y / eps);
        q[i].k[2] = (int64_t)floor(m->v[i].z / eps);
    }
    qsort(q, (size_t)m->nv, sizeof *q, cmp_quant);
    for (int i = 0; i < m->nv;) {
        int j = i;
        while (j < m->nv && !cmp_quant(&q[i], &(Quant){{q[j].k[0], q[j].k[1], q[j].k[2]}, q[i].idx}))
            j++;
        for (int k = i; k < j; k++)
            map[q[k].idx] = q[i].idx;
        i = j;
    }
    int kept = 0;
    for (int i = 0; i < m->nf; i++) {
        Tri t = {{map[m->f[i].v[0]], map[m->f[i].v[1]], map[m->f[i].v[2]]}};
        if (t.v[0] != t.v[1] && t.v[1] != t.v[2] && t.v[0] != t.v[2])
            m->f[kept++] = t;
    }
    m->nf = kept;
    free(q);
    free(map);
    compact(m);
}

typedef struct {
    uint64_t key;
    int face;
    int dir;
} EdgeRec;

static int cmp_edge(const void *a, const void *b)
{
    const EdgeRec *x = a, *y = b;
    if (x->key != y->key)
        return x->key < y->key ? -1 : 1;
    return x->face - y->face;
}

static EdgeRec *edge_records(const Mesh *m, int *count)
{
    EdgeRec *rec = malloc(((size_t)m->nf * 3 + 1) * sizeof *rec);
    if (!rec)
        return NULL;
    int n = 0;
    for (int i = 0; i < m->nf; i++)
        for (int k = 0; k < 3; k++) {
            int a = m->f[i].v[k], b = m->f[i].v[(k + 1) % 3];
            if (a == b)
                continue;
            int lo = a < b ? a : b, hi = a < b ? b : a;
            rec[n++] = (EdgeRec){(uint64_t)lo << 32 | (uint64_t)hi, i, a < b ? 1 : -1};
        }
    qsort(rec, (size_t)n, sizeof *rec, cmp_edge);
    *count = n;
    return rec;
}

Mesh *mesh_subdivide(const Mesh *m)
{
    if (!mesh_valid(m))
        return NULL;
    int n;
    EdgeRec *rec = edge_records(m, &n);
    if (!rec)
        return NULL;
    int unique = 0;
    for (int i = 0; i < n; i++)
        unique += i == 0 || rec[i].key != rec[i - 1].key;
    if ((long long)m->nv + unique > MAX_ELEMS || (long long)m->nf * 4 > MAX_ELEMS) {
        free(rec);
        return NULL;
    }
    Mesh *out = mesh_alloc(m->nv + unique, m->nf * 4);
    int *mid = malloc(((size_t)m->nf * 3 + 1) * sizeof *mid);
    if (!out || !mid) {
        free(rec);
        free(mid);
        mesh_free(out);
        return NULL;
    }
    memcpy(out->v, m->v, (size_t)m->nv * sizeof *m->v);
    int next = m->nv - 1;
    for (int i = 0; i < n; i++) {
        if (i == 0 || rec[i].key != rec[i - 1].key) {
            int a = (int)(rec[i].key >> 32), b = (int)(rec[i].key & 0xffffffffu);
            next++;
            out->v[next] = v3((m->v[a].x + m->v[b].x) / 2, (m->v[a].y + m->v[b].y) / 2,
                              (m->v[a].z + m->v[b].z) / 2);
        }
        const Tri *t = &m->f[rec[i].face];
        for (int k = 0; k < 3; k++) {
            int a = t->v[k], b = t->v[(k + 1) % 3];
            uint64_t key = (uint64_t)(a < b ? a : b) << 32 | (uint64_t)(a < b ? b : a);
            if (key == rec[i].key)
                mid[rec[i].face * 3 + k] = next;
        }
    }
    for (int i = 0; i < m->nf; i++) {
        int a = m->f[i].v[0], b = m->f[i].v[1], c = m->f[i].v[2];
        int ab = mid[i * 3], bc = mid[i * 3 + 1], ca = mid[i * 3 + 2];
        out->f[i * 4] = (Tri){{a, ab, ca}};
        out->f[i * 4 + 1] = (Tri){{ab, b, bc}};
        out->f[i * 4 + 2] = (Tri){{ca, bc, c}};
        out->f[i * 4 + 3] = (Tri){{ab, bc, ca}};
    }
    free(rec);
    free(mid);
    return out;
}

static bool analyze_orientation(const Mesh *m, const EdgeRec *rec, int n, int *flip)
{
    int pairs = 0;
    int *pf = malloc(((size_t)n + 1) * sizeof *pf), *pg = malloc(((size_t)n + 1) * sizeof *pg);
    int *pd = malloc(((size_t)n + 1) * sizeof *pd);
    int *off = calloc((size_t)m->nf + 2, sizeof *off), *adj = NULL, *queue = NULL;
    bool ok = pf && pg && pd && off;
    for (int i = 0; ok && i < n;) {
        int j = i;
        while (j < n && rec[j].key == rec[i].key)
            j++;
        if (j - i == 2 && rec[i].face != rec[i + 1].face) {
            pf[pairs] = rec[i].face;
            pg[pairs] = rec[i + 1].face;
            pd[pairs] = rec[i].dir * rec[i + 1].dir;
            pairs++;
        }
        i = j;
    }
    bool orientable = true;
    if (ok) {
        adj = malloc(((size_t)pairs * 2 + 1) * sizeof *adj);
        queue = malloc(((size_t)m->nf + 1) * sizeof *queue);
        ok = adj && queue;
    }
    if (ok) {
        for (int p = 0; p < pairs; p++) {
            off[pf[p] + 1]++;
            off[pg[p] + 1]++;
        }
        for (int f = 0; f < m->nf; f++)
            off[f + 1] += off[f];
        int *fill = malloc(((size_t)m->nf + 1) * sizeof *fill);
        ok = fill != NULL;
        if (ok) {
            memcpy(fill, off, ((size_t)m->nf + 1) * sizeof *fill);
            for (int p = 0; p < pairs; p++) {
                adj[fill[pf[p]]++] = p * 2;
                adj[fill[pg[p]]++] = p * 2 + 1;
            }
            free(fill);
        }
    }
    for (int f = 0; ok && f < m->nf; f++)
        flip[f] = -1;
    for (int s = 0; ok && s < m->nf && orientable; s++) {
        if (flip[s] >= 0)
            continue;
        int head = 0, tail = 0;
        flip[s] = 0;
        queue[tail++] = s;
        while (head < tail && orientable) {
            int f = queue[head++];
            for (int e = off[f]; e < off[f + 1] && orientable; e++) {
                int p = adj[e] / 2, other = adj[e] % 2 ? pf[p] : pg[p];
                int need = pd[p] > 0 ? 1 - flip[f] : flip[f];
                if (flip[other] < 0) {
                    flip[other] = need;
                    queue[tail++] = other;
                } else if (flip[other] != need) {
                    orientable = false;
                }
            }
        }
    }
    free(pf);
    free(pg);
    free(pd);
    free(off);
    free(adj);
    free(queue);
    return ok && orientable;
}

bool mesh_analyze(const Mesh *m, MeshInfo *info)
{
    memset(info, 0, sizeof *info);
    info->genus = -1;
    if (!mesh_valid(m))
        return false;
    int n;
    EdgeRec *rec = edge_records(m, &n);
    bool *used = calloc((size_t)m->nv, sizeof *used);
    int *deg = calloc((size_t)m->nv, sizeof *deg);
    int *flip = malloc(((size_t)m->nf + 1) * sizeof *flip);
    UnionFind uf;
    bool have_uf = uf_init(&uf, m->nv);
    if (!rec || !used || !deg || !flip || !have_uf) {
        free(rec);
        free(used);
        free(deg);
        free(flip);
        if (have_uf)
            uf_free(&uf);
        return false;
    }
    for (int i = 0; i < m->nf; i++)
        for (int k = 0; k < 3; k++) {
            used[m->f[i].v[k]] = true;
            uf_union(&uf, m->f[i].v[k], m->f[i].v[(k + 1) % 3]);
        }
    for (int i = 0; i < n;) {
        int j = i;
        while (j < n && rec[j].key == rec[i].key)
            j++;
        info->e++;
        if (j - i == 1)
            info->boundary_edges++;
        else if (j - i > 2)
            info->nonmanifold_edges++;
        deg[rec[i].key >> 32]++;
        deg[rec[i].key & 0xffffffffu]++;
        i = j;
    }
    int *seen_root = calloc((size_t)m->nv, sizeof *seen_root);
    for (int v = 0; v < m->nv; v++) {
        if (!used[v])
            continue;
        info->v++;
        if (deg[v] > info->max_degree)
            info->max_degree = deg[v];
        int r = uf_find(&uf, v);
        if (seen_root && !seen_root[r]) {
            seen_root[r] = 1;
            info->components++;
        }
    }
    info->f = m->nf;
    info->euler = info->v - info->e + info->f;
    info->closed = info->boundary_edges == 0 && info->nonmanifold_edges == 0;
    info->orientable = analyze_orientation(m, rec, n, flip);
    double volume = 0;
    for (int i = 0; i < m->nf; i++) {
        V3 a = m->v[m->f[i].v[0]], b = m->v[m->f[i].v[1]], c = m->v[m->f[i].v[2]];
        V3 normal = cross(sub(b, a), sub(c, a));
        info->area += length(normal) / 2;
        volume += (info->orientable && flip[i] == 1 ? -1 : 1) * dot(a, cross(b, c)) / 6;
    }
    if (info->closed && info->orientable) {
        info->volume = fabs(volume);
        info->genus = (2 * info->components - info->euler) / 2;
    }
    free(seen_root);
    free(rec);
    free(used);
    free(deg);
    free(flip);
    uf_free(&uf);
    return true;
}

bool mesh_edge_graph(const Mesh *m, Graph *g)
{
    if (!mesh_valid(m))
        return false;
    int n;
    EdgeRec *rec = edge_records(m, &n);
    if (!rec)
        return false;
    bool ok = true;
    for (int v = 0; ok && v < m->nv; v++)
        ok = graph_add_vertex(g, 0, 0) >= 0;
    for (int i = 0; ok && i < n; i++) {
        if (i > 0 && rec[i].key == rec[i - 1].key)
            continue;
        int a = (int)(rec[i].key >> 32), b = (int)(rec[i].key & 0xffffffffu);
        ok = graph_add_edge_raw(g, a, b, length(sub(m->v[a], m->v[b]))) >= 0;
    }
    free(rec);
    return ok;
}

bool mesh_dual_graph(const Mesh *m, Graph *g)
{
    if (!mesh_valid(m))
        return false;
    int n;
    EdgeRec *rec = edge_records(m, &n);
    if (!rec)
        return false;
    bool ok = true;
    for (int f = 0; ok && f < m->nf; f++)
        ok = graph_add_vertex(g, 0, 0) >= 0;
    for (int i = 0; ok && i < n;) {
        int j = i;
        while (j < n && rec[j].key == rec[i].key)
            j++;
        for (int k = i; ok && k + 1 < j; k++)
            if (rec[k].face != rec[k + 1].face)
                ok = graph_add_edge_raw(g, rec[k].face, rec[k + 1].face, 1) >= 0;
        i = j;
    }
    free(rec);
    return ok;
}

int mesh_color_faces(const Mesh *m, int *color)
{
    Graph g;
    graph_init(&g, false);
    int used = 0;
    if (mesh_dual_graph(m, &g))
        used = graph_color(&g, color);
    graph_free(&g);
    return used;
}

typedef struct {
    double lo[3], hi[3];
    int left, right, start, count;
} BNode;

struct Bvh {
    BNode *nodes;
    int n, cap, leaves, depth;
    int *order;
    int ntri;
};

static const double *sort_key;
static int sort_axis;

static int cmp_centroid(const void *a, const void *b)
{
    double x = sort_key[*(const int *)a * 3 + sort_axis], y = sort_key[*(const int *)b * 3 + sort_axis];
    return (x > y) - (x < y);
}

static int bvh_node(Bvh *b)
{
    if (b->n == b->cap) {
        int cap = b->cap ? b->cap * 2 : 64;
        BNode *grown = realloc(b->nodes, (size_t)cap * sizeof *grown);
        if (!grown)
            return -1;
        b->nodes = grown;
        b->cap = cap;
    }
    memset(&b->nodes[b->n], 0, sizeof(BNode));
    b->nodes[b->n].left = b->nodes[b->n].right = -1;
    return b->n++;
}

static void tri_bounds(const Mesh *m, int f, double lo[3], double hi[3])
{
    for (int a = 0; a < 3; a++) {
        lo[a] = INFINITY;
        hi[a] = -INFINITY;
    }
    for (int k = 0; k < 3; k++) {
        V3 p = m->v[m->f[f].v[k]];
        double c[3] = {p.x, p.y, p.z};
        for (int a = 0; a < 3; a++) {
            lo[a] = fmin(lo[a], c[a]);
            hi[a] = fmax(hi[a], c[a]);
        }
    }
}

typedef struct {
    int node, start, end, depth;
} Job;

Bvh *bvh_build(const Mesh *m)
{
    if (!mesh_valid(m))
        return NULL;
    Bvh *b = calloc(1, sizeof *b);
    double *cent = malloc((size_t)m->nf * 3 * sizeof *cent);
    int *order = malloc((size_t)m->nf * sizeof *order);
    Job *stack = malloc(((size_t)m->nf + 2) * 2 * sizeof *stack);
    if (!b || !cent || !order || !stack) {
        free(b);
        free(cent);
        free(order);
        free(stack);
        return NULL;
    }
    for (int f = 0; f < m->nf; f++) {
        double lo[3], hi[3];
        tri_bounds(m, f, lo, hi);
        for (int a = 0; a < 3; a++)
            cent[f * 3 + a] = (lo[a] + hi[a]) / 2;
        order[f] = f;
    }
    b->order = order;
    b->ntri = m->nf;
    int root = bvh_node(b), top = 0;
    bool ok = root == 0;
    if (ok)
        stack[top++] = (Job){0, 0, m->nf, 1};
    while (ok && top) {
        Job job = stack[--top];
        if (job.depth > b->depth)
            b->depth = job.depth;
        BNode *node = &b->nodes[job.node];
        double clo[3] = {INFINITY, INFINITY, INFINITY}, chi[3] = {-INFINITY, -INFINITY, -INFINITY};
        for (int a = 0; a < 3; a++) {
            node->lo[a] = INFINITY;
            node->hi[a] = -INFINITY;
        }
        for (int i = job.start; i < job.end; i++) {
            double lo[3], hi[3];
            tri_bounds(m, order[i], lo, hi);
            for (int a = 0; a < 3; a++) {
                node->lo[a] = fmin(node->lo[a], lo[a]);
                node->hi[a] = fmax(node->hi[a], hi[a]);
                clo[a] = fmin(clo[a], cent[order[i] * 3 + a]);
                chi[a] = fmax(chi[a], cent[order[i] * 3 + a]);
            }
        }
        int axis = 0;
        for (int a = 1; a < 3; a++)
            if (chi[a] - clo[a] > chi[axis] - clo[axis])
                axis = a;
        int count = job.end - job.start;
        if (count <= 4 || !(chi[axis] - clo[axis] > 0)) {
            node->start = job.start;
            node->count = count;
            b->leaves++;
            continue;
        }
        sort_key = cent;
        sort_axis = axis;
        qsort(order + job.start, (size_t)count, sizeof *order, cmp_centroid);
        int mid = job.start + count / 2;
        int l = bvh_node(b), r = bvh_node(b);
        if (l < 0 || r < 0) {
            ok = false;
            break;
        }
        b->nodes[job.node].left = l;
        b->nodes[job.node].right = r;
        stack[top++] = (Job){l, job.start, mid, job.depth + 1};
        stack[top++] = (Job){r, mid, job.end, job.depth + 1};
    }
    free(cent);
    free(stack);
    if (!ok) {
        bvh_free(b);
        return NULL;
    }
    return b;
}

void bvh_free(Bvh *b)
{
    if (b) {
        free(b->nodes);
        free(b->order);
        free(b);
    }
}

void bvh_stats(const Bvh *b, int *nodes, int *leaves, int *depth)
{
    *nodes = b->n;
    *leaves = b->leaves;
    *depth = b->depth;
}

static bool hit_box(const BNode *n, V3 o, V3 d, double tmax)
{
    double t0 = 0, t1 = tmax;
    const double oc[3] = {o.x, o.y, o.z}, dc[3] = {d.x, d.y, d.z};
    for (int a = 0; a < 3; a++) {
        if (fabs(dc[a]) < 1e-15) {
            if (oc[a] < n->lo[a] || oc[a] > n->hi[a])
                return false;
            continue;
        }
        double inv = 1 / dc[a], ta = (n->lo[a] - oc[a]) * inv, tb = (n->hi[a] - oc[a]) * inv;
        if (ta > tb) {
            double s = ta;
            ta = tb;
            tb = s;
        }
        t0 = fmax(t0, ta);
        t1 = fmin(t1, tb);
        if (t0 > t1)
            return false;
    }
    return true;
}

static bool hit_tri(const Mesh *m, int f, V3 o, V3 d, double *t)
{
    V3 a = m->v[m->f[f].v[0]], b = m->v[m->f[f].v[1]], c = m->v[m->f[f].v[2]];
    V3 e1 = sub(b, a), e2 = sub(c, a), p = cross(d, e2);
    double det = dot(e1, p);
    if (fabs(det) < 1e-14)
        return false;
    double inv = 1 / det;
    V3 s = sub(o, a);
    double u = dot(s, p) * inv;
    if (u < 0 || u > 1)
        return false;
    V3 q = cross(s, e1);
    double v = dot(d, q) * inv;
    if (v < 0 || u + v > 1)
        return false;
    double hit = dot(e2, q) * inv;
    if (hit < 0)
        return false;
    *t = hit;
    return true;
}

bool bvh_ray(const Bvh *b, const Mesh *m, V3 origin, V3 dir, double *t, int *face)
{
    if (!b || !mesh_valid(m) || b->ntri != m->nf)
        return false;
    int stack[128], top = 0;
    double best = INFINITY;
    int best_face = -1;
    stack[top++] = 0;
    while (top) {
        const BNode *n = &b->nodes[stack[--top]];
        if (!hit_box(n, origin, dir, best))
            continue;
        if (n->left < 0) {
            for (int i = n->start; i < n->start + n->count; i++) {
                double hit;
                if (hit_tri(m, b->order[i], origin, dir, &hit) && hit < best) {
                    best = hit;
                    best_face = b->order[i];
                }
            }
        } else if (top + 2 <= 128) {
            stack[top++] = n->left;
            stack[top++] = n->right;
        }
    }
    if (best_face < 0)
        return false;
    *t = best;
    *face = best_face;
    return true;
}

static V3 rotate_view(const MeshCam *cam, V3 p)
{
    double yaw = cam->yaw * PI / 180, pitch = cam->pitch * PI / 180;
    double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    double x = p.x * cy + p.z * sy, z = -p.x * sy + p.z * cy;
    double y = p.y * cp - z * sp;
    z = p.y * sp + z * cp;
    return v3(x, y, z);
}

static V3 unrotate_view(const MeshCam *cam, V3 p)
{
    double yaw = cam->yaw * PI / 180, pitch = cam->pitch * PI / 180;
    double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    double y = p.y * cp + p.z * sp, z = -p.y * sp + p.z * cp;
    double x = p.x * cy - z * sy;
    z = p.x * sy + z * cy;
    return v3(x, y, z);
}

#define EYE 3.0

static bool project_view(const MeshCam *cam, int w, int h, V3 p, double *sx, double *sy,
                         double *depth)
{
    double scale = (w < h ? w : h) * 0.4 * cam->zoom;
    double f = 1;
    if (cam->persp) {
        if (EYE + p.z < 0.05)
            return false;
        f = EYE / (EYE + p.z);
    }
    *sx = w / 2.0 + p.x * f * scale;
    *sy = h / 2.0 + p.y * f * scale;
    *depth = p.z;
    return isfinite(*sx) && isfinite(*sy) && isfinite(*depth);
}

void mesh_project(const MeshCam *cam, int w, int h, V3 p, double *sx, double *sy, double *depth)
{
    if (!project_view(cam, w, h, rotate_view(cam, p), sx, sy, depth)) {
        *sx = *sy = 0;
        *depth = INFINITY;
    }
}

void mesh_pick_ray(const MeshCam *cam, int w, int h, double sx, double sy, V3 *origin, V3 *dir)
{
    double scale = (w < h ? w : h) * 0.4 * cam->zoom;
    if (!(scale > 0))
        scale = 1;
    double px = (sx - w / 2.0) / scale, py = (sy - h / 2.0) / scale;
    V3 o, d;
    if (cam->persp) {
        o = v3(0, 0, -EYE);
        d = v3(px, py, EYE);
        double len = length(d);
        d = v3(d.x / len, d.y / len, d.z / len);
    } else {
        o = v3(px, py, -10);
        d = v3(0, 0, 1);
    }
    *origin = unrotate_view(cam, o);
    *dir = unrotate_view(cam, d);
}

static uint32_t shade(uint32_t c, double k)
{
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    uint32_t out = 0xff000000u;
    for (int sh = 16; sh >= 0; sh -= 8)
        out |= (uint32_t)lround((double)(c >> sh & 255) * k) << sh;
    return out;
}

static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    uint32_t out = 0xff000000u;
    for (int sh = 16; sh >= 0; sh -= 8)
        out |= (uint32_t)lround((double)(a >> sh & 255) * (1 - t) + (double)(b >> sh & 255) * t)
               << sh;
    return out;
}

static void fill_triangle(Image *dst, float *zbuf, const double sx[3], const double sy[3],
                          const double sz[3], uint32_t color)
{
    double area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (fabs(area) < 1e-9)
        return;
    int x0 = (int)floor(fmin(sx[0], fmin(sx[1], sx[2]))), x1 = (int)ceil(fmax(sx[0], fmax(sx[1], sx[2])));
    int y0 = (int)floor(fmin(sy[0], fmin(sy[1], sy[2]))), y1 = (int)ceil(fmax(sy[0], fmax(sy[1], sy[2])));
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 >= dst->w)
        x1 = dst->w - 1;
    if (y1 >= dst->h)
        y1 = dst->h - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            double px = x + 0.5, py = y + 0.5;
            double w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) / area;
            double w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) / area;
            double w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            float z = (float)(w0 * sz[0] + w1 * sz[1] + w2 * sz[2]);
            size_t at = (size_t)y * (size_t)dst->w + (size_t)x;
            if (z < zbuf[at]) {
                zbuf[at] = z;
                dst->px[at] = color;
            }
        }
}

static Point clamp_point(double x, double y)
{
    x = x < -1e5 ? -1e5 : x > 1e5 ? 1e5 : x;
    y = y < -1e5 ? -1e5 : y > 1e5 ? 1e5 : y;
    return (Point){(int)lround(x), (int)lround(y)};
}

void mesh_render(const Mesh *m, const MeshCam *cam, MeshStyle style, const MeshPaint *paint,
                 Image *dst)
{
    img_clear(dst, 0);
    if (!mesh_valid(m) || dst->w < 1 || dst->h < 1)
        return;
    static const MeshPaint plain = {.base = 0xff8888ff, .hot_face = -1, .pick = {-1, -1}};
    const MeshPaint *p = paint ? paint : &plain;
    int w = dst->w, h = dst->h;
    double *sx = malloc((size_t)m->nv * sizeof *sx), *sy = malloc((size_t)m->nv * sizeof *sy);
    double *sz = malloc((size_t)m->nv * sizeof *sz);
    V3 *view = malloc((size_t)m->nv * sizeof *view);
    bool *good = malloc((size_t)m->nv * sizeof *good);
    float *zbuf = style != MSTYLE_WIRE ? malloc((size_t)w * (size_t)h * sizeof *zbuf) : NULL;
    if (!sx || !sy || !sz || !view || !good || (style != MSTYLE_WIRE && !zbuf))
        goto done;
    for (int i = 0; i < m->nv; i++) {
        view[i] = rotate_view(cam, m->v[i]);
        good[i] = project_view(cam, w, h, view[i], &sx[i], &sy[i], &sz[i]);
    }
    if (zbuf) {
        for (size_t i = 0; i < (size_t)w * (size_t)h; i++)
            zbuf[i] = INFINITY;
        V3 to_light = v3(-0.4, -0.5, -1.0);
        double ll = length(to_light);
        to_light = v3(to_light.x / ll, to_light.y / ll, to_light.z / ll);
        for (int f = 0; f < m->nf; f++) {
            const Tri *t = &m->f[f];
            if (!good[t->v[0]] || !good[t->v[1]] || !good[t->v[2]])
                continue;
            V3 n = cross(sub(view[t->v[1]], view[t->v[0]]), sub(view[t->v[2]], view[t->v[0]]));
            double nl = length(n);
            if (!(nl > 0))
                continue;
            n = v3(n.x / nl, n.y / nl, n.z / nl);
            if (n.z > 0)
                n = v3(-n.x, -n.y, -n.z);
            uint32_t base = p->base;
            if (p->face_color && p->palette && p->npalette > 0)
                base = p->palette[(unsigned)p->face_color[f] % (unsigned)p->npalette];
            uint32_t color = shade(base, 0.35 + 0.65 * fmax(0, dot(n, to_light)));
            if (f == p->hot_face)
                color = mix(color, 0xffffff55u, 0.6);
            double tx[3] = {sx[t->v[0]], sx[t->v[1]], sx[t->v[2]]};
            double ty[3] = {sy[t->v[0]], sy[t->v[1]], sy[t->v[2]]};
            double tz[3] = {sz[t->v[0]], sz[t->v[1]], sz[t->v[2]]};
            fill_triangle(dst, zbuf, tx, ty, tz, color);
        }
    }
    if (style != MSTYLE_FLAT) {
        int n;
        EdgeRec *rec = edge_records(m, &n);
        uint32_t wire = style == MSTYLE_BOTH ? 0xff202040u : (p->base | 0xff000000u);
        for (int i = 0; rec && i < n; i++) {
            if (i > 0 && rec[i].key == rec[i - 1].key)
                continue;
            int a = (int)(rec[i].key >> 32), b = (int)(rec[i].key & 0xffffffffu);
            if (good[a] && good[b])
                draw_line(dst, clamp_point(sx[a], sy[a]), clamp_point(sx[b], sy[b]), 1,
                          BRUSH_SQUARE, wire);
        }
        free(rec);
    }
    for (int i = 0; p->path && i + 1 < p->npath; i++) {
        int a = p->path[i], b = p->path[i + 1];
        if (a >= 0 && b >= 0 && a < m->nv && b < m->nv && good[a] && good[b])
            draw_line(dst, clamp_point(sx[a], sy[a]), clamp_point(sx[b], sy[b]), 3, BRUSH_ROUND,
                      0xffff5555u);
    }
    for (int k = 0; k < 2; k++) {
        int v = p->pick[k];
        if (v >= 0 && v < m->nv && good[v]) {
            Point c = clamp_point(sx[v], sy[v]);
            img_fill_rect(dst, (Rect){c.x - 2, c.y - 2, 5, 5}, 0xffaa0000u);
        }
    }
done:
    free(sx);
    free(sy);
    free(sz);
    free(view);
    free(good);
    free(zbuf);
}

static char *read_file(const char *path, size_t *size, char *err, size_t errn)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, errn, "cannot open file");
        return NULL;
    }
    char *data = NULL;
    size_t cap = 0, len = 0;
    for (;;) {
        if (len + 4096 + 1 > cap) {
            cap = cap ? cap * 2 : 65536;
            if (cap > MAX_FILE + 4096) {
                snprintf(err, errn, "file too large");
                free(data);
                fclose(f);
                return NULL;
            }
            char *grown = realloc(data, cap);
            if (!grown) {
                snprintf(err, errn, "out of memory");
                free(data);
                fclose(f);
                return NULL;
            }
            data = grown;
        }
        size_t got = fread(data + len, 1, cap - len - 1, f);
        len += got;
        if (len > MAX_FILE) {
            snprintf(err, errn, "file too large");
            free(data);
            fclose(f);
            return NULL;
        }
        if (got == 0)
            break;
    }
    fclose(f);
    data[len] = 0;
    *size = len;
    return data;
}

typedef struct {
    V3 *v;
    int nv, capv;
    Tri *f;
    int nf, capf;
} Builder;

static bool add_vertex(Builder *b, V3 p)
{
    if (b->nv >= MAX_ELEMS)
        return false;
    if (b->nv == b->capv) {
        int cap = b->capv ? b->capv * 2 : 1024;
        V3 *grown = realloc(b->v, (size_t)cap * sizeof *grown);
        if (!grown)
            return false;
        b->v = grown;
        b->capv = cap;
    }
    b->v[b->nv++] = p;
    return true;
}

static bool add_face(Builder *b, int x, int y, int z)
{
    if (b->nf >= MAX_ELEMS)
        return false;
    if (b->nf == b->capf) {
        int cap = b->capf ? b->capf * 2 : 1024;
        Tri *grown = realloc(b->f, (size_t)cap * sizeof *grown);
        if (!grown)
            return false;
        b->f = grown;
        b->capf = cap;
    }
    b->f[b->nf++] = (Tri){{x, y, z}};
    return true;
}

static bool has_ext(const char *path, const char *ext)
{
    size_t n = strlen(path), e = strlen(ext);
    return n >= e && strcasecmp(path + n - e, ext) == 0;
}

static bool parse_obj(char *text, Builder *b, char *err, size_t errn)
{
    for (char *line = text; line && *line;) {
        char *end = strchr(line, '\n');
        if (end)
            *end = 0;
        while (*line == ' ' || *line == '\t')
            line++;
        if (line[0] == 'v' && (line[1] == ' ' || line[1] == '\t')) {
            char *p = line + 1;
            double c[3];
            for (int i = 0; i < 3; i++) {
                char *q;
                c[i] = strtod(p, &q);
                if (q == p || !isfinite(c[i])) {
                    snprintf(err, errn, "bad vertex");
                    return false;
                }
                p = q;
            }
            if (!add_vertex(b, v3(c[0], c[1], c[2]))) {
                snprintf(err, errn, "too many vertices");
                return false;
            }
        } else if (line[0] == 'f' && (line[1] == ' ' || line[1] == '\t')) {
            int idx[64], n = 0;
            char *p = line + 1;
            while (*p) {
                while (*p == ' ' || *p == '\t' || *p == '\r')
                    p++;
                if (!*p)
                    break;
                char *q;
                long v = strtol(p, &q, 10);
                if (q == p || v == 0) {
                    snprintf(err, errn, "bad face");
                    return false;
                }
                long at = v < 0 ? b->nv + v : v - 1;
                if (at < 0 || at >= b->nv) {
                    snprintf(err, errn, "face index out of range");
                    return false;
                }
                if (n < 64)
                    idx[n++] = (int)at;
                while (*q && *q != ' ' && *q != '\t' && *q != '\r')
                    q++;
                p = q;
            }
            if (n < 3) {
                snprintf(err, errn, "face with fewer than 3 vertices");
                return false;
            }
            for (int i = 1; i + 1 < n; i++)
                if (!add_face(b, idx[0], idx[i], idx[i + 1])) {
                    snprintf(err, errn, "too many faces");
                    return false;
                }
        }
        line = end ? end + 1 : NULL;
    }
    return true;
}

static bool parse_stl(char *data, size_t size, Builder *b, char *err, size_t errn)
{
    if (size >= 84) {
        uint32_t count = (uint32_t)(unsigned char)data[80] | (uint32_t)(unsigned char)data[81] << 8 |
                         (uint32_t)(unsigned char)data[82] << 16 |
                         (uint32_t)(unsigned char)data[83] << 24;
        if (count <= MAX_ELEMS && size == 84 + (size_t)count * 50) {
            for (uint32_t i = 0; i < count; i++) {
                const unsigned char *rec = (const unsigned char *)data + 84 + (size_t)i * 50 + 12;
                int base = b->nv;
                for (int k = 0; k < 3; k++) {
                    float c[3];
                    memcpy(c, rec + k * 12, 12);
                    if (!isfinite(c[0]) || !isfinite(c[1]) || !isfinite(c[2]) ||
                        !add_vertex(b, v3(c[0], c[1], c[2]))) {
                        snprintf(err, errn, "bad binary STL");
                        return false;
                    }
                }
                if (!add_face(b, base, base + 1, base + 2)) {
                    snprintf(err, errn, "too many faces");
                    return false;
                }
            }
            return true;
        }
    }
    int corner = 0;
    for (char *p = data; (p = strstr(p, "vertex")) != NULL;) {
        p += 6;
        double c[3];
        for (int i = 0; i < 3; i++) {
            char *q;
            c[i] = strtod(p, &q);
            if (q == p || !isfinite(c[i])) {
                snprintf(err, errn, "bad STL vertex");
                return false;
            }
            p = q;
        }
        if (!add_vertex(b, v3(c[0], c[1], c[2]))) {
            snprintf(err, errn, "too many vertices");
            return false;
        }
        if (++corner == 3) {
            corner = 0;
            if (!add_face(b, b->nv - 3, b->nv - 2, b->nv - 1)) {
                snprintf(err, errn, "too many faces");
                return false;
            }
        }
    }
    if (corner != 0) {
        snprintf(err, errn, "truncated STL");
        return false;
    }
    return true;
}

Mesh *mesh_load(const char *path, char *err, size_t errn)
{
    char local[96];
    if (!err || !errn) {
        err = local;
        errn = sizeof local;
    }
    err[0] = 0;
    bool obj = has_ext(path, ".obj"), stl = has_ext(path, ".stl");
    if (!obj && !stl) {
        snprintf(err, errn, "unknown file type (use .obj or .stl)");
        return NULL;
    }
    size_t size;
    char *data = read_file(path, &size, err, errn);
    if (!data)
        return NULL;
    Builder b = {0};
    bool ok = obj ? parse_obj(data, &b, err, errn) : parse_stl(data, size, &b, err, errn);
    free(data);
    Mesh *m = NULL;
    if (ok) {
        int kept = 0;
        for (int i = 0; i < b.nf; i++)
            if (b.f[i].v[0] != b.f[i].v[1] && b.f[i].v[1] != b.f[i].v[2] &&
                b.f[i].v[0] != b.f[i].v[2])
                b.f[kept++] = b.f[i];
        b.nf = kept;
        m = b.nv > 0 && b.nf > 0 ? mesh_alloc(b.nv, b.nf) : NULL;
        if (!m)
            snprintf(err, errn, b.nv > 0 && b.nf > 0 ? "out of memory" : "no faces found");
    }
    if (m) {
        memcpy(m->v, b.v, (size_t)b.nv * sizeof *b.v);
        memcpy(m->f, b.f, (size_t)b.nf * sizeof *b.f);
        if (stl) {
            V3 lo = m->v[0], hi = m->v[0];
            for (int i = 1; i < m->nv; i++) {
                lo = v3(fmin(lo.x, m->v[i].x), fmin(lo.y, m->v[i].y), fmin(lo.z, m->v[i].z));
                hi = v3(fmax(hi.x, m->v[i].x), fmax(hi.y, m->v[i].y), fmax(hi.z, m->v[i].z));
            }
            mesh_weld(m, 1e-6 * length(sub(hi, lo)));
        }
        if (!mesh_valid(m)) {
            snprintf(err, errn, "no usable faces");
            mesh_free(m);
            m = NULL;
        }
    }
    free(b.v);
    free(b.f);
    return m;
}
