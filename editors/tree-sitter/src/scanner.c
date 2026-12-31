// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "tree_sitter/parser.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

enum TokenType {
  NEWLINE,
  INDENT,
  DEDENT,
  CONTINUATION,
  LPAREN,
  RPAREN,
  LBRACKET,
  RBRACKET,
  WHITESPACE,
};

enum { MAX_INDENTS = 128 };
typedef struct {
  uint16_t indents[MAX_INDENTS];
  uint16_t size;
  uint16_t delimiter_depth;
  uint16_t pending_target;
  bool has_pending_target;
  bool eof_newline_emitted;
} Scanner;

void *tree_sitter_vitte_external_scanner_create(void) {
  Scanner *scanner = calloc(1, sizeof(Scanner));
  if (scanner) {
    scanner->size = 1;
    scanner->indents[0] = 0;
  }
  return scanner;
}
void tree_sitter_vitte_external_scanner_destroy(void *payload) { free(payload); }

unsigned tree_sitter_vitte_external_scanner_serialize(void *payload, char *buffer) {
  Scanner *scanner = payload;
  if (!scanner || scanner->size > MAX_INDENTS) return 0;
  unsigned offset = 0;
  buffer[offset++] = (char)scanner->size;
  buffer[offset++] = (char)scanner->delimiter_depth;
  buffer[offset++] = scanner->has_pending_target ? 1 : 0;
  buffer[offset++] = (char)(scanner->pending_target & 0xff);
  buffer[offset++] = (char)(scanner->pending_target >> 8);
  buffer[offset++] = scanner->eof_newline_emitted ? 1 : 0;
  for (uint16_t i = 0; i < scanner->size; ++i) {
    buffer[offset++] = (char)(scanner->indents[i] & 0xff);
    buffer[offset++] = (char)(scanner->indents[i] >> 8);
  }
  return offset;
}
void tree_sitter_vitte_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
  Scanner *scanner = payload;
  if (!scanner) return;
  scanner->size = 1;
  scanner->indents[0] = 0;
  scanner->delimiter_depth = 0;
  scanner->has_pending_target = false;
  scanner->eof_newline_emitted = false;
  if (length < 6) return;
  unsigned offset = 0;
  uint16_t size = (uint8_t)buffer[offset++];
  scanner->delimiter_depth = (uint8_t)buffer[offset++];
  scanner->has_pending_target = buffer[offset++] != 0;
  scanner->pending_target = (uint8_t)buffer[offset++];
  scanner->pending_target |= (uint16_t)(uint8_t)buffer[offset++] << 8;
  scanner->eof_newline_emitted = buffer[offset++] != 0;
  if (!size || size > MAX_INDENTS || length < 6 + size * 2) {
    scanner->size = 1;
    scanner->has_pending_target = false;
    return;
  }
  scanner->size = size;
  for (uint16_t i = 0; i < size; ++i) {
    scanner->indents[i] = (uint8_t)buffer[offset++];
    scanner->indents[i] |= (uint16_t)(uint8_t)buffer[offset++] << 8;
  }
}

static bool consume_newline(TSLexer *lexer) {
  if (lexer->lookahead == '\r') {
    lexer->advance(lexer, false);
    if (lexer->lookahead == '\n') lexer->advance(lexer, false);
    return true;
  }
  if (lexer->lookahead == '\n') {
    lexer->advance(lexer, false);
    return true;
  }
  return false;
}

static bool is_import_directive(TSLexer *lexer) {
  static const char directive[] = "#import";
  for (unsigned i = 0; i < sizeof(directive) - 1; ++i) {
    if (lexer->lookahead != (unsigned char)directive[i]) return false;
    lexer->advance(lexer, true);
  }
  return true;
}

static bool comment_or_blank(TSLexer *lexer) {
  if (lexer->lookahead == '\r' || lexer->lookahead == '\n' || lexer->lookahead == 0) return true;
  return lexer->lookahead == '#' && !is_import_directive(lexer);
}

static uint16_t indentation_after_newline(TSLexer *lexer, uint16_t current, bool *ignore) {
  uint32_t width = 0;
  bool has_tab = false;
  while (lexer->lookahead == ' ' || lexer->lookahead == '\t') {
    if (lexer->lookahead == '\t') {
      has_tab = true;
      width = ((width / 4) + 1) * 4;
    }
    else width++;
    lexer->advance(lexer, true);
  }
  *ignore = comment_or_blank(lexer);
  if (!*ignore && has_tab) return UINT16_MAX;
  if (*ignore) return current;
  return width > UINT16_MAX ? UINT16_MAX : (uint16_t)width;
}

static bool emit_dedent(Scanner *scanner, TSLexer *lexer) {
  scanner->size--;
  lexer->result_symbol = DEDENT;
  lexer->mark_end(lexer);
  if (!scanner->has_pending_target || scanner->indents[scanner->size - 1] <= scanner->pending_target)
    scanner->has_pending_target = false;
  return true;
}

bool tree_sitter_vitte_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid) {
  Scanner *scanner = payload;
  if (!scanner) return false;

  if (scanner->has_pending_target && scanner->size > 1 && scanner->indents[scanner->size - 1] > scanner->pending_target && valid[DEDENT])
    return emit_dedent(scanner, lexer);

  if (valid[LPAREN] && lexer->lookahead == '(') {
    lexer->advance(lexer, false);
    if (scanner->delimiter_depth < UINT16_MAX) scanner->delimiter_depth++;
    lexer->result_symbol = LPAREN;
    return true;
  }
  if (valid[RPAREN] && lexer->lookahead == ')') {
    lexer->advance(lexer, false);
    if (scanner->delimiter_depth) scanner->delimiter_depth--;
    lexer->result_symbol = RPAREN;
    return true;
  }
  if (valid[LBRACKET] && lexer->lookahead == '[') {
    lexer->advance(lexer, false);
    if (scanner->delimiter_depth < UINT16_MAX) scanner->delimiter_depth++;
    lexer->result_symbol = LBRACKET;
    return true;
  }
  if (valid[RBRACKET] && lexer->lookahead == ']') {
    lexer->advance(lexer, false);
    if (scanner->delimiter_depth) scanner->delimiter_depth--;
    lexer->result_symbol = RBRACKET;
    return true;
  }

  if ((valid[NEWLINE] || valid[CONTINUATION]) && (lexer->lookahead == '\n' || lexer->lookahead == '\r')) {
    if (scanner->delimiter_depth && valid[CONTINUATION]) {
      if (!consume_newline(lexer)) return false;
      lexer->result_symbol = CONTINUATION;
      return true;
    }
    if (valid[NEWLINE]) {
      if (!consume_newline(lexer)) return false;
      lexer->mark_end(lexer);
      if (scanner->delimiter_depth == 0) {
        bool ignore = false;
        uint16_t current = scanner->indents[scanner->size - 1];
        uint16_t next = indentation_after_newline(lexer, current, &ignore);
        scanner->has_pending_target = !ignore && next != current;
        scanner->pending_target = next;
      }
      lexer->result_symbol = NEWLINE;
      return true;
    }
  }

  if (valid[WHITESPACE] && (lexer->lookahead == ' ' || lexer->lookahead == '\t')) {
    uint32_t width = 0;
    bool has_tab = false;
    bool at_line_start = lexer->get_column(lexer) == 0;
    while (lexer->lookahead == ' ' || lexer->lookahead == '\t') {
      if (lexer->lookahead == '\t') {
        has_tab = true;
        width = ((width / 4) + 1) * 4;
      }
      else width++;
      lexer->advance(lexer, false);
    }
    lexer->mark_end(lexer);
    bool ignored = comment_or_blank(lexer);
    if (at_line_start && scanner->delimiter_depth == 0 && has_tab && !ignored) return false;
    if (scanner->has_pending_target && !ignored) {
      uint16_t target = scanner->pending_target;
      uint16_t current = scanner->indents[scanner->size - 1];
      if (target > current) {
        if (valid[INDENT] && target == current + 4 && scanner->size < MAX_INDENTS) {
          scanner->indents[scanner->size++] = target;
          scanner->has_pending_target = false;
          lexer->result_symbol = INDENT;
          return true;
        }
        return false;
      }
      if (target < current) {
        bool known = false;
        for (uint16_t i = 0; i < scanner->size; ++i) if (scanner->indents[i] == target) known = true;
        if (!known || !valid[DEDENT]) return false;
        scanner->pending_target = target;
        return emit_dedent(scanner, lexer);
      }
      scanner->has_pending_target = false;
    } else if (ignored) {
      scanner->has_pending_target = false;
    }
    lexer->result_symbol = WHITESPACE;
    return true;
  }

  if (scanner->has_pending_target && scanner->indents[scanner->size - 1] > scanner->pending_target && valid[DEDENT])
    return emit_dedent(scanner, lexer);

  if (valid[NEWLINE] && lexer->lookahead == 0 && !scanner->eof_newline_emitted && scanner->delimiter_depth == 0) {
    scanner->eof_newline_emitted = true;
    lexer->result_symbol = NEWLINE;
    lexer->mark_end(lexer);
    return true;
  }
  if (valid[DEDENT] && lexer->lookahead == 0 && scanner->size > 1) return emit_dedent(scanner, lexer);
  return false;
}
