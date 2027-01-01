/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "accel.h"
#include "minigles.h"
#include "render_gles.h"

#include <GLES2/gl2.h>

#include <math.h>
#include <stdlib.h>

#define HEAD "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n" \
             "#else\nprecision mediump float;\n#endif\n"

static const char *const blend_vertex =
    "attribute vec2 p;\nvarying vec2 uv;\n"
    "void main() { uv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }\n";

static const char *const blend_fragment =
    HEAD
    "uniform sampler2D under, over;\nuniform float opacity;\nuniform int mode;\n"
    "varying vec2 uv;\n"
    "void main() {\n"
    "    vec4 d = texture2D(under, uv), s = texture2D(over, uv);\n"
    "    float sa = s.a * opacity;\n"
    "    float ra = sa + d.a * (1.0 - sa);\n"
    "    if (sa <= 0.0 || ra <= 0.0) { gl_FragColor = d; return; }\n"
    "    vec3 b = s.rgb;\n"
    "    if (mode == 1) b = d.rgb * s.rgb;\n"
    "    if (mode == 2) b = d.rgb + s.rgb - d.rgb * s.rgb;\n"
    "    if (mode == 3) b = min(d.rgb + s.rgb, vec3(1.0));\n"
    "    vec3 mixed = (1.0 - d.a) * s.rgb + d.a * b;\n"
    "    vec3 c = (sa * mixed + d.a * d.rgb * (1.0 - sa)) / ra;\n"
    "    gl_FragColor = floor(vec4(c, ra) * 255.0 + 0.5) / 255.0;\n"
    "}\n";

static const char *const mesh_vertex =
    "attribute vec3 p;\nattribute vec4 c;\nuniform vec2 size;\nuniform vec2 range;\n"
    "varying vec4 color;\nvarying float depth;\n"
    "void main() {\n"
    "    color = c;\n    depth = (p.z - range.x) * range.y;\n"
    "    gl_Position = vec4(p.xy / size * 2.0 - 1.0, 1.0 - 2.0 * depth, 1.0);\n"
    "}\n";

static const char *const color_fragment =
    HEAD "varying vec4 color;\nvoid main() { gl_FragColor = color; }\n";

static const char *const depth_fragment =
    HEAD
    "varying float depth;\n"
    "void main() {\n"
    "    float v = floor(clamp(depth, 0.0, 1.0) * 65535.0 + 0.5);\n"
    "    float high = floor(v / 256.0);\n"
    "    gl_FragColor = vec4(high / 255.0, (v - high * 256.0) / 255.0, 0.0, 1.0);\n"
    "}\n";

static struct {
    GLuint blend, color, depth;
    GLuint frame, output, depth_buffer, under, over;
    GLint limit;
} gl;

static GLuint shader(GLenum kind, const char *source)
{
    GLuint id = glCreateShader(kind);
    GLint ok = 0;
    glShaderSource(id, 1, &source, NULL);
    glCompileShader(id);
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    return ok ? id : 0;
}

static GLuint program(const char *vertex, const char *fragment)
{
    GLuint v = shader(GL_VERTEX_SHADER, vertex), f = shader(GL_FRAGMENT_SHADER, fragment);
    GLuint id = glCreateProgram();
    GLint ok = 0;
    if (v && f) {
        glAttachShader(id, v);
        glAttachShader(id, f);
        glBindAttribLocation(id, 0, "p");
        glBindAttribLocation(id, 1, "c");
        glLinkProgram(id);
        glGetProgramiv(id, GL_LINK_STATUS, &ok);
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return ok ? id : 0;
}

static void texture(GLuint id, int w, int h, const void *pixels)
{
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

static bool module_open(int platform, const AccelDmabuf *dmabuf, char *info, size_t n)
{
    present_gles_use_dmabuf(dmabuf);
    present_gles_prepare(platform);
    if (!minigles_context_create(info, n))
        return false;
    gl.blend = program(blend_vertex, blend_fragment);
    gl.color = program(mesh_vertex, color_fragment);
    gl.depth = program(mesh_vertex, depth_fragment);
    GLuint ids[3];
    glGenTextures(3, ids);
    gl.output = ids[0];
    gl.under = ids[1];
    gl.over = ids[2];
    glGenFramebuffers(1, &gl.frame);
    glGenRenderbuffers(1, &gl.depth_buffer);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &gl.limit);
    if (gl.blend && gl.color && gl.depth && zoom_gles_open())
        return true;
    minigles_context_destroy();
    return false;
}

GLuint gles_program(const char *vertex, const char *fragment)
{
    return program(vertex, fragment);
}

void gles_texture(GLuint id, int w, int h, const void *pixels)
{
    texture(id, w, h, pixels);
}

static bool target(int w, int h, bool depth);

bool gles_target(int w, int h, bool depth)
{
    return target(w, h, depth);
}

static void module_close(void)
{
    present_gles_stop();
    minigles_context_destroy();
}

static bool target(int w, int h, bool depth)
{
    if (w > gl.limit || h > gl.limit || !minigles_context_current())
        return false;
    while (glGetError() != GL_NO_ERROR)
        ;
    texture(gl.output, w, h, NULL);
    glBindFramebuffer(GL_FRAMEBUFFER, gl.frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl.output, 0);
    if (depth) {
        glBindRenderbuffer(GL_RENDERBUFFER, gl.depth_buffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                              depth ? gl.depth_buffer : 0);
    glViewport(0, 0, w, h);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glDisable(GL_DITHER);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static bool module_blend(Image *dst, const Image *src, int opacity, int mode)
{
    static const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    if (mode < 0 || mode > 3 || dst->w != src->w || dst->h != src->h ||
        !target(dst->w, dst->h, false))
        return false;
    glActiveTexture(GL_TEXTURE0);
    texture(gl.under, dst->w, dst->h, dst->px);
    glActiveTexture(GL_TEXTURE1);
    texture(gl.over, src->w, src->h, src->px);
    glUseProgram(gl.blend);
    glUniform1i(glGetUniformLocation(gl.blend, "under"), 0);
    glUniform1i(glGetUniformLocation(gl.blend, "over"), 1);
    glUniform1i(glGetUniformLocation(gl.blend, "mode"), mode);
    glUniform1f(glGetUniformLocation(gl.blend, "opacity"),
                (float)(opacity < 0 ? 0 : opacity > 100 ? 100 : opacity) / 100.0f);
    glDisable(GL_DEPTH_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glActiveTexture(GL_TEXTURE0);
    if (glGetError() != GL_NO_ERROR)
        return false;
    glReadPixels(0, 0, dst->w, dst->h, GL_RGBA, GL_UNSIGNED_BYTE, dst->px);
    return glGetError() == GL_NO_ERROR;
}

static void pass(GLuint id, int w, int h, const float *xyz, const unsigned char *rgba, int count,
                 float low, float scale)
{
    glUseProgram(id);
    glUniform2f(glGetUniformLocation(id, "size"), (float)w, (float)h);
    glUniform2f(glGetUniformLocation(id, "range"), low, scale);
    glClearColor(0, 0, 0, 0);
    glClearDepthf(1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, xyz);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, rgba);
    glDrawArrays(GL_TRIANGLES, 0, count);
}

static bool module_triangles(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors,
                             int count)
{
    if (count < 1 || count > 1 << 22 || !target(dst->w, dst->h, true))
        return false;
    size_t vertices = (size_t)count * 3, pixels = (size_t)dst->w * (size_t)dst->h;
    unsigned char *rgba = malloc(vertices * 4);
    uint32_t *back = malloc(pixels * sizeof *back);
    bool ok = rgba && back;
    float low = 0, high = 0;
    for (size_t i = 0; ok && i < vertices; i++) {
        float z = xyz[i * 3 + 2];
        low = !i || z < low ? z : low;
        high = !i || z > high ? z : high;
        uint32_t c = colors[i / 3];
        for (int k = 0; k < 4; k++)
            rgba[i * 4 + (size_t)k] = (unsigned char)(c >> (8 * k));
    }
    if (ok) {
        float margin = fmaxf((high - low) * 0.01f, 1e-6f);
        low -= margin;
        float span = high + margin - low;
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        pass(gl.color, dst->w, dst->h, xyz, rgba, (int)vertices, low, 1.0f / span);
        glReadPixels(0, 0, dst->w, dst->h, GL_RGBA, GL_UNSIGNED_BYTE, back);
        ok = glGetError() == GL_NO_ERROR;
        if (ok && zbuf) {
            uint32_t *codes = malloc(pixels * sizeof *codes);
            ok = codes != NULL;
            if (ok) {
                pass(gl.depth, dst->w, dst->h, xyz, rgba, (int)vertices, low, 1.0f / span);
                glReadPixels(0, 0, dst->w, dst->h, GL_RGBA, GL_UNSIGNED_BYTE, codes);
                ok = glGetError() == GL_NO_ERROR;
            }
            for (size_t i = 0; ok && i < pixels; i++)
                if (codes[i] >> 24)
                    zbuf[i] = low + span * (float)((codes[i] & 255) * 256 + (codes[i] >> 8 & 255)) /
                                        65535.0f;
            free(codes);
        }
        for (size_t i = 0; ok && i < pixels; i++)
            if (back[i] >> 24)
                dst->px[i] = back[i];
        glDisable(GL_DEPTH_TEST);
    }
    free(rgba);
    free(back);
    return ok;
}

const AccelModule athpaint_accel = {
    ACCEL_ABI, module_open, module_close, module_blend, module_triangles, zoom_gles,
    present_gles_supports, present_gles, present_gles_wait, present_gles_stop,
};
