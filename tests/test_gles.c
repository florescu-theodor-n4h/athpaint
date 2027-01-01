/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "accel.h"
#include "check.h"
#include "layers.h"
#include "minigles.h"
#include "present.h"
#include "scene.h"
#include "view.h"
#include "zoom.h"

#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SKIPPED 77

static void test_symbols(void)
{
    static const char *const needed[] = {
        "eglGetDisplay", "eglInitialize", "eglCreateContext", "eglMakeCurrent",
        "eglGetProcAddress", "eglSwapBuffers", "glClear", "glDrawArrays", "glShaderSource",
        "glReadPixels", "glTexImage2D", "glBlendFuncSeparate",
    };
#ifdef EXPECT_MANUAL_LOAD
    CHECK(!minigles_has("glClear"));
    CHECK(glGetError() == 0);
#else
    CHECK(minigles_has("glClear"));
#endif
    CHECK(minigles_load());
    CHECK(minigles_load());
    for (size_t i = 0; i < sizeof needed / sizeof needed[0]; i++)
        CHECK(minigles_has(needed[i]));
    CHECK(!minigles_has("glNoSuchThing"));
}

static void make_gpu(const char *root, const char *card, const char *driver)
{
    char path[256], target[256];
    snprintf(path, sizeof path, "%s/%s", root, card);
    mkdir(path, 0700);
    snprintf(path, sizeof path, "%s/%s/device", root, card);
    mkdir(path, 0700);
    snprintf(path, sizeof path, "%s/%s/device/driver", root, card);
    snprintf(target, sizeof target, "../../bus/platform/drivers/%s", driver);
    unlink(path);
    CHECK(symlink(target, path) == 0);
}

static void test_drivers(void)
{
    mkdir("drm_plain", 0700);
    mkdir("drm_img", 0700);
    make_gpu("drm_plain", "card0", "i915");
    make_gpu("drm_img", "card0", "es_drm");
    make_gpu("drm_img", "renderD128", "pvrsrvkm");
    CHECK(!minigles_imagination("drm_plain"));
    CHECK(minigles_imagination("drm_img"));
    CHECK(!minigles_imagination("no_such_dir"));
    MiniglesChoice c[MINIGLES_CHOICES];
    CHECK(minigles_choices(true, c) == 1 && c[0].driver && !strcmp(c[0].driver, "es_drm"));
    CHECK(minigles_choices(false, c) == 2 && c[0].keep_environment && !c[1].keep_environment);
}

static uint32_t noise(uint32_t *seed)
{
    *seed = *seed * 1103515245u + 12345u;
    return *seed ^ *seed >> 13;
}

static int worst_channel(const Image *a, const Image *b)
{
    int worst = 0;
    for (size_t i = 0; i < (size_t)a->w * (size_t)a->h; i++)
        for (int shift = 0; shift < 32; shift += 8) {
            int d = (int)(a->px[i] >> shift & 255) - (int)(b->px[i] >> shift & 255);
            d = d < 0 ? -d : d;
            worst = d > worst ? d : worst;
        }
    return worst;
}

static void test_blend(void)
{
    char info[120];
    Image *src = img_new(320, 240, 0), *base = img_new(320, 240, 0);
    uint32_t seed = 7;
    for (int i = 0; i < 320 * 240; i++) {
        src->px[i] = noise(&seed);
        base->px[i] = noise(&seed) | 0xff000000u;
    }
    for (int mode = BLEND_NORMAL; mode <= BLEND_ADD; mode++) {
        Image *cpu = img_clone(base), *gpu = img_clone(base);
        accel_disable();
        blend_into(cpu, src, 70, (Blend)mode);
        CHECK(accel_enable(info, sizeof info));
        CHECK(accel_blend(gpu, src, 70, mode));
        CHECK(worst_channel(cpu, gpu) <= 2);
        img_free(cpu);
        img_free(gpu);
    }
    Image *small = img_clone(base);
    CHECK(!accel_blend(small, base, 100, BLEND_XOR));
    img_free(small);
    img_free(src);
    img_free(base);
}

static void test_zoom(void)
{
    char info[120];
    Image *src = img_new(400, 300, 0);
    uint32_t seed = 11;
    for (int i = 0; i < 400 * 300; i++)
        src->px[i] = noise(&seed);
    static const double zooms[] = {0.4, 1, 1.25, 7.3};
    for (size_t k = 0; k < sizeof zooms / sizeof zooms[0]; k++) {
        Image *cpu = img_new(520, 410, 0), *gpu = img_new(520, 410, 0);
        Rect vis = {20, 23, 450, 350};
        int ox = -31, oy = -17, cols[450], rows[350];
        if ((int)((vis.x + vis.w - ox) / zooms[k]) > src->w)
            vis.w = (int)(src->w * zooms[k]) + ox - vis.x;
        if ((int)((vis.y + vis.h - oy) / zooms[k]) > src->h)
            vis.h = (int)(src->h * zooms[k]) + oy - vis.y;
        accel_disable();
        zoom_blit(cpu, vis, src, ox, oy, zooms[k]);
        CHECK(accel_enable(info, sizeof info));
        zoom_map(cols, vis.w, vis.x - ox, zooms[k], src->w);
        zoom_map(rows, vis.h, vis.y - oy, zooms[k], src->h);
        if ((size_t)vis.w * (size_t)vis.h >= 65536) {
            CHECK(accel_zoom(gpu, vis, src, cols, rows));
            CHECK(worst_channel(cpu, gpu) == 0);
            zoom_blit(gpu, vis, src, ox, oy, zooms[k]);
            CHECK(worst_channel(cpu, gpu) == 0);
        }
        img_free(cpu);
        img_free(gpu);
    }
    img_free(src);
}

static void test_present(void)
{
    char info[120];
    setenv("ATHPAINT_DMABUF", "1", 1);
    accel_disable();
    CHECK(accel_enable(info, sizeof info));
    App app;
    CHECK(app_init(&app, 300, 200));
    uint32_t seed = 3;
    for (int i = 0; i < 300 * 200; i++)
        app.image->px[i] = noise(&seed);
    view_resize(&app, 420, 330);
    app.rulers = false;
    static const double zooms[] = {1, 1.25, 3};
    for (size_t k = 0; k < sizeof zooms / sizeof zooms[0]; k++) {
        app_zoom_to(&app, zooms[k], 100, 100);
        Image *cpu = img_new(420, 330, 0), *over = img_new(420, 330, 0);
        app.direct = false;
        view_render(&app, cpu);
        app.direct = true;
        view_render(&app, over);
        CHECK(app.layer.on && !img_get(over, app.layer.vis.x + 5, app.layer.vis.y + 5));
        for (int factor = 1; factor <= 2; factor++) {
            Image *shown = img_new(420 * factor, 330 * factor, 0);
            PresentTarget target = {PRESENT_OFFSCREEN, NULL, 0, 0};
            CHECK(present_canvas(&app, &target, over, factor, shown) && present_wait());
            size_t wrong = 0;
            for (int y = 0; y < shown->h; y++)
                for (int x = 0; x < shown->w; x++) {
                    uint32_t a = img_get(shown, x, y), b = img_get(cpu, x / factor, y / factor);
                    wrong += (a ^ b) & 0xffffffu ? 1 : 0;
                }
            CHECK(!wrong);
            img_free(shown);
        }
        PresentTarget shared = {PRESENT_DMABUF, NULL, 0, 0};
        Image *linear = img_new(420, 330, 0);
        if (present_canvas(&app, &shared, over, 1, linear)) {
            size_t wrong = 0;
            for (int i = 0; i < 420 * 330; i++)
                wrong += (linear->px[i] ^ cpu->px[i]) & 0xffffffu ? 1 : 0;
            CHECK(!wrong);
            printf("dmabuf frame matches the processor\n");
        } else {
            printf("no dmabuf buffers here\n");
        }
        img_free(linear);
        img_free(cpu);
        img_free(over);
    }
    app_free(&app);
    accel_disable();
}

static void test_scene(void)
{
    char info[120];
    Scene *s = scene_new();
    CHECK(scene_add_primitive(s, MESH_TORUS, (V3){0, 1, 0}) == 0);
    CHECK(scene_add_primitive(s, MESH_CUBE, (V3){1, 1, -2}) == 1);
    CHECK(scene_add_rocket(s, (V3){-3, 0, 0}) == 0);
    Image *cpu = img_new(480, 360, 0), *gpu = img_new(480, 360, 0);
    accel_disable();
    scene_render(s, cpu);
    CHECK(accel_enable(info, sizeof info));
    scene_render(s, gpu);
    size_t same = 0, total = 480 * 360;
    for (size_t i = 0; i < total; i++)
        same += cpu->px[i] == gpu->px[i];
    CHECK(same * 100 >= total * 98);
    img_free(cpu);
    img_free(gpu);
    scene_free(s);
    accel_disable();
    CHECK(!accel_active());
}

int main(int argc, char **argv)
{
    test_symbols();
    test_drivers();
    if (argc > 1) {
        CHECK(setenv("ATHPAINT_ACCEL_DIR", argv[1], 1) == 0);
        char info[120] = "";
        if (!accel_enable(info, sizeof info)) {
            fprintf(stderr, "skipped, no OpenGL ES: %s\n", info);
            return CHECK_RESULT() == EXIT_SUCCESS ? SKIPPED : EXIT_FAILURE;
        }
        printf("renderer: %s\n", info);
        test_blend();
        test_zoom();
        test_present();
        test_scene();
        CHECK(setenv("ATHPAINT_ACCEL_DIR", "no_such_dir", 1) == 0);
        CHECK(!accel_enable(info, sizeof info));
    }
    return CHECK_RESULT();
}
