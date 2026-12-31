; SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
; VITTEFOUNDATION PUBLIC LICENSE
; Version 1.0 — 2026
; Copyright (C) 2026 VitteFoundation
; https://vitte-lang.org/

(comment) @comment
(import_path) @string
(string) @string
(integer) @number
(float) @number.float

[
  "true"
  "false"
  "null"
] @boolean

[
  "const" "mut"
] @keyword.storage
[
  "proc" "extern" "struct"
] @keyword.declaration
[
  "if" "elif" "else" "while" "for" "in" "return" "break" "continue"
] @keyword.control
[
  "and" "or" "not"
] @keyword.operator
[
  "printn" "println"
] @function.builtin
"#import" @keyword.import

(procedure_declaration "proc" (identifier) @function)
(external_procedure_declaration (identifier) @function)
(struct_declaration (identifier) @type)
(parameter (identifier) @variable.parameter)
(struct_field (identifier) @property)
(identifier) @variable

[
  "=" "+=" "-=" "*=" "/=" "%=" "->" ".."
  "+" "-" "*" "/" "%" "==" "!=" "<" "<=" ">" ">=" "&"
] @operator

[
  "," ":" "<" ">"
] @punctuation.delimiter

(primitive_type) @type.builtin
