/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "script.h"

#include <string.h>

int main(void)
{
    App app;
    CHECK(app_init(&app, 200, 200));
    Image *blank = img_clone(app.image);
    Rect r;
    CHECK(script_builtin_count() == 6);
    for (int i = 0; i < script_builtin_count(); i++) {
        app_command(&app, CMD_CLEAR, 0);
        CHECK(script_run_builtin(&app, i));
        CHECK(img_diff_bounds(blank, app.image, &r));
    }

    app_command(&app, CMD_CLEAR, 0);
    CHECK(script_run(&app, "penup() moveto(10, 10) heading(0) pendown() forward(20)", "t"));
    CHECK(img_get(app.image, 30, 10) == 0xff000000u);
    app_command(&app, CMD_UNDO, 0);
    CHECK(img_get(app.image, 30, 10) == 0xffffffffu);

    static const char *const forbidden[] = {
        "os.exit(1)",           "io.open('x', 'w')",     "require('os')",
        "load('return 1')()",   "dofile('x')",           "while true do end",
        "local s = 'x' while true do s = s .. s end",
        "while true do rect(0, 0, 200, 200) end",        "forward(0/0)",
        "syntax error (",         "table.move({}, 1, 9, 2)",
        "setmetatable({}, {__gc = function() while true do end end})",
    };
    for (size_t i = 0; i < sizeof forbidden / sizeof forbidden[0]; i++) {
        app.message[0] = 0;
        CHECK(!script_run(&app, forbidden[i], "t"));
        CHECK(!strncmp(app.message, "Lua:", 4));
    }
    CHECK(!script_run(&app, "\x1bLua", "t"));
    CHECK(!script_run_file(&app, "missing.lua"));

    img_free(blank);
    app_free(&app);
    return CHECK_RESULT();
}
