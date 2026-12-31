/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_RENDER_GLES_H
#define ATH_RENDER_GLES_H

#include "image.h"

#include <GLES2/gl2.h>

#define GLES_HEAD "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n" \
                  "#else\nprecision mediump float;\n#endif\n"

GLuint gles_program(const char *vertex, const char *fragment);
void gles_texture(GLuint id, int w, int h, const void *pixels);
bool gles_target(int w, int h, bool depth);

bool zoom_gles_open(void);
bool zoom_gles(Image *out, Rect vis, const Image *src, const int *cols, const int *rows);

#endif
