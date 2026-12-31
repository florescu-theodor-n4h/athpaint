/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_SYSGRAPH_H
#define ATH_SYSGRAPH_H

#include "graph.h"

#define GRAPH_NAME 32
#define SYS_MAX 400

typedef enum { SYS_FILES, SYS_PROCESSES, SYS_ROUTES, SYS_DEVICES } SysKind;

bool sys_graph(SysKind kind, const char *path, Graph *g, char (**names)[GRAPH_NAME]);

#endif
