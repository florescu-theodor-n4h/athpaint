/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_FONT_H
#define ATH_FONT_H

#include "doldoc.h"

static inline int utf8_next(const char **p)
{
    return doldoc_utf8_next(p);
}

static inline int utf8_count(const char *s)
{
    return doldoc_utf8_count(s);
}

static inline void font_glyph_cp(int cp, unsigned char out[5])
{
    doldoc_glyph(cp, out);
}

#endif
