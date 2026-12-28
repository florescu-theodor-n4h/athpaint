/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_DOCK_H
#define ATH_DOCK_H

#include "image.h"

#define DOCK_BAND 56
#define DOCK_NEAR 24

typedef enum { DOCK_LEFT, DOCK_RIGHT, DOCK_TOP, DOCK_BOTTOM, DOCK_FLOAT } DockSide;

typedef struct {
    DockSide side;
    bool visible;
    int x, y;
    int order;
} Dock;

typedef void (*DockSizer)(void *ctx, int panel, bool horizontal, int *w, int *h);

Rect dock_layout(const Dock *docks, int n, Rect area, DockSizer size, void *ctx, Rect *out);
DockSide dock_drop_side(Rect area, int x, int y);
DockSide dock_pick_side(Rect area, Rect panel, int px, int py);
Rect dock_hint_rect(Rect area, DockSide side, int w, int h);

#endif
