// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_COMPAT_WINDOWS_H
#define VITTE_COMPAT_WINDOWS_H

#ifdef _WIN32

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <stdint.h>
#include <sys/types.h>

static inline FILE *
vitte_fmemopen_read(const void *buffer, size_t size)
{
    FILE *stream = tmpfile();

    if (!stream)
        return NULL;

    if (fwrite(buffer, 1, size, stream) != size ||
        fseek(stream, 0, SEEK_SET) != 0) {
        int saved_errno = errno;
        fclose(stream);
        errno = saved_errno;
        return NULL;
    }

    return stream;
}

static inline ssize_t
vitte_getline(char **line, size_t *capacity, FILE *stream)
{
    if (!line || !capacity || !stream) {
        errno = EINVAL;
        return -1;
    }

    if (!*line || *capacity == 0) {
        char *buffer = realloc(*line, 128);

        if (!buffer)
            return -1;

        *line = buffer;
        *capacity = 128;
    }

    size_t length = 0;
    int character;

    while ((character = fgetc(stream)) != EOF) {
        if (length >= (size_t)INTPTR_MAX - 1) {
            errno = EOVERFLOW;
            return -1;
        }

        if (length + 1 >= *capacity) {
            if (*capacity > SIZE_MAX / 2) {
                errno = EOVERFLOW;
                return -1;
            }

            size_t next = *capacity * 2;
            char *buffer = realloc(*line, next);

            if (!buffer)
                return -1;

            *line = buffer;
            *capacity = next;
        }

        (*line)[length++] = (char)character;

        if (character == '\n')
            break;
    }

    if (ferror(stream) || length == 0)
        return -1;

    (*line)[length] = '\0';

    return (ssize_t)length;
}


#include <windows.h>
#include <sys/stat.h>

static inline int
vitte_memstream_close(FILE *stream, char **buffer, size_t *size)
{
    char *data = NULL;
    long length;

    if (fflush(stream) != 0 ||
        fseek(stream, 0, SEEK_END) != 0 ||
        (length = ftell(stream)) < 0 ||
        fseek(stream, 0, SEEK_SET) != 0)
        goto fail;

    data = malloc((size_t)length + 1);

    if (!data)
        goto fail;

    if (fread(data, 1, (size_t)length, stream)
        != (size_t)length)
        goto fail;

    data[length] = '\0';

    if (fclose(stream) != 0) {
        free(data);
        return -1;
    }

    *buffer = data;
    *size = (size_t)length;

    return 0;

fail:
    free(data);
    fclose(stream);
    return -1;
}

static inline char *
vitte_realpath(const char *path)
{
    return _fullpath(NULL, path, 0);
}

static inline int
vitte_lstat(const char *path, struct stat *st)
{
    DWORD attributes = GetFileAttributesA(path);

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        errno = ENOENT;
        return -1;
    }

    if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
        errno = EACCES;
        return -1;
    }

    return stat(path, st);
}

#endif
#endif
