/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "graph.h"
#include "pixgraph.h"

#include <math.h>
#include <stdlib.h>

static void edges(Graph *g, int n, const int (*list)[2], int m)
{
    for (int i = 0; i < n; i++)
        graph_add_vertex(g, i * 10, 0);
    for (int i = 0; i < m; i++)
        graph_add_edge(g, list[i][0], list[i][1], 1);
}

static void test_basics(void)
{
    Graph g;
    graph_init(&g, false);
    for (int i = 0; i < 4; i++)
        graph_add_vertex(&g, i * 3, i * 4);
    CHECK(graph_add_edge(&g, 0, 1, -1) == 0);
    CHECK(fabs(g.edges[0].w - 5.0) < 1e-9);
    CHECK(graph_add_edge(&g, 1, 0, 1) == -1 && graph_add_edge(&g, 2, 2, 1) == -1);
    CHECK(graph_add_edge(&g, 1, 2, 1) >= 0 && graph_add_edge(&g, 2, 3, 1) >= 0);
    CHECK(graph_nearest(&g, 4, 5, 3) == 1 && graph_nearest(&g, 100, 100, 3) == -1);
    graph_remove_vertex(&g, 1);
    CHECK(g.n == 3 && g.m == 1 && g.edges[0].a == 1 && g.edges[0].b == 2);
    graph_free(&g);

    Heap h;
    CHECK(heap_init(&h));
    for (int i = 0; i < 100; i++)
        heap_push(&h, (i * 37) % 101, i);
    double last = -1, key;
    int val;
    for (int i = 0; i < 100; i++) {
        CHECK(heap_pop(&h, &key, &val) && key >= last);
        last = key;
    }
    CHECK(!heap_pop(&h, &key, &val));
    heap_free(&h);

    UnionFind uf;
    CHECK(uf_init(&uf, 5));
    CHECK(uf_union(&uf, 0, 1) && uf_union(&uf, 1, 2) && !uf_union(&uf, 0, 2));
    CHECK(uf_find(&uf, 0) == uf_find(&uf, 2) && uf_find(&uf, 3) != uf_find(&uf, 0));
    uf_free(&uf);
}

static void test_traversal(void)
{
    static const int list[][2] = {{0, 1}, {0, 2}, {1, 3}, {2, 3}, {3, 4}};
    Graph g;
    graph_init(&g, false);
    edges(&g, 6, list, 5);
    int dist[6], parent[6], order[6], path[6];
    CHECK(graph_bfs(&g, 0, dist, parent) == 5);
    CHECK(dist[3] == 2 && dist[4] == 3 && dist[5] == -1);
    CHECK(graph_dfs(&g, 0, order, parent) == 5 && order[0] == 0);
    double d[6];
    g.edges[1].w = 10;
    CHECK(graph_dijkstra(&g, 0, d, parent) == 5);
    CHECK(fabs(d[4] - 3) < 1e-9 && isinf(d[5]));
    int len = graph_path(parent, 0, 4, path);
    CHECK(len == 4 && path[0] == 0 && path[1] == 1 && path[3] == 4);
    CHECK(graph_path(parent, 0, 5, path) == 0);
    int label[6];
    CHECK(graph_components(&g, label) == 2 && label[0] == label[4] && label[5] != label[0]);
    graph_free(&g);
}

static void test_trees_and_weights(void)
{
    Graph g;
    graph_init(&g, false);
    unsigned seed = 12345;
    for (int i = 0; i < 60; i++) {
        seed = seed * 1103515245u + 12345u;
        int x = (int)(seed >> 16) % 500;
        seed = seed * 1103515245u + 12345u;
        graph_add_vertex(&g, x, (int)(seed >> 16) % 500);
    }
    for (int i = 0; i < 300; i++) {
        seed = seed * 1103515245u + 12345u;
        int a = (int)(seed >> 16) % 60;
        seed = seed * 1103515245u + 12345u;
        graph_add_edge(&g, a, (int)(seed >> 16) % 60, -1);
    }
    bool *k = malloc((size_t)g.m), *p = malloc((size_t)g.m);
    int label[60];
    int comps = graph_components(&g, label);
    double wk = graph_kruskal(&g, k), wp = graph_prim(&g, p);
    CHECK(fabs(wk - wp) < 1e-6);
    int tree_edges = 0;
    for (int i = 0; i < g.m; i++)
        tree_edges += k[i];
    CHECK(tree_edges == 60 - comps);
    free(k);
    free(p);
    graph_free(&g);
}

static void test_structure(void)
{
    static const int bridge_list[][2] = {{0, 1}, {1, 2}, {2, 0}, {2, 3}, {3, 4}};
    Graph g;
    graph_init(&g, false);
    edges(&g, 5, bridge_list, 5);
    bool bridge[5], cut[5];
    CHECK(graph_bridges(&g, bridge) == 2 && bridge[3] && bridge[4] && !bridge[0]);
    CHECK(graph_articulation(&g, cut) == 2 && cut[2] && cut[3] && !cut[0] && !cut[4]);
    int side[5];
    CHECK(!graph_bipartite(&g, side));
    graph_free(&g);

    static const int cycle4[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}};
    graph_init(&g, false);
    edges(&g, 4, cycle4, 4);
    CHECK(graph_bipartite(&g, side) && side[0] == side[2] && side[0] != side[1]);
    graph_free(&g);

    static const int k4[][2] = {{0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}};
    graph_init(&g, false);
    edges(&g, 4, k4, 6);
    int color[5];
    CHECK(graph_color(&g, color) == 4);
    graph_free(&g);

    static const int c5[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 0}};
    graph_init(&g, false);
    edges(&g, 5, c5, 5);
    int used = graph_color(&g, color);
    CHECK(used == 3);
    for (int i = 0; i < g.m; i++)
        CHECK(color[g.edges[i].a] != color[g.edges[i].b]);
    graph_free(&g);
}

static void test_directed(void)
{
    static const int dag[][2] = {{0, 1}, {0, 2}, {1, 3}, {2, 3}, {3, 4}};
    Graph g;
    graph_init(&g, true);
    edges(&g, 5, dag, 5);
    int order[5], pos[5];
    CHECK(graph_toposort(&g, order));
    for (int i = 0; i < 5; i++)
        pos[order[i]] = i;
    for (int i = 0; i < g.m; i++)
        CHECK(pos[g.edges[i].a] < pos[g.edges[i].b]);
    int dist[5], parent[5];
    CHECK(graph_bfs(&g, 3, dist, parent) == 2 && dist[0] == -1);
    graph_add_edge(&g, 4, 0, 1);
    CHECK(!graph_toposort(&g, order));
    int label[5];
    CHECK(graph_scc(&g, label) == 1 && label[0] == label[4] && label[1] == label[3]);
    graph_free(&g);

    static const int two[][2] = {{0, 1}, {1, 2}, {2, 0}, {2, 3}};
    graph_init(&g, true);
    edges(&g, 4, two, 4);
    CHECK(graph_scc(&g, label) == 2 && label[0] == label[2] && label[3] != label[0]);
    graph_free(&g);
}

static void test_pixels(void)
{
    Image *img = img_new(9, 3, 0xffffffffu);
    img_fill_rect(img, (Rect){3, 0, 1, 3}, 0xff000000u);
    img_fill_rect(img, (Rect){6, 0, 1, 3}, 0xff000000u);
    int label[27];
    CHECK(img_components(img, label) == 5);
    CHECK(label[0] == label[2] && label[0] != label[4]);
    static const uint32_t palette[2] = {0xffff0000u, 0xff00ff00u};
    CHECK(img_regions_color(img, 0xffffffffu, 1, palette, 2) == 2);
    CHECK(img_get(img, 0, 0) == img_get(img, 8, 0) && img_get(img, 0, 0) != img_get(img, 4, 0));
    CHECK(img_get(img, 3, 1) == 0xff000000u);
    img_free(img);

    Image *maze = img_new(21, 21, 0);
    uint32_t seed = 7;
    CHECK(img_maze(maze, (Rect){0, 0, 21, 21}, 1, 0xff000000u, 0xffffffffu, &seed));
    int floor_cells = 0;
    for (int i = 0; i < 21 * 21; i++)
        floor_cells += maze->px[i] == 0xffffffffu;
    CHECK(floor_cells == 2 * 100 - 1);
    CHECK(!img_maze(maze, (Rect){0, 0, 4, 4}, 2, 0, 1, &seed));
    img_free(maze);

    Image *line = img_new(40, 20, 0xffffffffu);
    img_fill_rect(line, (Rect){2, 10, 30, 1}, 0xff000000u);
    Point out[200];
    int n = pixel_path(line, (Point){2, 10}, (Point){31, 10}, out, 200);
    CHECK(n >= 30 && out[0].x == 2 && out[n - 1].x == 31);
    for (int i = 1; i < n; i++)
        CHECK(abs(out[i].x - out[i - 1].x) <= 1 && abs(out[i].y - out[i - 1].y) <= 1);
    CHECK(pixel_path(line, (Point){-50, 0}, (Point){31, 10}, out, 200) == 0);
    img_free(line);
}

int main(void)
{
    test_basics();
    test_traversal();
    test_trees_and_weights();
    test_structure();
    test_directed();
    test_pixels();
    return CHECK_RESULT();
}
