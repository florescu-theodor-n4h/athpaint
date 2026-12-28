/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "ribbon.h"

#define CELL 28

typedef const char *const Art[ICON_SIZE];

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

static int columns(int width)
{
    int cols = (width - 4) / CELL;
    return cols < 1 ? 1 : cols;
}

int ribbon_height(const App *app, int width)
{
    if (app->theme != THEME_RIBBON)
        return 0;
    int cols = columns(width);
    return (RIBBON_COUNT + cols - 1) / cols * CELL + 4;
}

Rect ribbon_item_rect(int width, int item)
{
    int cols = columns(width);
    return (Rect){2 + item % cols * CELL, 2 + item / cols * CELL, CELL, CELL};
}

int ribbon_hit(const App *app, int width, int x, int y)
{
    if (app->theme != THEME_RIBBON)
        return -1;
    for (int i = 0; i < RIBBON_COUNT; i++)
        if (rect_contains(ribbon_item_rect(width, i), x, y))
            return i;
    return -1;
}

const char *ribbon_label(int item)
{
    return item < RIBBON_ACTIONS ? actions[item].label : tool_names[item - RIBBON_ACTIONS];
}

void ribbon_click(App *app, int item)
{
    if (item < 0 || item >= RIBBON_COUNT || app->dialog.active)
        return;
    if (item < RIBBON_ACTIONS)
        app_command(app, actions[item].cmd, 0);
    else
        app_command(app, CMD_TOOL, item - RIBBON_ACTIONS);
}

void ribbon_render(const App *app, Image *out, Rect area)
{
    img_fill_rect(out, area, 0xffaaaaaa);
    img_fill_rect(out, (Rect){area.x, area.y + area.h - 2, area.w, 2}, 0xff0000aa);
    for (int i = 0; i < RIBBON_COUNT; i++) {
        Rect r = ribbon_item_rect(area.w, i);
        r.x += area.x;
        r.y += area.y;
        bool active = i - RIBBON_ACTIONS == (int)app->tool;
        uint32_t hi = active ? 0xff555555 : 0xffffffff, lo = active ? 0xffffffff : 0xff555555;
        img_fill_rect(out, r, active ? 0xffffffff : 0xffaaaaaa);
        img_fill_rect(out, (Rect){r.x, r.y, r.w, 1}, hi);
        img_fill_rect(out, (Rect){r.x, r.y, 1, r.h}, hi);
        img_fill_rect(out, (Rect){r.x, r.y + r.h - 1, r.w, 1}, lo);
        img_fill_rect(out, (Rect){r.x + r.w - 1, r.y, 1, r.h}, lo);
        paint(out, arts[i], r.x + (CELL - ICON_SIZE) / 2, r.y + (CELL - ICON_SIZE) / 2, 1);
    }
}
