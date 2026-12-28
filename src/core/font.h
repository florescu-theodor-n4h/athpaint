/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_FONT_H
#define ATH_FONT_H

int utf8_next(const char **p);
int utf8_count(const char *s);
void font_glyph_cp(int cp, unsigned char out[5]);

#endif
