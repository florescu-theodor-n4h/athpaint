/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_APP_INTERNAL_H
#define ATH_APP_INTERNAL_H

#include "app.h"

extern const uint32_t ath_palette8[8];

void gs_init(GraphState *gs);
void gs_free(GraphState *gs);
void gs_forget_names(GraphState *gs);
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
void mesh_install(App *app, Mesh *m, const char *name);

void app_scene_open(App *app);
void scene_add(App *app, int prim);
void scene_op(App *app, SceneOp op);
void scene_select_tool(App *app, int tool);
void scene_file(App *app, SceneOp op, const char *path);
void scene_pointer_app(App *app, PointerPhase phase, Point p, int button, unsigned mods);
bool scene_tick(App *app, double seconds);
bool scene_key(App *app, int key);

bool app_writable(App *app);
void app_set_label(App *app, const char *label);
bool app_stack_begin(App *app);
void app_stack_end(App *app, const char *label);

#endif
