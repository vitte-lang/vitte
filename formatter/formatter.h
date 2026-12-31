// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_FORMATTER_H
#define VITTE_FORMATTER_H

#include <stddef.h>

/* Format a UTF-8 Vitte source buffer. The caller owns *formatted. */
int vitte_format_source(const char *source_name, const char *source,
		size_t source_length, char **formatted, size_t *formatted_length);

#endif
