" SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
" VITTEFOUNDATION PUBLIC LICENSE
" Version 1.0 — 2026
" Copyright (C) 2026 VitteFoundation
" https://vitte-lang.org/

" Vitte syntax highlighting for the implemented grammar.
if exists("b:current_syntax") | finish | endif
syn case match

syn keyword vitteKeyword
      \ abort align alloc and append as assert bool break case const continue def defer delete done elif else enum export extern f32 f64 false fn for free i16 i32 i64 i8 if in insert int is len let match mut never nomem not null nullable opaque or println printn proc return rune static str struct switch true type u16 u32 u64 u8 uint uintptr union use vaarg vaend valist vastart void while yield _
syn keyword vitteType Bool i8 i16 i32 i64 int u8 u16 u32 u64 uint uintptr rune size f32 f64 String Unit
syn keyword vitteBoolean true false null

syn match vitteDirective "^\s*#import\>"
syn match vitteImportPath "^\s*#import\s*<\zs[^>]*\ze>"
syn match vitteComment "#\%(import\>\)\@!.*$" contains=vitteTodo
syn keyword vitteTodo TODO FIXME BUG HACK NOTE XXX contained

syn match vitteFunctionDecl "\<proc\s\+\zs[A-Za-z_][A-Za-z0-9_]*"
syn match vitteExternalFunctionDecl "\<extern\s\+proc\s\+\zs[A-Za-z_][A-Za-z0-9_]*"
syn match vitteStructDecl "\<struct\s\+\zs[A-Za-z_][A-Za-z0-9_]*"
syn match vitteBinding "\<\(mut\|const\)\s\+\zs[A-Za-z_][A-Za-z0-9_]*"
syn match vitteParameter "[(,]\s*\zs[A-Za-z_][A-Za-z0-9_]*\ze\s*:"
syn match vitteField "^[ \t]*\zs[A-Za-z_][A-Za-z0-9_]*\ze\s*:"
syn match vitteFunctionCall "\<[A-Za-z_][A-Za-z0-9_]*\ze\s*("

syn match vitteNumber "\<\%(0[bB][01]\+\|0[oO][0-7]\+\|0[xX][0-9A-Fa-f]\+\|[0-9][0-9]*\%([eE][+-]\?[0-9][0-9]*\)\?\)\>"
syn match vitteFloat "\<[0-9][0-9]*\.[0-9][0-9]*\([eE][+-]\?[0-9][0-9]*\)\?\>"
syn region vitteString start=+"+ skip=+\\\\|\\"+ end=+"+
syn match vitteOperator "\(->\|\.\.\|==\|!=\|<=\|>=\|+=\|-=\|\*=\|/=\|%=\|[-+*/%=<>&]\)"
syn match vitteDelimiter "[][(),:<>]"
syn match vitteTrailingWhitespace "\s\+$"

hi def link vitteKeyword Keyword
hi def link vitteType Type
hi def link vitteBoolean Boolean
hi def link vitteDirective Include
hi def link vitteImportPath String
hi def link vitteComment Comment
hi def link vitteTodo Todo
hi def link vitteFunctionDecl Function
hi def link vitteExternalFunctionDecl Function
hi def link vitteStructDecl Type
hi def link vitteBinding Identifier
hi def link vitteParameter Identifier
hi def link vitteField Identifier
hi def link vitteFunctionCall Function
hi def link vitteNumber Number
hi def link vitteFloat Float
hi def link vitteString String
hi def link vitteOperator Operator
hi def link vitteDelimiter Delimiter
hi def link vitteTrailingWhitespace Error
let b:current_syntax = "vitte"
