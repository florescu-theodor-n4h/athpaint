/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "grab.h"
#include "wlr-screencopy-client-protocol.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

#define FORMAT_XBGR 0x34324258u
#define FORMAT_ABGR 0x34324241u

typedef struct {
    uint32_t format, width, height, stride, flags;
    bool described, ready, failed;
} Frame;

static void frame_buffer(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t format,
                         uint32_t width, uint32_t height, uint32_t stride)
{
    (void)f;
    Frame *frame = data;
    frame->format = format;
    frame->width = width;
    frame->height = height;
    frame->stride = stride;
    frame->described = true;
}

static void frame_flags(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t flags)
{
    (void)f;
    ((Frame *)data)->flags = flags;
}

static void frame_ready(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t hi, uint32_t lo,
                        uint32_t nsec)
{
    (void)f;
    (void)hi;
    (void)lo;
    (void)nsec;
    ((Frame *)data)->ready = true;
}

static void frame_failed(void *data, struct zwlr_screencopy_frame_v1 *f)
{
    (void)f;
    ((Frame *)data)->failed = true;
}

static const struct zwlr_screencopy_frame_v1_listener frame_listener = {
    .buffer = frame_buffer,
    .flags = frame_flags,
    .ready = frame_ready,
    .failed = frame_failed,
};

static Image *convert(const Frame *f, const unsigned char *data)
{
    bool swap = f->format == FORMAT_XBGR || f->format == FORMAT_ABGR;
    if (!swap && f->format != WL_SHM_FORMAT_XRGB8888 && f->format != WL_SHM_FORMAT_ARGB8888)
        return NULL;
    Image *img = img_new((int)f->width, (int)f->height, 0);
    for (uint32_t y = 0; img && y < f->height; y++) {
        uint32_t from = f->flags & 1 ? f->height - 1 - y : y;
        const uint32_t *row = (const uint32_t *)(data + (size_t)from * f->stride);
        for (uint32_t x = 0; x < f->width; x++) {
            uint32_t c = row[x];
            if (swap)
                c = (c & 0x0000ff00u) | (c >> 16 & 255) | (c & 255) << 16;
            img->px[(size_t)y * f->width + x] = c | 0xff000000u;
        }
    }
    return img;
}

bool grab_output(struct wl_display *display, struct wl_shm *shm,
                 struct zwlr_screencopy_manager_v1 *manager, struct wl_output *output,
                 Image **out)
{
    *out = NULL;
    if (!manager || !output)
        return false;
    Frame frame = {0};
    struct zwlr_screencopy_frame_v1 *request =
        zwlr_screencopy_manager_v1_capture_output(manager, 0, output);
    zwlr_screencopy_frame_v1_add_listener(request, &frame_listener, &frame);
    for (int i = 0; i < 100 && !frame.described && !frame.failed; i++)
        if (wl_display_roundtrip(display) < 0)
            break;
    size_t size = (size_t)frame.stride * frame.height;
    int fd = -1;
    void *data = MAP_FAILED;
    struct wl_buffer *buffer = NULL;
    if (frame.described && size && size < 1u << 29 && frame.stride >= frame.width * 4) {
        char name[64];
        snprintf(name, sizeof name, "/athpaint-grab-%ld", (long)getpid());
        fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd >= 0)
            shm_unlink(name);
        if (fd >= 0 && ftruncate(fd, (off_t)size) == 0)
            data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    if (data != MAP_FAILED) {
        struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
        buffer = wl_shm_pool_create_buffer(pool, 0, (int)frame.width, (int)frame.height,
                                           (int)frame.stride, frame.format);
        wl_shm_pool_destroy(pool);
        zwlr_screencopy_frame_v1_copy(request, buffer);
        for (int i = 0; i < 200 && !frame.ready && !frame.failed; i++)
            if (wl_display_roundtrip(display) < 0)
                break;
        if (frame.ready)
            *out = convert(&frame, data);
    }
    if (buffer)
        wl_buffer_destroy(buffer);
    zwlr_screencopy_frame_v1_destroy(request);
    if (data != MAP_FAILED)
        munmap(data, size);
    if (fd >= 0)
        close(fd);
    return *out != NULL;
}
