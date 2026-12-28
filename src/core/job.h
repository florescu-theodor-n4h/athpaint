/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_JOB_H
#define ATH_JOB_H

#include "image.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum { JOB_NONE, JOB_COMMAND, JOB_GTK_OPEN, JOB_GTK_SAVE, JOB_GTK_PRINT } JobKind;

typedef enum { JOB_RUNNING, JOB_OK, JOB_CANCELLED, JOB_FAILED } JobState;

typedef struct {
    JobKind kind;
    long pid;
    int fd;
    char out[1024];
    size_t len;
} Job;

bool job_gtk_available(void);
bool job_print_command(Job *job, const char *command, const char *file);
bool job_gtk_file(Job *job, bool save, const char *title, const char *current);
bool job_gtk_print(Job *job, const Image *img, double dpi);
JobState job_poll(Job *job);
void job_abort(Job *job);

#endif
