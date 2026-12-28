/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "dock.h"

#include <stdlib.h>

#define DOCK_MAX 32

static int panels_on_side(const Dock *docks, int n, DockSide side, int *idx)
{
    int count = 0;
    for (int i = 0; i < n && count < DOCK_MAX; i++) {
        if (!docks[i].visible || docks[i].side != side)
            continue;
        int k = count++;
        while (k > 0 && docks[idx[k - 1]].order > docks[i].order) {
            idx[k] = idx[k - 1];
            k--;
        }
        idx[k] = i;
    }
    return count;
}

static void dock_side(const Dock *docks, int n, DockSide side, Rect *area, DockSizer size,
                      void *ctx, Rect *out)
{
    bool horizontal = side == DOCK_TOP || side == DOCK_BOTTOM;
    int idx[DOCK_MAX];
    int count = panels_on_side(docks, n, side, idx);
    int used = 0, thick = 0, along = 0;
    int limit = horizontal ? area->w : area->h;
    for (int k = 0; k < count; k++) {
        int i = idx[k], w, h;
        size(ctx, i, horizontal, &w, &h);
        int len = horizontal ? w : h, depth = horizontal ? h : w;
        if (along > 0 && along + len > limit) {
            used += thick;
            thick = 0;
            along = 0;
        }
        out[i] = (Rect){area->x + along, area->y + along, w, h};
        if (horizontal)
            out[i].y = side == DOCK_TOP ? area->y + used : area->y + area->h - used - h;
        else
            out[i].x = side == DOCK_LEFT ? area->x + used : area->x + area->w - used - w;
        along += len;
        if (depth > thick)
            thick = depth;
    }
    used += thick;
    if (side == DOCK_TOP)
        area->y += used;
    if (side == DOCK_LEFT)
        area->x += used;
    if (horizontal)
        area->h -= used;
    else
        area->w -= used;
    if (area->w < 1)
        area->w = 1;
    if (area->h < 1)
        area->h = 1;
}

Rect dock_layout(const Dock *docks, int n, Rect area, DockSizer size, void *ctx, Rect *out)
{
    Rect center = area;
    for (int i = 0; i < n; i++)
        out[i] = (Rect){0, 0, 0, 0};
    dock_side(docks, n, DOCK_TOP, &center, size, ctx, out);
    dock_side(docks, n, DOCK_BOTTOM, &center, size, ctx, out);
    dock_side(docks, n, DOCK_LEFT, &center, size, ctx, out);
    dock_side(docks, n, DOCK_RIGHT, &center, size, ctx, out);
    for (int i = 0; i < n; i++) {
        if (!docks[i].visible || docks[i].side != DOCK_FLOAT)
            continue;
        int w, h;
        size(ctx, i, false, &w, &h);
        int x = docks[i].x, y = docks[i].y;
        if (x > area.x + area.w - 20)
            x = area.x + area.w - 20;
        if (y > area.y + area.h - 14)
            y = area.y + area.h - 14;
        if (x < area.x)
            x = area.x;
        if (y < area.y)
            y = area.y;
        out[i] = (Rect){x, y, w, h};
    }
    return center;
}

DockSide dock_drop_side(Rect area, int x, int y)
{
    if (x < area.x + DOCK_BAND)
        return DOCK_LEFT;
    if (x >= area.x + area.w - DOCK_BAND)
        return DOCK_RIGHT;
    if (y < area.y + DOCK_BAND)
        return DOCK_TOP;
    if (y >= area.y + area.h - DOCK_BAND)
        return DOCK_BOTTOM;
    return DOCK_FLOAT;
}

DockSide dock_pick_side(Rect area, Rect panel, int px, int py)
{
    DockSide side = dock_drop_side(area, px, py);
    if (side != DOCK_FLOAT || panel.w <= 0 || panel.h <= 0)
        return side;
    if (abs(panel.x - area.x) <= DOCK_NEAR)
        return DOCK_LEFT;
    if (abs(panel.x + panel.w - area.x - area.w) <= DOCK_NEAR)
        return DOCK_RIGHT;
    if (abs(panel.y - area.y) <= DOCK_NEAR)
        return DOCK_TOP;
    if (abs(panel.y + panel.h - area.y - area.h) <= DOCK_NEAR)
        return DOCK_BOTTOM;
    return DOCK_FLOAT;
}

Rect dock_hint_rect(Rect area, DockSide side, int w, int h)
{
    switch (side) {
    case DOCK_LEFT:
        return (Rect){area.x, area.y, w, area.h};
    case DOCK_RIGHT:
        return (Rect){area.x + area.w - w, area.y, w, area.h};
    case DOCK_TOP:
        return (Rect){area.x, area.y, area.w, h};
    case DOCK_BOTTOM:
        return (Rect){area.x, area.y + area.h - h, area.w, h};
    default:
        return (Rect){0, 0, 0, 0};
    }
}
