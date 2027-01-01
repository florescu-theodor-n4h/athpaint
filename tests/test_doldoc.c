/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "doldoc.h"
#include "doldoc_sprite.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SIDE 200

static int files, sprites, bad_sprites, mismatched;

static DolDocImage blank(void)
{
    static uint32_t px[SIDE * SIDE];
    memset(px, 0, sizeof px);
    return (DolDocImage){SIDE, SIDE, px};
}

static DolDoc *parse(const char *text)
{
    DolDoc *d = doldoc_parse(text, strlen(text));
    doldoc_layout(d, 400);
    return d;
}

static void type(DolDoc *d, const char *s)
{
    while (*s)
        doldoc_key(d, (unsigned char)*s++, NULL);
}

static void test_forms(void)
{
    static const char *const fruit[] = {"apple", "pear"};
    DolDoc *d = parse("$CB,\"Sound\"$\n$DA,A=\"Name:%s\"$\n$LS,D=\"ST_FRUIT\"$\n$TR,\"More\"$\n");
    CHECK(doldoc_define(d, "ST_FRUIT", fruit, 2));
    CHECK(doldoc_widget_count(d) == 4);
    DolDocWidget w;
    int box = doldoc_widget_find(d, "Sound"), name = doldoc_widget_find(d, "Name");
    int list = doldoc_widget_find(d, "ST_FRUIT");
    CHECK(box >= 0 && name >= 0 && list >= 0);
    CHECK(doldoc_widget(d, box, &w) && w.visible && !w.number);
    const char *target;
    CHECK(doldoc_click(d, w.x + 1, w.y + 1, &target) == DOLDOC_HIT_CHECK);
    CHECK(doldoc_widget(d, box, &w) && w.number);
    CHECK(doldoc_focus(d, name));
    type(d, "Terr");
    doldoc_key(d, DOLDOC_KEY_BACKSPACE, NULL);
    doldoc_key(d, DOLDOC_KEY_HOME, NULL);
    type(d, "\"$");
    CHECK(doldoc_widget(d, name, &w) && !strcmp(w.value, "\"$Ter"));
    CHECK(doldoc_list_count(d, list) == 2);
    CHECK(doldoc_set_value(d, list, "pear"));
    CHECK(!doldoc_set_value(d, 99, "x"));

    size_t len = 0;
    unsigned char *data = doldoc_serialize(d, &len);
    DolDoc *back = doldoc_parse(data, len);
    free(data);
    CHECK(doldoc_widget_count(back) == 4);
    CHECK(doldoc_widget(back, box, &w) && w.number);
    CHECK(doldoc_widget(back, name, &w) && !strcmp(w.value, "\"$Ter"));
    CHECK(doldoc_widget(back, list, &w) && !strcmp(w.value, "pear"));
    doldoc_free(back);
    doldoc_free(d);
}

static DolDocRun lua_host(void *ud, DolDoc *doc, int widget, const char *code)
{
    (void)doc;
    (void)widget;
    snprintf(ud, 32, "%s", code);
    return DOLDOC_RUN_OK;
}

static void *compile(void *ud, const char *source, char *error, size_t size)
{
    (void)error;
    (void)size;
    snprintf(ud, 32, "%s", source);
    return ud;
}

static bool evaluate(void *ud, void *program, DolDoc *doc, char *error, size_t size)
{
    (void)ud;
    (void)program;
    (void)doc;
    snprintf(error, size, "boom");
    return false;
}

static void test_macros(void)
{
    DolDoc *d = parse("$MA,\"Go\",LM=\"lua:go()\"$ $MA,\"Holy\",LM=\"Dir;\\n\"$\n");
    char seen[32] = "";
    CHECK(doldoc_widget_count(d) == 2);
    CHECK(doldoc_run_macro(d, 0) == DOLDOC_RUN_UNAVAILABLE);
    doldoc_set_macro_handler(d, lua_host, seen);
    CHECK(!seen[0]);
    CHECK(doldoc_run_macro(d, 0) == DOLDOC_RUN_OK && !strcmp(seen, "go()"));
    CHECK(doldoc_run_macro(d, 1) == DOLDOC_RUN_UNAVAILABLE);
    CHECK(strstr(doldoc_error(d), "HolyC") != NULL);
    DolDocCompiler holy = {seen, compile, evaluate, NULL};
    doldoc_set_compiler(d, &holy);
    CHECK(doldoc_run_macro(d, 1) == DOLDOC_RUN_FAILED && !strcmp(doldoc_error(d), "boom"));
    CHECK(!strcmp(seen, "Dir;\n"));
    doldoc_free(d);
}

static void test_sprites(void)
{
    DolDocSprite s = {0};
    DolDocElem color = {.type = DOLDOC_SPT_COLOR, .color = 4};
    DolDocElem rect = {.type = DOLDOC_SPT_RECT, .x1 = 0, .y1 = 0, .x2 = 20, .y2 = 10};
    CHECK(doldoc_sprite_add(&s, &color) && doldoc_sprite_add(&s, &rect));
    DolDocVec3 v[3] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 5}};
    DolDocTri t = {2, {0, 1, 2}};
    DolDocMesh mesh = {.vertex_count = 3, .tri_count = 1, .vertices = v, .tris = &t};
    CHECK(doldoc_sprite_add_mesh(&s, &mesh));
    CHECK(doldoc_sprite_finish(&s));
    CHECK(doldoc_sprite_size(s.data, s.size) == s.size);

    size_t offset = 0;
    DolDocElem e;
    bool found = false;
    while (doldoc_sprite_next(s.data, s.size, &offset, &e) == 1)
        if (e.type == DOLDOC_SPT_MESH) {
            DolDocMesh back;
            CHECK(doldoc_elem_mesh(&e, &back));
            CHECK(back.vertex_count == 3 && back.tri_count == 1 && back.vertices[2].z == 5);
            CHECK(back.tris[0].color == 2 && back.tris[0].v[2] == 2);
            doldoc_mesh_free(&back);
            found = true;
        }
    CHECK(found);

    DolDocImage page = blank();
    CHECK(doldoc_sprite_draw(&page, 50, 50, s.data, s.size, doldoc_color(0)));
    CHECK(page.px[55 * SIDE + 65] == doldoc_color(4));

    FILE *f = tmpfile();
    DolDocBin bin = {1, s.data, s.size};
    static const char text[] = "$SP,\"\",BI=1$\nafter\n";
    CHECK(f && doldoc_write(f, text, sizeof text - 1, &bin, 1));
    unsigned char buf[512];
    rewind(f);
    size_t len = fread(buf, 1, sizeof buf, f);
    fclose(f);
    DolDoc *d = doldoc_parse(buf, len);
    doldoc_layout(d, 400);
    page = blank();
    doldoc_render(d, &page, 0, 0, SIDE, SIDE, 0);
    int red = 0;
    for (int i = 0; i < SIDE * SIDE; i++)
        red += page.px[i] == doldoc_color(4);
    CHECK(red > 100);
    size_t out_len = 0;
    unsigned char *out = doldoc_serialize(d, &out_len);
    CHECK(out && out_len == len && !memcmp(out, buf, len));
    free(out);
    doldoc_free(d);

    for (size_t cut = 0; cut < s.size; cut++) {
        unsigned char *part = malloc(cut ? cut : 1);
        memcpy(part, s.data, cut);
        page = blank();
        doldoc_sprite_draw(&page, 0, 0, part, cut, 0);
        CHECK(doldoc_sprite_size(part, cut) == 0);
        free(part);
    }
    doldoc_sprite_free(&s);
}

static void test_hostile(void)
{
    static const char src[] =
        "$SP,BI=1$$DA,A=\"%999999999d\",LEN=999999$$CM,99999999,99999999$x$ID,-9$"
        "$HD,99999$$PB$$CB$ $LS$ $MA$\0\1\0\0\0\0\0\0\0\xff\xff\xff\xff\1\0\0\0";
    DolDoc *d = doldoc_parse(src, sizeof src - 1);
    doldoc_layout(d, 1);
    DolDocImage page = blank();
    doldoc_render(d, &page, -5, -5, SIDE, SIDE, 0);
    for (int i = 0; i < 40; i++)
        doldoc_key(d, i % 3 ? 'x' : DOLDOC_KEY_TAB, NULL);
    CHECK(doldoc_widget_count(d) == 4);
    doldoc_free(d);
}

static void round_trip(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    unsigned char *data = len >= 0 && len < 1 << 24 ? malloc((size_t)len + 1) : NULL;
    if (data && fread(data, 1, (size_t)len, f) == (size_t)len) {
        DolDoc *d = doldoc_parse(data, (size_t)len);
        doldoc_layout(d, 640);
        DolDocImage page = blank();
        doldoc_render(d, &page, 0, 0, SIDE, SIDE, 0);
        size_t out_len = 0;
        unsigned char *out = doldoc_serialize(d, &out_len);
        if (!out || out_len != (size_t)len || memcmp(out, data, out_len)) {
            fprintf(stderr, "round trip differs: %s\n", path);
            mismatched++;
        }
        for (int i = 0; i < doldoc_bin_count(d); i++) {
            DolDocBin bin;
            doldoc_bin_at(d, i, &bin);
            if (doldoc_sprite_size(bin.data, bin.size))
                sprites++;
            else
                bad_sprites++;
        }
        files++;
        free(out);
        doldoc_free(d);
    }
    free(data);
    fclose(f);
}

static void walk(const char *dir, int depth)
{
    DIR *open = opendir(dir);
    if (!open)
        return;
    struct dirent *entry;
    while ((entry = readdir(open)) != NULL) {
        char path[1024];
        struct stat st;
        if (entry->d_name[0] == '.' ||
            snprintf(path, sizeof path, "%s/%s", dir, entry->d_name) >= (int)sizeof path ||
            stat(path, &st) != 0)
            continue;
        const char *ext = strrchr(entry->d_name, '.');
        if (S_ISDIR(st.st_mode) && depth < 8)
            walk(path, depth + 1);
        else if (ext && (!strcmp(ext, ".DD") || !strcmp(ext, ".HC")))
            round_trip(path);
    }
    closedir(open);
}

int main(void)
{
    test_forms();
    test_macros();
    test_sprites();
    test_hostile();
    walk("/opt/tos", 0);
    printf("TempleOS files %d, sprites read %d, unreadable records %d, mismatched %d\n", files,
           sprites, bad_sprites, mismatched);
    CHECK(!mismatched);
    CHECK(!files || sprites > bad_sprites * 5);
    return CHECK_RESULT();
}
