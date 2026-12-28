/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "script.h"
#include "scripts_gen.h"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEMORY_LIMIT (32u * 1024u * 1024u)
#define HOOK_STEP 10000
#define HOOK_BUDGET 5000
#define WORK_LIMIT 200000000LL

typedef struct {
    App *app;
    double x, y, heading;
    bool pen;
    int width;
    uint32_t color;
    size_t memory;
    int ticks;
    long long work;
} Context;

static void *limited_alloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
    Context *c = ud;
    size_t old = ptr ? osize : 0;
    if (!nsize) {
        free(ptr);
        c->memory -= old;
        return NULL;
    }
    if (nsize > old && c->memory + (nsize - old) > MEMORY_LIMIT)
        return NULL;
    void *p = realloc(ptr, nsize);
    if (p)
        c->memory = c->memory - old + nsize;
    return p;
}

static void hook(lua_State *L, lua_Debug *ar)
{
    (void)ar;
    void *ud;
    lua_getallocf(L, &ud);
    Context *c = ud;
    if (++c->ticks > HOOK_BUDGET) {
        c->ticks = HOOK_BUDGET;
        lua_sethook(L, hook, LUA_MASKCOUNT, 1);
        luaL_error(L, "script ran too long");
    }
}

static Context *ctx(lua_State *L)
{
    void *ud;
    lua_getallocf(L, &ud);
    return ud;
}

static void spend(lua_State *L, long long cost)
{
    Context *c = ctx(L);
    c->work += cost > 0 ? cost : 1;
    if (c->work > WORK_LIMIT)
        luaL_error(L, "script drew too much");
}

static int coord(lua_State *L, int arg)
{
    double v = luaL_checknumber(L, arg);
    if (!(v > -1e6))
        v = -1e6;
    if (v > 1e6)
        v = 1e6;
    return (int)lround(v);
}

static void pen_line(lua_State *L, Point a, Point b)
{
    Context *c = ctx(L);
    Image *img = c->app->image;
    double span = hypot(b.x - a.x, b.y - a.y);
    spend(L, (long long)(span + 1) * c->width * c->width);
    if ((a.x < -c->width && b.x < -c->width) || (a.y < -c->width && b.y < -c->width) ||
        (a.x > img->w + c->width && b.x > img->w + c->width) ||
        (a.y > img->h + c->width && b.y > img->h + c->width))
        return;
    draw_line(img, a, b, c->width, BRUSH_ROUND, c->color);
}

static void move_to(lua_State *L, double x, double y)
{
    Context *c = ctx(L);
    if (!isfinite(x) || !isfinite(y))
        luaL_error(L, "turtle position is not a number");
    x = fmax(-1e6, fmin(1e6, x));
    y = fmax(-1e6, fmin(1e6, y));
    if (c->pen)
        pen_line(L, (Point){(int)lround(c->x), (int)lround(c->y)},
                 (Point){(int)lround(x), (int)lround(y)});
    c->x = x;
    c->y = y;
}

static int l_forward(lua_State *L)
{
    Context *c = ctx(L);
    double d = luaL_checknumber(L, 1), a = c->heading * acos(-1.0) / 180;
    spend(L, 1);
    move_to(L, c->x + d * cos(a), c->y - d * sin(a));
    return 0;
}

static int l_turn(lua_State *L)
{
    Context *c = ctx(L);
    c->heading = fmod(c->heading + luaL_checknumber(L, 1), 360);
    return 0;
}

static int l_heading(lua_State *L)
{
    ctx(L)->heading = fmod(luaL_checknumber(L, 1), 360);
    return 0;
}

static int l_penup(lua_State *L)
{
    ctx(L)->pen = false;
    return 0;
}

static int l_pendown(lua_State *L)
{
    ctx(L)->pen = true;
    return 0;
}

static int l_goto(lua_State *L)
{
    move_to(L, luaL_checknumber(L, 1), luaL_checknumber(L, 2));
    return 0;
}

static int l_position(lua_State *L)
{
    lua_pushnumber(L, ctx(L)->x);
    lua_pushnumber(L, ctx(L)->y);
    lua_pushnumber(L, ctx(L)->heading);
    return 3;
}

static int l_width(lua_State *L)
{
    lua_Integer w = luaL_checkinteger(L, 1);
    ctx(L)->width = w < 1 ? 1 : w > 64 ? 64 : (int)w;
    return 0;
}

static int l_color(lua_State *L)
{
    lua_Integer v = luaL_checkinteger(L, 1);
    ctx(L)->color = 0xff000000u | ((uint32_t)v & 0xffffffu);
    return 0;
}

static int l_line(lua_State *L)
{
    Point a = {coord(L, 1), coord(L, 2)}, b = {coord(L, 3), coord(L, 4)};
    pen_line(L, a, b);
    return 0;
}

static int l_rect(lua_State *L)
{
    Context *c = ctx(L);
    int x = coord(L, 1), y = coord(L, 2), w = coord(L, 3), h = coord(L, 4);
    Image *img = c->app->image;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > img->w ? img->w : x + w, y1 = y + h > img->h ? img->h : y + h;
    if (x1 > x0 && y1 > y0) {
        spend(L, (long long)(x1 - x0) * (y1 - y0));
        img_fill_rect(img, (Rect){x0, y0, x1 - x0, y1 - y0}, c->color);
    }
    spend(L, 1);
    return 0;
}

static int l_size(lua_State *L)
{
    lua_pushinteger(L, ctx(L)->app->image->w);
    lua_pushinteger(L, ctx(L)->app->image->h);
    return 2;
}

static int l_colors(lua_State *L)
{
    lua_pushinteger(L, ctx(L)->app->fg & 0xffffffu);
    lua_pushinteger(L, ctx(L)->app->bg & 0xffffffu);
    return 2;
}

static const luaL_Reg api[] = {
    {"forward", l_forward}, {"turn", l_turn},         {"heading", l_heading},
    {"penup", l_penup},     {"pendown", l_pendown},   {"moveto", l_goto},
    {"position", l_position}, {"width", l_width},     {"color", l_color},
    {"line", l_line},       {"rect", l_rect},         {"size", l_size},
    {"colors", l_colors},   {NULL, NULL},
};

static int setup(lua_State *L)
{
    static const luaL_Reg libs[] = {
        {LUA_GNAME, luaopen_base},
        {LUA_MATHLIBNAME, luaopen_math},
    };
    for (size_t i = 0; i < sizeof libs / sizeof libs[0]; i++) {
        luaL_requiref(L, libs[i].name, libs[i].func, 1);
        lua_pop(L, 1);
    }
    static const char *const removed[] = {"dofile", "loadfile", "load", "require", "print",
                                          "collectgarbage", "pcall", "xpcall",
                                          "setmetatable"};
    for (size_t i = 0; i < sizeof removed / sizeof removed[0]; i++) {
        lua_pushnil(L);
        lua_setglobal(L, removed[i]);
    }
    lua_pushglobaltable(L);
    luaL_setfuncs(L, api, 0);
    lua_pop(L, 1);
    return 0;
}

bool script_run(App *app, const char *source, const char *chunk)
{
    if (app->doc.leaf->locked) {
        snprintf(app->message, sizeof app->message, "%s", _("Layer is locked"));
        return false;
    }
    Context c = {.app = app, .x = app->image->w / 2.0, .y = app->image->h / 2.0, .heading = 90,
                 .pen = true, .width = 1, .color = app->fg};
    lua_State *L = lua_newstate(limited_alloc, &c);
    if (!L) {
        snprintf(app->message, sizeof app->message, "Lua: out of memory");
        return false;
    }
    lua_pushcfunction(L, setup);
    int status = lua_pcall(L, 0, 0, 0);
    bool checkpointed = false;
    if (status == LUA_OK) {
        status = luaL_loadbufferx(L, source, strlen(source), chunk, "t");
        if (status == LUA_OK) {
            app_checkpoint(app);
            snprintf(app->label, sizeof app->label, "Script");
            checkpointed = true;
            lua_sethook(L, hook, LUA_MASKCOUNT, HOOK_STEP);
            status = lua_pcall(L, 0, 0, 0);
        }
    }
    if (status != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        snprintf(app->message, sizeof app->message, "Lua: %.150s", err ? err : "error");
    }
    lua_close(L);
    if (checkpointed)
        app_touch(app);
    return status == LUA_OK;
}

int script_builtin_count(void)
{
    return (int)(sizeof builtins / sizeof builtins[0]);
}

const char *script_builtin_name(int i)
{
    return i >= 0 && i < script_builtin_count() ? builtins[i].name : "";
}

bool script_run_builtin(App *app, int i)
{
    if (i < 0 || i >= script_builtin_count())
        return false;
    return script_run(app, builtins[i].source, builtins[i].name);
}

bool script_run_file(App *app, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(app->message, sizeof app->message, "Cannot open %.120s", path);
        return false;
    }
    static char source[65536];
    size_t n = fread(source, 1, sizeof source - 1, f);
    bool whole = !ferror(f) && feof(f);
    fclose(f);
    if (!whole) {
        snprintf(app->message, sizeof app->message, "Script unreadable or over 64 KiB");
        return false;
    }
    source[n] = 0;
    return script_run(app, source, "script");
}
