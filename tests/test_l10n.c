/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "draw.h"
#include "font.h"
#include "l10n.h"

#include <string.h>

static void test_utf8_and_font(void)
{
    const char *s = "a\xc3\xa9\xc8\x99";
    CHECK(utf8_count(s) == 3);
    const char *p = s;
    CHECK(utf8_next(&p) == 'a' && utf8_next(&p) == 0xe9 && utf8_next(&p) == 0x219 && utf8_next(&p) == 0);
    const char *bad = "\xff\x80z";
    CHECK(utf8_next(&bad) == 0xfffd && utf8_next(&bad) == 0xfffd && utf8_next(&bad) == 'z');
    const char *cut = "\xc3";
    CHECK(utf8_next(&cut) == 0xfffd && *cut == 0);

    unsigned char e[5], acute[5], question[5], plain[5];
    font_glyph_cp('e', plain);
    font_glyph_cp(0xe9, acute);
    font_glyph_cp(0x7e0, question);
    CHECK(memcmp(plain, acute, 5) != 0);
    unsigned char qm[5];
    font_glyph_cp('?', qm);
    CHECK(!memcmp(qm, question, 5));
    for (int c = 0; c < 5; c++)
        e[c] = acute[c] & (unsigned char)~3u;
    CHECK(memcmp(e, plain, 5) == 0);

    static const int all[] = {0xc0, 0xc7, 0xd1, 0xdc, 0xdf, 0xe0, 0xe5, 0xfc, 0x102, 0x103,
                              0x218, 0x219, 0x21a, 0x21b};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        unsigned char g[5];
        font_glyph_cp(all[i], g);
        CHECK(memcmp(g, qm, 5) != 0);
    }

    Image *img = img_new(30, 10, 0);
    draw_text(img, 0, 0, "\xc3\xa9", 1, 0xff000000u);
    int top = 0;
    for (int x = 0; x < 6; x++)
        top += img_get(img, x, 0) == 0xff000000u || img_get(img, x, 1) == 0xff000000u;
    CHECK(top > 0);
    CHECK(draw_text_width("\xc3\xa9\xc3\xa9", 2) == 24);
    img_free(img);
}

static void test_catalogs(void)
{
    CHECK(l10n_count() == 5);
    CHECK(l10n_set("en") && !strcmp(l10n_tr("File"), "File") && !strcmp(l10n_code(), "en"));
    unsigned gen = l10n_generation();
    CHECK(l10n_set("ro") && l10n_generation() != gen && l10n_index() == 1);
    CHECK(!strcmp(l10n_tr("File"), "Fi\xc8\x99ier"));
    CHECK(!strcmp(l10n_tr("No such message anywhere"), "No such message anywhere"));
    CHECK(l10n_set("RO_ro.UTF-8") && l10n_set("de") && l10n_set("fr_FR") && l10n_set("es"));
    CHECK(!l10n_set("xx") && !l10n_set("rom") && !l10n_set("") && !l10n_set(NULL));
    CHECK(!strcmp(l10n_code(), "es"));
    CHECK(!strcmp(l10n_lang_name(0), "English") && !strcmp(l10n_lang_code(1), "ro"));
    CHECK(!strcmp(l10n_lang_name(1), "Rom\xc3\xa2n\xc4\x83"));

    char out[32];
    l10n_latin1("Rom\xc3\xa2n\xc4\x83 \xc8\x99\xc8\x9b \xe2\x82\xac", out, sizeof out);
    CHECK(!strcmp(out, "Rom\xe2na st ?"));
    l10n_latin1("abcdef", out, 4);
    CHECK(!strcmp(out, "abc"));

    l10n_set("en");
    CHECK(l10n_has("anything"));
}

int main(void)
{
    test_utf8_and_font();
    test_catalogs();
    return CHECK_RESULT();
}
