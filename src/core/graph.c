/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "graph.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void graph_init(Graph *g, bool directed)
{
    memset(g, 0, sizeof *g);
    g->directed = directed;
}

void graph_free(Graph *g)
{
    free(g->pos);
    free(g->edges);
    bool directed = g->directed;
    graph_init(g, directed);
}

void graph_clear(Graph *g)
{
    g->n = g->m = 0;
}

int graph_add_vertex(Graph *g, int x, int y)
{
    if (g->n >= GRAPH_MAX)
        return -1;
    if (g->n == g->capn) {
        int cap = g->capn ? g->capn * 2 : 16;
        Point *p = realloc(g->pos, (size_t)cap * sizeof *p);
        if (!p)
            return -1;
        g->pos = p;
        g->capn = cap;
    }
    g->pos[g->n] = (Point){x, y};
    return g->n++;
}

bool graph_has_edge(const Graph *g, int a, int b)
{
    for (int i = 0; i < g->m; i++)
        if ((g->edges[i].a == a && g->edges[i].b == b) ||
            (!g->directed && g->edges[i].a == b && g->edges[i].b == a))
            return true;
    return false;
}

int graph_add_edge_raw(Graph *g, int a, int b, double w)
{
    if (a < 0 || b < 0 || a >= g->n || b >= g->n || a == b || g->m >= GRAPH_MAX)
        return -1;
    if (g->m == g->capm) {
        int cap = g->capm ? g->capm * 2 : 16;
        GEdge *e = realloc(g->edges, (size_t)cap * sizeof *e);
        if (!e)
            return -1;
        g->edges = e;
        g->capm = cap;
    }
    if (w < 0)
        w = hypot(g->pos[a].x - g->pos[b].x, g->pos[a].y - g->pos[b].y);
    g->edges[g->m] = (GEdge){a, b, w};
    return g->m++;
}

int graph_add_edge(Graph *g, int a, int b, double w)
{
    if (a < 0 || b < 0 || a >= g->n || b >= g->n || a == b || graph_has_edge(g, a, b))
        return -1;
    return graph_add_edge_raw(g, a, b, w);
}

void graph_remove_vertex(Graph *g, int v)
{
    if (v < 0 || v >= g->n)
        return;
    int kept = 0;
    for (int i = 0; i < g->m; i++) {
        GEdge e = g->edges[i];
        if (e.a == v || e.b == v)
            continue;
        e.a -= e.a > v;
        e.b -= e.b > v;
        g->edges[kept++] = e;
    }
    g->m = kept;
    memmove(g->pos + v, g->pos + v + 1, (size_t)(g->n - v - 1) * sizeof *g->pos);
    g->n--;
}

int graph_nearest(const Graph *g, int x, int y, int radius)
{
    int best = -1;
    long long best_d = (long long)radius * radius;
    for (int i = 0; i < g->n; i++) {
        long long dx = g->pos[i].x - x, dy = g->pos[i].y - y;
        if (dx * dx + dy * dy <= best_d) {
            best_d = dx * dx + dy * dy;
            best = i;
        }
    }
    return best;
}

bool graph_adj_build(const Graph *g, Adj *adj, bool both_ways)
{
    memset(adj, 0, sizeof *adj);
    adj->n = g->n;
    adj->off = calloc((size_t)g->n + 1, sizeof *adj->off);
    size_t slots = (size_t)g->m * (both_ways ? 2 : 1);
    adj->to = malloc((slots ? slots : 1) * sizeof *adj->to);
    adj->eid = malloc((slots ? slots : 1) * sizeof *adj->eid);
    int *fill = malloc(((size_t)g->n + 1) * sizeof *fill);
    if (!adj->off || !adj->to || !adj->eid || !fill) {
        free(fill);
        graph_adj_free(adj);
        return false;
    }
    for (int i = 0; i < g->m; i++) {
        adj->off[g->edges[i].a + 1]++;
        if (both_ways)
            adj->off[g->edges[i].b + 1]++;
    }
    for (int v = 0; v < g->n; v++)
        adj->off[v + 1] += adj->off[v];
    memcpy(fill, adj->off, ((size_t)g->n + 1) * sizeof *fill);
    for (int i = 0; i < g->m; i++) {
        int a = g->edges[i].a, b = g->edges[i].b;
        adj->to[fill[a]] = b;
        adj->eid[fill[a]++] = i;
        if (both_ways) {
            adj->to[fill[b]] = a;
            adj->eid[fill[b]++] = i;
        }
    }
    free(fill);
    return true;
}

void graph_adj_free(Adj *adj)
{
    free(adj->off);
    free(adj->to);
    free(adj->eid);
    memset(adj, 0, sizeof *adj);
}

bool uf_init(UnionFind *uf, int n)
{
    uf->n = n;
    uf->parent = malloc(((size_t)n + 1) * sizeof *uf->parent);
    uf->rank = calloc((size_t)n + 1, sizeof *uf->rank);
    if (!uf->parent || !uf->rank) {
        uf_free(uf);
        return false;
    }
    for (int i = 0; i < n; i++)
        uf->parent[i] = i;
    return true;
}

void uf_free(UnionFind *uf)
{
    free(uf->parent);
    free(uf->rank);
    memset(uf, 0, sizeof *uf);
}

int uf_find(UnionFind *uf, int x)
{
    while (uf->parent[x] != x) {
        uf->parent[x] = uf->parent[uf->parent[x]];
        x = uf->parent[x];
    }
    return x;
}

bool uf_union(UnionFind *uf, int a, int b)
{
    a = uf_find(uf, a);
    b = uf_find(uf, b);
    if (a == b)
        return false;
    if (uf->rank[a] < uf->rank[b]) {
        int t = a;
        a = b;
        b = t;
    }
    uf->parent[b] = a;
    if (uf->rank[a] == uf->rank[b])
        uf->rank[a]++;
    return true;
}

bool heap_init(Heap *h)
{
    memset(h, 0, sizeof *h);
    h->cap = 32;
    h->key = malloc((size_t)h->cap * sizeof *h->key);
    h->val = malloc((size_t)h->cap * sizeof *h->val);
    if (!h->key || !h->val) {
        heap_free(h);
        return false;
    }
    return true;
}

void heap_free(Heap *h)
{
    free(h->key);
    free(h->val);
    memset(h, 0, sizeof *h);
}

static void heap_swap(Heap *h, int i, int j)
{
    double k = h->key[i];
    int v = h->val[i];
    h->key[i] = h->key[j];
    h->val[i] = h->val[j];
    h->key[j] = k;
    h->val[j] = v;
}

bool heap_push(Heap *h, double key, int val)
{
    if (h->n == h->cap) {
        int cap = h->cap * 2;
        double *k = realloc(h->key, (size_t)cap * sizeof *k);
        if (!k)
            return false;
        h->key = k;
        int *v = realloc(h->val, (size_t)cap * sizeof *v);
        if (!v)
            return false;
        h->val = v;
        h->cap = cap;
    }
    int i = h->n++;
    h->key[i] = key;
    h->val[i] = val;
    while (i > 0 && h->key[(i - 1) / 2] > h->key[i]) {
        heap_swap(h, i, (i - 1) / 2);
        i = (i - 1) / 2;
    }
    return true;
}

bool heap_pop(Heap *h, double *key, int *val)
{
    if (!h->n)
        return false;
    *key = h->key[0];
    *val = h->val[0];
    h->n--;
    h->key[0] = h->key[h->n];
    h->val[0] = h->val[h->n];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, s = i;
        if (l < h->n && h->key[l] < h->key[s])
            s = l;
        if (r < h->n && h->key[r] < h->key[s])
            s = r;
        if (s == i)
            break;
        heap_swap(h, i, s);
        i = s;
    }
    return true;
}

int graph_bfs(const Graph *g, int src, int *dist, int *parent)
{
    for (int i = 0; i < g->n; i++)
        dist[i] = parent[i] = -1;
    Adj adj;
    int *queue = malloc(((size_t)g->n + 1) * sizeof *queue);
    if (src < 0 || src >= g->n || !queue || !graph_adj_build(g, &adj, !g->directed)) {
        free(queue);
        return 0;
    }
    int head = 0, tail = 0;
    dist[src] = 0;
    queue[tail++] = src;
    while (head < tail) {
        int v = queue[head++];
        for (int p = adj.off[v]; p < adj.off[v + 1]; p++) {
            int u = adj.to[p];
            if (dist[u] < 0) {
                dist[u] = dist[v] + 1;
                parent[u] = v;
                queue[tail++] = u;
            }
        }
    }
    graph_adj_free(&adj);
    free(queue);
    return tail;
}

int graph_dfs(const Graph *g, int src, int *order, int *parent)
{
    for (int i = 0; i < g->n; i++)
        parent[i] = -1;
    Adj adj;
    int *stack = malloc(((size_t)g->n + 1) * sizeof *stack);
    int *next = malloc(((size_t)g->n + 1) * sizeof *next);
    bool *seen = calloc((size_t)g->n + 1, sizeof *seen);
    if (src < 0 || src >= g->n || !stack || !next || !seen ||
        !graph_adj_build(g, &adj, !g->directed)) {
        free(stack);
        free(next);
        free(seen);
        return 0;
    }
    int top = 0, count = 0;
    stack[top++] = src;
    seen[src] = true;
    next[src] = adj.off[src];
    order[count++] = src;
    while (top) {
        int v = stack[top - 1];
        if (next[v] == adj.off[v + 1]) {
            top--;
            continue;
        }
        int u = adj.to[next[v]++];
        if (!seen[u]) {
            seen[u] = true;
            parent[u] = v;
            next[u] = adj.off[u];
            order[count++] = u;
            stack[top++] = u;
        }
    }
    graph_adj_free(&adj);
    free(stack);
    free(next);
    free(seen);
    return count;
}

int graph_dijkstra(const Graph *g, int src, double *dist, int *parent)
{
    for (int i = 0; i < g->n; i++) {
        dist[i] = INFINITY;
        parent[i] = -1;
    }
    Adj adj;
    Heap heap;
    if (src < 0 || src >= g->n || !graph_adj_build(g, &adj, !g->directed))
        return 0;
    if (!heap_init(&heap)) {
        graph_adj_free(&adj);
        return 0;
    }
    int reached = 0;
    dist[src] = 0;
    heap_push(&heap, 0, src);
    double d;
    int v;
    while (heap_pop(&heap, &d, &v)) {
        if (d > dist[v])
            continue;
        reached++;
        for (int p = adj.off[v]; p < adj.off[v + 1]; p++) {
            int u = adj.to[p];
            double w = g->edges[adj.eid[p]].w;
            double nd = d + (w > 0 ? w : 0);
            if (nd < dist[u]) {
                dist[u] = nd;
                parent[u] = v;
                heap_push(&heap, nd, u);
            }
        }
    }
    heap_free(&heap);
    graph_adj_free(&adj);
    return reached;
}

int graph_path(const int *parent, int src, int dst, int *out)
{
    int len = 1;
    for (int v = dst; v != src; v = parent[v]) {
        if (v < 0 || parent[v] < 0)
            return 0;
        len++;
    }
    int v = dst;
    for (int i = len - 1; i >= 0; i--) {
        out[i] = v;
        v = parent[v];
    }
    return len;
}

typedef struct {
    double w;
    int id;
} Ranked;

static int cmp_ranked(const void *a, const void *b)
{
    const Ranked *x = a, *y = b;
    if (x->w != y->w)
        return x->w < y->w ? -1 : 1;
    return x->id - y->id;
}

double graph_kruskal(const Graph *g, bool *in_tree)
{
    for (int i = 0; i < g->m; i++)
        in_tree[i] = false;
    Ranked *order = malloc(((size_t)g->m + 1) * sizeof *order);
    UnionFind uf;
    if (!order || !uf_init(&uf, g->n)) {
        free(order);
        return 0;
    }
    for (int i = 0; i < g->m; i++)
        order[i] = (Ranked){g->edges[i].w, i};
    qsort(order, (size_t)g->m, sizeof *order, cmp_ranked);
    double total = 0;
    for (int i = 0; i < g->m; i++) {
        const GEdge *e = &g->edges[order[i].id];
        if (uf_union(&uf, e->a, e->b)) {
            in_tree[order[i].id] = true;
            total += e->w;
        }
    }
    uf_free(&uf);
    free(order);
    return total;
}

double graph_prim(const Graph *g, bool *in_tree)
{
    for (int i = 0; i < g->m; i++)
        in_tree[i] = false;
    Adj adj;
    Heap heap;
    bool *seen = calloc((size_t)g->n + 1, sizeof *seen);
    if (!seen || !graph_adj_build(g, &adj, true)) {
        free(seen);
        return 0;
    }
    if (!heap_init(&heap)) {
        free(seen);
        graph_adj_free(&adj);
        return 0;
    }
    double total = 0;
    for (int start = 0; start < g->n; start++) {
        if (seen[start])
            continue;
        seen[start] = true;
        for (int p = adj.off[start]; p < adj.off[start + 1]; p++)
            heap_push(&heap, g->edges[adj.eid[p]].w, p);
        double w;
        int p;
        while (heap_pop(&heap, &w, &p)) {
            int u = adj.to[p];
            if (seen[u])
                continue;
            seen[u] = true;
            in_tree[adj.eid[p]] = true;
            total += w;
            for (int q = adj.off[u]; q < adj.off[u + 1]; q++)
                if (!seen[adj.to[q]])
                    heap_push(&heap, g->edges[adj.eid[q]].w, q);
        }
    }
    heap_free(&heap);
    graph_adj_free(&adj);
    free(seen);
    return total;
}

int graph_components(const Graph *g, int *label)
{
    UnionFind uf;
    int *name = malloc(((size_t)g->n + 1) * sizeof *name);
    if (!name || !uf_init(&uf, g->n)) {
        free(name);
        return 0;
    }
    for (int i = 0; i < g->m; i++)
        uf_union(&uf, g->edges[i].a, g->edges[i].b);
    for (int i = 0; i < g->n; i++)
        name[i] = -1;
    int count = 0;
    for (int v = 0; v < g->n; v++) {
        int r = uf_find(&uf, v);
        if (name[r] < 0)
            name[r] = count++;
        label[v] = name[r];
    }
    uf_free(&uf);
    free(name);
    return count;
}

bool graph_bipartite(const Graph *g, int *side)
{
    Adj adj;
    int *queue = malloc(((size_t)g->n + 1) * sizeof *queue);
    if (!queue || !graph_adj_build(g, &adj, true)) {
        free(queue);
        return false;
    }
    for (int i = 0; i < g->n; i++)
        side[i] = -1;
    bool ok = true;
    for (int s = 0; s < g->n && ok; s++) {
        if (side[s] >= 0)
            continue;
        int head = 0, tail = 0;
        side[s] = 0;
        queue[tail++] = s;
        while (head < tail && ok) {
            int v = queue[head++];
            for (int p = adj.off[v]; p < adj.off[v + 1]; p++) {
                int u = adj.to[p];
                if (side[u] < 0) {
                    side[u] = 1 - side[v];
                    queue[tail++] = u;
                } else if (side[u] == side[v]) {
                    ok = false;
                    break;
                }
            }
        }
    }
    graph_adj_free(&adj);
    free(queue);
    return ok;
}

static const int *degree_key;

static int cmp_degree(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    if (degree_key[x] != degree_key[y])
        return degree_key[y] - degree_key[x];
    return x - y;
}

int graph_color(const Graph *g, int *color)
{
    Adj adj;
    int *order = malloc(((size_t)g->n + 1) * sizeof *order);
    int *deg = malloc(((size_t)g->n + 1) * sizeof *deg);
    if (!order || !deg || !graph_adj_build(g, &adj, true)) {
        free(order);
        free(deg);
        return 0;
    }
    for (int v = 0; v < g->n; v++) {
        order[v] = v;
        deg[v] = adj.off[v + 1] - adj.off[v];
        color[v] = -1;
    }
    degree_key = deg;
    qsort(order, (size_t)g->n, sizeof *order, cmp_degree);
    int used = 0, left = g->n;
    for (int c = 0; left > 0; c++) {
        for (int i = 0; i < g->n; i++) {
            int v = order[i];
            if (color[v] >= 0)
                continue;
            bool clash = false;
            for (int p = adj.off[v]; p < adj.off[v + 1] && !clash; p++)
                clash = color[adj.to[p]] == c;
            if (!clash) {
                color[v] = c;
                left--;
            }
        }
        used = c + 1;
    }
    graph_adj_free(&adj);
    free(order);
    free(deg);
    return used;
}

bool graph_toposort(const Graph *g, int *order)
{
    Adj adj;
    int *indeg = calloc((size_t)g->n + 1, sizeof *indeg);
    if (!indeg || !graph_adj_build(g, &adj, false)) {
        free(indeg);
        return false;
    }
    for (int i = 0; i < g->m; i++)
        indeg[g->edges[i].b]++;
    int head = 0, tail = 0;
    for (int v = 0; v < g->n; v++)
        if (!indeg[v])
            order[tail++] = v;
    while (head < tail) {
        int v = order[head++];
        for (int p = adj.off[v]; p < adj.off[v + 1]; p++)
            if (--indeg[adj.to[p]] == 0)
                order[tail++] = adj.to[p];
    }
    graph_adj_free(&adj);
    free(indeg);
    return tail == g->n;
}

int graph_scc(const Graph *g, int *label)
{
    Adj adj;
    size_t n = (size_t)g->n + 1;
    int *index = malloc(n * sizeof *index), *low = malloc(n * sizeof *low);
    int *next = malloc(n * sizeof *next), *call = malloc(n * sizeof *call);
    int *tarjan = malloc(n * sizeof *tarjan);
    bool *on = calloc(n, sizeof *on);
    int count = 0;
    if (!index || !low || !next || !call || !tarjan || !on || !graph_adj_build(g, &adj, false)) {
        count = 0;
        goto done;
    }
    for (int v = 0; v < g->n; v++) {
        index[v] = -1;
        label[v] = -1;
    }
    int counter = 0, ctop = 0, ttop = 0;
    for (int s = 0; s < g->n; s++) {
        if (index[s] >= 0)
            continue;
        call[ctop++] = s;
        index[s] = low[s] = counter++;
        next[s] = adj.off[s];
        tarjan[ttop++] = s;
        on[s] = true;
        while (ctop) {
            int v = call[ctop - 1];
            if (next[v] < adj.off[v + 1]) {
                int u = adj.to[next[v]++];
                if (index[u] < 0) {
                    index[u] = low[u] = counter++;
                    next[u] = adj.off[u];
                    tarjan[ttop++] = u;
                    on[u] = true;
                    call[ctop++] = u;
                } else if (on[u] && index[u] < low[v]) {
                    low[v] = index[u];
                }
                continue;
            }
            if (low[v] == index[v]) {
                int u;
                do {
                    u = tarjan[--ttop];
                    on[u] = false;
                    label[u] = count;
                } while (u != v);
                count++;
            }
            ctop--;
            if (ctop && low[v] < low[call[ctop - 1]])
                low[call[ctop - 1]] = low[v];
        }
    }
    graph_adj_free(&adj);
done:
    free(index);
    free(low);
    free(next);
    free(call);
    free(tarjan);
    free(on);
    return count;
}

static bool lowlink(const Graph *g, bool *bridge, bool *cut)
{
    Adj adj;
    size_t n = (size_t)g->n + 1;
    int *disc = malloc(n * sizeof *disc), *low = malloc(n * sizeof *low);
    int *next = malloc(n * sizeof *next), *via = malloc(n * sizeof *via);
    int *call = malloc(n * sizeof *call), *kids = calloc(n, sizeof *kids);
    bool ok = disc && low && next && via && call && kids && graph_adj_build(g, &adj, true);
    if (ok) {
        for (int i = 0; i < g->m && bridge; i++)
            bridge[i] = false;
        for (int v = 0; v < g->n; v++) {
            disc[v] = -1;
            if (cut)
                cut[v] = false;
        }
        int counter = 0;
        for (int s = 0; s < g->n; s++) {
            if (disc[s] >= 0)
                continue;
            int top = 0;
            call[top++] = s;
            disc[s] = low[s] = counter++;
            next[s] = adj.off[s];
            via[s] = -1;
            while (top) {
                int v = call[top - 1];
                if (next[v] < adj.off[v + 1]) {
                    int p = next[v]++, u = adj.to[p];
                    if (adj.eid[p] == via[v])
                        continue;
                    if (disc[u] < 0) {
                        disc[u] = low[u] = counter++;
                        next[u] = adj.off[u];
                        via[u] = adj.eid[p];
                        kids[v]++;
                        call[top++] = u;
                    } else if (disc[u] < low[v]) {
                        low[v] = disc[u];
                    }
                    continue;
                }
                top--;
                if (!top)
                    continue;
                int parent = call[top - 1];
                if (low[v] < low[parent])
                    low[parent] = low[v];
                if (bridge && low[v] > disc[parent])
                    bridge[via[v]] = true;
                if (cut && parent != s && low[v] >= disc[parent])
                    cut[parent] = true;
            }
            if (cut && kids[s] >= 2)
                cut[s] = true;
        }
        graph_adj_free(&adj);
    }
    free(disc);
    free(low);
    free(next);
    free(via);
    free(call);
    free(kids);
    return ok;
}

int graph_bridges(const Graph *g, bool *is_bridge)
{
    if (!lowlink(g, is_bridge, NULL))
        return 0;
    int count = 0;
    for (int i = 0; i < g->m; i++)
        count += is_bridge[i];
    return count;
}

int graph_articulation(const Graph *g, bool *is_cut)
{
    if (!lowlink(g, NULL, is_cut))
        return 0;
    int count = 0;
    for (int v = 0; v < g->n; v++)
        count += is_cut[v];
    return count;
}
