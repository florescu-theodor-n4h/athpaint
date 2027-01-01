/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_CURSOR_H
#define ATH_CURSOR_H

#include <stdint.h>

#define CURSOR_SIZE 16

typedef enum {
    CUR_ARROW, CUR_CROSS, CUR_MOVE, CUR_TEXT, CUR_ZOOM, CUR_PICK, CUR_PENCIL, CUR_FILL,
    CUR_ERASER, CUR_RESIZE_H, CUR_RESIZE_V, CUR_RESIZE_D, CUR_COUNT
} CursorKind;

void cursor_hotspot(CursorKind kind, int *x, int *y);
int cursor_pixel(CursorKind kind, int x, int y);
void cursor_render(CursorKind kind, uint32_t out[CURSOR_SIZE * CURSOR_SIZE]);
void cursor_bits(CursorKind kind, unsigned char src[32], unsigned char mask[32]);
CursorKind cursor_for_tool(int tool);

#endif
