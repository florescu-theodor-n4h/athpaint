/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app_internal.h"
#include "doldoc.h"
#include "doldoc_sprite.h"
#include "scene.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

bool app_scene_active(const App *app)
{
    return app->tool == TOOL_MESH && !app->ms.mesh && app->ms.scene;
}

static void touched(App *app)
{
    Scene *s = app->ms.scene;
    app->ms.dirty = true;
    if (s->status) {
        snprintf(app->message, sizeof app->message, "%s", _(s->status));
        s->status = NULL;
    }
}

void app_scene_open(App *app)
{
    if (app->ms.mesh)
        mesh_op(app, MOP_CLEAR);
    if (app->tool != TOOL_MESH)
        app_command(app, CMD_TOOL, TOOL_MESH);
    app->ms.dirty = true;
}

void scene_add(App *app, int prim)
{
    if (prim < 0 || prim >= MESH_PRIM_COUNT)
        return;
    app_scene_open(app);
    Scene *s = app->ms.scene;
    if (!s)
        return;
    int n = s->nobjects;
    int at = scene_add_primitive(s, (MeshPrim)prim,
                                 (V3){(n % 4) * 2.5 - (n ? 2.5 : 0), 1, (n / 4) * 2.5});
    if (at >= 0)
        scene_select(s, SEL_OBJECT, at);
    touched(app);
}

void scene_pointer_app(App *app, PointerPhase phase, Point p, int button, unsigned mods)
{
    if (scene_pointer(app->ms.scene, (ScenePhase)phase, p.x, p.y, button, mods, app->doc.w,
                      app->doc.h))
        touched(app);
}

bool scene_tick(App *app, double seconds)
{
    if (!app_scene_active(app) || !scene_step(app->ms.scene, seconds))
        return false;
    touched(app);
    return true;
}

static void stamp(App *app)
{
    Scene *s = app->ms.scene;
    if (!app_writable(app))
        return;
    app_finish_pending(app);
    bool grid = s->grid;
    SceneSelKind kind = s->sel;
    int index = s->sel_index;
    s->grid = false;
    scene_select(s, SEL_NONE, -1);
    app->ms.dirty = true;
    app_mesh_refresh(app);
    if (app->ms.render) {
        app_checkpoint(app);
        app_set_label(app, "Mesh");
        blend_into(app->image, app->ms.render, 100, BLEND_NORMAL);
        app_touch(app);
    }
    s->grid = grid;
    scene_select(s, kind, index);
    app->ms.dirty = true;
}

static void inspect(App *app)
{
    Scene *s = app->ms.scene;
    if (s->sel != SEL_OBJECT) {
        snprintf(app->message, sizeof app->message, "%s", _("Select an object first"));
        return;
    }
    const SceneObject *o = &s->object[s->sel_index];
    Mesh *copy = mesh_clone(o->mesh);
    if (copy) {
        mesh_rotate(copy, (V3){1, 0, 0}, 180);
        mesh_install(app, copy, o->name);
    }
}

void scene_op(App *app, SceneOp op)
{
    Scene *s = app->ms.scene;
    if (!s)
        return;
    if (op != SOP_INSPECT)
        app_scene_open(app);
    switch (op) {
    case SOP_RUN:
        s->running ? scene_stop(s) : scene_start(s);
        break;
    case SOP_STEP:
        scene_single_step(s);
        break;
    case SOP_RESET:
        scene_reset(s);
        break;
    case SOP_AXIS:
        s->axis = (SceneAxis)((s->axis + 1) % SAXIS_COUNT);
        break;
    case SOP_SNAP:
        s->snap = !s->snap;
        break;
    case SOP_GRAVITY:
        s->gravity = !s->gravity;
        break;
    case SOP_GROUND:
        s->ground = !s->ground;
        break;
    case SOP_GRID:
        s->grid = !s->grid;
        break;
    case SOP_PERSP:
        s->cam.persp = !s->cam.persp;
        break;
    case SOP_PIN:
        scene_toggle_fixed(s);
        break;
    case SOP_GUIDE:
        scene_toggle_guided(s);
        break;
    case SOP_CENTER:
        scene_center(s);
        break;
    case SOP_DUPLICATE:
        scene_duplicate(s);
        break;
    case SOP_DELETE:
        scene_delete(s);
        break;
    case SOP_CLEAR:
        scene_clear(s);
        break;
    case SOP_INSPECT:
        inspect(app);
        break;
    case SOP_STAMP:
        stamp(app);
        break;
    default:
        break;
    }
    if (app_scene_active(app))
        touched(app);
}

void scene_select_tool(App *app, int tool)
{
    if (tool < 0 || tool >= STOOL_COUNT)
        return;
    app_scene_open(app);
    if (app->ms.scene)
        app->ms.scene->tool = (SceneTool)tool;
}

static bool rocket_on(const Scene *s, unsigned bit)
{
    for (int i = 0; i < s->rig.nrockets; i++)
        if ((s->sel != SEL_ROCKET || s->sel_index == i) && s->rig.rocket[i].control & bit)
            return true;
    return false;
}

bool scene_key(App *app, int key)
{
    Scene *s = app->ms.scene;
    if (!app_scene_active(app))
        return false;
    static const char tools[] = "vmsnt";
    static const SceneTool mapped[] = {STOOL_MOVE, STOOL_NODE, STOOL_STRUT, STOOL_CONNECTOR,
                                       STOOL_THRUSTER};
    int lower = key < 0x100 ? tolower(key) : key;
    const char *tool = lower > 0 && lower < 0x100 ? strchr(tools, lower) : NULL;
    if (tool) {
        s->tool = mapped[tool - tools];
    } else if (lower >= '0' && lower <= '9') {
        int digit = lower - '0';
        scene_action(s, digit, !(s->held >> digit & 1));
        if (!s->running)
            scene_action(s, digit, false);
    } else if (lower == 'd') {
        scene_damp(s, !s->damping);
    } else if (lower == 'c') {
        scene_center(s);
    } else if (lower == ' ') {
        scene_op(app, SOP_RUN);
    } else if (lower == 'x' || lower == 'y' || lower == 'z') {
        SceneAxis axis = lower == 'x' ? SAXIS_X : lower == 'y' ? SAXIS_Y : SAXIS_Z;
        s->axis = s->axis == axis ? SAXIS_FREE : axis;
    } else if (key == KEY_DELETE) {
        scene_delete(s);
    } else if (key == KEY_ESCAPE) {
        if (!scene_cancel(s))
            return false;
    } else if (key == KEY_UP || key == KEY_LEFT || key == KEY_RIGHT) {
        unsigned bit = key == KEY_UP     ? SCENE_ROCKET_UP
                       : key == KEY_LEFT ? SCENE_ROCKET_LEFT
                                         : SCENE_ROCKET_RIGHT;
        scene_rocket_control(s, bit, !rocket_on(s, bit));
    } else {
        return false;
    }
    touched(app);
    return true;
}

static bool import_sprite_mesh(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    unsigned char *data = malloc(1u << 23);
    size_t len = data ? fread(data, 1, 1u << 23, f) : 0;
    fclose(f);
    DolDoc *doc = data ? doldoc_parse(data, len) : NULL;
    free(data);
    int added = 0;
    for (int i = 0; doc && i < doldoc_bin_count(doc); i++) {
        DolDocBin bin;
        doldoc_bin_at(doc, i, &bin);
        size_t at = 0;
        DolDocElem e;
        while (doldoc_sprite_next(bin.data, bin.size, &at, &e) == 1) {
            DolDocMesh found;
            if (!doldoc_elem_mesh(&e, &found))
                continue;
            Mesh m = {found.vertex_count, found.tri_count,
                      malloc(((size_t)found.vertex_count + 1) * sizeof *m.v),
                      malloc(((size_t)found.tri_count + 1) * sizeof *m.f)};
            if (m.v && m.f) {
                for (int v = 0; v < m.nv; v++)
                    m.v[v] = (V3){found.vertices[v].x, -found.vertices[v].y,
                                  found.vertices[v].z};
                for (int t = 0; t < m.nf; t++)
                    m.f[t] = (Tri){{found.tris[t].v[0], found.tris[t].v[1], found.tris[t].v[2]}};
                if (m.nf && mesh_valid(&m)) {
                    mesh_normalize(&m);
                    added += scene_add_mesh(app->ms.scene, &m, "sprite",
                                            (V3){added * 2.5, 1, 0}) >= 0;
                }
            }
            free(m.v);
            free(m.f);
            doldoc_mesh_free(&found);
        }
    }
    doldoc_free(doc);
    return added > 0;
}

static bool ends_with(const char *path, const char *ext)
{
    size_t n = strlen(path), e = strlen(ext);
    return n >= e && !strcasecmp(path + n - e, ext);
}

void scene_file(App *app, SceneOp op, const char *path)
{
    app_scene_open(app);
    Scene *s = app->ms.scene;
    if (!s)
        return;
    bool ok;
    if (op == SOP_IMPORT && (ends_with(path, ".hc") || ends_with(path, ".dd"))) {
        ok = import_sprite_mesh(app, path);
    } else if (op == SOP_IMPORT) {
        char err[96] = {0};
        Mesh *m = mesh_load(path, err, sizeof err);
        ok = false;
        if (m) {
            mesh_normalize(m);
            const char *slash = strrchr(path, '/');
            ok = scene_add_mesh(s, m, slash ? slash + 1 : path, (V3){0, 1, 0}) >= 0;
            mesh_free(m);
        }
    } else if (op == SOP_SAVE) {
        ok = scene_save(s, path);
    } else if (op == SOP_LOAD) {
        ok = scene_load(s, path);
    } else {
        ok = scene_export_obj(s, path);
    }
    const char *done = op == SOP_SAVE || op == SOP_EXPORT ? _("Wrote %.120s") : _("Opened %.120s");
    const char *failed = op == SOP_SAVE || op == SOP_EXPORT ? _("Cannot write %.120s")
                                                            : _("Cannot open %.120s");
    snprintf(app->message, sizeof app->message, ok ? done : failed, path);
    app->ms.dirty = true;
}
