/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "sysgraph.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define DEPTH 3

typedef struct {
    Graph *g;
    char (*names)[GRAPH_NAME];
} Build;

static int vertex(Build *b, const char *name)
{
    if (b->g->n >= SYS_MAX)
        return -1;
    int v = graph_add_vertex(b->g, 0, 0);
    if (v < 0)
        return -1;
    snprintf(b->names[v], GRAPH_NAME, "%.*s", GRAPH_NAME - 1, name);
    for (char *p = b->names[v]; *p; p++)
        if (iscntrl((unsigned char)*p))
            *p = '?';
    return v;
}

static int named(Build *b, const char *name)
{
    for (int i = 0; i < b->g->n; i++)
        if (!strncmp(b->names[i], name, GRAPH_NAME - 1))
            return i;
    return vertex(b, name);
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void walk(Build *b, const char *path, int parent, int depth)
{
    DIR *dir = depth < DEPTH ? opendir(path) : NULL;
    if (!dir)
        return;
    char **list = NULL;
    size_t n = 0, cap = 0;
    struct dirent *entry;
    while (n < SYS_MAX && (entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.')
            continue;
        if (n == cap) {
            size_t more = cap ? cap * 2 : 32;
            char **grown = realloc(list, more * sizeof *list);
            if (!grown)
                break;
            list = grown;
            cap = more;
        }
        if (!(list[n] = strdup(entry->d_name)))
            break;
        n++;
    }
    closedir(dir);
    if (n)
        qsort(list, n, sizeof *list, by_name);
    for (size_t i = 0; i < n; i++) {
        char child[1024];
        struct stat st;
        if (snprintf(child, sizeof child, "%s/%s", path, list[i]) < (int)sizeof child &&
            lstat(child, &st) == 0 && (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode))) {
            int v = vertex(b, list[i]);
            if (v >= 0) {
                graph_add_edge_raw(b->g, parent, v, 1);
                if (S_ISDIR(st.st_mode))
                    walk(b, child, v, depth + 1);
            }
        }
        free(list[i]);
    }
    free(list);
}

static bool processes(Build *b, const char *root)
{
    DIR *dir = opendir(root);
    if (!dir)
        return false;
    static int pid[SYS_MAX], parent[SYS_MAX];
    struct dirent *entry;
    while (b->g->n < SYS_MAX && (entry = readdir(dir)) != NULL) {
        if (!isdigit((unsigned char)entry->d_name[0]))
            continue;
        char path[1024], line[512];
        if (snprintf(path, sizeof path, "%s/%s/stat", root, entry->d_name) >= (int)sizeof path)
            continue;
        FILE *f = fopen(path, "r");
        if (!f)
            continue;
        bool got = fgets(line, sizeof line, f) != NULL;
        fclose(f);
        char *open = got ? strchr(line, '(') : NULL, *close = got ? strrchr(line, ')') : NULL;
        int above;
        if (!open || !close || close < open || sscanf(close + 1, " %*c %d", &above) != 1)
            continue;
        *close = 0;
        char name[GRAPH_NAME];
        snprintf(name, sizeof name, "%.20s %d", open + 1, atoi(line));
        int v = vertex(b, name);
        if (v >= 0) {
            pid[v] = atoi(line);
            parent[v] = above;
        }
    }
    closedir(dir);
    for (int v = 0; v < b->g->n; v++)
        for (int u = 0; u < b->g->n; u++)
            if (u != v && pid[u] == parent[v])
                graph_add_edge_raw(b->g, u, v, 1);
    return b->g->n > 0;
}

static void address(unsigned long raw, unsigned long mask, char *out, size_t n)
{
    int bits = 0;
    for (; mask; mask >>= 1)
        bits += (int)(mask & 1);
    unsigned char octet[4];
    uint32_t value = (uint32_t)raw;
    memcpy(octet, &value, sizeof octet);
    snprintf(out, n, "%u.%u.%u.%u/%d", octet[0], octet[1], octet[2], octet[3], bits);
}

static bool routes(Build *b, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    char line[512];
    int host = vertex(b, "host");
    while (host >= 0 && fgets(line, sizeof line, f)) {
        char iface[24];
        unsigned long dest, gateway, mask;
        if (sscanf(line, "%23s %lx %lx %*s %*s %*s %*s %lx", iface, &dest, &gateway, &mask) != 4)
            continue;
        int via = named(b, iface);
        if (via < 0)
            break;
        graph_add_edge(b->g, host, via, 1);
        char text[GRAPH_NAME];
        if (gateway) {
            address(gateway, 0xffffffffu, text, sizeof text);
            *strchr(text, '/') = 0;
            int hop = named(b, text);
            if (hop >= 0) {
                graph_add_edge(b->g, via, hop, 1);
                via = hop;
            }
        }
        address(dest, mask, text, sizeof text);
        int net = named(b, mask ? text : "default");
        if (net >= 0)
            graph_add_edge(b->g, via, net, 1);
    }
    fclose(f);
    return b->g->n > 1;
}

bool sys_graph(SysKind kind, const char *path, Graph *g, char (**names)[GRAPH_NAME])
{
    Build b = {g, calloc(SYS_MAX, GRAPH_NAME)};
    if (!b.names)
        return false;
    g->directed = true;
    bool ok = false;
    if (kind == SYS_PROCESSES) {
        ok = processes(&b, path ? path : "/proc");
    } else if (kind == SYS_ROUTES) {
        ok = routes(&b, path ? path : "/proc/net/route");
    } else {
        const char *root = path ? path : "/sys/devices";
        const char *slash = strrchr(root, '/');
        int top = vertex(&b, slash && slash[1] ? slash + 1 : root);
        if (top >= 0)
            walk(&b, root, top, 0);
        ok = g->n > 1;
    }
    if (ok)
        *names = b.names;
    else
        free(b.names);
    return ok;
}
