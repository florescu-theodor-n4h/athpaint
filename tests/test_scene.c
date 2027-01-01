/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "scene.h"

#include <math.h>
#include <string.h>

#define W 640
#define H 480

static void run(Scene *s, double seconds)
{
    for (int i = 0; i < (int)(seconds * 60); i++)
        scene_step(s, 1.0 / 60);
}

static void click(Scene *s, int x, int y)
{
    scene_pointer(s, SCENE_DOWN, x, y, 1, 0, W, H);
    scene_pointer(s, SCENE_UP, x, y, 1, 0, W, H);
}

static void screen_of(const Scene *s, V3 p, int *x, int *y)
{
    double sx, sy, d;
    scene_project(s, W, H, p, &sx, &sy, &d);
    *x = (int)lround(sx);
    *y = (int)lround(sy);
}

static void test_camera(void)
{
    Scene *s = scene_new();
    for (int persp = 0; persp < 2; persp++) {
        s->cam.persp = persp;
        V3 p = {1.5, 2, -0.5}, o, d;
        double sx, sy, depth;
        scene_project(s, W, H, p, &sx, &sy, &depth);
        scene_ray(s, W, H, sx, sy, &o, &d);
        V3 w = {p.x - o.x, p.y - o.y, p.z - o.z};
        double t = w.x * d.x + w.y * d.y + w.z * d.z;
        CHECK(hypot(hypot(w.x - d.x * t, w.y - d.y * t), w.z - d.z * t) < 1e-6);
        double ux, uy;
        scene_project(s, W, H, (V3){1.5, 3, -0.5}, &ux, &uy, &depth);
        CHECK(uy < sy);
    }
    double x0, y0, x1, y1, d;
    scene_project(s, W, H, (V3){0, 0, 0}, &x0, &y0, &d);
    scene_pan(s, 30, 10, W, H);
    scene_project(s, W, H, (V3){0, 0, 0}, &x1, &y1, &d);
    CHECK(x1 > x0 && y1 > y0);
    scene_free(s);
}

static void test_objects(void)
{
    Scene *s = scene_new();
    Image *img = img_new(W, H, 0);
    int a = scene_add_primitive(s, MESH_CUBE, (V3){0, 1, 0});
    CHECK(a == 0);
    CHECK(scene_add_primitive(s, MESH_TORUS, (V3){4, 1, 0}) == 1);
    scene_render(s, img);
    int x, y;
    screen_of(s, (V3){0, 1, 0}, &x, &y);
    CHECK(img->px[y * W + x] != 0);
    SceneSelKind kind;
    int index;
    CHECK(scene_pick(s, W, H, x, y, &kind, &index) && kind == SEL_OBJECT && index == 0);
    s->tool = STOOL_MOVE;
    s->axis = SAXIS_X;
    scene_pointer(s, SCENE_DOWN, x, y, 1, 0, W, H);
    scene_pointer(s, SCENE_DRAG, x + 90, y + 20, 1, 0, W, H);
    scene_pointer(s, SCENE_UP, x + 90, y + 20, 1, 0, W, H);
    CHECK(s->object[0].pos.x > 0.4);
    CHECK(s->object[0].pos.y == 1 && s->object[0].pos.z == 0);
    CHECK(fabs(s->object[0].pos.x * 4 - round(s->object[0].pos.x * 4)) < 1e-9);
    s->tool = STOOL_ROTATE;
    s->axis = SAXIS_FREE;
    screen_of(s, s->object[0].pos, &x, &y);
    scene_pointer(s, SCENE_DOWN, x, y, 1, 0, W, H);
    scene_pointer(s, SCENE_UP, x + 60, y, 1, 0, W, H);
    CHECK(s->object[0].rot.y == 30);
    s->tool = STOOL_SCALE;
    scene_pointer(s, SCENE_DOWN, x, y, 1, 0, W, H);
    scene_pointer(s, SCENE_UP, x, y - 70, 1, 0, W, H);
    CHECK(s->object[0].scale.x > 1.5 && s->object[0].scale.x == s->object[0].scale.z);
    double yaw = s->cam.yaw;
    scene_pointer(s, SCENE_DOWN, 5, 5, 3, 0, W, H);
    scene_pointer(s, SCENE_UP, 45, 5, 3, 0, W, H);
    CHECK(s->cam.yaw == yaw + 20);
    CHECK(scene_duplicate(s) && s->nobjects == 3 && s->sel_index == 2);
    Mesh *m = scene_merge(s);
    CHECK(m && mesh_valid(m));
    CHECK(m->nf == s->object[0].mesh->nf * 2 + s->object[1].mesh->nf);
    CHECK(scene_delete(s) && s->nobjects == 2);
    CHECK(scene_add_mesh(s, m, "Imported part", (V3){0, 5, 0}) == 2);
    mesh_free(m);
    CHECK(scene_export_obj(s, "scene_test.obj"));
    scene_add_node(s, (V3){0, 2, 0});
    scene_add_node(s, (V3){1, 2, 0});
    CHECK(scene_add_link(s, 0, 1, LINK_STRUT, 1) == 0);
    CHECK(scene_add_link(s, 1, 0, LINK_STRUT, 1) < 0);
    scene_add_rocket(s, (V3){3, 0, 0});
    CHECK(scene_save(s, "scene_test.txt"));
    Scene *t = scene_new();
    CHECK(scene_load(t, "scene_test.txt"));
    CHECK(t->nobjects == 3 && t->rig.nnodes == 4 && t->rig.nlinks == 2 && t->rig.nrockets == 1);
    CHECK(!strcmp(t->object[2].name, "Imported part"));
    CHECK(t->object[2].mesh->nf == s->object[2].mesh->nf);
    CHECK(t->object[0].rot.y == 30);
    CHECK(t->rig.link[0].rest == s->rig.link[0].rest);
    FILE *f = fopen("scene_bad.txt", "w");
    fputs("athscene 1\nnode 0 0 0 0 0\nlink 0 7 0 1 5 5\n", f);
    fclose(f);
    CHECK(!scene_load(t, "scene_bad.txt"));
    CHECK(t->nobjects == 3);
    CHECK(!scene_load(t, "does_not_exist"));
    remove("scene_test.obj");
    remove("scene_test.txt");
    remove("scene_bad.txt");
    scene_free(t);
    img_free(img);
    scene_free(s);
}

static void test_struts(void)
{
    Scene *s = scene_new();
    s->gravity = false;
    scene_add_node(s, (V3){0, 3, 0});
    scene_add_node(s, (V3){2, 3, 0});
    scene_add_link(s, 0, 1, LINK_STRUT, 1);
    CHECK(s->rig.link[0].rest == 100 && s->rig.link[0].k == 250);
    s->rig.node[1].p.x += 20;
    scene_start(s);
    double low = 1e9, high = 0;
    for (int i = 0; i < 120; i++) {
        scene_step(s, 1.0 / 60);
        double d = s->rig.node[1].p.x - s->rig.node[0].p.x;
        low = fmin(low, d);
        high = fmax(high, d);
    }
    CHECK(low > 75 && low < 85 && high > 115 && high < 121);
    CHECK(fabs((s->rig.node[0].p.x + s->rig.node[1].p.x) / 2 - 60) < 0.1);
    scene_damp(s, true);
    run(s, 10);
    CHECK(fabs(s->rig.node[1].p.x - s->rig.node[0].p.x - 100) < 1);
    scene_reset(s);
    CHECK(!s->running && s->rig.node[1].p.x == 120);
    scene_free(s);
}

static void test_ground_and_anchor(void)
{
    Scene *s = scene_new();
    scene_add_node(s, (V3){0, 4, 0});
    scene_add_node(s, (V3){3, 4, 0});
    scene_add_node(s, (V3){3, 2, 0});
    scene_add_link(s, 1, 2, LINK_STRUT, 1);
    scene_select(s, SEL_NODE, 0);
    CHECK(scene_toggle_fixed(s));
    scene_start(s);
    run(s, 40);
    CHECK(s->rig.node[0].p.y == 200);
    CHECK(fabs(s->rig.node[2].p.y - SCENE_RADIUS) < 0.5);
    for (int i = 0; i < 3; i++)
        CHECK(isfinite(s->rig.node[i].p.y) && s->rig.node[i].p.y >= SCENE_RADIUS - 1e-9);
    scene_free(s);
}

static void test_thruster_connector(void)
{
    Scene *s = scene_new();
    s->gravity = false;
    s->ground = false;
    scene_add_node(s, (V3){0, 0, 0});
    scene_add_node(s, (V3){1, 0, 0});
    scene_add_node(s, (V3){3, 0, 0});
    scene_action(s, 3, true);
    scene_action(s, 3, false);
    CHECK(s->action_key == 3);
    scene_add_link(s, 0, 1, LINK_THRUSTER, 3);
    scene_add_link(s, 1, 2, LINK_CONNECTOR, 4);
    CHECK(s->rig.link[0].k == 0);
    scene_start(s);
    run(s, 0.5);
    CHECK(fabs(s->rig.node[0].p.x) < 1e-9);
    scene_action(s, 3, true);
    run(s, 0.5);
    CHECK(s->rig.node[0].p.x > 50);
    scene_action(s, 4, true);
    run(s, 0.1);
    CHECK(s->rig.nlinks == 1);
    scene_reset(s);
    CHECK(s->rig.nlinks == 2);
    scene_free(s);
}

static void test_collision(void)
{
    Scene *s = scene_new();
    s->gravity = false;
    scene_add_node(s, (V3){0, 3, 0});
    scene_add_node(s, (V3){0.1, 3, 0});
    scene_start(s);
    run(s, 1);
    CHECK(s->rig.node[1].p.x - s->rig.node[0].p.x >= 2 * SCENE_RADIUS - 0.5);
    CHECK(isfinite(s->rig.node[1].p.x));
    scene_free(s);
}

static void test_rocket(void)
{
    Scene *s = scene_new();
    Image *img = img_new(W, H, 0);
    CHECK(scene_add_rocket(s, (V3){0, 0, 0}) == 0);
    double base = s->rig.node[0].p.y;
    scene_start(s);
    run(s, 1);
    CHECK(fabs(s->rig.node[0].p.y - base) < 1);
    scene_rocket_control(s, SCENE_ROCKET_UP, true);
    run(s, 4);
    CHECK(s->rig.node[0].p.y > base + 150);
    CHECK(fabs(s->rig.node[0].p.x) < 1e-6);
    CHECK(fabs(s->rig.node[1].p.y - s->rig.node[0].p.y - 40) < 1);
    CHECK(fabs(s->rig.rocket[0].fuel - 16) < 0.05);
    CHECK(s->nsmoke > 0);
    scene_render(s, img);
    scene_rocket_control(s, SCENE_ROCKET_UP, false);
    scene_rocket_control(s, SCENE_ROCKET_LEFT, true);
    run(s, 0.5);
    CHECK(s->rig.node[1].p.x > s->rig.node[0].p.x + 1);
    scene_rocket_control(s, SCENE_ROCKET_LEFT, false);
    s->rig.rocket[0].fuel = 0.1;
    scene_rocket_control(s, SCENE_ROCKET_UP, true);
    run(s, 1);
    CHECK(s->rig.rocket[0].fuel == 0);
    scene_reset(s);
    CHECK(s->rig.node[0].p.y == base && s->rig.rocket[0].fuel == 20 && !s->nsmoke);
    s->gravity = false;
    scene_add_primitive(s, MESH_SPHERE, (V3){-4, 8, 0});
    scene_select(s, SEL_ROCKET, 0);
    CHECK(scene_toggle_guided(s) && s->rig.rocket[0].target == 0);
    scene_start(s);
    run(s, 10);
    CHECK(s->rig.rocket[0].hit);
    img_free(img);
    scene_free(s);
}

static void test_determinism_and_tools(void)
{
    Scene *a = scene_new(), *b = scene_new();
    Scene *both[2] = {a, b};
    for (int k = 0; k < 2; k++) {
        Scene *s = both[k];
        s->cam = (SceneCam){0, 0, 14, {0, 2, 0}, false};
        s->tool = STOOL_NODE;
        int x, y, u, v;
        screen_of(s, (V3){-1, 2, 0}, &x, &y);
        screen_of(s, (V3){1, 3, 0}, &u, &v);
        click(s, x, y);
        click(s, u, v);
        CHECK(s->rig.nnodes == 2);
        CHECK(scene_node_pos(s, 0).x == -1 && scene_node_pos(s, 0).y == 2);
        s->tool = STOOL_STRUT;
        scene_pointer(s, SCENE_DOWN, x, y, 1, 0, W, H);
        scene_pointer(s, SCENE_DRAG, (x + u) / 2, (y + v) / 2, 1, 0, W, H);
        scene_pointer(s, SCENE_UP, u, v, 1, 0, W, H);
        CHECK(s->rig.nlinks == 1 && s->sel == SEL_LINK);
        s->tool = STOOL_ROCKET;
        screen_of(s, (V3){3, 1, 0}, &x, &y);
        click(s, x, y);
        CHECK(s->rig.nrockets == 1);
        scene_start(s);
        scene_rocket_control(s, SCENE_ROCKET_RIGHT, true);
    }
    run(a, 3);
    for (int i = 0; i < 90; i++)
        scene_step(b, 1.0 / 30);
    for (int i = 0; i < a->rig.nnodes; i++) {
        CHECK(fabs(a->rig.node[i].p.x - b->rig.node[i].p.x) < 1e-9);
        CHECK(fabs(a->rig.node[i].p.y - b->rig.node[i].p.y) < 1e-9);
    }
    scene_stop(a);
    CHECK(!scene_step(a, 1));
    scene_single_step(a);
    CHECK(!a->running);
    Image *tiny = img_new(1, 1, 0), *wide = img_new(2000, 60, 0);
    a->cam.dist = 1;
    a->cam.persp = true;
    scene_add_primitive(a, MESH_CUBE, (V3){0, 0, 0});
    scene_render(a, tiny);
    scene_render(a, wide);
    img_free(tiny);
    img_free(wide);
    scene_free(a);
    scene_free(b);
}

static size_t count_color(const Image *img, uint32_t color)
{
    size_t n = 0;
    for (size_t i = 0; i < (size_t)img->w * (size_t)img->h; i++)
        n += img->px[i] == color;
    return n;
}

static void test_depth(void)
{
    Scene *s = scene_new();
    s->cam = (SceneCam){0, 0, 14, {0, 2, 0}, true};
    s->grid = false;
    Image *img = img_new(W, H, 0);
    V3 eye, dir;
    scene_ray(s, W, H, W / 2.0, H / 2.0, &eye, &dir);
    double near_z = dir.z > 0 ? -1 : 1;
    CHECK(scene_add_rocket(s, (V3){0, 1.6, -4 * near_z}) == 0);
    scene_render(s, img);
    size_t alone = count_color(img, 0xffccccd4u);
    CHECK(alone > 20);
    CHECK(scene_add_primitive(s, MESH_CUBE, (V3){0, 2, 0}) == 0);
    scene_set_transform(s, 0, (V3){0, 2, 0}, (V3){0, 0, 0}, (V3){2, 2, 0.5});
    scene_select(s, SEL_NONE, -1);
    scene_render(s, img);
    size_t first = count_color(img, 0xffccccd4u);
    scene_set_node(s, 0, (V3){0, 1.6, 4 * near_z});
    scene_render(s, img);
    size_t second = count_color(img, 0xffccccd4u);
    CHECK((first == 0) != (second == 0));
    img_free(img);
    scene_free(s);
}

static void drag_from_to(Scene *s, int x, int y, int u, int v)
{
    scene_pointer(s, SCENE_DOWN, x, y, 1, 0, W, H);
    scene_pointer(s, SCENE_DRAG, u, v, 1, 0, W, H);
    scene_pointer(s, SCENE_UP, u, v, 1, 0, W, H);
}

static void test_towing(void)
{
    Scene *s = scene_new();
    s->cam = (SceneCam){0, 0, 20, {0, 3, 0}, false};
    s->gravity = false;
    CHECK(scene_add_primitive(s, MESH_SPHERE, (V3){-3, 3, 0}) == 0);
    CHECK(scene_add_rocket(s, (V3){3, 2, 0}) == 0);
    int x, y, u, v;
    screen_of(s, (V3){-3, 3, 0}, &x, &y);
    screen_of(s, (V3){3, 2.4, 0}, &u, &v);
    s->tool = STOOL_STRUT;
    CHECK(scene_pointer(s, SCENE_HOVER, x, y, 0, 0, W, H));
    CHECK(s->hover_kind == SEL_OBJECT);
    CHECK(!scene_pointer(s, SCENE_HOVER, x, y, 0, 0, W, H));
    click(s, x, y);
    CHECK(s->from_kind == SEL_OBJECT && s->rig.nnodes == 2);
    CHECK(scene_cancel(s) && s->from_kind == SEL_NONE);
    click(s, x, y);
    click(s, u, v);
    CHECK(s->rig.nlinks == 2 && s->rig.nnodes == 3 && s->from_kind == SEL_NONE);
    CHECK(s->rig.node[2].body == 1);

    double start = s->object[0].pos.x, rocket_y = scene_node_pos(s, 0).y;
    scene_start(s);
    scene_rocket_control(s, SCENE_ROCKET_UP, true);
    run(s, 4);
    CHECK(scene_node_pos(s, 0).y > rocket_y + 1);
    CHECK(s->object[0].pos.x > start + 0.2 || s->object[0].pos.y > 3.5);
    CHECK(fabs(s->object[0].pos.y - scene_node_pos(s, 2).y) < 1e-9);
    scene_reset(s);
    CHECK(fabs(s->object[0].pos.x - start) < 1e-9);

    CHECK(scene_save(s, "tow.ascene"));
    Scene *back = scene_new();
    CHECK(scene_load(back, "tow.ascene"));
    CHECK(back->rig.nnodes == 3 && back->rig.node[2].body == 1 && back->rig.node[2].radius > 10);
    scene_free(back);

    CHECK(scene_add_primitive(s, MESH_CUBE, (V3){-3, 7, 0}) == 1);
    screen_of(s, (V3){-3, 7, 0}, &u, &v);
    screen_of(s, (V3){-3, 3, 0}, &x, &y);
    s->tool = STOOL_CONNECTOR;
    drag_from_to(s, x, y, u, v);
    CHECK(s->rig.nnodes == 4 && s->rig.nlinks == 3);
    scene_select(s, SEL_OBJECT, 0);
    CHECK(scene_delete(s));
    CHECK(s->nobjects == 1 && s->rig.nnodes == 3 && s->rig.nlinks == 1);
    CHECK(s->rig.node[2].body == 1);
    scene_free(s);
}

int main(void)
{
    test_depth();
    test_towing();
    test_camera();
    test_objects();
    test_struts();
    test_ground_and_anchor();
    test_thruster_connector();
    test_collision();
    test_rocket();
    test_determinism_and_tools();
    return CHECK_RESULT();
}
