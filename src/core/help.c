/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "help.h"
#include "doldoc.h"
#include "doldoc_sprite.h"
#include "font.h"
#include "io.h"
#include "report.h"
#include "ribbon.h"
#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "docs_gen.h"

#define HOME "@home"
#define BACK_DEPTH 16
#define DD_LIMIT (64u << 20)
#define NOTES_MARK "$AN,\"\",A=\"notes\"$\n"
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))

static const char *const bar_names[] = {"Back", "Document", "Manual", "Paint"};
static const char *const link_names[] = {
    "Paint", "New...", "Open...", "Save", "Save As...", "Print...", "Undo", "Redo", "Manual",
};

static const struct {
    Command cmd;
    const char *target;
} commands[] = {
    {CMD_NONE, "paint"},  {CMD_NEW, "new"},       {CMD_OPEN, "open"},
    {CMD_SAVE, "save"},   {CMD_SAVEAS, "saveas"}, {CMD_PRINTDLG, "print"},
    {CMD_UNDO, "undo"},   {CMD_REDO, "redo"},     {CMD_MANUAL, "manual"},
    {CMD_NOTE, "note"},   {CMD_ABOUT, "about"},
};

struct Help {
    DolDoc *doc;
    char page[512];
    int scroll, width;
    Image *cache;
    int cached_scroll;
    unsigned cached_language;
    bool stale;
    unsigned long long signature;
    struct {
        char page[512];
        int scroll;
    } back[BACK_DEPTH];
    int nback;
};

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char *data = NULL;
    size_t used = 0, cap = 0;
    bool ok = true;
    for (;;) {
        if (used == cap) {
            size_t bigger = cap ? cap * 2 : 65536;
            char *grown = bigger <= DD_LIMIT ? realloc(data, bigger) : NULL;
            if (!grown) {
                ok = false;
                break;
            }
            data = grown;
            cap = bigger;
        }
        size_t n = fread(data + used, 1, cap - used, f);
        used += n;
        if (!n)
            break;
    }
    ok = ok && !ferror(f);
    fclose(f);
    if (!ok) {
        free(data);
        return NULL;
    }
    *len = used;
    return data;
}

static const HelpDoc *find_doc(const char *name)
{
    for (int i = 0; i < COUNT(docs); i++)
        if (!strcasecmp(docs[i].name, name))
            return &docs[i];
    return NULL;
}

const Image *help_about_picture(void)
{
    static Image *small;
    const HelpDoc *d = find_doc("templeos.png");
    if (small || !d)
        return small;
    Image *full = io_decode_png((const unsigned char *)d->text, d->len);
    small = full ? img_new(ABOUT_W, ABOUT_H, 0xffffffffu) : NULL;
    for (int y = 0; small && y < ABOUT_H; y++)
        for (int x = 0; x < ABOUT_W; x++) {
            int x0 = x * full->w / ABOUT_W, x1 = (x + 1) * full->w / ABOUT_W;
            int y0 = y * full->h / ABOUT_H, y1 = (y + 1) * full->h / ABOUT_H;
            unsigned sum[3] = {0}, n = 0;
            for (int j = y0; j < y1; j++)
                for (int i = x0; i < x1; i++, n++) {
                    uint32_t c = img_get(full, i, j);
                    for (int k = 0; k < 3; k++)
                        sum[k] += c >> (16 - 8 * k) & 255;
                }
            if (n)
                img_set(small, x, y,
                        0xff000000u | sum[0] / n << 16 | sum[1] / n << 8 | sum[2] / n);
        }
    img_free(full);
    return small;
}

static bool load_picture(void *ud, const char *name, const unsigned char *bin, size_t size,
                         DolDocImage *out)
{
    App *app = ud;
    Image *img = NULL;
    if (bin && size > 8 && !memcmp(bin, "\x89PNG", 4)) {
        img = io_decode_png(bin, size);
    } else if (!strcmp(name, "@canvas")) {
        img = img_clone(app_flat(app));
        if (img) {
            img_fill_rect(img, (Rect){0, 0, img->w, 1}, 0xff555555);
            img_fill_rect(img, (Rect){0, img->h - 1, img->w, 1}, 0xff555555);
            img_fill_rect(img, (Rect){0, 0, 1, img->h}, 0xff555555);
            img_fill_rect(img, (Rect){img->w - 1, 0, 1, img->h}, 0xff555555);
        }
    } else if (find_doc(name)) {
        const HelpDoc *d = find_doc(name);
        img = io_decode_png((const unsigned char *)d->text, d->len);
    } else if (name[0] && !strchr(name, '/')) {
        const char *bases[2] = {app->help ? app->help->page : "", app->config_path};
        for (int i = 0; !img && i < 2; i++) {
            const char *slash = strrchr(bases[i], '/');
            char path[1024];
            if (slash && snprintf(path, sizeof path, "%.*s/%s", (int)(slash - bases[i]),
                                  bases[i], name) < (int)sizeof path)
                img = io_load(path);
        }
    }
    if (!img)
        return false;
    *out = (DolDocImage){img->w, img->h, img->px};
    img->px = NULL;
    img_free(img);
    return true;
}

static void put_escaped(FILE *f, const char *s, bool quoted)
{
    for (; *s; s++) {
        if (*s == '$')
            fputc('$', f);
        else if (quoted && (*s == '"' || *s == '\\'))
            fputc('\\', f);
        fputc(*s, f);
    }
}

static void put_link(FILE *f, const char *label, const char *target)
{
    fputs("$LK,\"[", f);
    put_escaped(f, label, true);
    fprintf(f, "]\",A=\"cmd:%s\"$ ", target);
}

static const char *base_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void put_title(FILE *f, const App *app, const char *path)
{
    fputs("$FG,BLUE$$TX+CX,\"", f);
    put_escaped(f, path[0] ? base_name(path) : _("untitled"), true);
    fputs("\"$$FG$\n\n", f);
    char line[96];
    snprintf(line, sizeof line, _("%d x %d px, %d layers"), app->doc.w, app->doc.h,
             doc_count(&app->doc, true));
    fputs("$TX+CX,\"", f);
    put_escaped(f, line, true);
    fputs("\"$\n", f);
}

static char *home_text(const App *app, size_t *len)
{
    char *text = NULL;
    FILE *f = open_memstream(&text, len);
    if (!f)
        return NULL;
    put_title(f, app, app->path);
    fputs("\n$BM+CX,\"@canvas\"$\n\n", f);
    static const char targets[][8] = {"paint", "new",  "open", "save",  "saveas",
                                      "print", "undo", "redo", "manual"};
    for (int i = 0; i < COUNT(link_names); i++)
        put_link(f, _(link_names[i]), targets[i]);
    fputs("\n\n$TR,\"", f);
    put_escaped(f, _("Tools"), true);
    fputs("\"$\n$ID,2$", f);
    for (int i = 0; i < TOOL_COUNT; i++) {
        char target[16];
        snprintf(target, sizeof target, "tool:%d", i);
        put_link(f, _(tool_names[i]), target);
    }
    fputs("\n$ID,-2$\n", f);
    put_link(f, _("Add note..."), "note");
    fputs("\n\n", f);
    if (app->notes)
        fputs(app->notes, f);
    if (fclose(f) != 0) {
        free(text);
        return NULL;
    }
    return text;
}

static unsigned long long mix(unsigned long long h, const void *data, size_t n)
{
    const unsigned char *p = data;
    while (n--)
        h = (h ^ *p++) * 1099511628211ULL;
    return h;
}

static unsigned long long signature(const App *app)
{
    unsigned long long h = 1469598103934665603ULL;
    int count = doc_count(&app->doc, true);
    unsigned language = l10n_generation();
    h = mix(h, &app->hist.cur->id, sizeof app->hist.cur->id);
    h = mix(h, &app->doc.w, sizeof app->doc.w);
    h = mix(h, &app->doc.h, sizeof app->doc.h);
    h = mix(h, &count, sizeof count);
    h = mix(h, &language, sizeof language);
    h = mix(h, app->path, strlen(app->path));
    if (app->notes)
        h = mix(h, app->notes, strlen(app->notes));
    return h;
}

static DolDocRun run_lua(void *ud, DolDoc *doc, int widget, const char *code)
{
    (void)widget;
    App *app = ud;
    if (script_run(app, code, "macro"))
        return DOLDOC_RUN_OK;
    doldoc_set_error(doc, app->message);
    return DOLDOC_RUN_FAILED;
}

static void add_temple_sprite(DolDoc *doc)
{
    Image *img = img_new(ICON_SIZE * 4, ICON_SIZE * 4, 0);
    if (!img)
        return;
    icon_temple(img, 0, 0, 4);
    DolDocImage source = {img->w, img->h, img->px};
    DolDocSprite sprite = {0};
    if (doldoc_sprite_add_image(&sprite, 0, 0, &source) && doldoc_sprite_finish(&sprite))
        doldoc_bin_set(doc, 1, sprite.data, sprite.size);
    doldoc_sprite_free(&sprite);
    img_free(img);
}

static DolDoc *parse_page(App *app, const char *page)
{
    DolDoc *doc = NULL;
    size_t len = 0;
    if (!strcmp(page, HOME)) {
        char *text = home_text(app, &len);
        if (text)
            doc = doldoc_parse(text, len);
        free(text);
    } else if (!strcmp(page, REPORT_PAGE)) {
        char *text = report_text(app, &len);
        if (text)
            doc = doldoc_parse(text, len);
        free(text);
    } else if (find_doc(page)) {
        const HelpDoc *d = find_doc(page);
        doc = doldoc_parse(d->text, d->len);
    } else {
        char *data = read_file(page, &len);
        if (data)
            doc = doldoc_parse(data, len);
        free(data);
    }
    if (doc) {
        doldoc_set_picture_loader(doc, load_picture, app);
        doldoc_set_macro_handler(doc, run_lua, app);
        if (!strcasecmp(page, "Index.DD"))
            add_temple_sprite(doc);
    }
    return doc;
}

static void clamp_scroll(App *app)
{
    Help *h = app->help;
    int max = doldoc_height(h->doc) - (app->view_h - HELP_BAR);
    if (h->scroll > max)
        h->scroll = max;
    if (h->scroll < 0)
        h->scroll = 0;
}

static void refresh_layout(App *app)
{
    Help *h = app->help;
    if (!strcmp(h->page, HOME) && signature(app) != h->signature) {
        DolDoc *fresh = parse_page(app, HOME);
        if (fresh) {
            doldoc_free(h->doc);
            h->doc = fresh;
            h->width = 0;
            h->signature = signature(app);
        }
    }
    if (h->width != app->view_w) {
        h->width = app->view_w;
        doldoc_layout(h->doc, h->width);
        h->stale = true;
    }
    clamp_scroll(app);
}

static bool show(App *app, const char *page, bool remember)
{
    char name[512];
    snprintf(name, sizeof name, "%s", page);
    bool fresh = !app->help;
    if (fresh && !(app->help = calloc(1, sizeof *app->help)))
        return false;
    Help *h = app->help;
    char previous[512];
    snprintf(previous, sizeof previous, "%s", h->page);
    snprintf(h->page, sizeof h->page, "%s", name);
    DolDoc *doc = parse_page(app, name);
    if (!doc) {
        snprintf(h->page, sizeof h->page, "%s", previous);
        if (fresh)
            help_close(app);
        snprintf(app->message, sizeof app->message, _("Cannot open %.120s"), name);
        return false;
    }
    if (remember && !fresh && strcmp(previous, name)) {
        if (h->nback == BACK_DEPTH)
            memmove(h->back, h->back + 1, sizeof h->back[0] * (size_t)--h->nback);
        snprintf(h->back[h->nback].page, sizeof h->back[0].page, "%s", previous);
        h->back[h->nback++].scroll = h->scroll;
    }
    doldoc_free(h->doc);
    h->doc = doc;
    h->scroll = 0;
    h->width = 0;
    h->signature = signature(app);
    app_finish_pending(app);
    refresh_layout(app);
    return true;
}

void help_open_manual(App *app, const char *name)
{
    show(app, name ? name : "Index.DD", true);
}

void help_open_home(App *app)
{
    show(app, HOME, true);
}

bool help_open_file(App *app, const char *path)
{
    return show(app, path, true);
}

void help_close(App *app)
{
    if (!app->help)
        return;
    doldoc_free(app->help->doc);
    img_free(app->help->cache);
    free(app->help);
    app->help = NULL;
}

const char *help_page(const App *app)
{
    return app->help ? app->help->page : NULL;
}

static void go_back(App *app)
{
    Help *h = app->help;
    if (!h->nback)
        return;
    int scroll = h->back[--h->nback].scroll;
    char page[512];
    snprintf(page, sizeof page, "%s", h->back[h->nback].page);
    if (show(app, page, false)) {
        app->help->scroll = scroll;
        clamp_scroll(app);
    }
}

static void run_link(App *app, const char *what)
{
    if (!strncmp(what, "tool:", 5)) {
        app_command(app, CMD_TOOL, atoi(what + 5));
        help_close(app);
        return;
    }
    if (!strncmp(what, "algo:", 5)) {
        app_command(app, CMD_GRAPH_ALGO, atoi(what + 5));
        app_command(app, CMD_GRAPH_REPORT, 0);
        return;
    }
    if (!strcmp(what, "tree") || !strcmp(what, "draw")) {
        app_command(app, CMD_GRAPH_TREE, what[0] == 'd');
        return;
    }
    if (!strcmp(what, "report")) {
        app_command(app, CMD_GRAPH_REPORT, 1);
        return;
    }
    for (int i = 0; i < COUNT(commands); i++)
        if (!strcmp(what, commands[i].target)) {
            if (commands[i].cmd == CMD_NONE)
                help_close(app);
            else
                app_command(app, commands[i].cmd, 0);
            return;
        }
}

static void follow(App *app, const char *target)
{
    if (!strncmp(target, "cmd:", 4)) {
        run_link(app, target + 4);
        return;
    }
    const char *p = target;
    if (strlen(p) > 2 && p[2] == ':')
        p += 3;
    while (*p == ':' || *p == '/')
        p++;
    char link[256];
    snprintf(link, sizeof link, "%s", p);
    char *extra = strchr(link, ',');
    if (extra)
        *extra++ = 0;
    const char *name = base_name(link);
    Help *h = app->help;
    if (name[0] && !find_doc(name)) {
        char path[1024];
        const char *slash = strrchr(h->page, '/');
        int n = slash ? snprintf(path, sizeof path, "%.*s/%s", (int)(slash - h->page), h->page,
                                 name)
                      : -1;
        if (n < 0 || n >= (int)sizeof path || access(path, R_OK) != 0 ||
            !show(app, path, true)) {
            snprintf(app->message, sizeof app->message, _("Link not available: %.100s"), target);
            return;
        }
    } else if (name[0] && !show(app, name, true)) {
        return;
    }
    if (extra) {
        int y = doldoc_anchor_y(app->help->doc, extra);
        if (y < 0)
            y = doldoc_find_y(app->help->doc, extra);
        if (y >= 0) {
            app->help->scroll = y;
            clamp_scroll(app);
        }
    }
}

static void run_macro(App *app, int widget)
{
    Help *h = app->help;
    DolDocRun result = doldoc_run_macro(h->doc, widget);
    if (result == DOLDOC_RUN_FAILED || result == DOLDOC_RUN_UNAVAILABLE)
        snprintf(app->message, sizeof app->message, "%.150s", doldoc_error(h->doc));
}

static Rect bar_button(int index)
{
    int x = 2;
    for (int i = 0; i < index; i++)
        x += utf8_count(_(bar_names[i])) * 6 + 14;
    return (Rect){x, 2, utf8_count(_(bar_names[index])) * 6 + 12, HELP_BAR - 4};
}

void help_render(App *app, Image *out)
{
    if (!app->help)
        return;
    refresh_layout(app);
    Help *h = app->help;
    if (h->cache && !h->stale && h->cache->w == out->w && h->cache->h == out->h &&
        h->cached_scroll == h->scroll && h->cached_language == l10n_generation()) {
        img_blit(out, h->cache, 0, 0);
        return;
    }
    DolDocImage surface = {out->w, out->h, out->px};
    img_clear(out, 0xffffffff);
    doldoc_render(h->doc, &surface, 0, HELP_BAR, out->w, out->h - HELP_BAR, h->scroll);
    img_fill_rect(out, (Rect){0, 0, out->w, HELP_BAR}, 0xff0000aa);
    for (int i = 0; i < COUNT(bar_names); i++) {
        Rect r = bar_button(i);
        img_fill_rect(out, r, 0xffaaaaaa);
        draw_text(out, r.x + 6, r.y + 4, _(bar_names[i]), 1, 0xff000000);
    }
    img_free(h->cache);
    h->cache = img_clone(out);
    h->cached_scroll = h->scroll;
    h->cached_language = l10n_generation();
    h->stale = false;
}

void help_input(App *app, PointerPhase phase, int x, int y)
{
    if (phase != PTR_DOWN || !app->help)
        return;
    refresh_layout(app);
    for (int i = 0; y < HELP_BAR && i < COUNT(bar_names); i++) {
        if (!rect_contains(bar_button(i), x, y))
            continue;
        if (i == 0)
            go_back(app);
        else if (i == 1)
            help_open_home(app);
        else if (i == 2)
            help_open_manual(app, NULL);
        else
            help_close(app);
        return;
    }
    if (y < HELP_BAR)
        return;
    Help *h = app->help;
    const char *target;
    int dy = y - HELP_BAR + h->scroll;
    DolDocHit hit = doldoc_click(h->doc, x, dy, &target);
    h->stale = true;
    if (hit == DOLDOC_HIT_TREE) {
        doldoc_layout(h->doc, h->width);
        clamp_scroll(app);
    } else if (hit == DOLDOC_HIT_LINK && target) {
        char copy[256];
        snprintf(copy, sizeof copy, "%s", target);
        follow(app, copy);
    } else if (hit == DOLDOC_HIT_MACRO) {
        run_macro(app, doldoc_focused(h->doc));
    }
}

bool help_clickable(App *app, int x, int y)
{
    if (!app->help || y < HELP_BAR)
        return false;
    refresh_layout(app);
    return doldoc_at(app->help->doc, x, y - HELP_BAR + app->help->scroll, NULL) !=
           DOLDOC_HIT_NONE;
}

bool help_link_rect(App *app, const char *target, Rect *out)
{
    if (!app->help)
        return false;
    refresh_layout(app);
    for (int y = HELP_BAR; y < app->view_h; y += 4)
        for (int x = 0; x < app->view_w; x += 3) {
            const char *found;
            DolDocHit hit =
                doldoc_at(app->help->doc, x, y - HELP_BAR + app->help->scroll, &found);
            if ((hit == DOLDOC_HIT_TREE && !strcmp(target, "tree")) ||
                ((hit == DOLDOC_HIT_LINK || hit == DOLDOC_HIT_MACRO) && found &&
                 !strcmp(found, target))) {
                *out = (Rect){x, y, 1, 1};
                return true;
            }
        }
    return false;
}

void help_wheel(App *app, int dy)
{
    if (!app->help)
        return;
    refresh_layout(app);
    app->help->scroll += dy * DOLDOC_LINE_H * 3;
    clamp_scroll(app);
}

static bool form_key(App *app, int key)
{
    Help *h = app->help;
    int focus = doldoc_focused(h->doc);
    int code = key == KEY_ESCAPE  ? DOLDOC_KEY_ESCAPE
               : key == KEY_ENTER ? DOLDOC_KEY_ENTER
               : key == KEY_DELETE ? DOLDOC_KEY_DELETE
               : key == KEY_LEFT   ? DOLDOC_KEY_LEFT
               : key == KEY_RIGHT  ? DOLDOC_KEY_RIGHT
               : key == KEY_UP     ? DOLDOC_KEY_UP
               : key == KEY_DOWN   ? DOLDOC_KEY_DOWN
                                   : key;
    if (focus < 0 && code != DOLDOC_KEY_TAB)
        return false;
    const char *target;
    DolDocHit hit = doldoc_key(h->doc, code, &target);
    h->stale = true;
    if (hit == DOLDOC_HIT_MACRO && (code == DOLDOC_KEY_ENTER || code == ' '))
        run_macro(app, focus);
    return true;
}

bool help_save(App *app)
{
    Help *h = app->help;
    if (!h || find_doc(h->page) || !strcmp(h->page, HOME) || !strcmp(h->page, REPORT_PAGE))
        return false;
    char temp[600];
    bool ok = snprintf(temp, sizeof temp, "%s.tmp%ld", h->page, (long)getpid()) <
              (int)sizeof temp;
    FILE *f = ok ? fopen(temp, "wb") : NULL;
    ok = f && doldoc_save(h->doc, f);
    if (f && fclose(f) != 0)
        ok = false;
    ok = ok && rename(temp, h->page) == 0;
    if (!ok && f)
        remove(temp);
    snprintf(app->message, sizeof app->message, ok ? _("Saved %.120s") : _("Cannot write %.120s"),
             h->page);
    return true;
}

bool help_key(App *app, int key)
{
    if (!app->help)
        return false;
    if (form_key(app, key))
        return true;
    if (key == KEY_ESCAPE)
        help_close(app);
    else if (key == KEY_UP || key == KEY_DOWN)
        help_wheel(app, key == KEY_UP ? -1 : 1);
    else if (key == KEY_LEFT)
        go_back(app);
    return true;
}

static bool temp_path(char *out, size_t n)
{
    const char *dir = getenv("TMPDIR");
    if (snprintf(out, n, "%s/athpaint-XXXXXX", dir && dir[0] ? dir : "/tmp") >= (int)n)
        return false;
    int fd = mkstemp(out);
    if (fd < 0)
        return false;
    close(fd);
    return true;
}

bool dd_save(App *app, const char *path)
{
    char *text = NULL;
    size_t text_len = 0;
    FILE *f = open_memstream(&text, &text_len);
    if (!f)
        return false;
    put_title(f, app, path);
    fputs("\n$BM+CX,\"preview\",BI=1$\n\n" NOTES_MARK, f);
    if (app->notes)
        fputs(app->notes, f);
    bool ok = fclose(f) == 0;

    unsigned char *png = NULL;
    size_t png_len = 0, layers_len = 0;
    char *layers = NULL;
    char scratch[512];
    ok = ok && io_encode_png(app_flat(app), &png, &png_len);
    if (ok && temp_path(scratch, sizeof scratch)) {
        if (doc_save(&app->doc, scratch))
            layers = read_file(scratch, &layers_len);
        remove(scratch);
    }
    char temp[1024];
    ok = ok && layers && snprintf(temp, sizeof temp, "%s.tmp%ld", path, (long)getpid()) <
                             (int)sizeof temp;
    if (ok) {
        DolDocBin bins[2] = {{1, png, png_len}, {2, (const unsigned char *)layers, layers_len}};
        FILE *out = fopen(temp, "wb");
        ok = out && doldoc_write(out, text, text_len, bins, 2);
        if (out && fclose(out) != 0)
            ok = false;
        ok = ok && rename(temp, path) == 0;
        if (!ok)
            remove(temp);
    }
    free(text);
    free(png);
    free(layers);
    return ok;
}

Doc *dd_read(const char *path, char **notes, bool *has_drawing)
{
    *notes = NULL;
    *has_drawing = false;
    size_t len;
    char *data = read_file(path, &len);
    if (!data)
        return NULL;
    DolDoc *parsed = doldoc_parse(data, len);
    free(data);
    if (!parsed)
        return NULL;
    size_t png_len = 0, layers_len = 0;
    const unsigned char *png = doldoc_bin(parsed, 1, &png_len);
    const unsigned char *layers = doldoc_bin(parsed, 2, &layers_len);
    *has_drawing = png || layers;
    Doc *doc = NULL;
    char scratch[512];
    if (layers && temp_path(scratch, sizeof scratch)) {
        FILE *out = fopen(scratch, "wb");
        bool ok = out && fwrite(layers, 1, layers_len, out) == layers_len;
        if (out && fclose(out) != 0)
            ok = false;
        if (ok)
            doc = doc_load(scratch);
        remove(scratch);
    } else if (png) {
        Image *img = io_decode_png(png, png_len);
        doc = img ? calloc(1, sizeof *doc) : NULL;
        if (doc && doc_init(doc, img->w, img->h, 0)) {
            img_replace(doc->leaf->img, img);
        } else {
            free(doc);
            doc = NULL;
            img_free(img);
        }
    }
    const char *mark = strstr(doldoc_text(parsed, NULL), NOTES_MARK);
    if (doc && mark && mark[strlen(NOTES_MARK)])
        *notes = strdup(mark + strlen(NOTES_MARK));
    doldoc_free(parsed);
    return doc;
}
