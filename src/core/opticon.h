/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_OPTICON_H
#define ATH_OPTICON_H

#include "app.h"

#define OPTION_ICON 14

bool option_has_icon(Command cmd, int arg);
void option_icon(Image *out, int x, int y, Command cmd, int arg);

#endif
