/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_GRAPH_H
#define ATH_GRAPH_H

#include "draw.h"

#include <stdbool.h>

#define GRAPH_MAX 4000000

typedef struct {
    int a, b;
    double w;
} GEdge;

typedef struct {
    int n, m, capn, capm;
    bool directed;
    Point *pos;
    GEdge *edges;
} Graph;

typedef struct {
    int n;
    int *off;
    int *to;
    int *eid;
} Adj;

typedef struct {
    int *parent;
    int *rank;
    int n;
} UnionFind;

typedef struct {
    double *key;
    int *val;
    int n, cap;
} Heap;

void graph_init(Graph *g, bool directed);
void graph_free(Graph *g);
void graph_clear(Graph *g);
int graph_add_vertex(Graph *g, int x, int y);
int graph_add_edge(Graph *g, int a, int b, double w);
int graph_add_edge_raw(Graph *g, int a, int b, double w);
bool graph_has_edge(const Graph *g, int a, int b);
void graph_remove_vertex(Graph *g, int v);
int graph_nearest(const Graph *g, int x, int y, int radius);
bool graph_adj_build(const Graph *g, Adj *adj, bool both_ways);
void graph_adj_free(Adj *adj);

bool uf_init(UnionFind *uf, int n);
void uf_free(UnionFind *uf);
int uf_find(UnionFind *uf, int x);
bool uf_union(UnionFind *uf, int a, int b);

bool heap_init(Heap *h);
void heap_free(Heap *h);
bool heap_push(Heap *h, double key, int val);
bool heap_pop(Heap *h, double *key, int *val);

int graph_bfs(const Graph *g, int src, int *dist, int *parent);
int graph_dfs(const Graph *g, int src, int *order, int *parent);
int graph_dijkstra(const Graph *g, int src, double *dist, int *parent);
int graph_path(const int *parent, int src, int dst, int *out);
double graph_kruskal(const Graph *g, bool *in_tree);
double graph_prim(const Graph *g, bool *in_tree);
int graph_components(const Graph *g, int *label);
bool graph_bipartite(const Graph *g, int *side);
int graph_color(const Graph *g, int *color);
bool graph_toposort(const Graph *g, int *order);
int graph_scc(const Graph *g, int *label);
int graph_bridges(const Graph *g, bool *is_bridge);
int graph_articulation(const Graph *g, bool *is_cut);

#endif
