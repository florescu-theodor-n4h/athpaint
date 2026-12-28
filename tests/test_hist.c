/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "hist.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    Doc doc;
    HistTree tree;
    Image *snap[64];
    int snap_id[64];
    int nsnap;
} Rig;

static void remember(Rig *r)
{
    r->snap[r->nsnap] = img_clone(r->doc.leaf->img);
    r->snap_id[r->nsnap++] = r->tree.cur->id;
}

static Image *snapshot_of(Rig *r, int id)
{
    for (int i = 0; i < r->nsnap; i++)
        if (r->snap_id[i] == id)
            return r->snap[i];
    return NULL;
}

static bool same_state(Rig *r)
{
    Image *want = snapshot_of(r, r->tree.cur->id);
    return want && !memcmp(want->px, r->doc.leaf->img->px,
                           (size_t)want->w * (size_t)want->h * sizeof(uint32_t));
}

static void rig_init(Rig *r, size_t limit)
{
    memset(r, 0, sizeof *r);
    CHECK(doc_init(&r->doc, 8, 8, 0xffffffffu));
    CHECK(hist_init(&r->tree, limit));
    remember(r);
}

static void rig_free(Rig *r)
{
    for (int i = 0; i < r->nsnap; i++)
        img_free(r->snap[i]);
    hist_free(&r->tree);
    doc_free(&r->doc);
}

static int edit(Rig *r, int x, int y, uint32_t color, const char *label)
{
    Image *before = img_clone(r->doc.leaf->img);
    img_set(r->doc.leaf->img, x, y, color);
    int result = hist_commit_pixels(&r->tree, r->doc.leaf->id, before, r->doc.leaf->img, label);
    img_free(before);
    if (result == 1)
        remember(r);
    return result;
}

static void test_linear_and_branching(void)
{
    Rig r;
    rig_init(&r, 1 << 20);
    CHECK(edit(&r, 1, 1, 0xff000000u, "a") == 1);
    CHECK(edit(&r, 2, 2, 0xff000000u, "b") == 1);
    CHECK(edit(&r, 2, 2, 0xff000000u, "same") == 0);
    CHECK(edit(&r, 3, 3, 0xff000000u, "c") == 1);
    HistNode *c = r.tree.cur;
    CHECK(hist_depth(c) == 3 && r.tree.count == 4);

    CHECK(hist_undo(&r.tree, &r.doc) && hist_undo(&r.tree, &r.doc) && same_state(&r));
    CHECK(img_get(r.doc.leaf->img, 1, 1) == 0xff000000u && img_get(r.doc.leaf->img, 2, 2) == 0xffffffffu);
    CHECK(hist_redo(&r.tree, &r.doc) && same_state(&r));
    CHECK(hist_undo(&r.tree, &r.doc));

    CHECK(edit(&r, 5, 5, 0xffff0000u, "b2") == 1);
    HistNode *b2 = r.tree.cur;
    CHECK(edit(&r, 6, 6, 0xffff0000u, "c2") == 1);
    HistNode *c2 = r.tree.cur;
    CHECK(hist_leaves(&r.tree) == 2 && hist_height(&r.tree) == 3);
    CHECK(hist_lca(c, c2) == b2->parent && hist_lca(c2, b2) == b2);

    CHECK(hist_goto(&r.tree, c, &r.doc) && r.tree.cur == c && same_state(&r));
    CHECK(img_get(r.doc.leaf->img, 5, 5) == 0xffffffffu && img_get(r.doc.leaf->img, 3, 3) == 0xff000000u);
    CHECK(hist_goto(&r.tree, c2, &r.doc) && same_state(&r));
    CHECK(hist_goto(&r.tree, r.tree.root, &r.doc) && same_state(&r));
    CHECK(hist_redo(&r.tree, &r.doc) && hist_redo(&r.tree, &r.doc) && r.tree.cur == b2);
    CHECK(hist_goto(&r.tree, c2, &r.doc));
    CHECK(hist_undo(&r.tree, &r.doc) && hist_undo(&r.tree, &r.doc) && hist_redo(&r.tree, &r.doc));
    CHECK(r.tree.cur == b2 && hist_redo(&r.tree, &r.doc) && r.tree.cur == c2);

    HistRow rows[16];
    int n = hist_rows(&r.tree, rows, 16);
    CHECK(n == r.tree.count && rows[0].node == r.tree.root && rows[0].depth == 0);
    int current = 0;
    for (int i = 0; i < n; i++)
        current += rows[i].current;
    CHECK(current == 1);
    CHECK(hist_find(&r.tree, c2->id) == c2 && hist_find(&r.tree, 9999) == NULL);
    rig_free(&r);
}

static void test_stack_nodes(void)
{
    Rig r;
    rig_init(&r, 1 << 20);
    Doc *before = doc_clone(&r.doc);
    Layer *top = doc_add(&r.doc, false, "Top");
    img_set(top->img, 0, 0, 0xff00ff00u);
    CHECK(hist_commit_stack(&r.tree, before, &r.doc, "Add layer") == 1);
    doc_free(before);
    free(before);
    int id = top->id;
    CHECK(hist_undo(&r.tree, &r.doc) && doc_count(&r.doc, true) == 1 && !doc_find(&r.doc, id));
    CHECK(r.doc.leaf && r.doc.active);
    CHECK(hist_redo(&r.tree, &r.doc) && doc_count(&r.doc, true) == 2);
    Layer *back = doc_find(&r.doc, id);
    CHECK(back && img_get(back->img, 0, 0) == 0xff00ff00u && r.doc.leaf == back);

    Doc *pre = doc_clone(&r.doc);
    CHECK(doc_resize(&r.doc, 16, 12, 0xffffffffu));
    CHECK(hist_commit_stack(&r.tree, pre, &r.doc, "Resize") == 1);
    doc_free(pre);
    free(pre);
    CHECK(hist_undo(&r.tree, &r.doc) && r.doc.w == 8 && r.doc.leaf->img->w == 8);
    Image *wrong = img_new(2, 2, 0);
    CHECK(hist_commit_pixels(&r.tree, r.doc.leaf->id, wrong, r.doc.leaf->img, "bad") == -1);
    img_free(wrong);
    rig_free(&r);
}

static void test_pruning(void)
{
    Rig r;
    rig_init(&r, 2000);
    for (int i = 0; i < 40; i++)
        CHECK(edit(&r, i % 8, i / 8 % 8, 0xff000000u + (uint32_t)i, "e") >= 0);
    CHECK(r.tree.bytes <= 2000 && r.tree.count < 41);
    CHECK(r.tree.cur->parent != NULL && hist_depth(r.tree.cur) == r.tree.count - 1);
    CHECK(r.tree.root->kind == HK_ROOT && r.tree.root->parent == NULL);
    CHECK(hist_undo(&r.tree, &r.doc));
    CHECK(hist_redo(&r.tree, &r.doc));
    rig_free(&r);

    rig_init(&r, 1000);
    CHECK(edit(&r, 0, 0, 0xff111111u, "main") == 1);
    HistNode *main_line = r.tree.cur;
    CHECK(hist_undo(&r.tree, &r.doc));
    CHECK(edit(&r, 1, 0, 0xff222222u, "side") == 1);
    HistNode *side = r.tree.cur;
    int id = side->id;
    CHECK(hist_goto(&r.tree, main_line, &r.doc));
    for (int i = 0; i < 6; i++)
        CHECK(edit(&r, 2 + i % 4, 2, 0xff333333u + (uint32_t)i, "more") >= 0);
    CHECK(hist_find(&r.tree, id) == NULL);
    CHECK(hist_on_path(&r.tree, r.tree.cur) && r.tree.root != NULL);
    rig_free(&r);
}

int main(void)
{
    test_linear_and_branching();
    test_stack_nodes();
    test_pruning();
    return CHECK_RESULT();
}
