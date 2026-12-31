/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DOLDOC_INTERNAL_H
#define DOLDOC_INTERNAL_H

#include "doldoc.h"
#include "doldoc_sprite.h"

#define MARGIN 6
#define TREE_DEPTH 32
#define COLORS 16
#define DEFAULT_LEN 64

enum {
    AF_T, AF_LEN, AF_A, AF_D, AF_HTML, AF_LE, AF_LM, AF_RE, AF_RM, AF_BI, AF_BP, AF_RT, AF_SX,
    AF_SY, AF_SCX, AF_U, AF_LC, AF_LIS, AF_RC, AF_RIS, AF_LX, AF_CX, AF_RX, AF_TY, AF_CY, AF_BY,
    AF_HL, AF_WW, AF_BK, AF_IV, AF_SEL, AF_UL, AF_TC, AF_PRY, AF_MRX, AF_WR, AF_L, AF_X, AF_Q,
    AF_FST, AF_B, AF_S, AF_BD, AF_C, AF_CA, AF_RD, AF_UD, AF_P, AF_M, AF_TRM, AF_Z, AF_H, AF_TR,
    AF_LS, AF_SK, AF_PU, AF_SIF, AF_FS, AF_NC, AF_DD, AF_DL, AF_DRT, AF_COUNT
};

#define BIT(f) ((uint64_t)1 << (f))

enum {
    C_TX, C_CR, C_SR, C_TB, C_PB, C_CU, C_MK, C_PT, C_CL, C_PL, C_LM, C_RM, C_HD, C_FO, C_ID,
    C_FG, C_BG, C_FD, C_BD, C_WW, C_HL, C_BK, C_IV, C_UL, C_SX, C_SY, C_CM, C_AN, C_LK, C_BT,
    C_DA, C_CB, C_LS, C_MA, C_MU, C_HX, C_TR, C_SP, C_IB, C_IS, C_SO, C_HC, C_ER, C_BM, C_COUNT
};

typedef enum { RUN_TEXT, RUN_PICTURE, RUN_SPRITE } RunKind;

typedef struct {
    RunKind kind;
    DolDocHit hit;
    int x, y, w, h;
    int ox, oy, sx, sy;
    char *text;
    char *target;
    uint32_t fg, bg;
    bool underline, border;
    int entry;
    DolDocImage picture;
} Run;

typedef struct {
    int cmd;
    int widget;
    char *tag, *aux, *lm, *define, *exp, *name;
    char *value, *value0;
    long num[2];
    long bin, len;
    int sx, sy;
    uint64_t flags, flags0;
    size_t start, end, tag_at, tag_end;
    int y;
} Entry;

typedef struct {
    uint32_t num, flags, use_cnt;
    unsigned char *data;
    size_t size;
} Bin;

typedef struct {
    char *name;
    char **items;
    int count;
} Define;

struct DolDoc {
    Entry *entries;
    int count, cap;
    int *widgets;
    int nwidgets;
    Run *runs;
    int nruns, runs_cap;
    int width, height;
    int char_w, line_h;
    char *source;
    size_t source_len;
    unsigned char *tail;
    size_t tail_len, junk_at;
    bool bins_changed;
    Bin *bins;
    int nbins;
    Define *defines;
    int ndefines;
    int focus, caret;
    DolDocPictureFn load;
    void *ud;
    DolDocMacroFn macro;
    void *macro_ud;
    DolDocCompiler compiler;
    char error[200];
};

char *doldoc_int_copy(const char *s, size_t n);
char *doldoc_int_utf8(const char *s);
uint64_t doldoc_int_default_flags(int cmd);
void doldoc_int_relayout(DolDoc *d);
void doldoc_int_clear_runs(DolDoc *d);
Entry *doldoc_int_widget(const DolDoc *d, int index);
const Define *doldoc_int_define(const DolDoc *d, const char *name);
DolDocHit doldoc_int_hit(const Entry *e);
DolDocHit doldoc_int_activate(DolDoc *d, int widget, const char **target);

#endif
