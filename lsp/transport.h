// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_LSP_TRANSPORT_H
#define VITTE_LSP_TRANSPORT_H

#include <stdbool.h>
#include <stddef.h>

#define LSP_MAX_MESSAGE (16u * 1024u * 1024u)

enum lsp_read_result {
	LSP_READ_EOF,
	LSP_READ_MESSAGE,
	LSP_READ_INVALID,
	LSP_READ_ERROR,
};

enum lsp_read_result lsp_read_message(char **body, size_t *length);
bool lsp_write_message(const char *body, size_t length);

#endif
