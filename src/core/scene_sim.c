/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "l10n.h"
#include "scene_internal.h"

#include <string.h>

#define GRAVITY 25.0
#define THRUSTER_FORCE 2000.0
#define ROCKET_THRUST 100.0
#define GUIDED_THRUST 1000.0
#define ACCEL_LIMIT 5e3
#define SPEED_LIMIT 5e3
#define STEP (1.0 / SCENE_STEP_HZ)

bool scene_rocket_firing(const Scene *s, const SceneRocket *r)
{
    return s->running && r->fuel != 0 && (r->guided ? !r->hit : r->control != 0);
}

static V3 side_of(V3 u)
{
    V3 p = vunit(vmake(-u.y, u.x, 0));
    return vlen(p) > 0 ? p : vmake(-1, 0, 0);
}

static V3 nozzle_of(const SceneRocket *r, V3 u)
{
    if (r->guided)
        return r->nozzle;
    double angle = r->control & SCENE_ROCKET_UP     ? 0
                   : r->control & SCENE_ROCKET_LEFT ? SCENE_PI / 8
                                                    : -SCENE_PI / 8;
    return vmul(side_of(u), angle);
}

V3 scene_rocket_thrust(const Scene *s, const SceneRocket *r, V3 bottom, V3 top)
{
    if (!scene_rocket_firing(s, r))
        return vmake(0, 0, 0);
    V3 u = vunit(vsub(top, bottom));
    V3 q = nozzle_of(r, u);
    V3 dir = vadd(vmul(u, cos(vlen(q))), vmul(vunit(q), sin(vlen(q))));
    return vmul(dir, r->guided ? GUIDED_THRUST : ROCKET_THRUST);
}

static void push_bodies(const SceneRig *r, int i, int j, V3 d, V3 *a)
{
    double ri = r->node[i].body ? r->node[i].radius : SCENE_RADIUS;
    double rj = r->node[j].body ? r->node[j].radius : SCENE_RADIUS;
    double len = vlen(d);
    if (len >= ri + rj)
        return;
    for (int k = 0; k < r->nlinks; k++)
        if ((r->link[k].a == i && r->link[k].b == j) || (r->link[k].a == j && r->link[k].b == i))
            return;
    V3 f = vmul(len > 1e-9 ? vmul(d, 1 / len) : vmake(0, 1, 0), (ri + rj - len) * 200);
    a[j] = vadd(a[j], f);
    a[i] = vsub(a[i], f);
}

static void derive(const Scene *s, const V3 *p, const V3 *v, V3 *a)
{
    const SceneRig *r = &s->rig;
    int n = r->nnodes;
    double v2 = s->damping ? 0.002 : 0.000002, v3 = s->damping ? 0.0001 : 0.0000001;
    for (int i = 0; i < n; i++) {
        a[i] = vmake(0, s->gravity ? -GRAVITY : 0, 0);
        double dd = vdot(v[i], v[i]);
        if (!r->node[i].rocket && dd > 0)
            a[i] = vsub(a[i], vmul(v[i], (v2 * sqrt(dd) + v3 * dd) * 100.0));
    }
    for (int i = 0; i < r->nlinks; i++) {
        const SceneLink *l = &r->link[i];
        V3 d = vsub(p[l->b], p[l->a]);
        double len = vlen(d);
        if (l->type == LINK_THRUSTER) {
            if (s->running && (s->held >> l->key & 1) && len > 0)
                a[l->a] = vadd(a[l->a], vmul(d, THRUSTER_FORCE / len));
        } else if (len > 0) {
            V3 f = vmul(d, (len - l->rest) * l->k / len);
            a[l->a] = vadd(a[l->a], f);
            a[l->b] = vsub(a[l->b], f);
        }
    }
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++) {
            V3 d = vsub(p[j], p[i]);
            if (r->node[i].body || r->node[j].body) {
                push_bodies(r, i, j, d, a);
                continue;
            }
            double dd = vdot(d, d), reach = 4 * SCENE_RADIUS * SCENE_RADIUS;
            if (dd > reach)
                continue;
            double o = (reach - dd) * (reach - dd);
            V3 f = vmul(d, 10.0 * o * o / (sqrt(dd) + 0.0001));
            a[j] = vadd(a[j], f);
            a[i] = vsub(a[i], f);
        }
    for (int i = 0; i < r->nrockets; i++) {
        const SceneRocket *k = &r->rocket[i];
        a[k->bottom] =
            vadd(a[k->bottom], scene_rocket_thrust(s, k, p[k->bottom], p[k->top]));
    }
    for (int i = 0; i < n; i++) {
        double len = vlen(a[i]);
        if (r->node[i].fixed)
            a[i] = vmake(0, 0, 0);
        else if (len > ACCEL_LIMIT)
            a[i] = vmul(a[i], ACCEL_LIMIT / len);
    }
}

static void integrate(Scene *s)
{
    static const double at[3] = {STEP / 2, STEP / 2, STEP};
    SceneNode *node = s->rig.node;
    int n = s->rig.nnodes;
    V3 p[SCENE_MAX_NODES], v[SCENE_MAX_NODES], kp[4][SCENE_MAX_NODES], kv[4][SCENE_MAX_NODES];
    for (int i = 0; i < n; i++) {
        p[i] = node[i].p;
        v[i] = node[i].fixed ? vmake(0, 0, 0) : node[i].v;
        kp[0][i] = v[i];
    }
    derive(s, p, v, kv[0]);
    for (int stage = 1; stage < 4; stage++) {
        for (int i = 0; i < n; i++) {
            p[i] = vadd(node[i].p, vmul(kp[stage - 1][i], at[stage - 1]));
            v[i] = vadd(kp[0][i], vmul(kv[stage - 1][i], at[stage - 1]));
            kp[stage][i] = v[i];
        }
        derive(s, p, v, kv[stage]);
    }
    for (int i = 0; i < n; i++) {
        if (node[i].fixed)
            continue;
        V3 dp = vadd(vadd(kp[0][i], kp[3][i]), vmul(vadd(kp[1][i], kp[2][i]), 2));
        V3 dv = vadd(vadd(kv[0][i], kv[3][i]), vmul(vadd(kv[1][i], kv[2][i]), 2));
        V3 np = vadd(node[i].p, vmul(dp, STEP / 6)), nv = vadd(kp[0][i], vmul(dv, STEP / 6));
        if (!vfinite(np) || !vfinite(nv)) {
            node[i].v = vmake(0, 0, 0);
            continue;
        }
        double speed = vlen(nv);
        if (speed > SPEED_LIMIT)
            nv = vmul(nv, SPEED_LIMIT / speed);
        double floor_at = node[i].body ? node[i].lift : SCENE_RADIUS;
        if (s->ground && np.y < floor_at) {
            np.y = floor_at;
            nv.y = fmax(nv.y, 0);
            nv.x *= 0.99;
            nv.z *= 0.99;
        }
        node[i].p = np;
        node[i].v = nv;
    }
}

static V3 clamp_length(V3 a, double limit)
{
    double d = vlen(a);
    return d > limit ? vmul(a, limit / d) : a;
}

static void guide(Scene *s, SceneRocket *r)
{
    if (r->target < 0 || r->target >= s->nobjects || r->hit)
        return;
    const SceneObject *o = &s->object[r->target];
    const SceneNode *m1 = &s->rig.node[r->bottom], *m2 = &s->rig.node[r->top];
    V3 aim = vmul(o->pos, SCENE_UNIT);
    double reach = 0;
    for (int i = 0; i < o->mesh->nv; i++)
        reach = fmax(reach, vlen(vsub(o->world[i], o->pos)) * SCENE_UNIT);
    V3 to = vsub(aim, m2->p);
    if (vlen(to) < reach + SCENE_RADIUS) {
        r->hit = true;
        s->status = _("Target hit");
        return;
    }
    V3 u = vunit(vsub(m2->p, m1->p)), h = vunit(to);
    V3 spin = vsub(m2->v, m1->v);
    spin = vsub(spin, vmul(u, vdot(spin, u)));
    V3 off = vsub(h, vmul(u, vdot(h, u)));
    if (vlen(off) < 1e-9 && vdot(h, u) < 0)
        off = side_of(u);
    double error = acos(fmax(-1, fmin(1, vdot(u, h))));
    V3 want = vsub(vmul(spin, 50.0 * 3.16227766016838 / ROCKET_HEIGHT),
                   vmul(vunit(off), 750 * error));
    want = clamp_length(want, SCENE_PI / 8);
    V3 pull = clamp_length(vmul(vsub(want, r->nozzle), 10000), 1000);
    r->nozzle_v = vadd(r->nozzle_v, vmul(vsub(pull, vmul(r->nozzle_v, 10)), STEP));
    r->nozzle = vadd(r->nozzle, vmul(r->nozzle_v, STEP));
    r->nozzle = vsub(r->nozzle, vmul(u, vdot(r->nozzle, u)));
}

static double jitter(Scene *s)
{
    s->seed = s->seed * 1103515245u + 12345u;
    return (double)(s->seed >> 16 & 1023) / 1023 - 0.5;
}

static void smoke(Scene *s, const SceneRocket *r)
{
    V3 a = s->rig.node[r->bottom].p, u = vunit(vsub(s->rig.node[r->top].p, a));
    for (int i = 0; i < 3; i++) {
        V3 at = vsub(a, vmul(u, 14));
        at.x += 12 * jitter(s);
        at.y += 12 * jitter(s);
        at.z += 12 * jitter(s);
        s->smoke[s->smoke_next] = vmul(at, 1 / SCENE_UNIT);
        s->smoke_next = (s->smoke_next + 1) % SCENE_MAX_SMOKE;
        s->nsmoke += s->nsmoke < SCENE_MAX_SMOKE;
    }
}

static void break_connectors(Scene *s)
{
    SceneRig *r = &s->rig;
    int kept = 0;
    for (int i = 0; i < r->nlinks; i++)
        if (r->link[i].type != LINK_CONNECTOR || !(s->held >> r->link[i].key & 1))
            r->link[kept++] = r->link[i];
    if (kept != r->nlinks && s->sel == SEL_LINK)
        scene_select(s, SEL_NONE, -1);
    r->nlinks = kept;
}

bool scene_step(Scene *s, double seconds)
{
    if ((!s->running && !s->damping) || !s->rig.nnodes || !(seconds > 0)) {
        s->pending = 0;
        return false;
    }
    s->pending += fmin(seconds, 0.1);
    bool stepped = false;
    while (s->pending >= STEP * 0.999) {
        s->pending -= STEP;
        if (s->running && s->held)
            break_connectors(s);
        for (int i = 0; s->running && i < s->rig.nrockets; i++)
            if (s->rig.rocket[i].guided)
                guide(s, &s->rig.rocket[i]);
        integrate(s);
        s->clock += 1;
        for (int i = 0; i < s->rig.nrockets; i++) {
            SceneRocket *r = &s->rig.rocket[i];
            if (!scene_rocket_firing(s, r))
                continue;
            if (r->fuel > 0)
                r->fuel = r->fuel > STEP ? r->fuel - STEP : 0;
            if (fmod(s->clock, SCENE_STEP_HZ / 60) == 0)
                smoke(s, r);
        }
        stepped = true;
    }
    if (stepped)
        scene_sync_bodies(s);
    return stepped;
}

void scene_start(Scene *s)
{
    if (s->running)
        return;
    if (!s->has_saved) {
        s->saved = s->rig;
        s->has_saved = true;
    }
    s->running = true;
    s->pending = 0;
}

void scene_stop(Scene *s)
{
    s->running = false;
    s->held = 0;
    for (int i = 0; i < s->rig.nrockets; i++)
        s->rig.rocket[i].control = 0;
}

void scene_reset(Scene *s)
{
    scene_stop(s);
    if (s->has_saved) {
        s->rig = s->saved;
        s->has_saved = false;
        s->from_kind = s->hover_kind = SEL_NONE;
        scene_select(s, SEL_NONE, -1);
        scene_sync_bodies(s);
    }
    s->nsmoke = s->smoke_next = 0;
    s->pending = s->clock = 0;
    s->seed = 1;
}

void scene_single_step(Scene *s)
{
    bool was = s->running;
    scene_start(s);
    scene_step(s, 1.0 / 60);
    s->running = was;
}

void scene_action(Scene *s, int digit, bool held)
{
    if (digit < 0 || digit > 9)
        return;
    if (held) {
        s->held |= 1u << digit;
        if (!s->running) {
            s->action_key = digit;
            if (s->sel == SEL_LINK)
                s->rig.link[s->sel_index].key = digit;
        }
    } else {
        s->held &= ~(1u << digit);
    }
}

void scene_rocket_control(Scene *s, unsigned bits, bool held)
{
    for (int i = 0; i < s->rig.nrockets; i++) {
        if (s->sel == SEL_ROCKET && s->sel_index != i)
            continue;
        SceneRocket *r = &s->rig.rocket[i];
        r->control = held ? r->control | bits : r->control & ~bits;
    }
}

void scene_damp(Scene *s, bool held)
{
    s->damping = held;
}
