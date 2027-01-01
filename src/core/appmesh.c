/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app_internal.h"
#include "scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void clear_picks(MeshState *ms)
{
    free(ms->path);
    ms->path = NULL;
    ms->npath = 0;
    ms->pick[0] = ms->pick[1] = -1;
    ms->picks = 0;
    ms->hot_face = -1;
    ms->dirty = true;
}

static void clear_colors(MeshState *ms)
{
    free(ms->face_color);
    ms->face_color = NULL;
    ms->ncolors = 0;
}

static void release_mesh(MeshState *ms)
{
    clear_picks(ms);
    clear_colors(ms);
    bvh_free(ms->bvh);
    ms->bvh = NULL;
    mesh_free(ms->mesh);
    ms->mesh = NULL;
    graph_free(&ms->edges);
    memset(&ms->info, 0, sizeof ms->info);
    ms->info_text[0] = 0;
}

void ms_init(MeshState *ms)
{
    memset(ms, 0, sizeof *ms);
    ms->cam = (MeshCam){30, 20, 1.0, false};
    ms->style = MSTYLE_BOTH;
    ms->pick[0] = ms->pick[1] = ms->hot_face = -1;
    graph_init(&ms->edges, false);
    ms->scene = scene_new();
}

void ms_free(MeshState *ms)
{
    release_mesh(ms);
    img_free(ms->render);
    ms->render = NULL;
    scene_free(ms->scene);
    ms->scene = NULL;
}

static void analyze(MeshState *ms)
{
    clear_picks(ms);
    clear_colors(ms);
    bvh_free(ms->bvh);
    ms->bvh = bvh_build(ms->mesh);
    if (ms->bvh)
        bvh_stats(ms->bvh, &ms->bvh_nodes, &ms->bvh_leaves, &ms->bvh_depth);
    mesh_analyze(ms->mesh, &ms->info);
    graph_free(&ms->edges);
    graph_init(&ms->edges, false);
    if (!mesh_edge_graph(ms->mesh, &ms->edges))
        graph_free(&ms->edges);
    ms->dirty = true;
}

void mesh_install(App *app, Mesh *m, const char *name)
{
    MeshState *ms = &app->ms;
    bvh_free(ms->bvh);
    ms->bvh = NULL;
    mesh_free(ms->mesh);
    ms->mesh = m;
    snprintf(ms->name, sizeof ms->name, "%s", name);
    analyze(ms);
}

void mesh_prim(App *app, int prim)
{
    if (prim < 0 || prim >= MESH_PRIM_COUNT)
        return;
    Mesh *m = mesh_primitive((MeshPrim)prim);
    if (!m) {
        snprintf(app->message, sizeof app->message, "%s", _("Out of memory"));
        return;
    }
    mesh_install(app, m, mesh_prim_names[prim]);
}

bool mesh_import(App *app, const char *path)
{
    char err[96] = {0};
    Mesh *m = mesh_load(path, err, sizeof err);
    if (!m) {
        snprintf(app->message, sizeof app->message, _("Cannot import: %.80s"), err);
        return false;
    }
    mesh_normalize(m);
    const char *slash = strrchr(path, '/');
    mesh_install(app, m, slash ? slash + 1 : path);
    snprintf(app->message, sizeof app->message, _("Imported %.60s"), app->ms.name);
    return true;
}

static void stamp(App *app)
{
    MeshState *ms = &app->ms;
    if (!ms->mesh || !app_writable(app))
        return;
    app_finish_pending(app);
    app_mesh_refresh(app);
    if (!ms->render)
        return;
    app_checkpoint(app);
    app_set_label(app, "Mesh");
    blend_into(app->image, ms->render, 100, BLEND_NORMAL);
    app_touch(app);
}

void mesh_op(App *app, MeshOp op)
{
    MeshState *ms = &app->ms;
    if (!ms->mesh && op != MOP_CLEAR) {
        snprintf(app->message, sizeof app->message, "%s", _("No mesh loaded"));
        return;
    }
    switch (op) {
    case MOP_NORMALIZE:
        mesh_normalize(ms->mesh);
        analyze(ms);
        break;
    case MOP_FLIP:
        mesh_flip(ms->mesh);
        analyze(ms);
        break;
    case MOP_SUBDIVIDE: {
        Mesh *finer = mesh_subdivide(ms->mesh);
        if (!finer) {
            snprintf(app->message, sizeof app->message, "%s", _("Mesh too large"));
            break;
        }
        mesh_free(ms->mesh);
        ms->mesh = finer;
        analyze(ms);
        break;
    }
    case MOP_BIGGER:
    case MOP_SMALLER:
        ms->cam.zoom *= op == MOP_BIGGER ? 1.25 : 0.8;
        ms->cam.zoom = ms->cam.zoom < 0.2 ? 0.2 : ms->cam.zoom > 8 ? 8 : ms->cam.zoom;
        ms->dirty = true;
        break;
    case MOP_COLOR_FACES:
        if (ms->face_color) {
            clear_colors(ms);
        } else {
            ms->face_color = malloc(((size_t)ms->mesh->nf + 1) * sizeof *ms->face_color);
            if (ms->face_color)
                ms->ncolors = mesh_color_faces(ms->mesh, ms->face_color);
            if (!ms->face_color || ms->ncolors < 1)
                clear_colors(ms);
            else
                snprintf(app->message, sizeof app->message, _("Faces need %d colors"),
                         ms->ncolors);
        }
        ms->dirty = true;
        break;
    case MOP_STYLE:
        ms->style = (MeshStyle)((ms->style + 1) % MSTYLE_COUNT);
        ms->dirty = true;
        break;
    case MOP_PROJECTION:
        ms->cam.persp = !ms->cam.persp;
        ms->dirty = true;
        break;
    case MOP_CLEAR_PICKS:
        clear_picks(ms);
        break;
    case MOP_STAMP:
        stamp(app);
        break;
    case MOP_CLEAR:
        release_mesh(ms);
        ms->dirty = true;
        break;
    default:
        break;
    }
}

static void pick_at(App *app, Point p)
{
    MeshState *ms = &app->ms;
    int w = app->image->w, h = app->image->h;
    V3 origin, dir;
    double t;
    int face;
    mesh_pick_ray(&ms->cam, w, h, p.x, p.y, &origin, &dir);
    if (!ms->bvh || !bvh_ray(ms->bvh, ms->mesh, origin, dir, &t, &face)) {
        ms->hot_face = -1;
        ms->dirty = true;
        return;
    }
    ms->hot_face = face;
    int best = ms->mesh->f[face].v[0];
    double best_d = INFINITY;
    for (int k = 0; k < 3; k++) {
        int v = ms->mesh->f[face].v[k];
        double sx, sy, depth;
        mesh_project(&ms->cam, w, h, ms->mesh->v[v], &sx, &sy, &depth);
        double d = hypot(sx - p.x, sy - p.y);
        if (d < best_d) {
            best_d = d;
            best = v;
        }
    }
    if (ms->picks >= 2) {
        clear_picks(ms);
        ms->hot_face = face;
    }
    ms->pick[ms->picks++] = best;
    free(ms->path);
    ms->path = NULL;
    ms->npath = 0;
    if (ms->picks == 2 && ms->edges.n == ms->mesh->nv) {
        size_t n = (size_t)ms->edges.n + 1;
        double *dist = malloc(n * sizeof *dist);
        int *parent = malloc(n * sizeof *parent);
        int *path = malloc(n * sizeof *path);
        if (dist && parent && path) {
            graph_dijkstra(&ms->edges, ms->pick[0], dist, parent);
            int len = graph_path(parent, ms->pick[0], ms->pick[1], path);
            if (len > 0) {
                ms->path = path;
                ms->npath = len;
                path = NULL;
                snprintf(app->message, sizeof app->message, _("Edge path: %d edges, length %.3f"),
                         len - 1, dist[ms->pick[1]]);
            } else {
                snprintf(app->message, sizeof app->message, "%s", _("Vertices are not connected"));
            }
        }
        free(dist);
        free(parent);
        free(path);
    }
    ms->dirty = true;
}

void mesh_pointer(App *app, PointerPhase phase, Point p, int button, unsigned mods)
{
    (void)button;
    (void)mods;
    MeshState *ms = &app->ms;
    if (!ms->mesh) {
        if (ms->scene)
            scene_pointer_app(app, phase, p, button, mods);
        return;
    }
    if (phase == PTR_DOWN) {
        ms->moved = false;
        return;
    }
    int dx = p.x - app->last.x, dy = p.y - app->last.y;
    if (phase == PTR_DRAG && (dx || dy)) {
        if (abs(p.x - app->start.x) > 3 || abs(p.y - app->start.y) > 3)
            ms->moved = true;
        if (ms->moved) {
            ms->cam.yaw += dx * 0.5;
            ms->cam.pitch += dy * 0.5;
            ms->cam.pitch = ms->cam.pitch > 89 ? 89 : ms->cam.pitch < -89 ? -89 : ms->cam.pitch;
            ms->dirty = true;
        }
    }
    app->last = p;
    if (phase == PTR_UP && !ms->moved)
        pick_at(app, p);
}

void app_mesh_refresh(App *app)
{
    MeshState *ms = &app->ms;
    if ((!ms->mesh && !ms->scene) || !ms->dirty)
        return;
    if (!ms->render || ms->render->w != app->doc.w || ms->render->h != app->doc.h) {
        img_free(ms->render);
        ms->render = img_new(app->doc.w, app->doc.h, 0);
    }
    if (!ms->render)
        return;
    if (!ms->mesh) {
        scene_render(ms->scene, ms->render);
        ms->dirty = false;
        return;
    }
    uint32_t base = 0xff000000u | (app->fg & 0xffffffu);
    unsigned luma = (base >> 16 & 255) + (base >> 8 & 255) * 2 + (base & 255);
    if (luma < 200)
        base = 0xff5555ffu;
    MeshPaint paint = {
        .base = base,
        .face_color = ms->face_color,
        .palette = ath_palette8,
        .npalette = 8,
        .hot_face = ms->hot_face,
        .pick = {ms->pick[0], ms->pick[1]},
        .path = ms->path,
        .npath = ms->npath,
    };
    mesh_render(ms->mesh, &ms->cam, ms->style, &paint, ms->render);
    ms->dirty = false;
}
