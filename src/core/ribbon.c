/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "ribbon.h"
#include "opticon.h"

#include <stdio.h>

#define CELL 26
#define SWATCH 14
#define ROW 17
#define CAPTION 12
#define BAND (2 * CELL + CAPTION + 3)
#define DROP_H 20

typedef const char *const Art[ICON_SIZE];

enum { RIBBON_NEW, RIBBON_OPEN, RIBBON_SAVE, RIBBON_CUT, RIBBON_COPY, RIBBON_PASTE,
       RIBBON_UNDO, RIBBON_REDO };

static const struct {
    const char *label;
    Command cmd;
} actions[RIBBON_ACTIONS] = {
    {"New...", CMD_NEW}, {"Open...", CMD_OPEN}, {"Save", CMD_SAVE},   {"Cut", CMD_CUT},
    {"Copy", CMD_COPY},  {"Paste", CMD_PASTE},  {"Undo", CMD_UNDO},   {"Redo", CMD_REDO},
};

static Art arts[RIBBON_COUNT] = {
    /* New */
    {"----------------", "---########-----", "---#oooooo##----", "---#oooooo#o#---",
     "---#oooooo####--", "---#ooooooooo#--", "---#ooooooooo#--", "---#ooooooooo#--",
     "---#ooooooooo#--", "---#ooooooooo#--", "---#ooooooooo#--", "---#ooooooooo#--",
     "---#ooooooooo#--", "---#ooooooooo#--", "---###########--", "----------------"},
    /* Open */
    {"----------------", "----------------", "-########-------", "-#yyyyyy#-------",
     "-#yyyyyy#######-", "-#yyyyyyyyyyyy#-", "-#yy###########-", "-#y#nnnnnnnnnn#-",
     "-#y#nnnnnnnnn#--", "-##nnnnnnnnnn#--", "-##nnnnnnnnn#---", "-#nnnnnnnnnn#---",
     "-############---", "----------------", "----------------", "----------------"},
    /* Save */
    {"----------------", "-##############-", "-#bb#oooooo#bb#-", "-#bb#oooooo#bb#-",
     "-#bb#oooooo#bb#-", "-#bb#oooooo#bb#-", "-#bb########bb#-", "-#bbbbbbbbbbbb#-",
     "-#bbbbbbbbbbbb#-", "-#bb########bb#-", "-#bb#aaaaa##b#-", "-#bb#aa##a##b#-",
     "-#bb#aa##a##b#-", "--##########bb#-", "---###########--", "----------------"},
    /* Cut */
    {"----------------", "---#-------#----", "---##-----##----", "----#-----#-----",
     "----##---##-----", "-----#---#------", "-----##-##------", "------###-------",
     "-------#--------", "------###-------", "---rrr#-#rrr----", "--r---r-r---r---",
     "--r---r-r---r---", "--r---r-r---r---", "---rrr---rrr----", "----------------"},
    /* Copy */
    {"----------------", "-#########------", "-#ooooooo#------", "-#o#####o#------",
     "-#ooooooo#------", "-#o###bbbbbbbbb-", "-#oooobooooooob-", "-#o###bobbbbbob-",
     "-#oooobooooooob-", "-#o###bobbbbbob-", "-#oooobooooooob-", "-#####bobbbbbob-",
     "------booooooob-", "------bbbbbbbbb-", "----------------", "----------------"},
    /* Paste */
    {"-----####-------", "-####yyyy####---", "-#nn#yyyy#nn#---", "-#nn######nn#---",
     "-#nnnnnnnnnn#---", "-#nnnn########--", "-#nnnn#oooooo#--", "-#nnnn#o####o#--",
     "-#nnnn#oooooo#--", "-#nnnn#o####o#--", "-#nnnn#oooooo#--", "-#nnnn#o####o#--",
     "-######oooooo#--", "------########--", "----------------", "----------------"},
    /* Undo */
    {"----------------", "----------------", "----b-----------", "---bb-----------",
     "--bbbbbbbb------", "-bbbbbbbbbbb----", "--bbbbbbbbbbb---", "---bb----bbbb---",
     "----b-----bbbb--", "-----------bbb--", "-----------bbb--", "----------bbbb--",
     "--------bbbbb---", "-------bbbb-----", "----------------", "----------------"},
    /* Redo */
    {"----------------", "----------------", "-----------b----", "-----------bb---",
     "------bbbbbbbb--", "----bbbbbbbbbbb-", "---bbbbbbbbbbb--", "---bbbb----bb---",
     "--bbbb-----b----", "--bbb-----------", "--bbb-----------", "--bbbb----------",
     "---bbbbb--------", "-----bbbb-------", "----------------", "----------------"},
    /* FreeSel */
    {"----------------", "-----##-##------", "---##------##---", "--#----------#--",
     "-------------#--", "-#--------------", "-#------------#-", "--------------#-",
     "-#-----------#--", "--#-------##----", "---##--#--------", "------#---------",
     "-----#----------", "-----#----------", "------##--------", "----------------"},
    /* Select */
    {"----------------", "----------------", "-##-##-##-##-##-", "-#------------#-",
     "----------------", "-#------------#-", "-#------------#-", "----------------",
     "-#------------#-", "-#------------#-", "----------------", "-#------------#-",
     "-##-##-##-##-##-", "----------------", "----------------", "----------------"},
    /* Eraser */
    {"----------------", "----------------", "---------####---", "--------#mmmm#--",
     "-------#mmmmmm#-", "------#mmmmmm#--", "-----#mmmmmm#---", "----#ommmmm#----",
     "---#oo#mmm#-----", "--#oooo#m#------", "--#ooooo#-------", "---#ooo#--------",
     "----###---------", "----------------", "-##############-", "----------------"},
    /* Fill */
    {"----------------", "------##--------", "-----#--#-------", "-----#-##-------",
     "-----##aa#------", "----#aaaaa#-----", "---#aaaaaaa#bb--", "--#aaaaaaaaa#bb-",
     "--#aaaaaaaaa#bb-", "---#aaaaaaa#-bb-", "----#aaaaa#--bb-", "-----#aaa#---bb-",
     "------#a#-----b-", "-------#--------", "----------------", "----------------"},
    /* Pick */
    {"----------------", "-----------###--", "----------#####-", "----------#####-",
     "-------########-", "--------#####---", "---------###----", "-------#oo##----",
     "------#ooo#-----", "-----#ooo#------", "----#ooo#-------", "---#coo#--------",
     "--#ccc#---------", "--#cc#----------", "-#-##-----------", "----------------"},
    /* Zoom */
    {"----------------", "----####--------", "--##cccc##------", "--#ccoocc#------",
     "-#ccocccccc#----", "-#cocccccccc#---", "-#cccccccccc#---", "-#cccccccccc#---",
     "--#cccccccc#----", "--##cccccc##----", "----######nn#---", "-----------nnn#-",
     "------------nnn#", "-------------nn#", "--------------#-", "----------------"},
    /* Pencil */
    {"----------------", "-----------##---", "----------#rr#--", "---------#arrr#-",
     "--------#yaar#--", "-------#yyya#---", "------#yyyy#----", "-----#yyyy#-----",
     "----#yyyy#------", "---#yyyy#-------", "--#yyyy#--------", "--#nyy#---------",
     "--#nn#----------", "--##------------", "----------------", "----------------"},
    /* Brush */
    {"----------------", "-------------##-", "------------#nn#", "-----------#nnn#",
     "----------#nnn#-", "---------#nnn#--", "--------#nnn#---", "-------#aaa#----",
     "------#aaa#-----", "----####a#------", "---#bbbb#-------", "--#bbbbb#-------",
     "--#bbbbb#-------", "-#bbbbb#--------", "-######---------", "----------------"},
    /* Spray */
    {"----------------", "--b-b-----------", "-b-b-b--###-----", "--b-b-b-#a#-----",
     "-b-b--#######---", "--b---#rrrrr#---", "------#rrrrr#---", "------#ooooo#---",
     "------#oyyyo#---", "------#oyyyo#---", "------#ooooo#---", "------#rrrrr#---",
     "------#rrrrr#---", "------#######---", "----------------", "----------------"},
    /* Text */
    {"----------------", "----------------", "-------##-------", "------####------",
     "------####------", "-----##--##-----", "-----##--##-----", "----##----##----",
     "----########----", "---##########---", "---##------##---", "--##--------##--",
     "-####------####-", "----------------", "----------------", "----------------"},
    /* Line */
    {"----------------", "-------------##-", "------------###-", "-----------###--",
     "----------###---", "---------###----", "--------###-----", "-------###------",
     "------###-------", "-----###--------", "----###---------", "---###----------",
     "--###-----------", "-###------------", "-##-------------", "----------------"},
    /* Curve */
    {"----------------", "---------####---", "-------##----##-", "------#-------#-",
     "-----#----------", "-----#----------", "------#---------", "-------##-------",
     "---------##-----", "----------#-----", "----------#-----", "---------#------",
     "-#-----##-------", "-##--##---------", "---##-----------", "----------------"},
    /* Rect */
    {"----------------", "----------------", "-##############-", "-#yyyyyyyyyyyy#-",
     "-#yyyyyyyyyyyy#-", "-#yyyyyyyyyyyy#-", "-#yyyyyyyyyyyy#-", "-#yyyyyyyyyyyy#-",
     "-#yyyyyyyyyyyy#-", "-#yyyyyyyyyyyy#-", "-#yyyyyyyyyyyy#-", "-#yyyyyyyyyyyy#-",
     "-##############-", "----------------", "----------------", "----------------"},
    /* Polygon */
    {"----------------", "-########-------", "-#gggggg#-------", "-#ggggggg#------",
     "-#gggggggg#-----", "-#ggggggggg#----", "-#gggggggggg###-", "-#ggggggggggggg#",
     "-#ggggggggggggg#", "-#ggggggggggggg#", "-#ggggggggggggg#", "-#ggggggggggggg#",
     "-###############", "----------------", "----------------", "----------------"},
    /* Ellipse */
    {"----------------", "----------------", "-----######-----", "---##cccccc##---",
     "--#cccccccccc#--", "-#cccccccccccc#-", "-#cccccccccccc#-", "-#cccccccccccc#-",
     "-#cccccccccccc#-", "--#cccccccccc#--", "---##cccccc##---", "-----######-----",
     "----------------", "----------------", "----------------", "----------------"},
    /* RRect */
    {"----------------", "----------------", "---##########---", "--#mmmmmmmmmm#--",
     "-#mmmmmmmmmmmm#-", "-#mmmmmmmmmmmm#-", "-#mmmmmmmmmmmm#-", "-#mmmmmmmmmmmm#-",
     "-#mmmmmmmmmmmm#-", "-#mmmmmmmmmmmm#-", "--#mmmmmmmmmm#--", "---##########---",
     "----------------", "----------------", "----------------", "----------------"},
    /* Star */
    {"-------##-------", "-------##-------", "------#yy#------", "------#yy#------",
     "-----#yyyy#-----", "######yyyy######", "-#yyyyyyyyyyyy#-", "--##yyyyyyyy##--",
     "----#yyyyyy#----", "----#yyyyyy#----", "---#yyyyyyyy#---", "---#yyy##yyy#---",
     "--#yy##--##yy#--", "--###------###--", "----------------", "----------------"},
    /* Ngon */
    {"----------------", "----########----", "----#rrrrrr#----", "---#rrrrrrrr#---",
     "---#rrrrrrrr#---", "--#rrrrrrrrrr#--", "--#rrrrrrrrrr#--", "-#rrrrrrrrrrrr#-",
     "--#rrrrrrrrrr#--", "--#rrrrrrrrrr#--", "---#rrrrrrrr#---", "---#rrrrrrrr#---",
     "----#rrrrrr#----", "----########----", "----------------", "----------------"},
    /* Gradient */
    {"----------------", "-##############-", "-#bbbBbBBBcoco#-", "-#bbbbBBBBccoo#-",
     "-#bbbBbBBBcoco#-", "-#bbbbBBBBccoo#-", "-#bbbBbBBBcoco#-", "-#bbbbBBBBccoo#-",
     "-#bbbBbBBBcoco#-", "-#bbbbBBBBccoo#-", "-#bbbBbBBBcoco#-", "-#bbbbBBBBccoo#-",
     "-##############-", "----------------", "----------------", "----------------"},
    /* Path */
    {"----------------", "------------rrr-", "------------rrr-", "------------rrr-",
     "-------------#--", "------------#---", "--------####----", "-------#--------",
     "-------#--------", "-------#--------", "----###---------", "---#------------",
     "-ggg------------", "-ggg------------", "-ggg------------", "----------------"},
    /* Graph */
    {"----------------", "------###-------", "------#r#-------", "------###-------",
     "-----#---#------", "----#-----#-----", "---#-------#----", "-###-------###--",
     "-#g#########b#--", "-###-------###--", "---#-------#----", "----#-----#-----",
     "-----#-###------", "------##y#------", "-------###------", "----------------"},
    /* Wand */
    {"----------------", "---y--------y---", "------------y---", "----------yyyyy-",
     "------------y---", "---------##-y---", "--------##------", "-------##-------",
     "------##--------", "-----nn---------", "----nn----------", "---nn-----------",
     "--nn------------", "-nn-------------", "----------------", "----------------"},
    /* Maze */
    {"################", "#--------------#", "#-####-#######-#", "#-#----#-----#-#",
     "#-#-####-###-#-#", "#-#------#---#-#", "#-########-###-#", "#--------#-#---#",
     "########-#-#-###", "#------#-#-#---#", "#-####-#-#-###-#", "#-#----#-----#-#",
     "#-#-########-#-#", "#-#----------#-#", "#-############-#", "################"},
    /* Fractal */
    {"----------------", "-------##-------", "------####------", "------####------",
     "-----##--##-----", "----########----", "----##----##----", "---####--####---",
     "---#--------#---", "--###------###--", "--###------###--", "-##--##--##--##-",
     "-##--##--##--##-", "################", "----------------", "----------------"},
    /* Mesh */
    {"----------------", "-----#########--", "----#cccccc##---", "---#cccccc#b#---",
     "--#########bb#--", "--#ooooooo#bb#--", "--#ooooooo#bb#--", "--#ooooooo#bb#--",
     "--#ooooooo#bb#--", "--#ooooooo#bb#--", "--#ooooooo#b#---", "--#ooooooo##----",
     "--#########-----", "----------------", "----------------", "----------------"},
    /* Measure */
    {"----------------", "----------------", "----------------", "----------------",
     "################", "#yyyyyyyyyyyyyy#", "#y#yy#yy#yy#yy##", "#y#yy#yy#yy#yy##",
     "#yyyy#yyyyy#yyy#", "#yyyyyyyyyyyyyy#", "################", "----------------",
     "----------------", "----------------", "----------------", "----------------"},
    /* Pan */
    {"----------------", "-------##-------", "----##o##o##----", "---#oo#oo#oo#---",
     "---#oo#oo#oo###-", "---#oo#oo#oo#o#-", "---#oo#oo#oo#o#-", "-##-#ooooooooo#-",
     "-#o##ooooooooo#-", "-#oo#oooooooo#--", "--#ooooooooooo#-", "---#ooooooooo#--",
     "----#oooooooo#--", "-----#oooooo#---", "-----########---", "----------------"},
};

static Art temple = {
    "-------yy-------", "-------yy-------", "-----yyyyyy-----", "-------yy-------",
    "-------yy-------", "------bbbb------", "----bbBBBBbb----", "--bbBBBBBBBBbb--",
    "bbbbbbbbbbbbbbbb", "-oo-oo-oo-oo-oo-", "-oa-oa-oa-oa-oa-", "-oa-oa##oa-oa-oa",
    "-oa-oa##oa-oa-oa", "-oa-oa##oa-oa-oa", "aaaaaaaaaaaaaaaa", "dddddddddddddddd",
};

static uint32_t ink(char code)
{
    switch (code) {
    case '#': return 0xff000000;
    case 'o': return 0xffffffff;
    case 'b': return 0xff0000aa;
    case 'B': return 0xff5555ff;
    case 'g': return 0xff00aa00;
    case 'c': return 0xff55ffff;
    case 'r': return 0xffaa0000;
    case 'm': return 0xffff55ff;
    case 'n': return 0xffaa5500;
    case 'y': return 0xffffff55;
    case 'a': return 0xffaaaaaa;
    case 'd': return 0xff555555;
    default: return 0;
    }
}

static void paint(Image *out, const char *const *rows, int x, int y, int scale)
{
    for (int j = 0; j < ICON_SIZE; j++)
        for (int i = 0; i < ICON_SIZE && rows[j][i]; i++) {
            uint32_t color = ink(rows[j][i]);
            if (color)
                img_fill_rect(out, (Rect){x + i * scale, y + j * scale, scale, scale}, color);
        }
}

void icon_temple(Image *out, int x, int y, int scale)
{
    paint(out, temple, x, y, scale);
}

enum { GROUP_CLIPBOARD, GROUP_FILE, GROUP_TOOLS, GROUP_SELECT, GROUP_BRUSHES, GROUP_SHAPES,
       GROUP_SIZE, GROUP_MORE, GROUP_COLORS, GROUP_COUNT };

static const char *const captions[GROUP_COUNT] = {
    "Clipboard", "File", "Tools", "Select", "Brushes", "Shapes", "Size", "More", "Colors",
};

static const int sizes[] = {1, 2, 4, 8, 16, 32};

typedef struct {
    int group, first, count;
} Drop;

static const Drop drops[RIBBON_DROPS] = {
    {GROUP_SELECT, TOOL_FREESELECT, 2},
    {GROUP_BRUSHES, TOOL_BRUSH, 2},
    {GROUP_SHAPES, TOOL_LINE, TOOL_PATH - TOOL_LINE + 1},
    {GROUP_SIZE, 0, (int)(sizeof sizes / sizeof sizes[0])},
    {GROUP_MORE, TOOL_GRAPH, TOOL_PAN - TOOL_GRAPH + 1},
};

typedef struct {
    Rect items[RIBBON_IDS];
    Rect groups[GROUP_COUNT];
    int height;
} Layout;

static int group_width(int group)
{
    static const int content[GROUP_COUNT] = {52, 78, 78, 44, 44, 44, 40, 40,
                                             58 + PALETTE_SIZE / 2 * SWATCH};
    int text = draw_text_width(_(captions[group]), 1) + 8;
    return content[group] > text ? content[group] : text;
}

static void arrange(int width, Layout *l)
{
    *l = (Layout){0};
    int x = 2, y = 0;
    for (int g = 0; g < GROUP_COUNT; g++) {
        int w = group_width(g);
        if (x > 2 && x + w + 4 > width) {
            x = 2;
            y += BAND;
        }
        l->groups[g] = (Rect){x, y, w + 4, BAND};
        x += w + 7;
    }
    l->height = y + BAND + 2;

    Rect r = l->groups[GROUP_CLIPBOARD];
    int left = r.x + (r.w - 2 * CELL) / 2;
    l->items[RIBBON_PASTE] = (Rect){left, r.y + 2, CELL, 2 * CELL};
    l->items[RIBBON_CUT] = (Rect){left + CELL, r.y + 2, CELL, CELL};
    l->items[RIBBON_COPY] = (Rect){left + CELL, r.y + 2 + CELL, CELL, CELL};

    static const int file_items[] = {RIBBON_NEW, RIBBON_OPEN, RIBBON_SAVE, RIBBON_UNDO,
                                     RIBBON_REDO};
    static const int tool_items[] = {TOOL_PENCIL, TOOL_FILL, TOOL_TEXT, TOOL_ERASER, TOOL_PICK,
                                     TOOL_ZOOM};
    r = l->groups[GROUP_FILE];
    left = r.x + (r.w - 3 * CELL) / 2;
    for (int i = 0; i < 5; i++)
        l->items[file_items[i]] =
            (Rect){left + i % 3 * CELL, r.y + 2 + i / 3 * CELL, CELL, CELL};
    r = l->groups[GROUP_TOOLS];
    left = r.x + (r.w - 3 * CELL) / 2;
    for (int i = 0; i < 6; i++)
        l->items[RIBBON_ACTIONS + tool_items[i]] =
            (Rect){left + i % 3 * CELL, r.y + 2 + i / 3 * CELL, CELL, CELL};

    for (int d = 0; d < RIBBON_DROPS; d++) {
        r = l->groups[drops[d].group];
        l->items[RIBBON_DROP + d] = (Rect){r.x + 2, r.y + 2, r.w - 4, 2 * CELL};
    }

    r = l->groups[GROUP_COLORS];
    l->items[RIBBON_FG] = (Rect){r.x + 4, r.y + 2, 26, 2 * CELL};
    l->items[RIBBON_BG] = (Rect){r.x + 32, r.y + 2, 26, 2 * CELL};
    for (int i = 0; i < PALETTE_SIZE; i++)
        l->items[RIBBON_COLOR + i] = (Rect){r.x + 62 + i % (PALETTE_SIZE / 2) * SWATCH,
                                            r.y + 2 + i / (PALETTE_SIZE / 2) * ROW,
                                            SWATCH, ROW};
    for (int i = 0; i < CUSTOM_COLORS; i++)
        l->items[RIBBON_CUSTOM + i] = (Rect){r.x + 62 + i * SWATCH, r.y + 2 + 2 * ROW,
                                             SWATCH, ROW};
}

int ribbon_height(const App *app, int width)
{
    if (app->theme != THEME_RIBBON)
        return 0;
    Layout l;
    arrange(width, &l);
    return l.height;
}

Rect ribbon_item_rect(int width, int item)
{
    Layout l;
    arrange(width, &l);
    return item >= 0 && item < RIBBON_IDS ? l.items[item] : (Rect){0, 0, 0, 0};
}

int ribbon_hit(const App *app, int width, int x, int y)
{
    if (app->theme != THEME_RIBBON)
        return -1;
    Layout l;
    arrange(width, &l);
    for (int i = 0; i < RIBBON_IDS; i++)
        if (rect_contains(l.items[i], x, y))
            return i;
    return -1;
}

const char *ribbon_label(int item)
{
    if (item < 0 || item >= RIBBON_IDS)
        return "";
    if (item < RIBBON_ACTIONS)
        return actions[item].label;
    if (item < RIBBON_DROP)
        return tool_names[item - RIBBON_ACTIONS];
    if (item < RIBBON_FG)
        return captions[drops[item - RIBBON_DROP].group];
    return item == RIBBON_FG   ? "Foreground color"
           : item == RIBBON_BG ? "Background color"
                               : "Color";
}

void ribbon_click(App *app, int item, int button)
{
    if (item < 0 || item >= RIBBON_IDS || app->dialog.active)
        return;
    int open = app->ribbon_open;
    app->ribbon_open = 0;
    if (item >= RIBBON_CUSTOM) {
        int at = item - RIBBON_CUSTOM;
        if (at >= app->ncustom)
            return;
        if (button == 3)
            app->bg = app->custom[at];
        else
            app_command(app, CMD_CUSTOM_COLOR, at);
    } else if (item >= RIBBON_COLOR) {
        if (button == 3)
            app->bg = app->palette[item - RIBBON_COLOR];
        else
            app_command(app, CMD_FG, item - RIBBON_COLOR);
    } else if (button != 1) {
        return;
    } else if (item < RIBBON_ACTIONS) {
        app_command(app, actions[item].cmd, 0);
    } else if (item < RIBBON_DROP) {
        app_command(app, CMD_TOOL, item - RIBBON_ACTIONS);
    } else if (item < RIBBON_FG) {
        int drop = item - RIBBON_DROP + 1;
        app->ribbon_open = open == drop ? 0 : drop;
    } else {
        app_command(app, item == RIBBON_FG ? CMD_EDITFG : CMD_EDITBG, 0);
    }
}

static int drop_rows(const Drop *d)
{
    return d->count + (d->group == GROUP_BRUSHES ? BRUSH_COUNT : 0);
}

static const char *drop_name(const Drop *d, int row)
{
    return row < d->count ? tool_names[d->first + row] : brush_names[row - d->count];
}

Rect ribbon_drop_rect(const App *app, int width)
{
    int d = app->ribbon_open - 1;
    if (app->theme != THEME_RIBBON || d < 0 || d >= RIBBON_DROPS)
        return (Rect){0, 0, 0, 0};
    Layout l;
    arrange(width, &l);
    Rect from = l.items[RIBBON_DROP + d];
    int w = 60;
    for (int i = 0; drops[d].group != GROUP_SIZE && i < drop_rows(&drops[d]); i++) {
        int text = draw_text_width(_(drop_name(&drops[d], i)), 1) + DROP_H + 16;
        w = text > w ? text : w;
    }
    int x = from.x + w + 4 > width ? width - w - 4 : from.x;
    return (Rect){x < 0 ? 0 : x, from.y + from.h, w + 4, drop_rows(&drops[d]) * DROP_H + 4};
}

void ribbon_drop_click(App *app, int width, int x, int y)
{
    Rect r = ribbon_drop_rect(app, width);
    if (!rect_contains(r, x, y) || app->dialog.active)
        return;
    const Drop *d = &drops[app->ribbon_open - 1];
    int row = (y - r.y - 2) / DROP_H;
    if (row < 0 || row >= drop_rows(d))
        return;
    app->ribbon_open = 0;
    if (d->group == GROUP_SIZE) {
        app_command(app, CMD_SIZE, sizes[row]);
    } else if (row < d->count) {
        app_command(app, CMD_TOOL, d->first + row);
    } else {
        app_command(app, CMD_TOOL, TOOL_BRUSH);
        app_command(app, CMD_BRUSHSHAPE, row - d->count);
    }
}

static void bevel(Image *out, Rect r, uint32_t face, bool sunken)
{
    uint32_t hi = sunken ? 0xff555555 : 0xffffffff, lo = sunken ? 0xffffffff : 0xff555555;
    img_fill_rect(out, r, face);
    img_fill_rect(out, (Rect){r.x, r.y, r.w, 1}, hi);
    img_fill_rect(out, (Rect){r.x, r.y, 1, r.h}, hi);
    img_fill_rect(out, (Rect){r.x, r.y + r.h - 1, r.w, 1}, lo);
    img_fill_rect(out, (Rect){r.x + r.w - 1, r.y, 1, r.h}, lo);
}

static void centred(Image *out, Rect r, int y, const char *text, uint32_t color)
{
    draw_text(out, r.x + (r.w - draw_text_width(text, 1)) / 2, y, text, 1, color);
}

void ribbon_drop_render(const App *app, Image *out, Rect r)
{
    if (!r.w || !app->ribbon_open)
        return;
    const Drop *d = &drops[app->ribbon_open - 1];
    img_fill_rect(out, r, 0xff0000aa);
    img_fill_rect(out, (Rect){r.x + 2, r.y + 2, r.w - 4, r.h - 4}, 0xffffffff);
    for (int i = 0; i < drop_rows(d); i++) {
        Rect row = {r.x + 2, r.y + 2 + i * DROP_H, r.w - 4, DROP_H};
        bool size = d->group == GROUP_SIZE;
        bool active = size           ? app->size == sizes[i]
                      : i < d->count ? (int)app->tool == d->first + i
                                     : (int)app->brush == i - d->count;
        if (active)
            img_fill_rect(out, row, 0xff0000aa);
        uint32_t text = active ? 0xffffff55 : 0xff000000;
        int icon = (DROP_H - OPTION_ICON) / 2;
        if (size) {
            char label[16];
            snprintf(label, sizeof label, "%dpx", sizes[i]);
            option_icon(out, row.x + 2, row.y + icon, CMD_SIZE, sizes[i]);
            centred(out, row, row.y + 6, label, text);
            continue;
        }
        if (i < d->count) {
            img_fill_rect(out, (Rect){row.x + 1, row.y + 1, DROP_H - 2, DROP_H - 2}, 0xffaaaaaa);
            paint(out, arts[RIBBON_ACTIONS + d->first + i], row.x + 2, row.y + 2, 1);
        } else {
            option_icon(out, row.x + 3, row.y + icon, CMD_BRUSHSHAPE, i - d->count);
        }
        draw_text(out, row.x + DROP_H + 4, row.y + 6, _(drop_name(d, i)), 1, text);
    }
}

static void render_drop_button(const App *app, Image *out, const Drop *d, Rect r, bool open)
{
    bool size = d->group == GROUP_SIZE;
    int tool = (int)app->tool;
    bool mine = !size && tool >= d->first && tool < d->first + d->count;
    bevel(out, r, mine || open ? 0xffffffff : 0xffaaaaaa, mine || open);
    if (size) {
        char label[16];
        snprintf(label, sizeof label, "%dpx", app->size);
        centred(out, r, r.y + 16, label, 0xff0000aa);
    } else {
        paint(out, arts[RIBBON_ACTIONS + (mine ? tool : d->first)], r.x + (r.w - 32) / 2,
              r.y + 6, 2);
    }
    for (int i = 0; i < 4; i++)
        img_fill_rect(out, (Rect){r.x + r.w / 2 - 4 + i, r.y + r.h - 9 + i, 8 - 2 * i, 1},
                      0xff000000);
}

void ribbon_render(const App *app, Image *out, Rect area)
{
    Layout l;
    arrange(area.w, &l);
    img_fill_rect(out, area, 0xffaaaaaa);
    img_fill_rect(out, (Rect){area.x, area.y + area.h - 2, area.w, 2}, 0xff0000aa);
    for (int i = 0; i < RIBBON_IDS; i++) {
        l.items[i].x += area.x;
        l.items[i].y += area.y;
    }
    for (int g = 0; g < GROUP_COUNT; g++) {
        Rect r = l.groups[g];
        r.x += area.x;
        r.y += area.y;
        img_fill_rect(out, (Rect){r.x, r.y + BAND - CAPTION, r.w, CAPTION - 1}, 0xff0000aa);
        centred(out, r, r.y + BAND - CAPTION + 2, _(captions[g]), 0xffffffff);
        img_fill_rect(out, (Rect){r.x + r.w + 1, r.y + 2, 1, BAND - 3}, 0xff555555);
        img_fill_rect(out, (Rect){r.x + r.w + 2, r.y + 2, 1, BAND - 3}, 0xffffffff);
    }
    for (int i = 0; i < RIBBON_DROP; i++) {
        Rect r = l.items[i];
        if (!r.w)
            continue;
        bool active = i - RIBBON_ACTIONS == (int)app->tool;
        bevel(out, r, active ? 0xffffffff : 0xffaaaaaa, active);
        int scale = r.h > CELL ? 1 : 1;
        paint(out, arts[i], r.x + (r.w - ICON_SIZE * scale) / 2,
              r.y + (r.h - ICON_SIZE * scale) / 2, scale);
    }
    for (int d = 0; d < RIBBON_DROPS; d++)
        render_drop_button(app, out, &drops[d], l.items[RIBBON_DROP + d],
                           app->ribbon_open == d + 1);
    uint32_t fg = img_over(0xffffffffu, app->fg), bg = img_over(0xffffffffu, app->bg);
    bevel(out, l.items[RIBBON_FG], fg, false);
    centred(out, l.items[RIBBON_FG], l.items[RIBBON_FG].y + 22, "F",
            (fg & 0xff00) > 0x8000 ? 0xff000000 : 0xffffffff);
    bevel(out, l.items[RIBBON_BG], bg, false);
    centred(out, l.items[RIBBON_BG], l.items[RIBBON_BG].y + 22, "B",
            (bg & 0xff00) > 0x8000 ? 0xff000000 : 0xffffffff);
    for (int i = 0; i < PALETTE_SIZE; i++)
        bevel(out, l.items[RIBBON_COLOR + i], app->palette[i], true);
    for (int i = 0; i < CUSTOM_COLORS; i++)
        bevel(out, l.items[RIBBON_CUSTOM + i],
              i < app->ncustom ? img_over(0xffffffffu, app->custom[i]) : 0xffaaaaaa, true);
}
