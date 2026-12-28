#ifndef ATH_DOCK_H
#define ATH_DOCK_H

#include "image.h"

typedef enum { DOCK_LEFT, DOCK_RIGHT, DOCK_TOP, DOCK_BOTTOM, DOCK_FLOAT } DockSide;

typedef struct {
    DockSide side;
    bool visible;
    int x, y;
} Dock;

typedef void (*DockSizer)(void *ctx, int panel, bool horizontal, int *w, int *h);

Rect dock_layout(const Dock *docks, int n, Rect area, DockSizer size, void *ctx, Rect *out);
DockSide dock_drop_side(Rect area, int x, int y);

#endif
