// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "transport.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <unistd.h>

#define LSP_MAX_HEADER 8192

static bool
read_exact(char *buffer, size_t length)
{
	size_t offset = 0;
	while (offset < length) {
		ssize_t count = read(STDIN_FILENO, buffer + offset, length - offset);
		if (count > 0) {
			offset += (size_t)count;
			continue;
		}
		if (count == 0) return false;
		if (errno == EINTR) continue;
		return false;
	}
	return true;
}

static int
read_header(unsigned char *header, size_t *length)
{
	static const unsigned char terminator[] = {'\r', '\n', '\r', '\n'};
	size_t used = 0;
	while (used < LSP_MAX_HEADER) {
		unsigned char byte;
		ssize_t count = read(STDIN_FILENO, &byte, 1);
		if (count == 0) return used == 0 ? 0 : -1;
		if (count < 0) {
			if (errno == EINTR) continue;
			return -1;
		}
		header[used++] = byte;
		if (used >= sizeof(terminator)) {
			bool found = true;
			for (size_t i = 0; i < sizeof(terminator); ++i) {
				if (header[used - sizeof(terminator) + i] != terminator[i]) {
					found = false;
					break;
				}
			}
			if (found) {
				*length = used;
				return 1;
			}
		}
	}
	return -1;
}

enum lsp_read_result
lsp_read_message(char **body, size_t *length)
{
	unsigned char header[LSP_MAX_HEADER];
	size_t header_length = 0;
	int header_status = read_header(header, &header_length);
	if (header_status == 0) return LSP_READ_EOF;
	if (header_status < 0) return LSP_READ_INVALID;
	size_t content_length = 0;
	bool found_length = false;
	size_t line_start = 0;
	while (line_start + 1 < header_length) {
		size_t line_end = line_start;
		while (line_end + 1 < header_length
				&& !(header[line_end] == '\r' && header[line_end + 1] == '\n')) ++line_end;
		if (line_end + 1 >= header_length || line_end == line_start) break;
		if (line_end - line_start >= 15
				&& strncasecmp((const char *)header + line_start, "Content-Length:", 15) == 0) {
			if (found_length) return LSP_READ_INVALID;
			found_length = true;
			size_t cursor = line_start + 15;
			while (cursor < line_end && (header[cursor] == ' ' || header[cursor] == '\t')) ++cursor;
			if (cursor == line_end) return LSP_READ_INVALID;
			for (; cursor < line_end; ++cursor) {
				if (header[cursor] < '0' || header[cursor] > '9') return LSP_READ_INVALID;
				unsigned digit = (unsigned)(header[cursor] - '0');
				if (content_length > (SIZE_MAX - digit) / 10) return LSP_READ_INVALID;
				content_length = content_length * 10 + digit;
			}
		}
		line_start = line_end + 2;
	}
	if (!found_length || content_length > LSP_MAX_MESSAGE) return LSP_READ_INVALID;
	char *message = malloc(content_length + 1);
	if (!message) return LSP_READ_ERROR;
	if (content_length && !read_exact(message, content_length)) {
		free(message);
		return LSP_READ_ERROR;
	}
	message[content_length] = '\0';
	*body = message;
	*length = content_length;
	return LSP_READ_MESSAGE;
}

bool
lsp_write_message(const char *body, size_t length)
{
	char header[64];
	int header_length = snprintf(header, sizeof(header), "Content-Length: %zu\r\n\r\n", length);
	if (header_length < 0 || (size_t)header_length >= sizeof(header)) return false;
	const char *parts[] = {header, body};
	size_t sizes[] = {(size_t)header_length, length};
	for (size_t part = 0; part < 2; ++part) {
		size_t offset = 0;
		while (offset < sizes[part]) {
			ssize_t count = write(STDOUT_FILENO, parts[part] + offset, sizes[part] - offset);
			if (count > 0) offset += (size_t)count;
			else if (count < 0 && errno == EINTR) continue;
			else return false;
		}
	}
	return true;
}
