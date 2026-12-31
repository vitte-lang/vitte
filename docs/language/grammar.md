---
title: Grammar specification
description: English reference for the current Vitte frontend grammar and lexical forms.
permalink: /language/grammar/
section: Language
section_url: /language/reference/
---

# Grammar specification

This is an English rendering of the active grammar in `syntax/grammar.ebnf`. The repository file remains authoritative for exact parser productions. The grammar describes lexical and syntactic acceptance; it does not guarantee that semantic analysis, LLVM lowering, or native execution succeeds for every parsed form.

## Notation

Quoted strings are literal tokens. `A ::= B` defines a production. `[ X ]` means optional, `{ X }` means zero or more, and `|` means alternatives. The lexer emits `NEWLINE`, `INDENT`, and `DEDENT` tokens. Every indentation increase is exactly four leading spaces.

## Program and declarations

```text
program                 ::= { separators } { top_level_item { separators } } EOF
top_level_item          ::= compound_top_level_item | simple_top_level_item NEWLINE
compound_top_level_item ::= procedure | struct_declaration
simple_top_level_item   ::= external_procedure | import_declaration | global_declaration

struct_declaration      ::= "struct" identifier [ "<" identifier ">" ] NEWLINE
                             [ INDENT { NEWLINE } struct_field_line
                               { { NEWLINE } struct_field_line } { NEWLINE } DEDENT ]
struct_field_line       ::= struct_field { "," struct_field } [ "," ] NEWLINE
struct_field            ::= identifier ":" value_type
import_declaration      ::= "#import" { horizontal_space } "<" import_path ">"

global_declaration      ::= "const" identifier [ ":" value_type ] "=" expression
                           | "mut" identifier
                             ( ":" value_type [ "=" expression ] | "=" expression )

procedure               ::= "proc" identifier "(" [ parameters ] ")"
                             [ "->" return_type ] NEWLINE [ block_body ]
external_procedure      ::= "extern" "proc" identifier "(" [ parameters ] ")"
                             [ "->" return_type ]
parameters              ::= parameter { "," parameter } [ "," ]
parameter               ::= identifier ":" value_type
return_type             ::= value_type
block_body              ::= INDENT { NEWLINE } statement
                             { { NEWLINE } statement } { NEWLINE } DEDENT
```

## Statements

```text
statement         ::= simple_statement NEWLINE | compound_statement
simple_statement  ::= variable_declaration | assignment | return_statement
                    | output_statement | loop_control | expression_statement
compound_statement ::= if_statement | while_statement | for_statement

variable_declaration ::= "const" identifier [ ":" value_type ] "=" expression
                       | "mut" identifier
                         ( ":" value_type [ "=" expression ] | "=" expression )
assignment          ::= expression assignment_operator expression
assignment_operator ::= "=" | "+=" | "-=" | "*=" | "/=" | "%="
return_statement    ::= "return" [ expression ]
output_statement    ::= ( "printn" | "println" ) "(" expression [ "," ] ")"
if_statement        ::= "if" expression block
                        { "elif" expression block } [ "else" block ]
while_statement     ::= "while" expression block
for_statement       ::= "for" identifier "in" expression ".." expression block
loop_control        ::= "break" | "continue"
block               ::= NEWLINE INDENT { NEWLINE } statement
                        { { NEWLINE } statement } { NEWLINE } DEDENT
```

The grammar has no colon or brace delimiters. Blocks require a newline and increased indentation. A simple statement ends at a logical newline.

## Expressions

```text
expression                  ::= or_expression
or_expression               ::= and_expression { "or" and_expression }
and_expression              ::= comparison_expression { "and" comparison_expression }
comparison_expression       ::= additive_expression
                                { ( "==" | "!=" | "<" | "<=" | ">" | ">=" ) additive_expression }
additive_expression         ::= multiplicative_expression { ( "+" | "-" ) multiplicative_expression }
multiplicative_expression   ::= unary_expression { ( "*" | "/" | "%" ) unary_expression }
unary_expression            ::= ( "+" | "-" | "not" | "&" [ "mut" ] | "*" ) unary_expression
                              | cast_expression
cast_expression              ::= postfix_expression { "as" value_type }
postfix_expression          ::= primary_expression
                                { "(" [ arguments ] ")" | "[" expression "]"
                                | "." identifier }
arguments                   ::= expression { "," expression } [ "," ]
primary_expression          ::= integer | float | string | "true" | "false" | "null"
                              | identifier | "(" expression ")" | array_expression
array_expression            ::= "[" [ arguments ] "]"
```

Postfix field selection (`value.field`) is available for structure fields, and `value as Type` explicitly casts between numeric types or converts `null` to a pointer type. Casts do not perform range validation. There is still no structure literal, named-argument, generic-call, or postfix-`?` production.

## Types

```text
value_type     ::= pointer_type | type_atom { array_suffix }
pointer_type   ::= "*" [ "const" ] value_type [ "?" ]
type_atom      ::= primitive_type | identifier [ "<" value_type ">" ]
array_suffix   ::= "[" [ integer ] "]"
primitive_type ::= "Bool" | "i8" | "i16" | "i32" | "i64" | "int"
                 | "u8" | "u16" | "u32" | "u64" | "uint" | "uintptr"
                 | "rune" | "size" | "f32" | "f64" | "String" | "Unit"
```

The empty array suffix `[]` is the slice type spelling; `[N]` is a fixed-length array. A named type accepts at most one argument in the grammar. Semantic substitution is implemented for one-parameter structures, not generic procedures.

## Lexical forms

```text
identifier ::= ( letter { letter | digit } ) except keyword
letter     ::= "A"..."Z" | "a"..."z" | "_"
digit      ::= "0"..."9"
integer    ::= decimal_integer | binary_integer | octal_integer | hexadecimal_integer
decimal_integer     ::= digit { digit }
binary_integer      ::= "0" ( "b" | "B" ) binary_digit { binary_digit }
octal_integer       ::= "0" ( "o" | "O" ) octal_digit { octal_digit }
hexadecimal_integer ::= "0" ( "x" | "X" ) hexadecimal_digit { hexadecimal_digit }
float ::= digit { digit } "." digit { digit } [ exponent ]
        | digit { digit } exponent
exponent ::= ( "e" | "E" ) [ "+" | "-" ] digit { digit }
string ::= '"' { string_character | escape_sequence } '"'
escape_sequence ::= BACKSLASH ( '"' | BACKSLASH | "n" | "r" | "t" | "0"
                               | "x" hexadecimal_digit hexadecimal_digit )
```

Integers have no digit separators or suffixes. Floating-point forms are decimal. A line beginning with `#` is a line comment except where `#import` begins a directive. Physical newlines are suppressed inside `()` and `[]`.

## Reserved words and implemented productions

The complete reserved token inventory is in `syntax/keywords.txt`. Active syntax words include `and`, `as`, `break`, `const`, `continue`, `elif`, `else`, `extern`, `false`, `for`, `if`, `in`, `mut`, `not`, `null`, `or`, `printn`, `println`, `proc`, `return`, `struct`, `true`, and `while`. The primitive spelling `size` is recognized in type position and may also be used as an identifier. Other reserved words can be rejected as identifiers without having a statement or declaration production; `enum`, `match`, `fn`, `let`, `use`, and `yield` remain unsupported language constructs.

## Implementation boundary

The parser recognizes exactly the source productions in this section and the repository grammar file. Type compatibility, integer range checking, nullability, pointer dereference checks, import resolution, and backend restrictions are semantic or implementation concerns. A grammar pass alone is not evidence that a source file compiles or that its native behavior is portable.
