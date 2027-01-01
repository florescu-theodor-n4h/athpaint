/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "render_gles.h"

#include <stdlib.h>
#include <string.h>

static const char *const zoom_vertex =
    "attribute vec2 p;\nvoid main() { gl_Position = vec4(p, 0.0, 1.0); }\n";

static const char *const zoom_fragment =
    GLES_HEAD
    "uniform sampler2D source, xmap, ymap;\n"
    "uniform vec2 view, used, origin;\n"
    "float index(vec4 v) { return floor(v.r * 255.0 + 0.5) + floor(v.g * 255.0 + 0.5) * 256.0; }\n"
    "void main() {\n"
    "    vec2 p = floor(gl_FragCoord.xy);\n"
    "    vec2 at = vec2(index(texture2D(xmap, vec2((p.x + 0.5) / view.x, 0.5))),\n"
    "                   index(texture2D(ymap, vec2((p.y + 0.5) / view.y, 0.5))));\n"
    "    vec4 s = texture2D(source, (at + 0.5) / used);\n"
    "    vec2 cell = floor((origin + p) / 8.0);\n"
    "    float back = mod(cell.x + cell.y, 2.0) > 0.5 ? 170.0 : 255.0;\n"
    "    float a = floor(s.a * 255.0 + 0.5);\n"
    "    vec3 v = floor(s.rgb * 255.0 + 0.5);\n"
    "    gl_FragColor = vec4(floor((v * a + back * (255.0 - a)) / 255.0 + 0.002) / 255.0, 1.0);\n"
    "}\n";

static struct {
    GLuint program, source, xmap, ymap;
    GLint view, used, origin;
    uint32_t *scratch;
    size_t capacity;
} zoom;

bool zoom_gles_open(void)
{
    zoom.program = gles_program(zoom_vertex, zoom_fragment);
    if (!zoom.program)
        return false;
    GLuint ids[3];
    glGenTextures(3, ids);
    zoom.source = ids[0];
    zoom.xmap = ids[1];
    zoom.ymap = ids[2];
    glUseProgram(zoom.program);
    glUniform1i(glGetUniformLocation(zoom.program, "source"), 0);
    glUniform1i(glGetUniformLocation(zoom.program, "xmap"), 1);
    glUniform1i(glGetUniformLocation(zoom.program, "ymap"), 2);
    zoom.view = glGetUniformLocation(zoom.program, "view");
    zoom.used = glGetUniformLocation(zoom.program, "used");
    zoom.origin = glGetUniformLocation(zoom.program, "origin");
    return true;
}

static uint32_t *scratch(size_t n)
{
    if (n > zoom.capacity) {
        uint32_t *grown = realloc(zoom.scratch, n * sizeof *grown);
        if (!grown)
            return NULL;
        zoom.scratch = grown;
        zoom.capacity = n;
    }
    return zoom.scratch;
}

static void upload_map(GLuint unit, GLuint id, const int *map, int n, uint32_t *buffer)
{
    for (int i = 0; i < n; i++)
        buffer[i] = 0xff000000u | (uint32_t)(map[i] - map[0]);
    glActiveTexture(unit);
    gles_texture(id, n, 1, buffer);
}

bool zoom_gles(Image *out, Rect vis, const Image *src, const int *cols, const int *rows)
{
    static const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    int left = cols[0], top = rows[0];
    int w = cols[vis.w - 1] - left + 1, h = rows[vis.h - 1] - top + 1;
    size_t longest = (size_t)(vis.w > vis.h ? vis.w : vis.h);
    size_t area = (size_t)w * (size_t)h, pixels = (size_t)vis.w * (size_t)vis.h;
    uint32_t *buffer = scratch(area > pixels ? area : pixels > longest ? pixels : longest);
    if (!buffer || w > 65536 || h > 65536 || !gles_target(vis.w, vis.h, false))
        return false;
    upload_map(GL_TEXTURE1, zoom.xmap, cols, vis.w, buffer);
    upload_map(GL_TEXTURE2, zoom.ymap, rows, vis.h, buffer);
    const uint32_t *from = src->px + (size_t)top * (size_t)src->w + left;
    if (w != src->w) {
        for (int y = 0; y < h; y++)
            memcpy(buffer + (size_t)y * (size_t)w, from + (size_t)y * (size_t)src->w,
                   (size_t)w * sizeof *buffer);
        from = buffer;
    }
    glActiveTexture(GL_TEXTURE0);
    gles_texture(zoom.source, w, h, from);
    glUseProgram(zoom.program);
    glUniform2f(zoom.view, (float)vis.w, (float)vis.h);
    glUniform2f(zoom.used, (float)w, (float)h);
    glUniform2f(zoom.origin, (float)vis.x, (float)vis.y);
    glDisable(GL_DEPTH_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (glGetError() != GL_NO_ERROR)
        return false;
    glReadPixels(0, 0, vis.w, vis.h, GL_RGBA, GL_UNSIGNED_BYTE, buffer);
    if (glGetError() != GL_NO_ERROR)
        return false;
    for (int y = 0; y < vis.h; y++)
        memcpy(out->px + (size_t)(vis.y + y) * (size_t)out->w + vis.x,
               buffer + (size_t)y * (size_t)vis.w, (size_t)vis.w * sizeof *buffer);
    return true;
}
