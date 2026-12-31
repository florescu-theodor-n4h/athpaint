/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const graph_algo_names[GA_COUNT] = {
    "", "BFS", "DFS", "Dijkstra", "Prim", "Kruskal", "Components", "Strong", "Color", "Bipartite",
    "Topo", "Bridges", "Cuts",
};

const uint32_t ath_palette8[8] = {
    0xffaa0000, 0xff0000aa, 0xff00aa00, 0xffaa5500, 0xffaa00aa, 0xff00aaaa, 0xff555555, 0xffffff55,
};

void gs_reset_results(GraphState *gs)
{
    free(gs->vcolor);
    free(gs->ehi);
    free(gs->vlabel);
    gs->vcolor = NULL;
    gs->ehi = NULL;
    gs->vlabel = NULL;
    gs->algo = GA_NONE;
    gs->info[0] = 0;
}

void gs_init(GraphState *gs)
{
    memset(gs, 0, sizeof *gs);
    graph_init(&gs->g, false);
    gs->src = gs->dst = gs->edge_from = -1;
}

void gs_free(GraphState *gs)
{
    gs_reset_results(gs);
    gs_forget_names(gs);
    graph_free(&gs->g);
}

void gs_forget_names(GraphState *gs)
{
    free(gs->names);
    gs->names = NULL;
    gs->structure = false;
}

static bool alloc_results(GraphState *gs)
{
    gs_reset_results(gs);
    int n = gs->g.n, m = gs->g.m;
    gs->vcolor = malloc(((size_t)n + 1) * sizeof *gs->vcolor);
    gs->vlabel = malloc(((size_t)n + 1) * sizeof *gs->vlabel);
    gs->ehi = calloc((size_t)m + 1, sizeof *gs->ehi);
    if (!gs->vcolor || !gs->vlabel || !gs->ehi) {
        gs_reset_results(gs);
        return false;
    }
    for (int i = 0; i < n; i++)
        gs->vcolor[i] = gs->vlabel[i] = -1;
    return true;
}

void graph_pointer(App *app, PointerPhase phase, Point p, int button, unsigned mods)
{
    GraphState *gs = &app->gs;
    Graph *g = &gs->g;
    int hit = graph_nearest(g, p.x, p.y, 8);
    app->last = p;
    if (phase == PTR_DOWN) {
        if (button == 3) {
            if (hit >= 0) {
                graph_remove_vertex(g, hit);
                gs->src = gs->src == hit ? -1 : gs->src > hit ? gs->src - 1 : gs->src;
                gs->dst = gs->dst == hit ? -1 : gs->dst > hit ? gs->dst - 1 : gs->dst;
                gs_reset_results(gs);
                gs_forget_names(gs);
            }
            app->down = false;
            return;
        }
        if (hit >= 0) {
            gs->edge_from = hit;
        } else {
            gs->edge_from = -1;
            if (graph_add_vertex(g, p.x, p.y) >= 0) {
                gs_reset_results(gs);
                gs_forget_names(gs);
            } else {
                snprintf(app->message, sizeof app->message, "%s", _("Too many vertices"));
            }
        }
    } else if (phase == PTR_UP && gs->edge_from >= 0) {
        if (hit >= 0 && hit != gs->edge_from) {
            if (graph_add_edge(g, gs->edge_from, hit, -1) >= 0)
                gs_reset_results(gs);
        } else if (hit == gs->edge_from) {
            if (mods & MOD_SHIFT)
                gs->dst = hit;
            else
                gs->src = hit;
        }
        gs->edge_from = -1;
    }
}

void graph_toggle_directed(App *app)
{
    GraphState *gs = &app->gs;
    gs->g.directed = !gs->g.directed;
    gs_reset_results(gs);
}

static void mark_parents(const Graph *g, const int *parent, bool *ehi)
{
    for (int i = 0; i < g->m; i++) {
        int a = g->edges[i].a, b = g->edges[i].b;
        if (parent[b] == a || (!g->directed && parent[a] == b))
            ehi[i] = true;
    }
}

static void mark_path(const Graph *g, const int *path, int len, bool *ehi)
{
    for (int k = 0; k + 1 < len; k++)
        for (int i = 0; i < g->m; i++) {
            int a = g->edges[i].a, b = g->edges[i].b;
            if ((a == path[k] && b == path[k + 1]) ||
                (!g->directed && a == path[k + 1] && b == path[k])) {
                ehi[i] = true;
                break;
            }
        }
}

static void run(App *app, GraphAlgo algo, int *parent, int *order, double *dist, int *tmp,
                bool *flags)
{
    GraphState *gs = &app->gs;
    const Graph *g = &gs->g;
    int src = gs->src >= 0 ? gs->src : 0;
    char *info = gs->info;
    size_t cap = sizeof gs->info;
    switch (algo) {
    case GA_BFS: {
        int reached = graph_bfs(g, src, tmp, parent);
        for (int v = 0; v < g->n; v++) {
            gs->vlabel[v] = tmp[v];
            gs->vcolor[v] = tmp[v] >= 0 ? tmp[v] % 8 : -1;
        }
        mark_parents(g, parent, gs->ehi);
        snprintf(info, cap, _("BFS from %d: %d reached"), src, reached);
        break;
    }
    case GA_DFS: {
        int reached = graph_dfs(g, src, order, parent);
        for (int k = 0; k < reached; k++) {
            gs->vlabel[order[k]] = k;
            gs->vcolor[order[k]] = k % 8;
        }
        mark_parents(g, parent, gs->ehi);
        snprintf(info, cap, _("DFS from %d: %d reached"), src, reached);
        break;
    }
    case GA_DIJKSTRA: {
        graph_dijkstra(g, src, dist, parent);
        for (int v = 0; v < g->n; v++)
            if (dist[v] < INFINITY) {
                gs->vlabel[v] = (int)lround(dist[v]);
                gs->vcolor[v] = 0;
            }
        if (gs->dst >= 0 && dist[gs->dst] < INFINITY) {
            int len = graph_path(parent, src, gs->dst, order);
            mark_path(g, order, len, gs->ehi);
            for (int k = 0; k < len; k++)
                gs->vcolor[order[k]] = 1;
            snprintf(info, cap, _("Shortest %d to %d: %.1f"), src, gs->dst, dist[gs->dst]);
        } else if (gs->dst >= 0) {
            snprintf(info, cap, _("No path from %d to %d"), src, gs->dst);
        } else {
            mark_parents(g, parent, gs->ehi);
            snprintf(info, cap, "%s", _("Shortest path tree (Shift+click sets target)"));
        }
        break;
    }
    case GA_PRIM:
    case GA_KRUSKAL: {
        double w = algo == GA_PRIM ? graph_prim(g, flags) : graph_kruskal(g, flags);
        int count = 0;
        for (int i = 0; i < g->m; i++) {
            gs->ehi[i] = flags[i];
            count += flags[i];
        }
        snprintf(info, cap, _("MST weight %.1f, %d edges"), w, count);
        break;
    }
    case GA_COMPONENTS: {
        int k = graph_components(g, tmp);
        for (int v = 0; v < g->n; v++)
            gs->vcolor[v] = tmp[v] % 8;
        snprintf(info, cap, _("%d components"), k);
        break;
    }
    case GA_SCC: {
        int k = g->directed ? graph_scc(g, tmp) : graph_components(g, tmp);
        for (int v = 0; v < g->n; v++)
            gs->vcolor[v] = tmp[v] % 8;
        snprintf(info, cap, _("%d strong components"), k);
        break;
    }
    case GA_COLOR: {
        int k = graph_color(g, tmp);
        for (int v = 0; v < g->n; v++)
            gs->vcolor[v] = tmp[v] % 8;
        snprintf(info, cap, _("%d colors used"), k);
        break;
    }
    case GA_BIPARTITE: {
        bool ok = graph_bipartite(g, tmp);
        for (int v = 0; v < g->n && ok; v++)
            gs->vcolor[v] = tmp[v] ? 1 : 0;
        snprintf(info, cap, "%s", ok ? _("Bipartite") : _("Not bipartite"));
        break;
    }
    case GA_TOPO: {
        if (graph_toposort(g, order)) {
            for (int k = 0; k < g->n; k++) {
                gs->vlabel[order[k]] = k;
                gs->vcolor[order[k]] = 2;
            }
            snprintf(info, cap, "%s", _("Topological order found"));
        } else {
            snprintf(info, cap, "%s", _("Cycle found, no topological order"));
        }
        break;
    }
    case GA_BRIDGES: {
        int k = graph_bridges(g, flags);
        for (int i = 0; i < g->m; i++)
            gs->ehi[i] = flags[i];
        snprintf(info, cap, _("%d bridges"), k);
        break;
    }
    case GA_CUTS: {
        int k = graph_articulation(g, flags);
        for (int v = 0; v < g->n; v++)
            gs->vcolor[v] = flags[v] ? 0 : -1;
        snprintf(info, cap, _("%d cut vertices"), k);
        break;
    }
    default:
        break;
    }
}

void graph_algo(App *app, GraphAlgo algo)
{
    GraphState *gs = &app->gs;
    if (algo <= GA_NONE || algo >= GA_COUNT || gs->g.n == 0) {
        snprintf(app->message, sizeof app->message, "%s", _("Add vertices first"));
        return;
    }
    if (!alloc_results(gs)) {
        snprintf(app->message, sizeof app->message, "%s", _("Out of memory"));
        return;
    }
    size_t n = (size_t)gs->g.n + 1, m = (size_t)gs->g.m + 1;
    int *parent = malloc(n * sizeof *parent), *order = malloc(n * sizeof *order);
    int *tmp = malloc(n * sizeof *tmp);
    double *dist = malloc(n * sizeof *dist);
    bool *flags = calloc(n > m ? n : m, sizeof *flags);
    if (parent && order && tmp && dist && flags) {
        run(app, algo, parent, order, dist, tmp, flags);
        gs->algo = algo;
    } else {
        gs_reset_results(gs);
        snprintf(app->message, sizeof app->message, "%s", _("Out of memory"));
    }
    free(parent);
    free(order);
    free(tmp);
    free(dist);
    free(flags);
}

void graph_draw(const GraphState *gs, Image *dst, int ox, int oy, double zoom, bool markers)
{
    const Graph *g = &gs->g;
    for (int i = 0; i < g->m; i++) {
        Point a = {ox + (int)(g->pos[g->edges[i].a].x * zoom),
                   oy + (int)(g->pos[g->edges[i].a].y * zoom)};
        Point b = {ox + (int)(g->pos[g->edges[i].b].x * zoom),
                   oy + (int)(g->pos[g->edges[i].b].y * zoom)};
        bool hot = gs->ehi && gs->ehi[i];
        draw_line(dst, a, b, hot ? 3 : 1, BRUSH_ROUND, hot ? 0xffaa0000u : 0xff000000u);
        if (g->directed) {
            double dx = b.x - a.x, dy = b.y - a.y, len = hypot(dx, dy);
            if (len > 8) {
                double ux = dx / len, uy = dy / len;
                Point tip = {b.x - (int)lround(ux * 7), b.y - (int)lround(uy * 7)};
                Point l = {tip.x - (int)lround(ux * 6 - uy * 4), tip.y - (int)lround(uy * 6 + ux * 4)};
                Point r = {tip.x - (int)lround(ux * 6 + uy * 4), tip.y - (int)lround(uy * 6 - ux * 4)};
                draw_line(dst, tip, l, 1, BRUSH_SQUARE, 0xff000000u);
                draw_line(dst, tip, r, 1, BRUSH_SQUARE, 0xff000000u);
            }
        }
    }
    for (int i = 0; i < g->n; i++) {
        Point c = {ox + (int)(g->pos[i].x * zoom), oy + (int)(g->pos[i].y * zoom)};
        if (markers && i == gs->src)
            draw_stamp(dst, c.x, c.y, 19, BRUSH_ROUND, 0xffffff55u);
        if (markers && i == gs->dst)
            draw_stamp(dst, c.x, c.y, 19, BRUSH_ROUND, 0xff55ffffu);
        int color = gs->vcolor ? gs->vcolor[i] : -1;
        draw_stamp(dst, c.x, c.y, 13, BRUSH_ROUND, 0xff000000u);
        draw_stamp(dst, c.x, c.y, 9, BRUSH_ROUND, color >= 0 ? ath_palette8[color % 8] : 0xffffffffu);
        if (gs->names) {
            char text[GRAPH_NAME];
            snprintf(text, sizeof text, "%.14s", gs->names[i]);
            draw_text(dst, c.x - draw_text_width(text, 1) / 2, c.y + 9, text, 1, 0xff000000u);
        }
        if (gs->vlabel && gs->vlabel[i] >= 0) {
            char text[16];
            snprintf(text, sizeof text, "%d", gs->vlabel[i]);
            draw_text(dst, c.x + 8, c.y - 12, text, 1, 0xff0000aau);
        }
    }
}

void graph_stamp(App *app)
{
    if (!app_writable(app))
        return;
    if (app->gs.g.n == 0) {
        snprintf(app->message, sizeof app->message, "%s", _("Add vertices first"));
        return;
    }
    app_finish_pending(app);
    app_checkpoint(app);
    app_set_label(app, "Graph");
    graph_draw(&app->gs, app->image, 0, 0, 1, false);
    app_touch(app);
}
