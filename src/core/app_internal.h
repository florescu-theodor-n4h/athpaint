/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_APP_INTERNAL_H
#define ATH_APP_INTERNAL_H

#include "app.h"

extern const uint32_t ath_palette8[8];

void gs_init(GraphState *gs);
void gs_free(GraphState *gs);
void gs_reset_results(GraphState *gs);
void graph_pointer(App *app, PointerPhase phase, Point p, int button, unsigned mods);
void graph_algo(App *app, GraphAlgo algo);
void graph_stamp(App *app);
void graph_toggle_directed(App *app);

void ms_init(MeshState *ms);
void ms_free(MeshState *ms);
void mesh_pointer(App *app, PointerPhase phase, Point p, int button, unsigned mods);
void mesh_op(App *app, MeshOp op);
void mesh_prim(App *app, int prim);
bool mesh_import(App *app, const char *path);

bool app_writable(App *app);
void app_set_label(App *app, const char *label);
bool app_stack_begin(App *app);
void app_stack_end(App *app, const char *label);

#endif
