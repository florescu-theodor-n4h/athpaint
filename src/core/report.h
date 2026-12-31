/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_REPORT_H
#define ATH_REPORT_H

#include "app.h"

#define REPORT_PAGE "graph:report"

void report_forest(const GraphState *gs, int *parent, int *order);
void report_layout(const GraphState *gs, int w, int h, Point *pos);
void report_draw_tree(const GraphState *gs, Image *dst);
bool report_scene(const struct Scene *s, int w, int h, Graph *g, char (**names)[GRAPH_NAME]);
char *report_text(const App *app, size_t *len);

#endif
