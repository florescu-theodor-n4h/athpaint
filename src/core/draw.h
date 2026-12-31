/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_DRAW_H
#define ATH_DRAW_H

#include "image.h"

typedef enum { BRUSH_ROUND, BRUSH_SQUARE, BRUSH_SLASH, BRUSH_BACKSLASH, BRUSH_DIAMOND,
    BRUSH_RING, BRUSH_FLAT, BRUSH_TALL, BRUSH_SPECKLE, BRUSH_COUNT } BrushShape;
typedef enum { SHAPE_OUTLINE, SHAPE_BOTH, SHAPE_FILLED, SHAPE_COUNT } ShapeMode;
typedef enum {
    PAT_SOLID, PAT_CHECKER, PAT_BRICKS, PAT_HATCH, PAT_CARPET, PAT_TRIANGLE,
    PAT_XOR, PAT_MANDEL, PAT_DOODLE, PAT_COUNT
} Pattern;

typedef struct {
    int x, y;
} Point;

extern const char *const pattern_names[PAT_COUNT];

void draw_stamp(Image *img, int x, int y, int size, BrushShape shape, uint32_t color);
void draw_line(Image *img, Point a, Point b, int size, BrushShape shape, uint32_t color);
void draw_bezier(Image *img, const Point p[4], int size, uint32_t color);
void draw_polygon(Image *img, const Point *pts, int n, bool closed, ShapeMode mode,
                  int size, uint32_t line, uint32_t fill);
void draw_rectangle(Image *img, Point a, Point b, ShapeMode mode, int size,
                    uint32_t line, uint32_t fill);
void draw_ellipse(Image *img, Point a, Point b, ShapeMode mode, int size,
                  uint32_t line, uint32_t fill);
void draw_rounded(Image *img, Point a, Point b, ShapeMode mode, int size,
                  uint32_t line, uint32_t fill);
void draw_regular(Image *img, Point center, Point edge, int sides, double star_ratio,
                  ShapeMode mode, int size, uint32_t line, uint32_t fill);
void draw_gradient(Image *img, Point a, Point b, uint32_t from, uint32_t to, bool radial);
void draw_flood(Image *img, int x, int y, Pattern pat, uint32_t fg, uint32_t bg);
void draw_spray(Image *img, int x, int y, int radius, int dots, uint32_t *seed, uint32_t color);
void draw_replace_color(Image *img, int x, int y, int size, uint32_t from, uint32_t to);
void draw_text(Image *img, int x, int y, const char *text, int scale, uint32_t color);
int draw_text_width(const char *text, int scale);
bool pattern_at(Pattern pat, int x, int y);
Image *polygon_mask(const Point *pts, int n, Rect *bounds);

#endif
