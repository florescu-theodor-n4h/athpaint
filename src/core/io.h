/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_IO_H
#define ATH_IO_H

#include "image.h"

#include <stddef.h>

Image *io_load(const char *path);
bool io_save(const Image *img, const char *path);
bool io_encode_png(const Image *img, unsigned char **out, size_t *len);
Image *io_decode_png(const unsigned char *data, size_t len);
bool io_save_postscript(const Image *img, const char *path, double dpi);

#endif
