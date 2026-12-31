/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "opticon.h"

bool option_has_icon(Command cmd, int arg)
{
    return cmd == CMD_BRUSHSHAPE || cmd == CMD_SIZE || cmd == CMD_PATTERN ||
           cmd == CMD_SHAPEMODE || (cmd == CMD_FRACTAL && arg >= 0);
}

static void frame(Image *img, int inset)
{
    int side = OPTION_ICON - 2 * inset;
    img_fill_rect(img, (Rect){inset, inset, side, 1}, 0xff000000u);
    img_fill_rect(img, (Rect){inset, inset + side - 1, side, 1}, 0xff000000u);
    img_fill_rect(img, (Rect){inset, inset, 1, side}, 0xff000000u);
    img_fill_rect(img, (Rect){inset + side - 1, inset, 1, side}, 0xff000000u);
}

void option_icon(Image *out, int x, int y, Command cmd, int arg)
{
    Image *img = img_new(OPTION_ICON, OPTION_ICON, 0xffffffffu);
    if (!img)
        return;
    int middle = OPTION_ICON / 2;
    Rect all = {0, 0, OPTION_ICON, OPTION_ICON};
    switch (cmd) {
    case CMD_BRUSHSHAPE:
        draw_stamp(img, middle, middle, 11, (BrushShape)arg, 0xff000000u);
        break;
    case CMD_SIZE:
        draw_stamp(img, middle, middle, arg > 12 ? 12 : arg, BRUSH_ROUND, 0xff000000u);
        break;
    case CMD_PATTERN:
        draw_flood(img, 0, 0, (Pattern)arg, 0xff000000u, 0xffffffffu);
        break;
    case CMD_SHAPEMODE:
        if (arg != 0)
            img_fill_rect(img, (Rect){2, 2, 10, 10}, arg == 1 ? 0xffaaaaaau : 0xff0000aau);
        if (arg != 2)
            frame(img, 2);
        break;
    case CMD_FRACTAL:
        tool_fractal(img, NULL, all, (Fractal)arg, 0xff0000aau, 0xffffffffu, 1);
        break;
    default:
        break;
    }
    frame(img, 0);
    img_blit(out, img, x, y);
    img_free(img);
}
