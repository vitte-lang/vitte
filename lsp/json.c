// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "json.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define JSON_MAX_DEPTH 128
#define JSON_MAX_TOKENS 1000000

struct parser {
	struct json_document *document;
	size_t position;
	unsigned depth;
};

static void
skip_space(struct parser *parser)
{
	while (parser->position < parser->document->source_length) {
		char c = parser->document->source[parser->position];
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
		++parser->position;
	}
}

static int
append_token(struct parser *parser, enum json_kind kind, size_t start)
{
	struct json_document *document = parser->document;
	if (document->token_count >= JSON_MAX_TOKENS) return -1;
	if (document->token_count == document->token_capacity) {
		size_t capacity = document->token_capacity ? document->token_capacity * 2 : 128;
		if (capacity > JSON_MAX_TOKENS) capacity = JSON_MAX_TOKENS;
		if (capacity <= document->token_capacity || capacity > SIZE_MAX / sizeof(*document->tokens)) return -1;
		void *allocation = realloc(document->tokens, capacity * sizeof(*document->tokens));
		if (!allocation) return -1;
		document->tokens = allocation;
		document->token_capacity = capacity;
	}
	int result = (int)document->token_count++;
	document->tokens[result] = (struct json_token){
		.kind = kind, .start = start, .first_child = -1,
		.last_child = -1, .next_sibling = -1,
	};
	return result;
}

static void
append_child(struct json_document *document, int parent, int child)
{
	struct json_token *container = &document->tokens[parent];
	if (container->first_child < 0) container->first_child = child;
	else document->tokens[container->last_child].next_sibling = child;
	container->last_child = child;
}

static bool
append_utf8(char *output, size_t capacity, size_t *length, uint32_t rune)
{
	unsigned char bytes[4];
	size_t count;
	if (rune <= 0x7f) { bytes[0] = (unsigned char)rune; count = 1; }
	else if (rune <= 0x7ff) {
		bytes[0] = (unsigned char)(0xc0 | (rune >> 6));
		bytes[1] = (unsigned char)(0x80 | (rune & 0x3f)); count = 2;
	} else if (rune <= 0xffff) {
		bytes[0] = (unsigned char)(0xe0 | (rune >> 12));
		bytes[1] = (unsigned char)(0x80 | ((rune >> 6) & 0x3f));
		bytes[2] = (unsigned char)(0x80 | (rune & 0x3f)); count = 3;
	} else if (rune <= 0x10ffff) {
		bytes[0] = (unsigned char)(0xf0 | (rune >> 18));
		bytes[1] = (unsigned char)(0x80 | ((rune >> 12) & 0x3f));
		bytes[2] = (unsigned char)(0x80 | ((rune >> 6) & 0x3f));
		bytes[3] = (unsigned char)(0x80 | (rune & 0x3f)); count = 4;
	} else return false;
	if (*length > capacity || count > capacity - *length) return false;
	memcpy(output + *length, bytes, count);
	*length += count;
	return true;
}

static bool
hex4(const char *source, size_t length, size_t *position, uint32_t *value)
{
	if (*position > length || length - *position < 4) return false;
	uint32_t result = 0;
	for (unsigned i = 0; i < 4; ++i) {
		char c = source[(*position)++];
		unsigned digit;
		if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
		else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A' + 10);
		else return false;
		result = (result << 4) | digit;
	}
	*value = result;
	return true;
}

static bool
parse_string(struct parser *parser, int *out)
{
	const char *source = parser->document->source;
	size_t source_length = parser->document->source_length;
	size_t start = parser->position++;
	int token = append_token(parser, JSON_STRING, start);
	if (token < 0) return false;
	char *decoded = malloc(source_length - start + 1);
	if (!decoded) return false;
	size_t decoded_length = 0;
	while (parser->position < source_length) {
		unsigned char c = (unsigned char)source[parser->position++];
		if (c == '"') {
			struct json_token *item = &parser->document->tokens[token];
			item->end = parser->position;
			item->string = decoded;
			item->string_length = decoded_length;
			decoded[decoded_length] = '\0';
			*out = token;
			return true;
		}
		if (c < 0x20) break;
		if (c != '\\') {
			if (c < 0x80) {
				decoded[decoded_length++] = (char)c;
				continue;
			}
		size_t raw_start = parser->position - 1;
		size_t width = c >= 0xc2 && c <= 0xdf ? 2
			: c >= 0xe0 && c <= 0xef ? 3
			: c >= 0xf0 && c <= 0xf4 ? 4 : 0;
		if (!width || source_length - raw_start < width) goto fail;
		uint32_t rune = c & (width == 2 ? 0x1f : width == 3 ? 0x0f : 0x07);
		for (size_t j = 1; j < width; ++j) {
			unsigned char continuation = (unsigned char)source[raw_start + j];
			if ((continuation & 0xc0) != 0x80) goto fail;
			rune = (rune << 6) | (continuation & 0x3f);
		}
		if ((width == 2 && rune < 0x80) || (width == 3 && rune < 0x800)
				|| (width == 4 && (rune < 0x10000 || rune > 0x10ffff))
				|| (rune >= 0xd800 && rune <= 0xdfff)) goto fail;
		if (width == 3 && c == 0xe0 && (unsigned char)source[raw_start + 1] < 0xa0) goto fail;
		if (width == 4 && c == 0xf0 && (unsigned char)source[raw_start + 1] < 0x90) goto fail;
		if (width == 4 && c == 0xf4 && (unsigned char)source[raw_start + 1] > 0x8f) goto fail;
		memcpy(decoded + decoded_length, source + raw_start, width);
		decoded_length += width;
		parser->position += width - 1;
			continue;
		}
		if (parser->position >= source_length) break;
		char escape = source[parser->position++];
		switch (escape) {
		case '"': decoded[decoded_length++] = '"'; break;
		case '\\': decoded[decoded_length++] = '\\'; break;
		case '/': decoded[decoded_length++] = '/'; break;
		case 'b': decoded[decoded_length++] = '\b'; break;
		case 'f': decoded[decoded_length++] = '\f'; break;
		case 'n': decoded[decoded_length++] = '\n'; break;
		case 'r': decoded[decoded_length++] = '\r'; break;
		case 't': decoded[decoded_length++] = '\t'; break;
		case 'u': {
			uint32_t rune;
			if (!hex4(source, source_length, &parser->position, &rune)) goto fail;
			if (rune >= 0xd800 && rune <= 0xdbff) {
				if (source_length - parser->position < 6
						|| source[parser->position] != '\\'
						|| source[parser->position + 1] != 'u') goto fail;
				parser->position += 2;
				uint32_t low;
				if (!hex4(source, source_length, &parser->position, &low)
						|| low < 0xdc00 || low > 0xdfff) goto fail;
				rune = 0x10000 + ((rune - 0xd800) << 10) + (low - 0xdc00);
			} else if (rune >= 0xdc00 && rune <= 0xdfff) goto fail;
			if (!append_utf8(decoded, source_length - start, &decoded_length, rune)) goto fail;
			break;
		}
		default: goto fail;
		}
	}
fail:
	free(decoded);
	return false;
}

static int parse_value(struct parser *parser);

static int
parse_container(struct parser *parser, enum json_kind kind, char close)
{
	if (parser->depth >= JSON_MAX_DEPTH) return -1;
	size_t start = parser->position++;
	int token = append_token(parser, kind, start);
	if (token < 0) return -1;
	++parser->depth;
	skip_space(parser);
	if (parser->position < parser->document->source_length
			&& parser->document->source[parser->position] == close) {
		++parser->position;
		--parser->depth;
		parser->document->tokens[token].end = parser->position;
		return token;
	}
	for (;;) {
		if (kind == JSON_OBJECT) {
			if (parser->position >= parser->document->source_length
					|| parser->document->source[parser->position] != '"') return -1;
			int key;
			if (!parse_string(parser, &key)) return -1;
			append_child(parser->document, token, key);
			skip_space(parser);
			if (parser->position >= parser->document->source_length
					|| parser->document->source[parser->position++] != ':') return -1;
			skip_space(parser);
			int value = parse_value(parser);
			if (value < 0) return -1;
			append_child(parser->document, token, value);
		} else {
			int value = parse_value(parser);
			if (value < 0) return -1;
			append_child(parser->document, token, value);
		}
		skip_space(parser);
		if (parser->position >= parser->document->source_length) return -1;
		char next = parser->document->source[parser->position++];
		if (next == close) break;
		if (next != ',') return -1;
		skip_space(parser);
	}
	--parser->depth;
	parser->document->tokens[token].end = parser->position;
	return token;
}

static int
parse_value(struct parser *parser)
{
	skip_space(parser);
	if (parser->position >= parser->document->source_length) return -1;
	char c = parser->document->source[parser->position];
	if (c == '"') {
		int token;
		return parse_string(parser, &token) ? token : -1;
	}
	if (c == '{') return parse_container(parser, JSON_OBJECT, '}');
	if (c == '[') return parse_container(parser, JSON_ARRAY, ']');
	enum json_kind kind;
	const char *word;
	size_t word_length;
	if (c == 't') { kind = JSON_TRUE; word = "true"; word_length = 4; }
	else if (c == 'f') { kind = JSON_FALSE; word = "false"; word_length = 5; }
	else if (c == 'n') { kind = JSON_NULL; word = "null"; word_length = 4; }
	else {
		size_t start = parser->position;
		if (c == '-') ++parser->position;
		if (parser->position >= parser->document->source_length) return -1;
		if (parser->document->source[parser->position] == '0') ++parser->position;
		else {
			if (parser->document->source[parser->position] < '1'
					|| parser->document->source[parser->position] > '9') return -1;
			while (parser->position < parser->document->source_length
					&& parser->document->source[parser->position] >= '0'
					&& parser->document->source[parser->position] <= '9') ++parser->position;
		}
		if (parser->position < parser->document->source_length && parser->document->source[parser->position] == '.') {
			++parser->position;
			if (parser->position >= parser->document->source_length
					|| parser->document->source[parser->position] < '0'
					|| parser->document->source[parser->position] > '9') return -1;
			while (parser->position < parser->document->source_length
					&& parser->document->source[parser->position] >= '0'
					&& parser->document->source[parser->position] <= '9') ++parser->position;
		}
		if (parser->position < parser->document->source_length
				&& (parser->document->source[parser->position] == 'e'
				|| parser->document->source[parser->position] == 'E')) {
			++parser->position;
			if (parser->position < parser->document->source_length
					&& (parser->document->source[parser->position] == '+'
					|| parser->document->source[parser->position] == '-')) ++parser->position;
			if (parser->position >= parser->document->source_length
					|| parser->document->source[parser->position] < '0'
					|| parser->document->source[parser->position] > '9') return -1;
			while (parser->position < parser->document->source_length
					&& parser->document->source[parser->position] >= '0'
					&& parser->document->source[parser->position] <= '9') ++parser->position;
		}
		int token = append_token(parser, JSON_NUMBER, start);
		if (token >= 0) parser->document->tokens[token].end = parser->position;
		return token;
	}
	if (parser->document->source_length - parser->position < word_length
			|| memcmp(parser->document->source + parser->position, word, word_length)) return -1;
	size_t start = parser->position;
	parser->position += word_length;
	int token = append_token(parser, kind, start);
	if (token >= 0) parser->document->tokens[token].end = parser->position;
	return token;
}

bool
json_parse(const char *source, size_t length, struct json_document *document)
{
	*document = (struct json_document){ .source = source, .source_length = length, .root = -1 };
	struct parser parser = { .document = document };
	skip_space(&parser);
	int root = parse_value(&parser);
	if (root < 0) goto fail;
	skip_space(&parser);
	if (parser.position != length) goto fail;
	document->root = root;
	return true;
fail:
	json_document_destroy(document);
	return false;
}

void
json_document_destroy(struct json_document *document)
{
	for (size_t i = 0; i < document->token_count; ++i) free(document->tokens[i].string);
	free(document->tokens);
	*document = (struct json_document){ .root = -1 };
}

int
json_object_get(const struct json_document *document, int object, const char *name)
{
	if (object < 0 || (size_t)object >= document->token_count
			|| document->tokens[object].kind != JSON_OBJECT) return -1;
	for (int key = document->tokens[object].first_child; key >= 0;) {
		int value = document->tokens[key].next_sibling;
		if (value < 0) return -1;
		if (document->tokens[key].kind == JSON_STRING
				&& document->tokens[key].string_length == strlen(name)
				&& memcmp(document->tokens[key].string, name, strlen(name)) == 0) return value;
		key = document->tokens[value].next_sibling;
	}
	return -1;
}

bool
json_string_equals(const struct json_document *document, int token, const char *value)
{
	return token >= 0 && (size_t)token < document->token_count
		&& document->tokens[token].kind == JSON_STRING
		&& document->tokens[token].string_length == strlen(value)
		&& memcmp(document->tokens[token].string, value, strlen(value)) == 0;
}

char *
json_string_copy(const struct json_document *document, int token)
{
	if (token < 0 || (size_t)token >= document->token_count
			|| document->tokens[token].kind != JSON_STRING) return NULL;
	if (memchr(document->tokens[token].string, '\0',
			document->tokens[token].string_length) != NULL) return NULL;
	char *copy = malloc(document->tokens[token].string_length + 1);
	if (!copy) return NULL;
	memcpy(copy, document->tokens[token].string, document->tokens[token].string_length);
	copy[document->tokens[token].string_length] = '\0';
	return copy;
}

bool
json_number_i64(const struct json_document *document, int token, long long *value)
{
	if (token < 0 || (size_t)token >= document->token_count
			|| document->tokens[token].kind != JSON_NUMBER) return false;
	size_t length;
	const char *raw = json_raw(document, token, &length);
	if (!raw || !length || length >= 64) return false;
	char buffer[64];
	memcpy(buffer, raw, length);
	buffer[length] = '\0';
	char *end = NULL;
	errno = 0;
	long long result = strtoll(buffer, &end, 10);
	if (errno || !end || *end) return false;
	*value = result;
	return true;
}

const char *
json_raw(const struct json_document *document, int token, size_t *length)
{
	if (token < 0 || (size_t)token >= document->token_count) return NULL;
	size_t start = document->tokens[token].start;
	size_t end = document->tokens[token].end;
	if (end < start || end > document->source_length) return NULL;
	if (length) *length = end - start;
	return document->source + start;
}
