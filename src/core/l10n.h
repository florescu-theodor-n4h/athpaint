/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_L10N_H
#define ATH_L10N_H

#include <stdbool.h>
#include <stddef.h>

#define _(s) l10n_tr(s)

void l10n_init_from_env(void);
bool l10n_set(const char *code);
const char *l10n_code(void);
int l10n_index(void);
int l10n_count(void);
const char *l10n_lang_code(int i);
const char *l10n_lang_name(int i);
const char *l10n_tr(const char *msgid);
bool l10n_has(const char *msgid);
unsigned l10n_generation(void);
void l10n_latin1(const char *utf8, char *out, size_t n);

#endif
