#ifndef ATH_IO_H
#define ATH_IO_H

#include "image.h"

Image *io_load(const char *path);
bool io_save(const Image *img, const char *path);
bool io_save_postscript(const Image *img, const char *path, double dpi);

#endif
