/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_SCENE_INTERNAL_H
#define ATH_SCENE_INTERNAL_H

#include "scene.h"

#include <math.h>

#define SCENE_PI 3.14159265358979323846
#define ROCKET_HEIGHT 40.0
#define ROCKET_CONST 10000.0
#define ROCKET_TANK 20.0

static inline V3 vmake(double x, double y, double z)
{
    return (V3){x, y, z};
}

static inline V3 vadd(V3 a, V3 b)
{
    return vmake(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline V3 vsub(V3 a, V3 b)
{
    return vmake(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline V3 vmul(V3 a, double k)
{
    return vmake(a.x * k, a.y * k, a.z * k);
}

static inline double vdot(V3 a, V3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline V3 vcross(V3 a, V3 b)
{
    return vmake(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static inline double vlen(V3 a)
{
    return sqrt(vdot(a, a));
}

static inline V3 vunit(V3 a)
{
    double d = vlen(a);
    return d > 1e-12 ? vmul(a, 1 / d) : vmake(0, 0, 0);
}

static inline bool vfinite(V3 a)
{
    return isfinite(a.x) && isfinite(a.y) && isfinite(a.z);
}

void scene_edited(Scene *s);
V3 scene_local(const SceneObject *o, V3 world);
V3 scene_local_dir(const SceneObject *o, V3 world);
void scene_refresh_object(SceneObject *o);
void scene_null_springs(Scene *s);
double scene_stiffness(SceneLinkType type, double rest);
V3 scene_rocket_thrust(const Scene *s, const SceneRocket *r, V3 bottom, V3 top);
bool scene_rocket_firing(const Scene *s, const SceneRocket *r);
int scene_rocket_of(const Scene *s, int node);
int scene_hook_of(const Scene *s, int object);
void scene_fit_hook(Scene *s, int node);
void scene_sync_bodies(Scene *s);
int scene_node_for(Scene *s, SceneSelKind kind, int index);

#endif
