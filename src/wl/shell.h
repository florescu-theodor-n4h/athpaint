/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_SHELL_H
#define ATH_SHELL_H

#include "cursor.h"
#include "ui.h"

enum { SHELL_KEY_BACKSPACE = 8, SHELL_KEY_TAB = 9 };

#define SHELL_TITLE_H 18
#define SHELL_MIN_W 480
#define SHELL_MIN_H 320

typedef enum { SHELL_NONE, SHELL_MOVE, SHELL_RESIZE } ShellAction;

typedef struct {
    App *app;
    int w, h;
    bool decorate;
    int open_menu;
    int hover_x, hover_y;
    int field;
    bool drag_view;
    Image *view;
} Shell;

void shell_init(Shell *s, App *app, int w, int h, bool decorate);
void shell_free(Shell *s);
void shell_resize(Shell *s, int w, int h);
void shell_render(Shell *s, Image *out);
ShellAction shell_pointer(Shell *s, PointerPhase phase, int x, int y, int button, unsigned mods);
void shell_wheel(Shell *s, int x, int y, int dx, int dy, unsigned mods);
void shell_key(Shell *s, int key, unsigned mods);

Rect shell_canvas_rect(const Shell *s);
Rect shell_menu_title_rect(const Shell *s, int menu);
Rect shell_menu_entry_rect(const Shell *s, int menu, int entry);
Rect shell_panel_rect(const Shell *s, Panel panel);
Rect shell_dialog_field_rect(const Shell *s, int field);
Rect shell_dialog_button_rect(const Shell *s, bool cancel);
Rect shell_dialog_choice_rect(const Shell *s, int choice);
Rect shell_dialog_extra_rect(const Shell *s);
CursorKind shell_cursor(const Shell *s, int x, int y);

#endif
