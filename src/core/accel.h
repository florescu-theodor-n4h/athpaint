/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_ACCEL_H
#define ATH_ACCEL_H

#include "image.h"

#include <stddef.h>

#define ACCEL_ABI 1

typedef struct {
    int abi;
    bool (*open)(char *info, size_t n);
    void (*close)(void);
    bool (*blend)(Image *dst, const Image *src, int opacity, int mode);
    bool (*triangles)(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                      int count);
} AccelModule;

bool accel_enable(char *info, size_t n);
void accel_disable(void);
bool accel_active(void);
bool accel_blend(Image *dst, const Image *src, int opacity, int mode);
bool accel_triangles(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                     int count);

#endif
