/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "layers.h"

#include <stdlib.h>
#include <string.h>

static bool near(uint32_t a, uint32_t b, int tol)
{
    for (int sh = 0; sh <= 24; sh += 8)
        if (abs((int)(a >> sh & 255) - (int)(b >> sh & 255)) > tol)
            return false;
    return true;
}

static uint32_t flat(const Doc *doc, int x, int y)
{
    Image *out = img_new(doc->w, doc->h, 0);
    doc_render(doc, out);
    uint32_t c = img_get(out, x, y);
    img_free(out);
    return c;
}

static void test_blend_and_visibility(void)
{
    Doc doc;
    CHECK(doc_init(&doc, 4, 4, 0xffffffffu));
    Layer *l = doc_add(&doc, false, "Red");
    CHECK(l && doc.leaf == l && doc.active == l && doc_count(&doc, true) == 2);
    img_set(l->img, 0, 0, 0xffff0000u);
    CHECK(flat(&doc, 0, 0) == 0xffff0000u && flat(&doc, 1, 1) == 0xffffffffu);
    l->opacity = 50;
    CHECK(near(flat(&doc, 0, 0), 0xffff8080u, 2));
    l->opacity = 100;
    l->visible = false;
    CHECK(flat(&doc, 0, 0) == 0xffffffffu);
    l->visible = true;
    img_clear(doc.root->first->img, 0xff808080u);
    l->blend = BLEND_MULTIPLY;
    CHECK(near(flat(&doc, 0, 0), 0xff800000u, 2));
    l->blend = BLEND_SCREEN;
    CHECK(near(flat(&doc, 0, 0), 0xffff8080u, 2));
    l->blend = BLEND_ADD;
    CHECK(near(flat(&doc, 0, 0), 0xffff8080u, 2));
    l->blend = BLEND_XOR;
    CHECK(near(flat(&doc, 0, 0), 0xff7f8080u, 2));
    doc_free(&doc);
}

static void test_tree_operations(void)
{
    Doc doc;
    CHECK(doc_init(&doc, 4, 4, 0xffffffffu));
    Layer *base = doc.leaf;
    Layer *a = doc_add(&doc, false, "A");
    Layer *g = doc_add(&doc, true, "G");
    CHECK(g && !g->img && g->parent == doc.root && doc.leaf == a);
    Layer *inner = doc_add(&doc, false, "Inner");
    CHECK(inner->parent == g && layer_depth(inner) == 1 && doc.active == inner);
    img_set(inner->img, 1, 1, 0xff00ff00u);
    g->opacity = 50;
    CHECK(near(flat(&doc, 1, 1), 0xff80ff80u, 2));
    g->opacity = 100;
    CHECK(doc_outdent(&doc, inner) && inner->parent == doc.root && inner->next == NULL);
    CHECK(!doc_outdent(&doc, inner));
    CHECK(doc_indent(&doc, inner) && inner->parent == g);
    CHECK(!doc_indent(&doc, a));
    g->collapsed = true;
    CHECK(!layer_shown(inner) && layer_shown(g));
    g->collapsed = false;

    CHECK(doc_move(&doc, a, 1) && g->next == a && base->next == g);
    CHECK(!doc_move(&doc, base, -1));
    CHECK(doc_move(&doc, a, -1) && a->next == g && base->next == a);

    Layer *copy = doc_duplicate(&doc, g);
    CHECK(copy && copy->first && copy->first != inner && copy->first->id != inner->id);
    CHECK(img_get(copy->first->img, 1, 1) == 0xff00ff00u);
    CHECK(doc_count(&doc, false) == 6 && doc_count(&doc, true) == 4);
    CHECK(doc_delete(&doc, copy) && doc_count(&doc, false) == 4);
    CHECK(doc.leaf && doc.active && doc_find(&doc, doc.leaf->id) == doc.leaf);

    img_set(a->img, 2, 2, 0xff0000ffu);
    doc_select(&doc, a);
    CHECK(doc_merge_down(&doc, a) && doc.leaf == base);
    CHECK(img_get(base->img, 2, 2) == 0xff0000ffu);
    CHECK(!doc_merge_down(&doc, base));
    CHECK(doc_flatten(&doc) && doc_count(&doc, true) == 1 && doc_count(&doc, false) == 1);
    CHECK(img_get(doc.leaf->img, 1, 1) == 0xff00ff00u && img_get(doc.leaf->img, 2, 2) == 0xff0000ffu);
    CHECK(!doc_delete(&doc, doc.leaf) && !doc_delete(&doc, doc.root));
    doc_free(&doc);
}

static Image *flip(const Image *src, void *ud)
{
    (void)ud;
    return img_flipped(src, true);
}

static void test_clone_map_resize(void)
{
    Doc doc;
    CHECK(doc_init(&doc, 6, 4, 0xffffffffu));
    Layer *l = doc_add(&doc, false, "Top");
    img_set(l->img, 0, 0, 0xff123456u);
    Doc *copy = doc_clone(&doc);
    CHECK(copy && copy->active && copy->leaf && copy->leaf->id == doc.leaf->id &&
          copy->leaf->img != doc.leaf->img);
    CHECK(flat(copy, 0, 0) == flat(&doc, 0, 0));
    CHECK(doc_map(&doc, flip, NULL));
    CHECK(img_get(l->img, 5, 0) == 0xff123456u && flat(copy, 0, 0) == 0xff123456u);
    CHECK(doc_resize(&doc, 10, 8, 0xff000000u));
    CHECK(doc.w == 10 && doc.h == 8 && l->img->w == 10 && img_get(doc.root->first->img, 9, 7) == 0xff000000u);
    CHECK(img_get(l->img, 9, 7) == 0);
    CHECK(!doc_resize(&doc, 0, 8, 0));
    CHECK(doc.w == 10 && l->img->w == 10);
    doc_free(&doc);
    Doc *other = doc_clone(copy);
    doc_replace(copy, other);
    CHECK(copy->w == 6);
    doc_free(copy);
    free(copy);
}

static void test_file_format(void)
{
    Doc doc;
    CHECK(doc_init(&doc, 9, 5, 0xffffffffu));
    Layer *a = doc_add(&doc, false, "Sky");
    Layer *g = doc_add(&doc, true, "Group");
    Layer *b = doc_add(&doc, false, "In group");
    img_set(a->img, 3, 3, 0xff112233u);
    img_set(b->img, 8, 4, 0x80445566u);
    a->opacity = 40;
    a->blend = BLEND_SCREEN;
    a->locked = true;
    g->collapsed = true;
    b->visible = false;
    doc_select(&doc, g);
    CHECK(doc_save(&doc, "t.athl"));
    Doc *back = doc_load("t.athl");
    CHECK(back && back->w == 9 && back->h == 5 && doc_count(back, false) == 4);
    if (back) {
        Layer *a2 = back->root->first->next;
        CHECK(!strcmp(a2->name, "Sky") && a2->opacity == 40 && a2->blend == BLEND_SCREEN && a2->locked);
        CHECK(img_get(a2->img, 3, 3) == 0xff112233u);
        Layer *g2 = a2->next;
        CHECK(g2->group && g2->collapsed && back->active == g2 && g2->first->visible == false);
        CHECK(img_get(g2->first->img, 8, 4) == 0x80445566u && back->leaf == g2->first);
        Image *x = img_new(9, 5, 0), *y = img_new(9, 5, 0);
        doc_render(&doc, x);
        doc_render(back, y);
        CHECK(!memcmp(x->px, y->px, 45 * sizeof(uint32_t)));
        img_free(x);
        img_free(y);
        doc_free(back);
        free(back);
    }

    FILE *f = fopen("t.athl", "rb");
    unsigned char bytes[4096];
    size_t n = f ? fread(bytes, 1, sizeof bytes, f) : 0;
    if (f)
        fclose(f);
    CHECK(n > 40);
    for (size_t cut = 0; cut < n; cut += 7) {
        f = fopen("t_bad.athl", "wb");
        fwrite(bytes, 1, cut, f);
        fclose(f);
        Doc *bad = doc_load("t_bad.athl");
        CHECK(bad == NULL);
        if (bad) {
            doc_free(bad);
            free(bad);
        }
    }
    bytes[0] = 'X';
    f = fopen("t_bad.athl", "wb");
    fwrite(bytes, 1, n, f);
    fclose(f);
    CHECK(doc_load("t_bad.athl") == NULL && doc_load("missing.athl") == NULL);
    remove("t.athl");
    remove("t_bad.athl");
    doc_free(&doc);
}

int main(void)
{
    test_blend_and_visibility();
    test_tree_operations();
    test_clone_map_resize();
    test_file_format();
    return CHECK_RESULT();
}
