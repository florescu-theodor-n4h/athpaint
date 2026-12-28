/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_CONFIG_H
#define ATH_CONFIG_H

#include "app.h"

void config_load(App *app);
bool config_save(const App *app);

#endif
