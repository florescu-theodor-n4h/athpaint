/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_SCENE_H
#define ATH_SCENE_H

#include "mesh.h"

#define SCENE_MAX_OBJECTS 64
#define SCENE_MAX_NODES 256
#define SCENE_MAX_LINKS 512
#define SCENE_MAX_ROCKETS 16
#define SCENE_MAX_SMOKE 1024
#define SCENE_UNIT 50.0
#define SCENE_RADIUS 7.0
#define SCENE_STEP_HZ 600

enum { SCENE_SHIFT = 1, SCENE_CTRL = 2 };
enum { SCENE_ROCKET_UP = 1, SCENE_ROCKET_LEFT = 2, SCENE_ROCKET_RIGHT = 4 };

typedef enum { SCENE_DOWN, SCENE_DRAG, SCENE_UP, SCENE_HOVER } ScenePhase;

typedef enum {
    STOOL_SELECT, STOOL_MOVE, STOOL_ROTATE, STOOL_SCALE, STOOL_NODE, STOOL_STRUT,
    STOOL_CONNECTOR, STOOL_THRUSTER, STOOL_ROCKET, STOOL_COUNT
} SceneTool;

typedef enum { SAXIS_FREE, SAXIS_X, SAXIS_Y, SAXIS_Z, SAXIS_COUNT } SceneAxis;

typedef enum { SEL_NONE, SEL_OBJECT, SEL_NODE, SEL_LINK, SEL_ROCKET } SceneSelKind;

typedef enum { LINK_STRUT, LINK_CONNECTOR, LINK_THRUSTER, LINK_ROCKET } SceneLinkType;

typedef struct {
    char name[32];
    int prim;
    Mesh *mesh;
    Bvh *bvh;
    V3 *world;
    int *edges;
    int nedges;
    V3 pos, rot, scale;
    uint32_t color;
} SceneObject;

typedef struct {
    V3 p, v;
    bool fixed, rocket;
    int body;
    double lift, radius;
} SceneNode;

typedef struct {
    int a, b;
    SceneLinkType type;
    int key;
    double rest, k;
} SceneLink;

typedef struct {
    int bottom, top;
    double fuel, tank;
    bool guided, hit;
    int target;
    V3 nozzle, nozzle_v;
    unsigned control;
} SceneRocket;

typedef struct {
    double yaw, pitch, dist;
    V3 target;
    bool persp;
} SceneCam;

typedef struct {
    int nnodes, nlinks, nrockets;
    SceneNode node[SCENE_MAX_NODES];
    SceneLink link[SCENE_MAX_LINKS];
    SceneRocket rocket[SCENE_MAX_ROCKETS];
} SceneRig;

typedef struct Scene {
    int nobjects;
    SceneObject object[SCENE_MAX_OBJECTS];
    SceneRig rig, saved;
    bool has_saved;

    SceneCam cam;
    SceneTool tool;
    SceneAxis axis;
    bool snap, gravity, ground, grid, follow, running, damping;
    int prim, action_key;

    SceneSelKind sel;
    int sel_index;
    const char *status;

    unsigned held;
    double clock, pending;
    V3 smoke[SCENE_MAX_SMOKE];
    int nsmoke, smoke_next;
    uint32_t seed;

    bool down, moved;
    int button, down_x, down_y, last_x, last_y;
    SceneSelKind from_kind, hover_kind;
    int from_index, hover_index;
    V3 grab, origin, origin_rot, origin_scale;

    float *zbuf;
    size_t zcap;
    double *proj;
    int projcap;
} Scene;

Scene *scene_new(void);
void scene_free(Scene *s);
void scene_clear(Scene *s);

int scene_add_primitive(Scene *s, MeshPrim prim, V3 pos);
int scene_add_mesh(Scene *s, const Mesh *m, const char *name, V3 pos);
void scene_set_transform(Scene *s, int object, V3 pos, V3 rot, V3 scale);
int scene_add_node(Scene *s, V3 pos);
int scene_add_link(Scene *s, int a, int b, SceneLinkType type, int key);
int scene_add_rocket(Scene *s, V3 base);
void scene_set_node(Scene *s, int node, V3 pos);
V3 scene_node_pos(const Scene *s, int node);
void scene_select(Scene *s, SceneSelKind kind, int index);
bool scene_delete(Scene *s);
bool scene_duplicate(Scene *s);
bool scene_toggle_fixed(Scene *s);
bool scene_toggle_guided(Scene *s);
void scene_center(Scene *s);

void scene_start(Scene *s);
void scene_stop(Scene *s);
void scene_reset(Scene *s);
bool scene_step(Scene *s, double seconds);
void scene_single_step(Scene *s);
void scene_action(Scene *s, int digit, bool held);
void scene_rocket_control(Scene *s, unsigned bits, bool held);
void scene_damp(Scene *s, bool held);

void scene_orbit(Scene *s, double dx, double dy);
void scene_pan(Scene *s, double dx, double dy, int w, int h);
void scene_zoom(Scene *s, double factor);
void scene_project(const Scene *s, int w, int h, V3 p, double *sx, double *sy, double *depth);
void scene_ray(const Scene *s, int w, int h, double sx, double sy, V3 *origin, V3 *dir);
bool scene_pick(const Scene *s, int w, int h, double sx, double sy, SceneSelKind *kind,
                int *index);
void scene_render(Scene *s, Image *dst);

bool scene_pointer(Scene *s, ScenePhase phase, int x, int y, int button, unsigned mods, int w,
                   int h);
const char *scene_tool_name(SceneTool tool);
void scene_describe(const Scene *s, SceneSelKind kind, int index, char *buf, size_t n);
bool scene_cancel(Scene *s);

bool scene_save(const Scene *s, const char *path);
bool scene_load(Scene *s, const char *path);
Mesh *scene_merge(const Scene *s);
bool scene_export_obj(const Scene *s, const char *path);

#endif
