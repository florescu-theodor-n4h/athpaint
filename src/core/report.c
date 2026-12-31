/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "report.h"
#include "app_internal.h"
#include "scene_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROWS 200

void report_forest(const GraphState *gs, int *parent, int *order)
{
    const Graph *g = &gs->g;
    bool marked = false;
    for (int i = 0; gs->ehi && i < g->m; i++)
        marked = marked || gs->ehi[i];
    bool *seen = calloc((size_t)g->n + 1, sizeof *seen);
    int *stack = malloc(((size_t)g->n + 1) * sizeof *stack);
    Adj adj = {0};
    if (!seen || !stack || !graph_adj_build(g, &adj, !g->directed)) {
        for (int i = 0; i < g->n; i++) {
            parent[i] = -1;
            order[i] = i;
        }
        free(seen);
        free(stack);
        return;
    }
    int count = 0;
    for (int pass = -1; pass < 2 * g->n; pass++) {
        int root = pass < 0 ? gs->src : pass % g->n;
        if (root < 0 || root >= g->n || seen[root])
            continue;
        bool child = false;
        for (int i = 0; pass >= 0 && pass < g->n && i < g->m; i++)
            child = child || (g->edges[i].b == root && (!marked || gs->ehi[i]) && g->directed);
        if (child)
            continue;
        int top = 0;
        parent[root] = -1;
        stack[top++] = root;
        while (top) {
            int v = stack[--top];
            if (seen[v])
                continue;
            seen[v] = true;
            order[count++] = v;
            for (int k = adj.off[v + 1] - 1; k >= adj.off[v]; k--) {
                int to = adj.to[k];
                if (!seen[to] && (!marked || gs->ehi[adj.eid[k]])) {
                    parent[to] = v;
                    stack[top++] = to;
                }
            }
        }
    }
    graph_adj_free(&adj);
    free(seen);
    free(stack);
}

void report_layout(const GraphState *gs, int w, int h, Point *pos)
{
    int n = gs->g.n;
    int *parent = malloc(((size_t)n + 1) * sizeof *parent);
    int *order = malloc(((size_t)n + 1) * sizeof *order);
    int *depth = calloc((size_t)n + 1, sizeof *depth);
    int *kids = calloc((size_t)n + 1, sizeof *kids);
    double *x = calloc((size_t)n + 1, sizeof *x);
    double *low = malloc(((size_t)n + 1) * sizeof *low);
    double *high = malloc(((size_t)n + 1) * sizeof *high);
    if (parent && order && depth && kids && x && low && high) {
        report_forest(gs, parent, order);
        int deepest = 0, leaves = 0;
        for (int i = 0; i < n; i++) {
            int v = order[i];
            if (parent[v] >= 0) {
                depth[v] = depth[parent[v]] + 1;
                kids[parent[v]]++;
                deepest = depth[v] > deepest ? depth[v] : deepest;
            }
            low[v] = INFINITY;
            high[v] = -INFINITY;
        }
        for (int i = 0; i < n; i++)
            if (!kids[order[i]])
                x[order[i]] = leaves++;
        for (int i = n - 1; i >= 0; i--) {
            int v = order[i], up = parent[v];
            if (kids[v])
                x[v] = (low[v] + high[v]) / 2;
            if (up >= 0) {
                low[up] = fmin(low[up], x[v]);
                high[up] = fmax(high[up], x[v]);
            }
        }
        double step = leaves > 1 ? fmin(90, (w - 60.0) / (leaves - 1)) : 0;
        double fall = deepest ? fmin(64, (h - 60.0) / deepest) : 0;
        double left = (w - step * (leaves - 1)) / 2;
        for (int v = 0; v < n; v++)
            pos[v] = (Point){(int)(left + x[v] * step), (int)(30 + depth[v] * fall)};
    }
    free(parent);
    free(order);
    free(depth);
    free(kids);
    free(x);
    free(low);
    free(high);
}

static void vertex_name(const GraphState *gs, int v, char *out, size_t n)
{
    if (gs->names)
        snprintf(out, n, "%s", gs->names[v]);
    else
        snprintf(out, n, "%d", v);
}

void report_draw_tree(const GraphState *gs, Image *dst)
{
    int n = gs->g.n;
    int *parent = malloc(((size_t)n + 1) * sizeof *parent);
    int *order = malloc(((size_t)n + 1) * sizeof *order);
    Point *pos = malloc(((size_t)n + 1) * sizeof *pos);
    if (parent && order && pos) {
        report_forest(gs, parent, order);
        report_layout(gs, dst->w, dst->h, pos);
        for (int v = 0; v < n; v++)
            if (parent[v] >= 0)
                draw_line(dst, pos[parent[v]], pos[v], 1, BRUSH_ROUND, 0xff000000u);
        for (int v = 0; v < n; v++) {
            int color = gs->vcolor && gs->vcolor[v] >= 0 ? gs->vcolor[v] % 8 : 1;
            draw_stamp(dst, pos[v].x, pos[v].y, 13, BRUSH_ROUND, 0xff000000u);
            draw_stamp(dst, pos[v].x, pos[v].y, 9, BRUSH_ROUND, ath_palette8[color]);
            char name[GRAPH_NAME];
            vertex_name(gs, v, name, sizeof name);
            name[14] = 0;
            draw_text(dst, pos[v].x - draw_text_width(name, 1) / 2, pos[v].y + 9, name, 1,
                      0xff0000aau);
        }
    }
    free(parent);
    free(order);
    free(pos);
}

bool report_scene(const struct Scene *s, int w, int h, Graph *g, char (**names)[GRAPH_NAME])
{
    if (!s || s->rig.nnodes < 1)
        return false;
    char(*list)[GRAPH_NAME] = calloc((size_t)s->rig.nnodes, GRAPH_NAME);
    if (!list)
        return false;
    double lo[3] = {INFINITY, INFINITY, INFINITY}, hi[3] = {-INFINITY, -INFINITY, -INFINITY};
    for (int i = 0; i < s->rig.nnodes; i++) {
        const double p[3] = {s->rig.node[i].p.x, s->rig.node[i].p.y, s->rig.node[i].p.z};
        for (int k = 0; k < 3; k++) {
            lo[k] = fmin(lo[k], p[k]);
            hi[k] = fmax(hi[k], p[k]);
        }
    }
    int up = hi[1] - lo[1] >= hi[2] - lo[2] ? 1 : 2;
    double span = fmax(fmax(hi[0] - lo[0], hi[up] - lo[up]), 1e-6);
    double scale = (fmin(w, h) - 60.0) / span;
    bool ok = true;
    for (int i = 0; ok && i < s->rig.nnodes; i++) {
        const SceneNode *node = &s->rig.node[i];
        double across = node->p.x - lo[0], tall = (up == 1 ? node->p.y : node->p.z) - lo[up];
        ok = graph_add_vertex(g, 30 + (int)(across * scale), h - 30 - (int)(tall * scale)) >= 0;
        if (node->body > 0 && node->body <= s->nobjects)
            snprintf(list[i], GRAPH_NAME, "%.*s", GRAPH_NAME - 1, s->object[node->body - 1].name);
        else
            snprintf(list[i], GRAPH_NAME, node->fixed ? _("Pin %d") : _("Joint %d"), i);
    }
    for (int i = 0; ok && i < s->rig.nlinks; i++) {
        const SceneLink *l = &s->rig.link[i];
        V3 d = vsub(s->rig.node[l->a].p, s->rig.node[l->b].p);
        if (!graph_has_edge(g, l->a, l->b))
            ok = graph_add_edge(g, l->a, l->b, floor(sqrt(vdot(d, d)) * 10 + 0.5) / 10) >= 0;
    }
    if (ok)
        *names = list;
    else
        free(list);
    return ok;
}

static void put(FILE *f, const char *s)
{
    for (; *s; s++) {
        if (*s == '$')
            fputc('$', f);
        fputc(*s == '"' ? '\'' : *s == '\\' ? '/' : *s, f);
    }
}

static void line(FILE *f, const char *s)
{
    put(f, s);
    fputc('\n', f);
}

static void heading(FILE *f, const char *s)
{
    fputs("\n$FG,RED$", f);
    put(f, s);
    fputs("$FG$\n", f);
}

static void link(FILE *f, const char *label, const char *target)
{
    fputs("$LK,\"[", f);
    put(f, label);
    fprintf(f, "]\",A=\"cmd:%s\"$  ", target);
}

static void weak(FILE *f, const GraphState *gs)
{
    const Graph *g = &gs->g;
    bool *bridge = calloc((size_t)g->m + 1, sizeof *bridge);
    bool *cut = calloc((size_t)g->n + 1, sizeof *cut);
    if (bridge && cut && !g->directed) {
        int bridges = graph_bridges(g, bridge), cuts = graph_articulation(g, cut);
        heading(f, _("Weak spots"));
        if (!bridges && !cuts)
            line(f, _("None: no single edge or vertex splits it."));
        char a[GRAPH_NAME], b[GRAPH_NAME], text[96];
        for (int i = 0, shown = 0; i < g->m && shown < ROWS; i++)
            if (bridge[i]) {
                vertex_name(gs, g->edges[i].a, a, sizeof a);
                vertex_name(gs, g->edges[i].b, b, sizeof b);
                snprintf(text, sizeof text, _("Only link: %s - %s"), a, b);
                line(f, text);
                shown++;
            }
        for (int v = 0, shown = 0; v < g->n && shown < ROWS; v++)
            if (cut[v]) {
                vertex_name(gs, v, a, sizeof a);
                snprintf(text, sizeof text, _("Weak joint: %s"), a);
                line(f, text);
                shown++;
            }
    }
    free(bridge);
    free(cut);
}

static void vertices(FILE *f, const GraphState *gs)
{
    const Graph *g = &gs->g;
    int *degree = calloc((size_t)g->n + 1, sizeof *degree);
    if (!degree)
        return;
    for (int i = 0; i < g->m; i++) {
        degree[g->edges[i].a]++;
        degree[g->edges[i].b]++;
    }
    heading(f, _("Vertices"));
    fprintf(f, "%4s  %-24s ", "#", "");
    put(f, _("Links"));
    fputs("  ", f);
    line(f, _("Value"));
    for (int v = 0; v < g->n && v < ROWS; v++) {
        char name[GRAPH_NAME];
        vertex_name(gs, v, name, sizeof name);
        fprintf(f, "%4d  ", v);
        put(f, name);
        for (size_t pad = strlen(name); pad < 24; pad++)
            fputc(' ', f);
        fprintf(f, " %5d", degree[v]);
        if (gs->vlabel && gs->vlabel[v] >= 0)
            fprintf(f, "  %5d", gs->vlabel[v]);
        else if (gs->vcolor && gs->vcolor[v] >= 0)
            fprintf(f, "  %5d", gs->vcolor[v]);
        fputc('\n', f);
    }
    free(degree);
}

static void tree(FILE *f, const GraphState *gs)
{
    int n = gs->g.n;
    int *parent = malloc(((size_t)n + 1) * sizeof *parent);
    int *order = malloc(((size_t)n + 1) * sizeof *order);
    int *depth = calloc((size_t)n + 1, sizeof *depth);
    if (parent && order && depth) {
        report_forest(gs, parent, order);
        heading(f, _("Tree"));
        for (int i = 0; i < n && i < ROWS; i++) {
            int v = order[i];
            depth[v] = parent[v] < 0 ? 0 : depth[parent[v]] + 1;
            for (int d = 0; d < depth[v] && d < 20; d++)
                fputs(d + 1 == depth[v] ? "+- " : "   ", f);
            char name[GRAPH_NAME];
            vertex_name(gs, v, name, sizeof name);
            line(f, name);
        }
    }
    free(parent);
    free(order);
    free(depth);
}

char *report_text(const App *app, size_t *len)
{
    const GraphState *gs = &app->gs;
    const Graph *g = &gs->g;
    char *text = NULL;
    FILE *f = open_memstream(&text, len);
    if (!f)
        return NULL;
    fputs("$WW,1$$FG,BLUE$$TX+CX,\"", f);
    put(f, _("Graph report"));
    fputs("\"$$FG$\n\n", f);
    int *label = malloc(((size_t)g->n + 1) * sizeof *label);
    int parts = label && g->n ? graph_components(g, label) : 0;
    free(label);
    char row[160];
    snprintf(row, sizeof row, _("%d vertices, %d edges, %d pieces"), g->n, g->m, parts);
    line(f, row);
    line(f, g->directed ? _("Edges have a direction.") : _("Edges go both ways."));
    if (!g->directed) {
        snprintf(row, sizeof row, _("Independent cycles: %d"), g->m - g->n + parts);
        line(f, row);
    }
    if (gs->structure) {
        snprintf(row, sizeof row, _("Maxwell count: %d (above 0 it can flex)"),
                 3 * g->n - g->m - 6);
        line(f, row);
    }
    if (gs->info[0])
        line(f, gs->info);
    fputc('\n', f);
    link(f, _("Draw tree on new layer"), "tree");
    link(f, _("Draw graph on new layer"), "draw");
    link(f, _("Save report"), "report");
    link(f, _("Back to painting"), "paint");
    fputc('\n', f);
    for (int i = GA_BFS; i < GA_COUNT; i++) {
        char target[16];
        snprintf(target, sizeof target, "algo:%d", i);
        link(f, _(graph_algo_names[i]), target);
    }
    fputc('\n', f);
    weak(f, gs);
    tree(f, gs);
    vertices(f, gs);
    if (g->n > ROWS) {
        snprintf(row, sizeof row, _("%d more not shown"), g->n - ROWS);
        line(f, row);
    }
    if (fclose(f) != 0) {
        free(text);
        return NULL;
    }
    return text;
}
