/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_ACCEL_H
#define ATH_ACCEL_H

#include "image.h"

#include <stddef.h>

#define ACCEL_ABI 3

enum { PRESENT_OFFSCREEN, PRESENT_WAYLAND, PRESENT_X11, PRESENT_DMABUF };

typedef struct {
    int platform;
    void *display;
    uintptr_t window;
    unsigned long visual;
} PresentTarget;

typedef struct {
    int w, h, factor;
    const Image *source;
    Rect vis;
    const int *cols, *rows;
    int origin_x, origin_y;
    bool unchanged;
    const Image *overlay;
    Image *capture;
} PresentFrame;

#define ACCEL_DMABUF_ABI 1

typedef struct {
    int abi;
    bool (*linear)(void);
    bool (*available)(void);
    bool (*begin)(const PresentTarget *target, int w, int h);
    bool (*end)(void);
    void (*close)(void);
} AccelDmabuf;

typedef struct {
    int abi;
    bool (*open)(int platform, const AccelDmabuf *dmabuf, char *info, size_t n);
    void (*close)(void);
    bool (*blend)(Image *dst, const Image *src, int opacity, int mode);
    bool (*triangles)(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                      int count);
    bool (*zoom)(Image *out, Rect vis, const Image *src, const int *cols, const int *rows);
    bool (*supports)(int platform);
    bool (*present)(const PresentTarget *target, const PresentFrame *frame);
    bool (*present_wait)(void);
    void (*present_stop)(void);
} AccelModule;

void accel_prefer(int platform);
bool accel_enable(char *info, size_t n);
void accel_disable(void);
bool accel_active(void);
unsigned accel_session(void);
bool accel_blend(Image *dst, const Image *src, int opacity, int mode);
bool accel_zoom(Image *out, Rect vis, const Image *src, const int *cols, const int *rows);
bool accel_supports(int platform);
bool accel_present(const PresentTarget *target, const PresentFrame *frame);
bool accel_present_wait(void);
void accel_present_stop(void);
bool accel_triangles(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                     int count);

#endif
