/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "l10n.h"
#include "scene_internal.h"

#include <stdlib.h>

static double segment_distance(double px, double py, double ax, double ay, double bx, double by)
{
    double dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
    double t = len > 0 ? fmax(0, fmin(1, ((px - ax) * dx + (py - ay) * dy) / len)) : 0;
    return hypot(px - ax - t * dx, py - ay - t * dy);
}

static int pick_node(const Scene *s, int w, int h, double sx, double sy)
{
    int best = -1;
    double best_d = 14;
    for (int i = 0; i < s->rig.nnodes; i++) {
        if (s->rig.node[i].body)
            continue;
        double x, y, depth;
        scene_project(s, w, h, scene_node_pos(s, i), &x, &y, &depth);
        double d = hypot(x - sx, y - sy);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

static double link_distance(const Scene *s, int w, int h, int a, int b, double sx, double sy)
{
    double ax, ay, bx, by, da, db;
    scene_project(s, w, h, scene_node_pos(s, a), &ax, &ay, &da);
    scene_project(s, w, h, scene_node_pos(s, b), &bx, &by, &db);
    if (!isfinite(da) || !isfinite(db))
        return INFINITY;
    return segment_distance(sx, sy, ax, ay, bx, by);
}

static int pick_object(const Scene *s, int w, int h, double sx, double sy)
{
    V3 origin, dir;
    scene_ray(s, w, h, sx, sy, &origin, &dir);
    int best = -1;
    double best_t = INFINITY;
    for (int i = 0; i < s->nobjects; i++) {
        const SceneObject *o = &s->object[i];
        double t;
        int face;
        if (bvh_ray(o->bvh, o->mesh, scene_local(o, origin), scene_local_dir(o, dir), &t, &face) &&
            t < best_t) {
            best_t = t;
            best = i;
        }
    }
    return best;
}

bool scene_pick(const Scene *s, int w, int h, double sx, double sy, SceneSelKind *kind,
                int *index)
{
    for (int i = 0; i < s->rig.nrockets; i++)
        if (link_distance(s, w, h, s->rig.rocket[i].bottom, s->rig.rocket[i].top, sx, sy) <= 14) {
            *kind = SEL_ROCKET;
            *index = i;
            return true;
        }
    int n = pick_node(s, w, h, sx, sy);
    if (n >= 0) {
        *kind = SEL_NODE;
        *index = n;
        return true;
    }
    for (int i = 0; i < s->rig.nlinks; i++) {
        const SceneLink *l = &s->rig.link[i];
        if (l->type != LINK_ROCKET && link_distance(s, w, h, l->a, l->b, sx, sy) <= 8) {
            *kind = SEL_LINK;
            *index = i;
            return true;
        }
    }
    n = pick_object(s, w, h, sx, sy);
    *kind = n >= 0 ? SEL_OBJECT : SEL_NONE;
    *index = n;
    return n >= 0;
}

static bool link_tool(SceneTool tool)
{
    return tool == STOOL_STRUT || tool == STOOL_CONNECTOR || tool == STOOL_THRUSTER;
}

static SceneSelKind link_target(const Scene *s, int w, int h, int x, int y, int *index)
{
    int node = pick_node(s, w, h, x, y);
    if (node >= 0 && !s->rig.node[node].rocket) {
        *index = node;
        return SEL_NODE;
    }
    if (node >= 0) {
        double nx, ny, depth;
        scene_project(s, w, h, scene_node_pos(s, node), &nx, &ny, &depth);
        if (hypot(nx - x, ny - y) < 9) {
            *index = node;
            return SEL_NODE;
        }
    }
    for (int i = 0; i < s->rig.nrockets; i++)
        if (link_distance(s, w, h, s->rig.rocket[i].bottom, s->rig.rocket[i].top, x, y) <= 14) {
            *index = i;
            return SEL_ROCKET;
        }
    *index = pick_object(s, w, h, x, y);
    return *index >= 0 ? SEL_OBJECT : SEL_NONE;
}

static void join(Scene *s, SceneSelKind kind, int index)
{
    static const SceneLinkType types[3] = {LINK_STRUT, LINK_CONNECTOR, LINK_THRUSTER};
    if (kind == s->from_kind && index == s->from_index)
        return;
    int before = s->rig.nnodes;
    int a = scene_node_for(s, s->from_kind, s->from_index);
    int b = scene_node_for(s, kind, index);
    int link = a >= 0 && b >= 0
                   ? scene_add_link(s, a, b, types[s->tool - STOOL_STRUT], s->action_key)
                   : -1;
    if (link >= 0)
        scene_select(s, SEL_LINK, link);
    else
        s->rig.nnodes = before;
    s->from_kind = SEL_NONE;
}

static bool hover(Scene *s, int x, int y, int w, int h)
{
    SceneSelKind kind = SEL_NONE;
    int index = -1;
    if (link_tool(s->tool) && !s->running)
        kind = link_target(s, w, h, x, y, &index);
    else if (!scene_pick(s, w, h, x, y, &kind, &index))
        kind = SEL_NONE;
    bool changed = kind != s->hover_kind || index != s->hover_index;
    s->hover_kind = kind;
    s->hover_index = index;
    bool banding = link_tool(s->tool) && s->from_kind != SEL_NONE;
    s->last_x = x;
    s->last_y = y;
    return changed || banding;
}

static V3 work_point(const Scene *s, int w, int h, int x, int y)
{
    V3 o, d, eye, f;
    scene_ray(s, w, h, x, y, &o, &d);
    scene_ray(s, w, h, w / 2.0, h / 2.0, &eye, &f);
    int axis = fabs(f.y) > 0.8 ? 1 : fabs(f.z) >= fabs(f.x) ? 2 : 0;
    double at = axis == 1 ? SCENE_RADIUS / SCENE_UNIT : axis == 2 ? s->cam.target.z
                                                                 : s->cam.target.x;
    double oc[3] = {o.x, o.y, o.z}, dc[3] = {d.x, d.y, d.z};
    double t = fabs(dc[axis]) > 1e-6 ? (at - oc[axis]) / dc[axis] : s->cam.dist;
    return vadd(o, vmul(d, fmax(0, fmin(500, t))));
}

static V3 drag_point(const Scene *s, int w, int h, int x, int y, unsigned mods)
{
    V3 o, d, eye, f;
    scene_ray(s, w, h, x, y, &o, &d);
    scene_ray(s, w, h, w / 2.0, h / 2.0, &eye, &f);
    SceneAxis axis = s->axis == SAXIS_FREE && (mods & SCENE_SHIFT) ? SAXIS_Y : s->axis;
    V3 p = s->origin;
    if (axis != SAXIS_FREE) {
        V3 u = vmake(axis == SAXIS_X, axis == SAXIS_Y, axis == SAXIS_Z);
        V3 w0 = vsub(p, o);
        double b = vdot(u, d), den = 1 - b * b;
        double t = den > 1e-6 ? (b * vdot(d, w0) - vdot(u, w0)) / den : 0;
        return vadd(p, vmul(u, fmax(-500, fmin(500, t))));
    }
    V3 n = fabs(d.y) > 0.25 ? vmake(0, 1, 0) : f;
    double den = vdot(d, n);
    double t = fabs(den) > 1e-6 ? vdot(vsub(p, o), n) / den : 0;
    return vadd(o, vmul(d, fmax(0, fmin(500, t))));
}

static double snap_to(const Scene *s, double v, double step)
{
    return s->snap ? round(v / step) * step : v;
}

static V3 snap_point(const Scene *s, V3 p, double step)
{
    return vmake(snap_to(s, p.x, step), snap_to(s, p.y, step), snap_to(s, p.z, step));
}

enum { DRAG_NONE, DRAG_ORBIT, DRAG_PAN, DRAG_MOVE, DRAG_ROTATE, DRAG_SCALE, DRAG_LINK };

static void press(Scene *s, int x, int y, unsigned mods, int w, int h)
{
    SceneSelKind kind;
    int index;
    s->button = mods & SCENE_SHIFT ? DRAG_PAN : DRAG_ORBIT;
    if (s->running) {
        scene_pick(s, w, h, x, y, &kind, &index);
        scene_select(s, kind, index);
        return;
    }
    switch (s->tool) {
    case STOOL_SELECT:
        scene_pick(s, w, h, x, y, &kind, &index);
        scene_select(s, kind, index);
        break;
    case STOOL_MOVE:
    case STOOL_ROTATE:
    case STOOL_SCALE:
        if (!scene_pick(s, w, h, x, y, &kind, &index))
            break;
        scene_select(s, kind, index);
        if (s->tool == STOOL_MOVE && kind != SEL_LINK) {
            int node = kind == SEL_ROCKET ? s->rig.rocket[index].bottom : index;
            s->origin = kind == SEL_OBJECT ? s->object[index].pos : scene_node_pos(s, node);
            s->grab = vsub(s->origin, drag_point(s, w, h, x, y, mods));
            s->button = DRAG_MOVE;
        } else if (s->tool != STOOL_MOVE && kind == SEL_OBJECT) {
            s->origin_rot = s->object[index].rot;
            s->origin_scale = s->object[index].scale;
            s->button = s->tool == STOOL_ROTATE ? DRAG_ROTATE : DRAG_SCALE;
        }
        break;
    case STOOL_NODE:
    case STOOL_ROCKET: {
        V3 p = snap_point(s, work_point(s, w, h, x, y), 0.25);
        if (s->tool == STOOL_ROCKET) {
            V3 o, d;
            scene_ray(s, w, h, x, y, &o, &d);
            if (d.y < -0.05 && o.y > 0)
                p = snap_point(s, vadd(o, vmul(d, -o.y / d.y)), 0.25);
        }
        index = s->tool == STOOL_NODE ? scene_add_node(s, p) : scene_add_rocket(s, p);
        if (index < 0)
            s->status = _("Scene is full");
        else
            scene_select(s, s->tool == STOOL_NODE ? SEL_NODE : SEL_ROCKET, index);
        s->button = DRAG_NONE;
        break;
    }
    case STOOL_STRUT:
    case STOOL_CONNECTOR:
    case STOOL_THRUSTER:
        kind = link_target(s, w, h, x, y, &index);
        if (kind == SEL_NONE) {
            s->from_kind = SEL_NONE;
            s->status = _("Pick a mass, rocket or mesh, then the other end");
            break;
        }
        s->button = DRAG_LINK;
        if (s->from_kind != SEL_NONE) {
            join(s, kind, index);
        } else {
            s->from_kind = kind;
            s->from_index = index;
        }
        break;
    default:
        break;
    }
}

static void drag(Scene *s, int x, int y, unsigned mods, int w, int h)
{
    int i = s->sel_index;
    if (s->button == DRAG_ORBIT) {
        scene_orbit(s, x - s->last_x, y - s->last_y);
    } else if (s->button == DRAG_PAN) {
        scene_pan(s, x - s->last_x, y - s->last_y, w, h);
    } else if (s->button == DRAG_MOVE && !s->running && s->sel != SEL_NONE) {
        V3 p = vadd(drag_point(s, w, h, x, y, mods), s->grab);
        p = vadd(s->origin, snap_point(s, vsub(p, s->origin), 0.25));
        if (s->sel == SEL_OBJECT)
            scene_set_transform(s, i, p, s->object[i].rot, s->object[i].scale);
        else if (s->sel == SEL_NODE)
            scene_set_node(s, i, p);
        else if (s->sel == SEL_ROCKET)
            scene_set_node(s, s->rig.rocket[i].bottom, p);
    } else if (s->button == DRAG_ROTATE && s->sel == SEL_OBJECT) {
        double a = snap_to(s, (x - s->down_x) * 0.5, 15);
        V3 r = s->origin_rot;
        r.x += s->axis == SAXIS_X ? a : 0;
        r.y += s->axis == SAXIS_Y || s->axis == SAXIS_FREE ? a : 0;
        r.z += s->axis == SAXIS_Z ? a : 0;
        scene_set_transform(s, i, s->object[i].pos, r, s->object[i].scale);
    } else if (s->button == DRAG_SCALE && s->sel == SEL_OBJECT) {
        double k = snap_to(s, exp(fmax(-500, fmin(500, s->down_y - y)) * 0.01), 0.1);
        V3 v = s->origin_scale;
        v.x *= s->axis == SAXIS_X || s->axis == SAXIS_FREE ? k : 1;
        v.y *= s->axis == SAXIS_Y || s->axis == SAXIS_FREE ? k : 1;
        v.z *= s->axis == SAXIS_Z || s->axis == SAXIS_FREE ? k : 1;
        scene_set_transform(s, i, s->object[i].pos, s->object[i].rot, v);
    }
}

bool scene_pointer(Scene *s, ScenePhase phase, int x, int y, int button, unsigned mods, int w,
                   int h)
{
    if (w < 1 || h < 1)
        return false;
    if (!link_tool(s->tool) || s->running)
        s->from_kind = SEL_NONE;
    if (phase == SCENE_HOVER)
        return !s->down && hover(s, x, y, w, h);
    if (phase == SCENE_DOWN) {
        s->down = true;
        s->moved = false;
        s->down_x = s->last_x = x;
        s->down_y = s->last_y = y;
        s->hover_kind = SEL_NONE;
        s->status = NULL;
        if (button == 1)
            press(s, x, y, mods, w, h);
        else
            s->button = button == 2 || (mods & SCENE_SHIFT) ? DRAG_PAN : DRAG_ORBIT;
        return true;
    }
    if (!s->down)
        return false;
    s->moved = s->moved || abs(x - s->down_x) > 3 || abs(y - s->down_y) > 3;
    if (s->moved)
        drag(s, x, y, mods, w, h);
    if (s->button == DRAG_LINK && phase == SCENE_DRAG)
        s->hover_kind = link_target(s, w, h, x, y, &s->hover_index);
    s->last_x = x;
    s->last_y = y;
    if (phase == SCENE_UP) {
        if (s->button == DRAG_LINK && s->moved && s->from_kind != SEL_NONE) {
            int index;
            SceneSelKind kind = link_target(s, w, h, x, y, &index);
            if (kind != SEL_NONE)
                join(s, kind, index);
        }
        s->down = false;
        s->hover_kind = SEL_NONE;
    }
    return true;
}

const char *scene_tool_name(SceneTool tool)
{
    switch (tool) {
    case STOOL_SELECT:
        return _("Select");
    case STOOL_MOVE:
        return _("Move");
    case STOOL_ROTATE:
        return _("Rotate");
    case STOOL_SCALE:
        return _("Scale");
    case STOOL_NODE:
        return _("Mass");
    case STOOL_STRUT:
        return _("Spring");
    case STOOL_CONNECTOR:
        return _("Connector");
    case STOOL_THRUSTER:
        return _("Thruster");
    case STOOL_ROCKET:
        return _("Rocket");
    default:
        return "";
    }
}
