/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "scene_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t object_colors[] = {0xff5555ffu, 0xff55aa55u, 0xffaa5555u,
                                         0xffaa55aau, 0xff55aaaau, 0xffaa8855u};

static V3 rotate(V3 p, V3 deg, bool inverse)
{
    double a[3] = {deg.x * SCENE_PI / 180, deg.y * SCENE_PI / 180, deg.z * SCENE_PI / 180};
    double v[3] = {p.x, p.y, p.z};
    for (int n = 0; n < 3; n++) {
        int axis = inverse ? 2 - n : n;
        int i = (axis + 1) % 3, j = (axis + 2) % 3;
        double c = cos(a[axis]), s = sin(a[axis]) * (inverse ? -1 : 1);
        double x = v[i] * c - v[j] * s;
        v[j] = v[i] * s + v[j] * c;
        v[i] = x;
    }
    return vmake(v[0], v[1], v[2]);
}

V3 scene_local_dir(const SceneObject *o, V3 world)
{
    V3 p = rotate(world, o->rot, true);
    return vmake(p.x / o->scale.x, p.y / o->scale.y, p.z / o->scale.z);
}

V3 scene_local(const SceneObject *o, V3 world)
{
    return scene_local_dir(o, vsub(world, o->pos));
}

void scene_refresh_object(SceneObject *o)
{
    for (int i = 0; i < o->mesh->nv; i++) {
        V3 p = o->mesh->v[i];
        p = vmake(p.x * o->scale.x, p.y * o->scale.y, p.z * o->scale.z);
        o->world[i] = vadd(rotate(p, o->rot, false), o->pos);
    }
}

void scene_edited(Scene *s)
{
    if (!s->running)
        s->has_saved = false;
}

static void free_object(SceneObject *o)
{
    mesh_free(o->mesh);
    bvh_free(o->bvh);
    free(o->world);
    free(o->edges);
}

static int cmp_pair(const void *a, const void *b)
{
    const int *x = a, *y = b;
    if (x[0] != y[0])
        return x[0] - y[0];
    return x[1] - y[1];
}

static bool build_edges(SceneObject *o)
{
    const Mesh *m = o->mesh;
    int *e = malloc((size_t)m->nf * 6 * sizeof *e);
    if (!e)
        return false;
    for (int f = 0; f < m->nf; f++)
        for (int k = 0; k < 3; k++) {
            int a = m->f[f].v[k], b = m->f[f].v[(k + 1) % 3];
            e[(f * 3 + k) * 2] = a < b ? a : b;
            e[(f * 3 + k) * 2 + 1] = a < b ? b : a;
        }
    qsort(e, (size_t)m->nf * 3, 2 * sizeof *e, cmp_pair);
    int n = 0;
    for (int i = 0; i < m->nf * 3; i++)
        if (!n || e[i * 2] != e[n * 2 - 2] || e[i * 2 + 1] != e[n * 2 - 1]) {
            e[n * 2] = e[i * 2];
            e[n * 2 + 1] = e[i * 2 + 1];
            n++;
        }
    o->edges = e;
    o->nedges = n;
    return true;
}

static int insert_object(Scene *s, Mesh *m, int prim, const char *name, V3 pos)
{
    if (s->nobjects >= SCENE_MAX_OBJECTS || !mesh_valid(m)) {
        mesh_free(m);
        return -1;
    }
    SceneObject o = {.prim = prim, .mesh = m, .pos = pos, .scale = {1, 1, 1}};
    snprintf(o.name, sizeof o.name, "%s", name);
    o.color = object_colors[s->nobjects % (int)(sizeof object_colors / sizeof *object_colors)];
    o.bvh = bvh_build(m);
    o.world = malloc((size_t)m->nv * sizeof *o.world);
    if (!o.bvh || !o.world || !build_edges(&o)) {
        free_object(&o);
        return -1;
    }
    scene_refresh_object(&o);
    s->object[s->nobjects] = o;
    scene_edited(s);
    return s->nobjects++;
}

int scene_add_primitive(Scene *s, MeshPrim prim, V3 pos)
{
    if ((int)prim < 0 || prim >= MESH_PRIM_COUNT)
        return -1;
    char name[32];
    snprintf(name, sizeof name, "%s %d", mesh_prim_names[prim], s->nobjects + 1);
    Mesh *m = mesh_primitive(prim);
    return m ? insert_object(s, m, (int)prim, name, pos) : -1;
}

int scene_add_mesh(Scene *s, const Mesh *m, const char *name, V3 pos)
{
    Mesh *c = mesh_valid(m) ? mesh_clone(m) : NULL;
    return c ? insert_object(s, c, -1, name, pos) : -1;
}

void scene_set_transform(Scene *s, int object, V3 pos, V3 rot, V3 scale)
{
    if (object < 0 || object >= s->nobjects || !vfinite(pos) || !vfinite(rot) || !vfinite(scale))
        return;
    SceneObject *o = &s->object[object];
    o->pos = pos;
    o->rot = rot;
    o->scale = vmake(fmax(scale.x, 0.05), fmax(scale.y, 0.05), fmax(scale.z, 0.05));
    scene_refresh_object(o);
    int hook = scene_hook_of(s, object);
    if (hook >= 0) {
        scene_fit_hook(s, hook);
        scene_null_springs(s);
    }
    scene_edited(s);
}

double scene_stiffness(SceneLinkType type, double rest)
{
    if (type == LINK_THRUSTER)
        return 0;
    if (type == LINK_ROCKET)
        return ROCKET_CONST;
    double d = fmax(rest, 2 * SCENE_RADIUS);
    return 2500000 / (d * d);
}

static V3 to_sim(const Scene *s, V3 pos)
{
    V3 p = vmul(pos, SCENE_UNIT);
    if (s->ground && p.y < SCENE_RADIUS)
        p.y = SCENE_RADIUS;
    return p;
}

int scene_add_node(Scene *s, V3 pos)
{
    SceneRig *r = &s->rig;
    if (r->nnodes >= SCENE_MAX_NODES || !vfinite(pos))
        return -1;
    r->node[r->nnodes] = (SceneNode){.p = to_sim(s, pos)};
    scene_edited(s);
    return r->nnodes++;
}

V3 scene_node_pos(const Scene *s, int node)
{
    if (node < 0 || node >= s->rig.nnodes)
        return vmake(0, 0, 0);
    return vmul(s->rig.node[node].p, 1 / SCENE_UNIT);
}

int scene_add_link(Scene *s, int a, int b, SceneLinkType type, int key)
{
    SceneRig *r = &s->rig;
    if (r->nlinks >= SCENE_MAX_LINKS || a == b || a < 0 || b < 0 || a >= r->nnodes ||
        b >= r->nnodes || (int)type < 0 || type > LINK_ROCKET || key < 0 || key > 9)
        return -1;
    for (int i = 0; i < r->nlinks; i++) {
        const SceneLink *l = &r->link[i];
        if (l->type == type && ((l->a == a && l->b == b) || (l->a == b && l->b == a)))
            return -1;
    }
    double rest = vlen(vsub(r->node[b].p, r->node[a].p));
    r->link[r->nlinks] = (SceneLink){a, b, type, key, rest, scene_stiffness(type, rest)};
    scene_edited(s);
    return r->nlinks++;
}

void scene_null_springs(Scene *s)
{
    SceneRig *r = &s->rig;
    for (int i = 0; i < r->nlinks; i++)
        if (r->link[i].type != LINK_ROCKET)
            r->link[i].rest = vlen(vsub(r->node[r->link[i].b].p, r->node[r->link[i].a].p));
}

int scene_rocket_of(const Scene *s, int node)
{
    for (int i = 0; i < s->rig.nrockets; i++)
        if (s->rig.rocket[i].bottom == node || s->rig.rocket[i].top == node)
            return i;
    return -1;
}

int scene_add_rocket(Scene *s, V3 base)
{
    SceneRig *r = &s->rig;
    if (r->nrockets >= SCENE_MAX_ROCKETS || r->nnodes + 2 > SCENE_MAX_NODES ||
        r->nlinks >= SCENE_MAX_LINKS || !vfinite(base))
        return -1;
    int a = scene_add_node(s, base);
    int b = scene_add_node(s, vadd(scene_node_pos(s, a), vmake(0, ROCKET_HEIGHT / SCENE_UNIT, 0)));
    r->node[a].rocket = r->node[b].rocket = true;
    int l = scene_add_link(s, a, b, LINK_ROCKET, 0);
    r->link[l].rest = ROCKET_HEIGHT;
    r->rocket[r->nrockets] = (SceneRocket){
        .bottom = a, .top = b, .fuel = ROCKET_TANK, .tank = ROCKET_TANK, .target = -1};
    return r->nrockets++;
}

void scene_set_node(Scene *s, int node, V3 pos)
{
    SceneRig *r = &s->rig;
    if (node < 0 || node >= r->nnodes || !vfinite(pos))
        return;
    V3 delta = vsub(to_sim(s, pos), r->node[node].p);
    int k = scene_rocket_of(s, node);
    if (k >= 0) {
        int a = r->rocket[k].bottom, b = r->rocket[k].top;
        double low = fmin(r->node[a].p.y, r->node[b].p.y) + delta.y;
        if (s->ground && low < SCENE_RADIUS)
            delta.y += SCENE_RADIUS - low;
        r->node[a].p = vadd(r->node[a].p, delta);
        r->node[b].p = vadd(r->node[b].p, delta);
    } else {
        r->node[node].p = vadd(r->node[node].p, delta);
    }
    scene_sync_bodies(s);
    scene_null_springs(s);
    scene_edited(s);
}

static void remove_link(SceneRig *r, int i)
{
    memmove(&r->link[i], &r->link[i + 1], (size_t)(--r->nlinks - i) * sizeof *r->link);
}

static void remove_node(SceneRig *r, int n)
{
    for (int i = r->nlinks - 1; i >= 0; i--) {
        SceneLink *l = &r->link[i];
        if (l->a == n || l->b == n) {
            remove_link(r, i);
            continue;
        }
        l->a -= l->a > n;
        l->b -= l->b > n;
    }
    for (int i = 0; i < r->nrockets; i++) {
        r->rocket[i].bottom -= r->rocket[i].bottom > n;
        r->rocket[i].top -= r->rocket[i].top > n;
    }
    memmove(&r->node[n], &r->node[n + 1], (size_t)(--r->nnodes - n) * sizeof *r->node);
}

static void remove_rocket(SceneRig *r, int k)
{
    int a = r->rocket[k].bottom, b = r->rocket[k].top;
    memmove(&r->rocket[k], &r->rocket[k + 1], (size_t)(--r->nrockets - k) * sizeof *r->rocket);
    remove_node(r, a > b ? a : b);
    remove_node(r, a > b ? b : a);
}

void scene_select(Scene *s, SceneSelKind kind, int index)
{
    int n = kind == SEL_OBJECT ? s->nobjects : kind == SEL_NODE ? s->rig.nnodes
            : kind == SEL_LINK ? s->rig.nlinks : kind == SEL_ROCKET ? s->rig.nrockets : 0;
    bool ok = index >= 0 && index < n;
    s->sel = ok ? kind : SEL_NONE;
    s->sel_index = ok ? index : -1;
}

bool scene_delete(Scene *s)
{
    int i = s->sel_index;
    s->from_kind = s->hover_kind = SEL_NONE;
    if (s->sel == SEL_OBJECT) {
        int hook = scene_hook_of(s, i);
        if (hook >= 0)
            remove_node(&s->rig, hook);
        for (int k = 0; k < s->rig.nnodes; k++)
            s->rig.node[k].body -= s->rig.node[k].body > i + 1;
        free_object(&s->object[i]);
        memmove(&s->object[i], &s->object[i + 1],
                (size_t)(--s->nobjects - i) * sizeof *s->object);
        for (int k = 0; k < s->rig.nrockets; k++) {
            SceneRocket *r = &s->rig.rocket[k];
            if (r->target == i) {
                r->target = -1;
                r->guided = false;
            } else if (r->target > i) {
                r->target--;
            }
        }
    } else if (s->sel == SEL_NODE) {
        int k = scene_rocket_of(s, i);
        if (k >= 0)
            remove_rocket(&s->rig, k);
        else
            remove_node(&s->rig, i);
    } else if (s->sel == SEL_LINK) {
        if (s->rig.link[i].type == LINK_ROCKET) {
            remove_rocket(&s->rig, scene_rocket_of(s, s->rig.link[i].a));
        } else {
            remove_link(&s->rig, i);
            for (int k = s->rig.nnodes - 1; k >= 0; k--) {
                bool used = !s->rig.node[k].body;
                for (int m = 0; !used && m < s->rig.nlinks; m++)
                    used = s->rig.link[m].a == k || s->rig.link[m].b == k;
                if (!used)
                    remove_node(&s->rig, k);
            }
        }
    } else if (s->sel == SEL_ROCKET) {
        remove_rocket(&s->rig, i);
    } else {
        return false;
    }
    scene_select(s, SEL_NONE, -1);
    s->has_saved = false;
    return true;
}

bool scene_duplicate(Scene *s)
{
    int i = s->sel_index, n = -1;
    if (s->sel == SEL_OBJECT) {
        SceneObject *o = &s->object[i];
        V3 pos = vadd(o->pos, vmake(1, 0, 1));
        n = o->prim >= 0 ? scene_add_primitive(s, (MeshPrim)o->prim, pos)
                         : scene_add_mesh(s, o->mesh, o->name, pos);
        if (n >= 0)
            scene_set_transform(s, n, pos, s->object[i].rot, s->object[i].scale);
    } else if (s->sel == SEL_NODE && scene_rocket_of(s, i) < 0) {
        n = scene_add_node(s, vadd(scene_node_pos(s, i), vmake(0.5, 0.5, 0)));
        if (n >= 0)
            s->rig.node[n].fixed = s->rig.node[i].fixed;
    } else if (s->sel == SEL_ROCKET) {
        V3 base = scene_node_pos(s, s->rig.rocket[i].bottom);
        n = scene_add_rocket(s, vadd(base, vmake(1, 0, 0)));
    }
    if (n < 0)
        return false;
    s->sel_index = n;
    return true;
}

bool scene_toggle_fixed(Scene *s)
{
    if (s->sel != SEL_NODE)
        return false;
    SceneNode *n = &s->rig.node[s->sel_index];
    n->fixed = !n->fixed;
    n->v = vmake(0, 0, 0);
    scene_edited(s);
    return true;
}

bool scene_toggle_guided(Scene *s)
{
    if (s->sel != SEL_ROCKET || !s->nobjects)
        return false;
    SceneRocket *r = &s->rig.rocket[s->sel_index];
    r->guided = !r->guided;
    r->hit = false;
    r->target = -1;
    V3 at = scene_node_pos(s, r->top);
    for (int i = 0; r->guided && i < s->nobjects; i++)
        if (scene_hook_of(s, i) < 0 &&
            (r->target < 0 ||
             vlen(vsub(s->object[i].pos, at)) < vlen(vsub(s->object[r->target].pos, at))))
            r->target = i;
    scene_edited(s);
    return true;
}

void scene_center(Scene *s)
{
    if (!s->rig.nnodes)
        return;
    V3 p = s->rig.node[0].p;
    if (s->gravity && s->ground)
        p.y = 0;
    for (int i = 0; i < s->rig.nnodes; i++)
        s->rig.node[i].p = vsub(s->rig.node[i].p, p);
    scene_sync_bodies(s);
    scene_edited(s);
}

void scene_clear(Scene *s)
{
    for (int i = 0; i < s->nobjects; i++)
        free_object(&s->object[i]);
    s->nobjects = 0;
    memset(&s->rig, 0, sizeof s->rig);
    s->has_saved = s->running = s->damping = s->down = false;
    s->held = 0;
    s->nsmoke = s->smoke_next = 0;
    s->pending = s->clock = 0;
    s->status = NULL;
    s->from_kind = s->hover_kind = SEL_NONE;
    scene_select(s, SEL_NONE, -1);
}

Scene *scene_new(void)
{
    Scene *s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->cam = (SceneCam){25, 20, 14, {0, 1.5, 0}, true};
    s->gravity = s->ground = s->grid = s->snap = true;
    s->action_key = 1;
    s->seed = 1;
    s->sel_index = -1;
    return s;
}

void scene_free(Scene *s)
{
    if (!s)
        return;
    scene_clear(s);
    free(s->zbuf);
    free(s->proj);
    free(s);
}
