/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_ACCEL_H
#define ATH_ACCEL_H

#include "image.h"

#include <stddef.h>

#define ACCEL_ABI 2

typedef struct {
    int abi;
    bool (*open)(char *info, size_t n);
    void (*close)(void);
    bool (*blend)(Image *dst, const Image *src, int opacity, int mode);
    bool (*triangles)(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                      int count);
    bool (*zoom)(Image *out, Rect vis, const Image *src, const int *cols, const int *rows);
} AccelModule;

bool accel_enable(char *info, size_t n);
void accel_disable(void);
bool accel_active(void);
unsigned accel_session(void);
bool accel_blend(Image *dst, const Image *src, int opacity, int mode);
bool accel_zoom(Image *out, Rect vis, const Image *src, const int *cols, const int *rows);
bool accel_triangles(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                     int count);

#endif
