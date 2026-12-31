// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

module.exports = grammar({
  name: 'vitte',

  extras: $ => [$.comment, $._continuation, $._whitespace],
  word: $ => $.identifier,

  externals: $ => [
    $._newline,
    $._indent,
    $._dedent,
    $._continuation,
    $._lparen,
    $._rparen,
    $._lbracket,
    $._rbracket,
    $._whitespace,
  ],

  rules: {
    source_file: $ => repeat(choice($.top_level_item, $._newline)),

    top_level_item: $ => choice(
      $.procedure_declaration,
      $.struct_declaration,
      seq($.external_procedure_declaration, $._newline),
      seq($.import_declaration, $._newline),
      seq($.global_declaration, $._newline),
    ),

    procedure_declaration: $ => seq(
      'proc', $.identifier, $.parameter_list, optional(seq('->', $.return_type)),
      $._newline, optional($.procedure_body),
    ),

    procedure_body: $ => seq(
      $._indent,
      repeat($._newline),
      optional(seq($.statement, repeat(choice($.statement, $._newline)))),
      $._dedent,
    ),

    external_procedure_declaration: $ => seq(
      'extern', 'proc', $.identifier, $.parameter_list,
      optional(seq('->', $.return_type)),
    ),

    struct_declaration: $ => seq(
      'struct', $.identifier, optional(seq('<', $.identifier, '>')),
      $._newline, optional($.struct_body),
    ),

    struct_body: $ => seq(
      $._indent,
      repeat($._newline),
      $.struct_field_line,
      repeat(choice($.struct_field_line, $._newline)),
      $._dedent,
    ),

    struct_field_line: $ => seq(
      $.struct_field, repeat(seq(',', $.struct_field)), optional(','), $._newline,
    ),

    struct_field: $ => seq($.identifier, ':', $.value_type),

    import_declaration: $ => seq(
      token(prec(2, '#import')), '<', $.import_path, '>',
    ),
    import_path: _ => token(prec(1, /[^<>\r\n]*/)),
    comment: _ => token(prec(-1, seq('#', /[^\r\n]*/))),

    global_declaration: $ => choice(
      seq('const', $.identifier, optional(seq(':', $.value_type)), '=', $.expression),
      seq('mut', $.identifier, choice(
        seq(':', $.value_type, optional(seq('=', $.expression))),
        seq('=', $.expression),
      )),
    ),

    statement: $ => choice(
      seq($.simple_statement, $._newline),
      $.if_statement,
      $.while_statement,
      $.for_statement,
    ),

    simple_statement: $ => choice(
      $.variable_declaration,
      $.assignment,
      $.return_statement,
      $.output_statement,
      $.loop_control,
      $.expression_statement,
    ),

    variable_declaration: $ => choice(
      seq('const', $.identifier, optional(seq(':', $.value_type)), '=', $.expression),
      seq('mut', $.identifier, choice(
        seq(':', $.value_type, optional(seq('=', $.expression))),
        seq('=', $.expression),
      )),
    ),

    assignment: $ => seq($.expression, $.assignment_operator, $.expression),
    assignment_operator: _ => choice('=', '+=', '-=', '*=', '/=', '%='),
    return_statement: $ => seq('return', optional($.expression)),
    output_statement: $ => seq(choice('printn', 'println'), $._lparen, $.expression, optional(','), $._rparen),
    loop_control: _ => choice('break', 'continue'),
    expression_statement: $ => $.expression,

    if_statement: $ => seq(
      'if', $.expression, $.block,
      repeat(seq('elif', $.expression, $.block)),
      optional(seq('else', $.block)),
    ),
    while_statement: $ => seq('while', $.expression, $.block),
    for_statement: $ => seq('for', $.identifier, 'in', $.expression, '..', $.expression, $.block),

    block: $ => seq(
      $._newline, $._indent, repeat($._newline),
      $.statement, repeat(choice($.statement, $._newline)), $._dedent,
    ),

    parameter_list: $ => seq($._lparen, optional(seq($.parameter, repeat(seq(',', $.parameter)), optional(','))), $._rparen),
    parameter: $ => seq($.identifier, ':', $.value_type),
    return_type: $ => $.value_type,

    value_type: $ => choice($.pointer_type, $.array_type, $.named_type),
    pointer_type: $ => prec.right(seq('*', optional('const'), $.value_type, optional('?'))),
    array_type: $ => seq(choice($.primitive_type, $.generic_type, $.identifier), repeat1(seq($._lbracket, $.integer, $._rbracket))),
    named_type: $ => choice($.primitive_type, $.generic_type, $.identifier),
    generic_type: $ => seq($.identifier, '<', $.value_type, '>'),
    primitive_type: _ => choice('Bool', 'String', 'Unit', 'i32', 'i64', 'u32', 'u64', 'f32', 'f64'),

    expression: $ => $.or_expression,
    or_expression: $ => prec.left(seq($.and_expression, repeat(seq('or', $.and_expression)))),
    and_expression: $ => prec.left(seq($.comparison_expression, repeat(seq('and', $.comparison_expression)))),
    comparison_expression: $ => prec.left(seq($.additive_expression, repeat(seq(choice('==', '!=', '<', '<=', '>', '>='), $.additive_expression)))),
    additive_expression: $ => prec.left(seq($.multiplicative_expression, repeat(seq(choice('+', '-'), $.multiplicative_expression)))),
    multiplicative_expression: $ => prec.left(seq($.unary_expression, repeat(seq(choice('*', '/', '%'), $.unary_expression)))),
    unary_expression: $ => choice(
      prec.right(2, seq(choice('+', '-', 'not', '*', seq('&', optional('mut'))), $.unary_expression)),
      $.postfix_expression,
    ),
    postfix_expression: $ => choice(
      $.primary_expression,
      prec.left(3, seq($.postfix_expression, $._lparen, optional(seq($.expression, repeat(seq(',', $.expression)), optional(','))), $._rparen)),
      prec.left(3, seq($.postfix_expression, $._lbracket, $.expression, $._rbracket)),
    ),
    primary_expression: $ => choice(
      $.integer,
      $.float,
      $.string,
      'true', 'false', 'null',
      $.identifier,
      seq($._lparen, $.expression, $._rparen),
      seq($._lbracket, optional(seq($.expression, repeat(seq(',', $.expression)), optional(','))), $._rbracket),
    ),

    integer: _ => /[0-9]+/,
    float: _ => token(prec(1, /[0-9]+\.[0-9]+([eE][+-]?[0-9]+)?/)),
    string: _ => seq('"', repeat(choice(/[^"\\\r\n]/, /\\["\\nrt0]/)), '"'),
    identifier: _ => /[A-Za-z_][A-Za-z0-9_]*/,
  },
});
