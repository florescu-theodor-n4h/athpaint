/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_WL_GRAB_H
#define ATH_WL_GRAB_H

#include "image.h"

#include <wayland-client.h>

struct zwlr_screencopy_manager_v1;

bool grab_output(struct wl_display *display, struct wl_shm *shm,
                 struct zwlr_screencopy_manager_v1 *manager, struct wl_output *output,
                 Image **out);

#endif
