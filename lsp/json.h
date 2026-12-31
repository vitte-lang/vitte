// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_LSP_JSON_H
#define VITTE_LSP_JSON_H

#include <stdbool.h>
#include <stddef.h>

enum json_kind {
	JSON_OBJECT,
	JSON_ARRAY,
	JSON_STRING,
	JSON_NUMBER,
	JSON_TRUE,
	JSON_FALSE,
	JSON_NULL,
};

struct json_token {
	enum json_kind kind;
	size_t start;
	size_t end;
	int first_child;
	int last_child;
	int next_sibling;
	char *string;
	size_t string_length;
};

struct json_document {
	const char *source;
	size_t source_length;
	struct json_token *tokens;
	size_t token_count;
	size_t token_capacity;
	int root;
};

bool json_parse(const char *source, size_t length, struct json_document *document);
void json_document_destroy(struct json_document *document);
int json_object_get(const struct json_document *document, int object,
	const char *name);
bool json_string_equals(const struct json_document *document, int token,
	const char *value);
char *json_string_copy(const struct json_document *document, int token);
bool json_number_i64(const struct json_document *document, int token,
	long long *value);
const char *json_raw(const struct json_document *document, int token,
	size_t *length);

#endif
