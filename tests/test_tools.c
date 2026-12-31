/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "io.h"
#include "png_mini.h"

#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char *data = malloc(1 << 22);
    *len = data ? fread(data, 1, 1 << 22, f) : 0;
    fclose(f);
    return data;
}

static bool same(const Image *a, const Image *b)
{
    return a && b && a->w == b->w && a->h == b->h &&
           !memcmp(a->px, b->px, (size_t)a->w * (size_t)a->h * sizeof *a->px);
}

static void test_png(void)
{
    Image *img = img_new(300, 250, 0);
    for (int y = 0; y < img->h; y++)
        for (int x = 0; x < img->w; x++)
            img_set(img, x, y, (uint32_t)(x * 859 + y * 7919) * 2654435761u);
    unsigned char *data = NULL;
    size_t len = 0;
    CHECK(png_mini_encode(img, &data, &len));
    Image *mine = png_mini_decode(data, len);
    Image *library = io_decode_png(data, len);
    CHECK(same(img, mine));
    CHECK(same(img, library));
    CHECK(!png_mini_decode(data, len / 2));
    for (size_t at = 8; at < len && at < 400; at++) {
        data[at] ^= 0x5a;
        img_free(png_mini_decode(data, len));
        data[at] ^= 0x5a;
    }
    free(data);
    img_free(mine);
    img_free(library);
    img_free(img);

    size_t size = 0;
    unsigned char *temple = slurp(TEMPLE_PNG, &size);
    CHECK(temple && size);
    if (!temple)
        return;
    mine = png_mini_decode(temple, size);
    library = io_decode_png(temple, size);
    CHECK(same(mine, library));
    img_free(mine);
    img_free(library);
    free(temple);
}

int main(void)
{
    test_png();
    return CHECK_RESULT();
}
