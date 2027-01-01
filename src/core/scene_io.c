/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "scene_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COORD_LIMIT 1e7
#define MESH_LIMIT 500000

bool scene_save(const Scene *s, const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    const SceneCam *c = &s->cam;
    fprintf(f, "athscene 1\ncamera %.17g %.17g %.17g %.17g %.17g %.17g %d\n", c->yaw, c->pitch,
            c->dist, c->target.x, c->target.y, c->target.z, c->persp);
    fprintf(f, "env %d %d\n", s->gravity, s->ground);
    for (int i = 0; i < s->nobjects; i++) {
        const SceneObject *o = &s->object[i];
        fprintf(f, "object %d %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %lx %s\n",
                o->prim, o->pos.x, o->pos.y, o->pos.z, o->rot.x, o->rot.y, o->rot.z, o->scale.x,
                o->scale.y, o->scale.z, (unsigned long)o->color, o->name);
        if (o->prim >= 0)
            continue;
        fprintf(f, "mesh %d %d\n", o->mesh->nv, o->mesh->nf);
        for (int v = 0; v < o->mesh->nv; v++)
            fprintf(f, "v %.17g %.17g %.17g\n", o->mesh->v[v].x, o->mesh->v[v].y,
                    o->mesh->v[v].z);
        for (int k = 0; k < o->mesh->nf; k++)
            fprintf(f, "f %d %d %d\n", o->mesh->f[k].v[0], o->mesh->f[k].v[1],
                    o->mesh->f[k].v[2]);
    }
    for (int i = 0; i < s->rig.nnodes; i++) {
        const SceneNode *n = &s->rig.node[i];
        fprintf(f, "node %.17g %.17g %.17g %d %d %d\n", n->p.x, n->p.y, n->p.z, n->fixed,
                n->rocket, n->body);
    }
    for (int i = 0; i < s->rig.nlinks; i++) {
        const SceneLink *l = &s->rig.link[i];
        fprintf(f, "link %d %d %d %d %.17g %.17g\n", l->a, l->b, (int)l->type, l->key, l->rest,
                l->k);
    }
    for (int i = 0; i < s->rig.nrockets; i++) {
        const SceneRocket *r = &s->rig.rocket[i];
        fprintf(f, "rocket %d %d %.17g %.17g %d %d\n", r->bottom, r->top, r->fuel, r->tank,
                r->guided, r->target);
    }
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

static bool sane(const double *v, int n)
{
    for (int i = 0; i < n; i++)
        if (!isfinite(v[i]) || fabs(v[i]) > COORD_LIMIT)
            return false;
    return true;
}

static Mesh *read_mesh(FILE *f)
{
    char line[256];
    int nv, nf;
    if (!fgets(line, sizeof line, f) || sscanf(line, "mesh %d %d", &nv, &nf) != 2 || nv < 1 ||
        nf < 1 || nv > MESH_LIMIT || nf > MESH_LIMIT)
        return NULL;
    Mesh *m = calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->v = malloc((size_t)nv * sizeof *m->v);
    m->f = malloc((size_t)nf * sizeof *m->f);
    m->nv = nv;
    m->nf = nf;
    bool ok = m->v && m->f;
    for (int i = 0; ok && i < nv; i++) {
        double p[3];
        ok = fgets(line, sizeof line, f) && sscanf(line, "v %lf %lf %lf", p, p + 1, p + 2) == 3 &&
             sane(p, 3);
        if (ok)
            m->v[i] = vmake(p[0], p[1], p[2]);
    }
    for (int i = 0; ok && i < nf; i++) {
        int *t = m->f[i].v;
        ok = fgets(line, sizeof line, f) && sscanf(line, "f %d %d %d", t, t + 1, t + 2) == 3;
    }
    if (!ok || !mesh_valid(m)) {
        mesh_free(m);
        return NULL;
    }
    return m;
}

static bool read_object(Scene *s, FILE *f, const char *line)
{
    int prim, used = 0;
    double v[9];
    unsigned long color;
    if (sscanf(line, "object %d %lf %lf %lf %lf %lf %lf %lf %lf %lf %lx %n", &prim, v, v + 1,
               v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, &color, &used) != 11 ||
        !used || !sane(v, 9))
        return false;
    V3 pos = vmake(v[0], v[1], v[2]);
    int at;
    if (prim >= 0) {
        at = scene_add_primitive(s, (MeshPrim)prim, pos);
    } else {
        Mesh *m = read_mesh(f);
        at = m ? scene_add_mesh(s, m, "", pos) : -1;
        mesh_free(m);
    }
    if (at < 0)
        return false;
    SceneObject *o = &s->object[at];
    snprintf(o->name, sizeof o->name, "%.*s", (int)strcspn(line + used, "\r\n"), line + used);
    o->color = (uint32_t)color | 0xff000000u;
    scene_set_transform(s, at, pos, vmake(v[3], v[4], v[5]), vmake(v[6], v[7], v[8]));
    return true;
}

static bool read_line(Scene *s, FILE *f, const char *line)
{
    SceneRig *r = &s->rig;
    double v[6];
    int i[4];
    if (!strncmp(line, "object ", 7))
        return read_object(s, f, line);
    if (sscanf(line, "camera %lf %lf %lf %lf %lf %lf %d", v, v + 1, v + 2, v + 3, v + 4, v + 5,
               i) == 7) {
        if (!sane(v, 6) || v[2] < 1 || v[2] > 200)
            return false;
        s->cam = (SceneCam){v[0], fmax(-89, fmin(89, v[1])), v[2], {v[3], v[4], v[5]}, i[0] != 0};
        return true;
    }
    if (sscanf(line, "env %d %d", i, i + 1) == 2) {
        s->gravity = i[0] != 0;
        s->ground = i[1] != 0;
        return true;
    }
    i[2] = 0;
    if (sscanf(line, "node %lf %lf %lf %d %d %d", v, v + 1, v + 2, i, i + 1, i + 2) >= 5) {
        if (!sane(v, 3) || r->nnodes >= SCENE_MAX_NODES || i[2] < 0 || i[2] > s->nobjects ||
            (i[2] && (i[1] || scene_hook_of(s, i[2] - 1) >= 0)))
            return false;
        int at = r->nnodes++;
        r->node[at] = (SceneNode){
            .p = {v[0], v[1], v[2]}, .fixed = i[0] != 0, .rocket = i[1] != 0, .body = i[2]};
        if (i[2]) {
            V3 p = r->node[at].p;
            scene_fit_hook(s, at);
            r->node[at].p = p;
            scene_sync_bodies(s);
        }
        return true;
    }
    if (sscanf(line, "link %d %d %d %d %lf %lf", i, i + 1, i + 2, i + 3, v, v + 1) == 6) {
        if (!sane(v, 2) || v[0] < 0 || v[1] < 0 || v[1] > ROCKET_CONST * 2)
            return false;
        int at = scene_add_link(s, i[0], i[1], (SceneLinkType)i[2], i[3]);
        if (at < 0)
            return false;
        r->link[at].rest = v[0];
        r->link[at].k = v[1];
        return true;
    }
    if (sscanf(line, "rocket %d %d %lf %lf %d %d", i, i + 1, v, v + 1, i + 2, i + 3) == 6) {
        if (!sane(v, 2) || r->nrockets >= SCENE_MAX_ROCKETS || i[0] < 0 || i[1] < 0 ||
            i[0] >= r->nnodes || i[1] >= r->nnodes || i[0] == i[1] ||
            scene_rocket_of(s, i[0]) >= 0 || scene_rocket_of(s, i[1]) >= 0 ||
            !r->node[i[0]].rocket || !r->node[i[1]].rocket)
            return false;
        r->rocket[r->nrockets++] = (SceneRocket){
            .bottom = i[0], .top = i[1], .fuel = v[0], .tank = v[1], .guided = i[2] != 0,
            .target = i[3] >= 0 && i[3] < s->nobjects ? i[3] : -1};
        return true;
    }
    return line[0] == '\n' || line[0] == '\r';
}

bool scene_load(Scene *s, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    Scene *t = scene_new();
    char line[256];
    bool ok = t && fgets(line, sizeof line, f) && !strncmp(line, "athscene 1", 10);
    if (ok)
        t->ground = false;
    while (ok && fgets(line, sizeof line, f))
        ok = read_line(t, f, line);
    ok = ok && !ferror(f);
    fclose(f);
    if (ok) {
        scene_clear(s);
        memcpy(s->object, t->object, sizeof s->object);
        s->nobjects = t->nobjects;
        s->rig = t->rig;
        s->cam = t->cam;
        s->gravity = t->gravity;
        s->ground = t->ground;
        t->nobjects = 0;
    }
    scene_free(t);
    return ok;
}

Mesh *scene_merge(const Scene *s)
{
    int nv = 0, nf = 0;
    for (int i = 0; i < s->nobjects; i++) {
        nv += s->object[i].mesh->nv;
        nf += s->object[i].mesh->nf;
    }
    if (!nv || !nf)
        return NULL;
    Mesh *m = calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->v = malloc((size_t)nv * sizeof *m->v);
    m->f = malloc((size_t)nf * sizeof *m->f);
    if (!m->v || !m->f) {
        mesh_free(m);
        return NULL;
    }
    for (int i = 0; i < s->nobjects; i++) {
        const SceneObject *o = &s->object[i];
        memcpy(m->v + m->nv, o->world, (size_t)o->mesh->nv * sizeof *m->v);
        for (int k = 0; k < o->mesh->nf; k++)
            for (int c = 0; c < 3; c++)
                m->f[m->nf + k].v[c] = o->mesh->f[k].v[c] + m->nv;
        m->nv += o->mesh->nv;
        m->nf += o->mesh->nf;
    }
    return m;
}

bool scene_export_obj(const Scene *s, const char *path)
{
    Mesh *m = scene_merge(s);
    FILE *f = m ? fopen(path, "w") : NULL;
    if (!f) {
        mesh_free(m);
        return false;
    }
    for (int i = 0; i < m->nv; i++)
        fprintf(f, "v %.9g %.9g %.9g\n", m->v[i].x, m->v[i].y, m->v[i].z);
    for (int i = 0; i < m->nf; i++)
        fprintf(f, "f %d %d %d\n", m->f[i].v[0] + 1, m->f[i].v[1] + 1, m->f[i].v[2] + 1);
    mesh_free(m);
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}
