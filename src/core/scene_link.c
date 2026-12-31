/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "l10n.h"
#include "scene_internal.h"

#include <stdio.h>

int scene_hook_of(const Scene *s, int object)
{
    for (int i = 0; i < s->rig.nnodes; i++)
        if (s->rig.node[i].body == object + 1)
            return i;
    return -1;
}

void scene_fit_hook(Scene *s, int node)
{
    SceneNode *n = &s->rig.node[node];
    if (n->body < 1 || n->body > s->nobjects)
        return;
    const SceneObject *o = &s->object[n->body - 1];
    double low = 0, far = 0;
    for (int i = 0; i < o->mesh->nv; i++) {
        V3 d = vsub(o->world[i], o->pos);
        low = fmax(low, -d.y);
        far = fmax(far, vlen(d));
    }
    n->p = vmul(o->pos, SCENE_UNIT);
    n->lift = low * SCENE_UNIT;
    n->radius = far * SCENE_UNIT;
}

void scene_sync_bodies(Scene *s)
{
    for (int i = 0; i < s->rig.nnodes; i++) {
        int body = s->rig.node[i].body;
        if (body < 1 || body > s->nobjects)
            continue;
        SceneObject *o = &s->object[body - 1];
        o->pos = scene_node_pos(s, i);
        scene_refresh_object(o);
    }
}

int scene_node_for(Scene *s, SceneSelKind kind, int index)
{
    if (kind == SEL_NODE && index >= 0 && index < s->rig.nnodes)
        return index;
    if (kind == SEL_ROCKET && index >= 0 && index < s->rig.nrockets)
        return s->rig.rocket[index].bottom;
    if (kind != SEL_OBJECT || index < 0 || index >= s->nobjects)
        return -1;
    int node = scene_hook_of(s, index);
    if (node >= 0)
        return node;
    node = scene_add_node(s, s->object[index].pos);
    if (node < 0)
        return -1;
    s->rig.node[node].body = index + 1;
    scene_fit_hook(s, node);
    return node;
}

void scene_describe(const Scene *s, SceneSelKind kind, int index, char *buf, size_t n)
{
    buf[0] = 0;
    if (kind == SEL_OBJECT && index >= 0 && index < s->nobjects) {
        snprintf(buf, n, "%s", s->object[index].name);
    } else if (kind == SEL_NODE && index >= 0 && index < s->rig.nnodes) {
        int rocket = scene_rocket_of(s, index);
        if (rocket >= 0)
            snprintf(buf, n, "%s %d", _("Rocket"), rocket + 1);
        else
            snprintf(buf, n, "%s %d", _("Mass"), index + 1);
    } else if (kind == SEL_ROCKET && index >= 0 && index < s->rig.nrockets) {
        snprintf(buf, n, "%s %d", _("Rocket"), index + 1);
    } else if (kind == SEL_LINK && index >= 0 && index < s->rig.nlinks) {
        SceneLinkType type = s->rig.link[index].type;
        snprintf(buf, n, "%s %d",
                 type == LINK_STRUT       ? _("Spring")
                 : type == LINK_CONNECTOR ? _("Connector")
                                          : _("Thruster"),
                 index + 1);
    }
}

bool scene_cancel(Scene *s)
{
    bool had = s->from_kind != SEL_NONE || s->sel != SEL_NONE;
    if (s->from_kind != SEL_NONE)
        s->from_kind = SEL_NONE;
    else
        scene_select(s, SEL_NONE, -1);
    return had;
}
