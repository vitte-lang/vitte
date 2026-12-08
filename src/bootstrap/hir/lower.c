#include "lower.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct vitte_hir_lower_symbol {
    vitte_hir_string_id_t name;
    vitte_hir_symbol_id_t symbol;
} vitte_hir_lower_symbol_t;

typedef struct vitte_hir_lower_proc_return {
    vitte_hir_string_id_t name;
    vitte_hir_type_id_t type;
} vitte_hir_lower_proc_return_t;

typedef struct vitte_hir_lower_type_alias {
    vitte_hir_symbol_id_t symbol;
    vitte_ast_node_id_t ast_type;
    vitte_hir_type_id_t type;
    bool resolving;
} vitte_hir_lower_type_alias_t;

typedef struct vitte_hir_lower_global_type {
    vitte_hir_symbol_id_t symbol;
    vitte_ast_node_id_t declaration;
    unsigned char state;
} vitte_hir_lower_global_type_t;

typedef struct vitte_hir_lower_context {
    vitte_hir_t *hir;
    const vitte_parser_t *parser;
    const vitte_sema_t *sema;
    vitte_hir_type_id_t unit_type;
    vitte_hir_type_id_t never_type;
    vitte_hir_type_id_t bool_type;
    vitte_hir_type_id_t i64_type;
    vitte_hir_type_id_t u64_type;
    vitte_hir_type_id_t f64_type;
    vitte_hir_type_id_t string_type;
    vitte_hir_lower_symbol_t *symbols;
    size_t symbol_count;
    size_t symbol_capacity;
    vitte_hir_lower_proc_return_t *proc_returns;
    size_t proc_return_count;
    size_t proc_return_capacity;
    vitte_hir_lower_type_alias_t *type_aliases;
    size_t type_alias_count;
    size_t type_alias_capacity;
    vitte_hir_lower_global_type_t *global_types;
    size_t global_type_count;
    size_t global_type_capacity;
    size_t global_type_depth;
} vitte_hir_lower_context_t;

static vitte_hir_node_id_t
vitte_hir_lower_fail(vitte_hir_lower_context_t *context,
                     vitte_hir_error_t error)
{
    if (context != NULL && context->hir != NULL &&
        context->hir->last_error == VITTE_HIR_ERROR_NONE) {
        context->hir->last_error = error;
    }
    return VITTE_HIR_INVALID_ID;
}

static bool
vitte_hir_lower_ast_kind_supported(vitte_ast_node_kind_t kind)
{
    switch (kind) {
        case VITTE_AST_NODE_TRANSLATION_UNIT:
        case VITTE_AST_NODE_IDENTIFIER:
        case VITTE_AST_NODE_PATH:
        case VITTE_AST_NODE_SPACE_DECL:
        case VITTE_AST_NODE_USE_DECL:
        case VITTE_AST_NODE_CONST_DECL:
        case VITTE_AST_NODE_STATIC_DECL:
        case VITTE_AST_NODE_TYPE_DECL:
        case VITTE_AST_NODE_PROC_DECL:
        case VITTE_AST_NODE_EXTERN_PROC_DECL:
        case VITTE_AST_NODE_PARAMETER:
        case VITTE_AST_NODE_BLOCK:
        case VITTE_AST_NODE_LET_STMT:
        case VITTE_AST_NODE_RETURN_STMT:
        case VITTE_AST_NODE_IF_STMT:
        case VITTE_AST_NODE_WHILE_STMT:
        case VITTE_AST_NODE_LOOP_STMT:
        case VITTE_AST_NODE_BREAK_STMT:
        case VITTE_AST_NODE_CONTINUE_STMT:
        case VITTE_AST_NODE_EXPR_STMT:
        case VITTE_AST_NODE_TYPE_EXPR:
        case VITTE_AST_NODE_POINTER_TYPE:
        case VITTE_AST_NODE_REFERENCE_TYPE:
        case VITTE_AST_NODE_ARRAY_TYPE:
        case VITTE_AST_NODE_INTEGER_LITERAL:
        case VITTE_AST_NODE_FLOAT_LITERAL:
        case VITTE_AST_NODE_STRING_LITERAL:
        case VITTE_AST_NODE_CHARACTER_LITERAL:
        case VITTE_AST_NODE_BOOL_LITERAL:
        case VITTE_AST_NODE_NULL_LITERAL:
        case VITTE_AST_NODE_GROUP_EXPR:
        case VITTE_AST_NODE_UNARY_EXPR:
        case VITTE_AST_NODE_BINARY_EXPR:
        case VITTE_AST_NODE_CAST_EXPR:
        case VITTE_AST_NODE_ASSIGN_EXPR:
        case VITTE_AST_NODE_CALL_EXPR:
        case VITTE_AST_NODE_INDEX_EXPR:
        case VITTE_AST_NODE_MEMBER_EXPR:
            return true;

        /* These forms are parsed and may pass semantic analysis, but the
         * HIR/IR pipeline has no faithful representation for them yet. */
        default:
            return false;
    }
}

typedef struct vitte_hir_lower_ast_frame {
    vitte_ast_node_id_t id;
    size_t depth;
} vitte_hir_lower_ast_frame_t;

static bool
vitte_hir_lower_validate_ast(vitte_hir_lower_context_t *context)
{
    const vitte_parser_t *parser;
    vitte_hir_lower_ast_frame_t *stack = NULL;
    unsigned char *visited = NULL;
    size_t stack_count = 0u;
    size_t node_count;
    bool valid = false;

    if (context == NULL || context->hir == NULL || context->parser == NULL) {
        return false;
    }
    parser = context->parser;
    node_count = parser->node_count;
    if (node_count == 0u ||
        node_count > SIZE_MAX / sizeof(*stack)) {
        (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_INVALID_NODE);
        return false;
    }
    stack = (vitte_hir_lower_ast_frame_t *)malloc(
        node_count * sizeof(*stack));
    visited = (unsigned char *)calloc(node_count, sizeof(*visited));
    if (stack == NULL || visited == NULL) {
        (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_OUT_OF_MEMORY);
        goto cleanup;
    }
    if (vitte_parser_root(parser) == VITTE_AST_INVALID_ID ||
        vitte_parser_root(parser) > (vitte_ast_node_id_t)node_count) {
        (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_INVALID_NODE);
        goto cleanup;
    }
    stack[stack_count++] = (vitte_hir_lower_ast_frame_t){
        vitte_parser_root(parser), 1u
    };

    while (stack_count != 0u) {
        const vitte_hir_lower_ast_frame_t frame = stack[--stack_count];
        const vitte_ast_node_t *node;
        size_t child_index;
        size_t array_index;

        if (frame.id == VITTE_AST_INVALID_ID ||
            frame.id > (vitte_ast_node_id_t)node_count || frame.depth == 0u) {
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_INVALID_NODE);
            goto cleanup;
        }
        array_index = (size_t)(frame.id - UINT64_C(1));
        if (visited[array_index] != 0u) {
            /* AST nodes have one owning parent in the parser arena. Reused
             * nodes and cycles make source-to-lowered span ownership
             * ambiguous, so reject them instead of silently deduplicating. */
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_CORRUPTION);
            goto cleanup;
        }
        visited[array_index] = 1u;
        if (frame.depth > parser->max_recursion_depth) {
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_RECURSION_LIMIT);
            goto cleanup;
        }
        node = vitte_parser_get_node(parser, frame.id);
        if (node == NULL || !vitte_hir_lower_ast_kind_supported(node->kind)) {
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_UNSUPPORTED);
            goto cleanup;
        }
        if (node->kind == VITTE_AST_NODE_ARRAY_TYPE &&
            node->child_count == 2u) {
            /* Fixed arrays currently have no value representation in the IR
             * backend. Slices use the one-child form and remain supported. */
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_UNSUPPORTED);
            goto cleanup;
        }
        if (node->kind == VITTE_AST_NODE_STATIC_DECL) {
            /* The IR has no global storage object yet, so treating a mutable
             * static as an immutable literal would corrupt assignments. */
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_UNSUPPORTED);
            goto cleanup;
        }
        if (node->child_count != 0u && node->children == NULL) {
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_CORRUPTION);
            goto cleanup;
        }
        if (node->child_count > node_count - stack_count) {
            /* The AST is a tree in this pipeline. A child-count sum larger
             * than the remaining node budget indicates corruption/cycles. */
            (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_CORRUPTION);
            goto cleanup;
        }
        for (child_index = 0u; child_index < node->child_count; ++child_index) {
            const vitte_ast_node_id_t child_id = node->children[child_index];
            size_t child_array_index;
            if (child_id == VITTE_AST_INVALID_ID ||
                child_id > (vitte_ast_node_id_t)node_count) {
                (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_INVALID_NODE);
                goto cleanup;
            }
            child_array_index = (size_t)(child_id - UINT64_C(1));
            if (visited[child_array_index] == 0u) {
                if (frame.depth == SIZE_MAX || stack_count == node_count) {
                    (void)vitte_hir_lower_fail(context, VITTE_HIR_ERROR_RECURSION_LIMIT);
                    goto cleanup;
                }
                stack[stack_count++] = (vitte_hir_lower_ast_frame_t){
                    child_id, frame.depth + 1u
                };
            }
        }
    }
    valid = true;

cleanup:
    free(stack);
    free(visited);
    return valid;
}

static vitte_hir_span_t
vitte_hir_lower_span(const vitte_parser_span_t *span)
{
    vitte_hir_span_t result;
    memset(&result, 0, sizeof(result));
    if (span != NULL) {
        result.file_id = span->file_id;
        result.begin = span->begin;
        result.end = span->end;
        result.valid = span->valid;
    }
    return result;
}

static const vitte_ast_node_t *
vitte_hir_lower_node(const vitte_hir_lower_context_t *context,
                    vitte_ast_node_id_t id)
{
    return context == NULL || context->parser == NULL
        ? NULL
        : vitte_parser_get_node(context->parser, id);
}

static const vitte_token_t *
vitte_hir_lower_token(const vitte_hir_lower_context_t *context,
                     const vitte_ast_node_t *node)
{
    return context == NULL ? NULL : vitte_parser_node_token(context->parser, node);
}

static vitte_hir_string_id_t
vitte_hir_lower_intern_node_text(const vitte_hir_lower_context_t *context,
                                 const vitte_ast_node_t *node)
{
    const vitte_token_t *token = vitte_hir_lower_token(context, node);
    char path[1024];
    size_t position = 0u;
    size_t index;
    if (node != NULL && node->kind == VITTE_AST_NODE_PATH && node->child_count != 0u) {
        for (index = 0u; index < node->child_count; ++index) {
            const vitte_ast_node_t *segment = vitte_hir_lower_node(context, node->children[index]);
            const vitte_token_t *segment_token = vitte_hir_lower_token(context, segment);
            if (segment_token == NULL || position > sizeof(path) - 3u ||
                segment_token->length > sizeof(path) - position - 3u) {
                return VITTE_HIR_INVALID_ID;
            }
            if (index != 0u) { path[position++] = ':'; path[position++] = ':'; }
            memcpy(path + position, segment_token->lexeme, segment_token->length);
            position += segment_token->length;
        }
        return vitte_hir_intern_string(context->hir, path, position);
    }
    return token == NULL ? VITTE_HIR_INVALID_ID :
        vitte_hir_intern_string(context->hir, token->lexeme, token->length);
}

static bool
vitte_hir_lower_list_push(vitte_hir_node_list_t *list, vitte_hir_node_id_t id)
{
    vitte_hir_node_id_t *items;
    size_t capacity;
    if (list == NULL || id == VITTE_HIR_INVALID_ID) return false;
    if (list->count == list->capacity) {
        capacity = list->capacity == 0u ? 4u : list->capacity * 2u;
        if (capacity < list->count + 1u ||
            capacity > SIZE_MAX / sizeof(*items)) return false;
        items = (vitte_hir_node_id_t *)realloc(list->items,
                                               capacity * sizeof(*items));
        if (items == NULL) return false;
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = id;
    return true;
}

static void
vitte_hir_lower_list_destroy(vitte_hir_node_list_t *list)
{
    if (list != NULL) {
        free(list->items);
        list->items = NULL;
        list->count = 0u;
        list->capacity = 0u;
    }
}

static vitte_hir_node_id_t
vitte_hir_lower_add(vitte_hir_lower_context_t *context,
                    vitte_hir_node_t *node)
{
    vitte_hir_node_id_t id;
    if (context == NULL || node == NULL) return VITTE_HIR_INVALID_ID;
    id = vitte_hir_add_node(context->hir, node);
    return id;
}

static vitte_hir_type_id_t
vitte_hir_lower_primitive(vitte_hir_lower_context_t *context,
                          vitte_hir_type_kind_t kind)
{
    vitte_hir_type_t type;
    memset(&type, 0, sizeof(type));
    type.kind = kind;
    return vitte_hir_add_type(context->hir, &type);
}

static vitte_hir_symbol_id_t
vitte_hir_lower_find_symbol(const vitte_hir_lower_context_t *,
                            vitte_hir_string_id_t);

static vitte_hir_type_id_t
vitte_hir_lower_type(vitte_hir_lower_context_t *, vitte_ast_node_id_t);
static vitte_hir_type_id_t
vitte_hir_lower_infer_expr_type(vitte_hir_lower_context_t *, vitte_ast_node_id_t);
static vitte_hir_type_id_t
vitte_hir_lower_infer_global_type(vitte_hir_lower_context_t *,
                                  vitte_hir_symbol_id_t);
static bool vitte_hir_lower_parse_integer(const vitte_token_t *, uint64_t *);

static vitte_hir_type_id_t
vitte_hir_lower_resolve_type_alias(vitte_hir_lower_context_t *context,
                                   vitte_hir_symbol_id_t symbol)
{
    size_t index;

    if (context == NULL || symbol == VITTE_HIR_INVALID_ID) {
        return VITTE_HIR_INVALID_ID;
    }
    for (index = 0u; index < context->type_alias_count; ++index) {
        vitte_hir_lower_type_alias_t *alias = &context->type_aliases[index];
        if (alias->symbol != symbol) continue;
        if (alias->type != VITTE_HIR_INVALID_ID) return alias->type;
        if (alias->resolving) {
            context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
            return VITTE_HIR_INVALID_ID;
        }
        alias->resolving = true;
        alias->type = vitte_hir_lower_type(context, alias->ast_type);
        alias->resolving = false;
        if (alias->type == VITTE_HIR_INVALID_ID) return alias->type;
        if (symbol <= context->hir->symbol_count) {
            context->hir->symbols[symbol - 1u].type = alias->type;
        }
        return alias->type;
    }
    return VITTE_HIR_INVALID_ID;
}

static vitte_hir_type_id_t
vitte_hir_lower_type(vitte_hir_lower_context_t *context,
                     vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    const vitte_token_t *token;
    const vitte_hir_string_t *interned_name;
    vitte_hir_string_id_t interned_name_id;
    vitte_hir_type_t type;
    vitte_hir_type_id_t element;
    const char *name;

    if (node == NULL) {
        context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
        return VITTE_HIR_INVALID_ID;
    }
    if (node->kind == VITTE_AST_NODE_TYPE_EXPR && node->child_count != 0u) {
        if (node->operator_kind == VITTE_TOKEN_KW_PROC ||
            node->child_count != 1u ||
            (node->flags & VITTE_AST_FLAG_FUNCTION_TYPE_HAS_RETURN) != 0u) {
            context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
            return VITTE_HIR_INVALID_ID;
        }
        return vitte_hir_lower_type(context, node->children[0]);
    }
    token = vitte_hir_lower_token(context, node);
    interned_name_id = vitte_hir_lower_intern_node_text(context, node);
    interned_name = interned_name_id == VITTE_HIR_INVALID_ID
        ? NULL : vitte_hir_get_string(context->hir, interned_name_id);
    name = interned_name == NULL
        ? (token == NULL ? NULL : token->lexeme) : interned_name->data;
    if (name != NULL) {
        size_t name_length = interned_name == NULL ? token->length : interned_name->length;
        if (name_length == 5u && memcmp(name, "never", 5u) == 0) return context->never_type;
        if ((name_length == 4u && memcmp(name, "void", 4u) == 0) ||
            (name_length == 4u && memcmp(name, "unit", 4u) == 0)) return context->unit_type;
        if (name_length == 4u && memcmp(name, "bool", 4u) == 0) return context->bool_type;
        if (name_length == 4u && memcmp(name, "char", 4u) == 0) {
            return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_CHAR);
        }
        if (name_length == 2u && memcmp(name, "i8", 2u) == 0) {
            return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_I8);
        }
        if (name_length == 3u && memcmp(name, "i16", 3u) == 0) {
            return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_I16);
        }
        if (name_length == 3u && (memcmp(name, "i32", 3u) == 0 || memcmp(name, "int", 3u) == 0)) {
            return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_I32);
        }
        if (name_length == 3u && memcmp(name, "i64", 3u) == 0) return context->i64_type;
        if (name_length == 2u && memcmp(name, "u8", 2u) == 0) {
            memset(&type, 0, sizeof(type));
            type.kind = VITTE_HIR_TYPE_U8;
            return vitte_hir_add_type(context->hir, &type);
        }
        if (name_length == 3u && memcmp(name, "u16", 3u) == 0) {
            memset(&type, 0, sizeof(type));
            type.kind = VITTE_HIR_TYPE_U16;
            return vitte_hir_add_type(context->hir, &type);
        }
        if (name_length == 3u && memcmp(name, "u32", 3u) == 0) {
            memset(&type, 0, sizeof(type));
            type.kind = VITTE_HIR_TYPE_U32;
            return vitte_hir_add_type(context->hir, &type);
        }
        if (name_length == 3u && memcmp(name, "u64", 3u) == 0) {
            memset(&type, 0, sizeof(type));
            type.kind = VITTE_HIR_TYPE_U64;
            return vitte_hir_add_type(context->hir, &type);
        }
        if (name_length == 5u && memcmp(name, "usize", 5u) == 0) return context->u64_type;
        if (name_length == 3u && memcmp(name, "f32", 3u) == 0) {
            return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_F32);
        }
        if (name_length == 3u && memcmp(name, "f64", 3u) == 0) return context->f64_type;
        if (name_length == 6u && memcmp(name, "double", 6u) == 0) return context->f64_type;
        if (name_length == 6u && memcmp(name, "string", 6u) == 0) return context->string_type;
        if (name_length == 3u && memcmp(name, "str", 3u) == 0) return context->string_type;
        if (name_length == 3u && memcmp(name, "int", 3u) == 0) {
            return context->i64_type;
        }
        if (interned_name_id != VITTE_HIR_INVALID_ID) {
            vitte_hir_symbol_id_t alias_symbol =
                vitte_hir_lower_find_symbol(context, interned_name_id);
            const vitte_hir_symbol_t *resolved_symbol =
                vitte_hir_get_symbol(context->hir, alias_symbol);
            if (resolved_symbol != NULL &&
                resolved_symbol->kind == VITTE_HIR_SYMBOL_TYPE) {
                return vitte_hir_lower_resolve_type_alias(
                    context, alias_symbol);
            }
        }
    }
    if (node->kind == VITTE_AST_NODE_POINTER_TYPE ||
        node->kind == VITTE_AST_NODE_REFERENCE_TYPE) {
        if (node->child_count != 1u) {
            context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
            return VITTE_HIR_INVALID_ID;
        }
        element = vitte_hir_lower_type(context, node->children[0]);
        if (element == VITTE_HIR_INVALID_ID) return element;
        memset(&type, 0, sizeof(type));
        type.kind = node->kind == VITTE_AST_NODE_POINTER_TYPE
            ? VITTE_HIR_TYPE_POINTER : VITTE_HIR_TYPE_REFERENCE;
        type.element_type = element;
        type.mutable_reference = (node->flags & VITTE_AST_FLAG_MUTABLE) != 0u;
        return vitte_hir_add_type(context->hir, &type);
    }
    if (node->kind == VITTE_AST_NODE_ARRAY_TYPE) {
        size_t element_index = node->child_count == 1u ? 0u : 1u;
        if ((node->child_count != 1u && node->child_count != 2u) ||
            element_index >= node->child_count) {
            context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
            return VITTE_HIR_INVALID_ID;
        }
        memset(&type, 0, sizeof(type));
        type.kind = node->child_count == 1u
            ? VITTE_HIR_TYPE_SLICE : VITTE_HIR_TYPE_ARRAY;
        type.element_type = vitte_hir_lower_type(context, node->children[element_index]);
        if (type.element_type == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
        if (node->child_count > 1u) {
            const vitte_ast_node_t *length_node =
                vitte_hir_lower_node(context, node->children[0]);
            const vitte_token_t *length_token =
                vitte_hir_lower_token(context, length_node);
            char *end = NULL;
            unsigned long long length;
            if (length_node == NULL ||
                length_node->kind != VITTE_AST_NODE_INTEGER_LITERAL ||
                length_token == NULL) return VITTE_HIR_INVALID_ID;
            errno = 0;
            length = strtoull(length_token->lexeme, &end, 0);
            if (errno != 0 || end == length_token->lexeme ||
                length > (unsigned long long)SIZE_MAX) {
                return VITTE_HIR_INVALID_ID;
            }
            type.array_length = (size_t)length;
        }
        return vitte_hir_add_type(context->hir, &type);
    }
    context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
    return VITTE_HIR_INVALID_ID;
}

static vitte_hir_symbol_id_t
vitte_hir_lower_find_symbol(const vitte_hir_lower_context_t *context,
                            vitte_hir_string_id_t name)
{
    size_t index;
    if (context == NULL) return VITTE_HIR_INVALID_ID;
    for (index = context->symbol_count; index > 0u; --index) {
        if (context->symbols[index - 1u].name == name) {
            return context->symbols[index - 1u].symbol;
        }
    }
    return VITTE_HIR_INVALID_ID;
}

static vitte_hir_type_id_t
vitte_hir_lower_find_proc_return(const vitte_hir_lower_context_t *context,
                                 vitte_hir_string_id_t name)
{
    size_t index;
    if (context == NULL || name == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
    for (index = context->proc_return_count; index > 0u; --index) {
        if (context->proc_returns[index - 1u].name == name) {
            return context->proc_returns[index - 1u].type;
        }
    }
    return VITTE_HIR_INVALID_ID;
}

static bool
vitte_hir_lower_set_proc_return(vitte_hir_lower_context_t *context,
                                vitte_hir_string_id_t name,
                                vitte_hir_type_id_t type)
{
    vitte_hir_lower_proc_return_t *items;
    size_t index;
    size_t capacity;
    if (context == NULL || name == VITTE_HIR_INVALID_ID || type == VITTE_HIR_INVALID_ID) return false;
    for (index = 0u; index < context->proc_return_count; ++index) {
        if (context->proc_returns[index].name == name) {
            context->proc_returns[index].type = type;
            return true;
        }
    }
    if (context->proc_return_count == context->proc_return_capacity) {
        capacity = context->proc_return_capacity == 0u ? 8u : context->proc_return_capacity * 2u;
        if (capacity < context->proc_return_count + 1u ||
            capacity > SIZE_MAX / sizeof(*items)) {
            context->hir->last_error = VITTE_HIR_ERROR_OVERFLOW;
            return false;
        }
        items = (vitte_hir_lower_proc_return_t *)realloc(
            context->proc_returns, capacity * sizeof(*items));
        if (items == NULL) {
            context->hir->last_error = VITTE_HIR_ERROR_OUT_OF_MEMORY;
            return false;
        }
        context->proc_returns = items;
        context->proc_return_capacity = capacity;
    }
    context->proc_returns[context->proc_return_count].name = name;
    context->proc_returns[context->proc_return_count].type = type;
    ++context->proc_return_count;
    return true;
}

static vitte_hir_symbol_id_t
vitte_hir_lower_symbol(vitte_hir_lower_context_t *context,
                       vitte_ast_node_id_t name_id,
                       vitte_hir_symbol_kind_t kind,
                       vitte_hir_type_id_t type,
                       vitte_hir_visibility_t visibility,
                       vitte_hir_mutability_t mutability)
{
    const vitte_ast_node_t *name_node = vitte_hir_lower_node(context, name_id);
    vitte_hir_string_id_t name;
    vitte_hir_symbol_t symbol;
    vitte_hir_symbol_id_t id;
    vitte_hir_lower_symbol_t *symbols;
    size_t capacity;

    if (name_node == NULL) return VITTE_HIR_INVALID_ID;
    name = vitte_hir_lower_intern_node_text(context, name_node);
    if (name == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
    /* Locals and parameters are declarations with lexical scope. Reusing a
     * same-named symbol from an earlier procedure carries its old type into
     * HIR (for example, `text: *const u8` shadowing a later `text: str`). */
    if (kind != VITTE_HIR_SYMBOL_LOCAL &&
        kind != VITTE_HIR_SYMBOL_PARAMETER) {
        id = vitte_hir_lower_find_symbol(context, name);
        if (id != VITTE_HIR_INVALID_ID) return id;
    }
    memset(&symbol, 0, sizeof(symbol));
    symbol.kind = kind;
    symbol.name = name;
    symbol.type = type;
    symbol.visibility = visibility;
    symbol.mutability = mutability;
    symbol.span = vitte_hir_lower_span(&name_node->span);
    id = vitte_hir_add_symbol(context->hir, &symbol);
    if (id == VITTE_HIR_INVALID_ID) return id;
    if (context->symbol_count == context->symbol_capacity) {
        capacity = context->symbol_capacity == 0u ? 16u : context->symbol_capacity * 2u;
        if (capacity < context->symbol_count + 1u ||
            capacity > SIZE_MAX / sizeof(*symbols)) {
            context->hir->last_error = VITTE_HIR_ERROR_OVERFLOW;
            return VITTE_HIR_INVALID_ID;
        }
        symbols = (vitte_hir_lower_symbol_t *)realloc(
            context->symbols, capacity * sizeof(*symbols));
        if (symbols == NULL) {
            context->hir->last_error = VITTE_HIR_ERROR_OUT_OF_MEMORY;
            return VITTE_HIR_INVALID_ID;
        }
        context->symbols = symbols;
        context->symbol_capacity = capacity;
    }
    context->symbols[context->symbol_count].name = name;
    context->symbols[context->symbol_count].symbol = id;
    ++context->symbol_count;
    return id;
}

static vitte_hir_symbol_id_t
vitte_hir_lower_member_symbol(vitte_hir_lower_context_t *context,
                              vitte_ast_node_id_t name_id)
{
    const vitte_ast_node_t *name_node = vitte_hir_lower_node(context, name_id);
    vitte_hir_symbol_t symbol;
    if (name_node == NULL) return VITTE_HIR_INVALID_ID;
    memset(&symbol, 0, sizeof(symbol));
    symbol.kind = VITTE_HIR_SYMBOL_FIELD;
    symbol.name = vitte_hir_lower_intern_node_text(context, name_node);
    if (symbol.name == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
    symbol.type = context->i64_type;
    symbol.visibility = VITTE_HIR_VISIBILITY_PRIVATE;
    symbol.mutability = VITTE_HIR_MUTABILITY_IMMUTABLE;
    symbol.span = vitte_hir_lower_span(&name_node->span);
    return vitte_hir_add_symbol(context->hir, &symbol);
}

static vitte_hir_node_id_t
vitte_hir_lower_declaration(vitte_hir_lower_context_t *, vitte_ast_node_id_t);

static bool
vitte_hir_lower_register_type_alias(vitte_hir_lower_context_t *context,
                                    vitte_hir_symbol_id_t symbol,
                                    vitte_ast_node_id_t ast_type)
{
    vitte_hir_lower_type_alias_t *aliases;
    size_t index;
    size_t capacity;

    if (context == NULL || symbol == VITTE_HIR_INVALID_ID ||
        ast_type == VITTE_AST_INVALID_ID) return false;
    for (index = 0u; index < context->type_alias_count; ++index) {
        if (context->type_aliases[index].symbol == symbol) {
            context->type_aliases[index].ast_type = ast_type;
            context->type_aliases[index].type = VITTE_HIR_INVALID_ID;
            context->type_aliases[index].resolving = false;
            return true;
        }
    }
    if (context->type_alias_count == context->type_alias_capacity) {
        capacity = context->type_alias_capacity == 0u
            ? 8u : context->type_alias_capacity * 2u;
        if (capacity < context->type_alias_count + 1u ||
            capacity > SIZE_MAX / sizeof(*aliases)) {
            context->hir->last_error = VITTE_HIR_ERROR_OVERFLOW;
            return false;
        }
        aliases = (vitte_hir_lower_type_alias_t *)realloc(
            context->type_aliases, capacity * sizeof(*aliases));
        if (aliases == NULL) {
            context->hir->last_error = VITTE_HIR_ERROR_OUT_OF_MEMORY;
            return false;
        }
        context->type_aliases = aliases;
        context->type_alias_capacity = capacity;
    }
    context->type_aliases[context->type_alias_count++] =
        (vitte_hir_lower_type_alias_t){
            symbol, ast_type, VITTE_HIR_INVALID_ID, false
        };
    return true;
}

static bool
vitte_hir_lower_predeclare_node(vitte_hir_lower_context_t *context,
                                vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    size_t index;
    if (node == NULL) return false;
    if (node->kind == VITTE_AST_NODE_SPACE_DECL) {
        if (node->child_count < 2u) return true;
        node = vitte_hir_lower_node(context, node->children[1]);
        if (node == NULL) return false;
        for (index = 0u; index < node->child_count; ++index) {
            if (!vitte_hir_lower_predeclare_node(context, node->children[index])) return false;
        }
        return true;
    }
    if (node->kind == VITTE_AST_NODE_PROC_DECL ||
        node->kind == VITTE_AST_NODE_EXTERN_PROC_DECL ||
        node->kind == VITTE_AST_NODE_CONST_DECL ||
        node->kind == VITTE_AST_NODE_STATIC_DECL ||
        node->kind == VITTE_AST_NODE_TYPE_DECL) {
        vitte_hir_symbol_kind_t kind =
            node->kind == VITTE_AST_NODE_PROC_DECL ||
            node->kind == VITTE_AST_NODE_EXTERN_PROC_DECL
                ? VITTE_HIR_SYMBOL_PROC
                : node->kind == VITTE_AST_NODE_TYPE_DECL
                    ? VITTE_HIR_SYMBOL_TYPE
                    : node->kind == VITTE_AST_NODE_CONST_DECL
                        ? VITTE_HIR_SYMBOL_CONST : VITTE_HIR_SYMBOL_STATIC;
        vitte_hir_symbol_id_t symbol;
        if (node->child_count == 0u) return false;
        symbol = vitte_hir_lower_symbol(
                context,
                node->children[0],
                kind,
                context->i64_type,
                (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                    ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE,
                kind == VITTE_HIR_SYMBOL_STATIC
                    ? VITTE_HIR_MUTABILITY_MUTABLE : VITTE_HIR_MUTABILITY_IMMUTABLE);
        if (symbol == VITTE_HIR_INVALID_ID) {
            return false;
        }
        if (kind == VITTE_HIR_SYMBOL_CONST) {
            vitte_hir_lower_global_type_t *globals;
            size_t capacity;
            if (context->global_type_count == context->global_type_capacity) {
                capacity = context->global_type_capacity == 0u
                    ? 8u : context->global_type_capacity * 2u;
                if (capacity < context->global_type_count + 1u ||
                    capacity > SIZE_MAX / sizeof(*globals)) {
                    context->hir->last_error = VITTE_HIR_ERROR_OVERFLOW;
                    return false;
                }
                globals = (vitte_hir_lower_global_type_t *)realloc(
                    context->global_types, capacity * sizeof(*globals));
                if (globals == NULL) {
                    context->hir->last_error = VITTE_HIR_ERROR_OUT_OF_MEMORY;
                    return false;
                }
                context->global_types = globals;
                context->global_type_capacity = capacity;
            }
            context->global_types[context->global_type_count++] =
                (vitte_hir_lower_global_type_t){symbol, id, 0u};
        }
        if (node->kind == VITTE_AST_NODE_TYPE_DECL && node->child_count >= 2u &&
            !vitte_hir_lower_register_type_alias(
                context, symbol, node->children[node->child_count - 1u])) {
            return false;
        }
    }
    return true;
}

static bool
vitte_hir_lower_bind_alias(vitte_hir_lower_context_t *context,
                           vitte_hir_string_id_t name,
                           vitte_hir_symbol_id_t symbol)
{
    vitte_hir_lower_symbol_t *symbols;
    size_t capacity;
    if (context == NULL || name == VITTE_HIR_INVALID_ID ||
        symbol == VITTE_HIR_INVALID_ID) return false;
    if (context->symbol_count == context->symbol_capacity) {
        capacity = context->symbol_capacity == 0u ? 16u : context->symbol_capacity * 2u;
        if (capacity < context->symbol_count + 1u ||
            capacity > SIZE_MAX / sizeof(*symbols)) {
            context->hir->last_error = VITTE_HIR_ERROR_OVERFLOW;
            return false;
        }
        symbols = (vitte_hir_lower_symbol_t *)realloc(
            context->symbols, capacity * sizeof(*symbols));
        if (symbols == NULL) {
            context->hir->last_error = VITTE_HIR_ERROR_OUT_OF_MEMORY;
            return false;
        }
        context->symbols = symbols;
        context->symbol_capacity = capacity;
    }
    context->symbols[context->symbol_count].name = name;
    context->symbols[context->symbol_count].symbol = symbol;
    ++context->symbol_count;
    return true;
}

static bool
vitte_hir_lower_bind_space_aliases(vitte_hir_lower_context_t *context,
                                   vitte_ast_node_id_t id,
                                   vitte_hir_string_id_t parent)
{
    const vitte_ast_node_t *space = vitte_hir_lower_node(context, id);
    const vitte_ast_node_t *body;
    vitte_hir_string_id_t prefix;
    size_t index;
    if (space == NULL || space->kind != VITTE_AST_NODE_SPACE_DECL ||
        space->child_count == 0u) return false;
    prefix = vitte_hir_lower_intern_node_text(
        context, vitte_hir_lower_node(context, space->children[0]));
    if (parent != VITTE_HIR_INVALID_ID) {
        const vitte_hir_string_t *parent_string = vitte_hir_get_string(context->hir, parent);
        const vitte_hir_string_t *prefix_string = vitte_hir_get_string(context->hir, prefix);
        char qualified[1024];
        int written;
        if (parent_string == NULL || prefix_string == NULL) return false;
        written = snprintf(qualified, sizeof(qualified), "%s::%s",
            parent_string->data, prefix_string->data);
        if (written < 0 || (size_t)written >= sizeof(qualified)) return false;
        prefix = vitte_hir_intern_string(context->hir, qualified, (size_t)written);
    }
    if (space->child_count < 2u) return true;
    body = vitte_hir_lower_node(context, space->children[1]);
    if (body == NULL) return false;
    for (index = 0u; index < body->child_count; ++index) {
        const vitte_ast_node_t *item = vitte_hir_lower_node(context, body->children[index]);
        if (item == NULL || item->child_count == 0u) return false;
        if (item->kind == VITTE_AST_NODE_SPACE_DECL) {
            if (!vitte_hir_lower_bind_space_aliases(context, item->id, prefix)) return false;
        } else if (item->kind == VITTE_AST_NODE_PROC_DECL ||
                   item->kind == VITTE_AST_NODE_EXTERN_PROC_DECL ||
                   item->kind == VITTE_AST_NODE_CONST_DECL ||
                   item->kind == VITTE_AST_NODE_STATIC_DECL ||
                   item->kind == VITTE_AST_NODE_TYPE_DECL) {
            const vitte_hir_string_t *prefix_string = vitte_hir_get_string(context->hir, prefix);
            const vitte_hir_string_t *name_string = vitte_hir_get_string(
                context->hir, vitte_hir_lower_intern_node_text(
                    context, vitte_hir_lower_node(context, item->children[0])));
            char qualified[1024];
            int written;
            vitte_hir_symbol_id_t symbol;
            vitte_hir_string_id_t qualified_id;
            if (prefix_string == NULL || name_string == NULL) return false;
            symbol = vitte_hir_lower_find_symbol(context,
                vitte_hir_lower_intern_node_text(
                    context, vitte_hir_lower_node(context, item->children[0])));
            written = snprintf(qualified, sizeof(qualified), "%s::%s",
                prefix_string->data, name_string->data);
            if (written < 0 || (size_t)written >= sizeof(qualified)) return false;
            qualified_id = vitte_hir_intern_string(context->hir, qualified, (size_t)written);
            if (!vitte_hir_lower_bind_alias(context, qualified_id, symbol)) return false;
        }
    }
    return true;
}

static bool
vitte_hir_lower_collect_proc_returns(vitte_hir_lower_context_t *context,
                                     vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    size_t index;
    if (node == NULL) return false;
    if (node->kind == VITTE_AST_NODE_SPACE_DECL) {
        if (node->child_count < 2u) return true;
        node = vitte_hir_lower_node(context, node->children[1]);
        if (node == NULL) return false;
        for (index = 0u; index < node->child_count; ++index) {
            if (!vitte_hir_lower_collect_proc_returns(context, node->children[index])) return false;
        }
        return true;
    }
    if (node->kind == VITTE_AST_NODE_PROC_DECL ||
        node->kind == VITTE_AST_NODE_EXTERN_PROC_DECL) {
        vitte_hir_type_id_t return_type = context->unit_type;
        vitte_hir_symbol_id_t procedure_symbol;
        vitte_hir_string_id_t name;
        if (node->child_count == 0u) return false;
        name = vitte_hir_lower_intern_node_text(
            context, vitte_hir_lower_node(context, node->children[0]));
        if (name == VITTE_HIR_INVALID_ID) return false;
        for (index = 1u; index < node->child_count; ++index) {
            const vitte_ast_node_t *part = vitte_hir_lower_node(context, node->children[index]);
            if (part != NULL && vitte_ast_node_kind_is_type(part->kind)) {
                return_type = vitte_hir_lower_type(context, node->children[index]);
                if (return_type == VITTE_HIR_INVALID_ID) return false;
            }
        }
        if (!vitte_hir_lower_set_proc_return(context, name, return_type)) return false;
        procedure_symbol = vitte_hir_lower_find_symbol(context, name);
        if (procedure_symbol != VITTE_HIR_INVALID_ID) {
            for (index = 0u; index < context->symbol_count; ++index) {
                if (context->symbols[index].symbol == procedure_symbol &&
                    context->symbols[index].name != name &&
                    !vitte_hir_lower_set_proc_return(
                        context, context->symbols[index].name, return_type)) {
                    return false;
                }
            }
        }
        return true;
    }
    return true;
}

static bool
vitte_hir_lower_append_declarations(vitte_hir_lower_context_t *context,
                                    vitte_hir_node_t *module,
                                    vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    size_t index;
    if (node == NULL || module == NULL) return false;
    if (node->kind == VITTE_AST_NODE_SPACE_DECL) {
        if (node->child_count < 2u) return true;
        node = vitte_hir_lower_node(context, node->children[1]);
        if (node == NULL) return false;
        for (index = 0u; index < node->child_count; ++index) {
            if (!vitte_hir_lower_append_declarations(
                    context, module, node->children[index])) return false;
        }
        return true;
    }
    if (node->kind == VITTE_AST_NODE_SPACE_DECL) return true;
    {
        vitte_hir_node_id_t child = vitte_hir_lower_declaration(context, id);
        return child != VITTE_HIR_INVALID_ID &&
               vitte_hir_lower_list_push(&module->as.module.items, child);
    }
}

static vitte_hir_binary_operator_t
vitte_hir_lower_binary(vitte_token_kind_t kind)
{
    switch (kind) {
        case VITTE_TOKEN_PLUS: return VITTE_HIR_BINARY_ADD;
        case VITTE_TOKEN_MINUS: return VITTE_HIR_BINARY_SUBTRACT;
        case VITTE_TOKEN_STAR: return VITTE_HIR_BINARY_MULTIPLY;
        case VITTE_TOKEN_SLASH: return VITTE_HIR_BINARY_DIVIDE;
        case VITTE_TOKEN_PERCENT: return VITTE_HIR_BINARY_REMAINDER;
        case VITTE_TOKEN_AMP: return VITTE_HIR_BINARY_BIT_AND;
        case VITTE_TOKEN_PIPE: return VITTE_HIR_BINARY_BIT_OR;
        case VITTE_TOKEN_CARET: return VITTE_HIR_BINARY_BIT_XOR;
        case VITTE_TOKEN_SHIFT_LEFT: return VITTE_HIR_BINARY_SHIFT_LEFT;
        case VITTE_TOKEN_SHIFT_RIGHT: return VITTE_HIR_BINARY_SHIFT_RIGHT;
        case VITTE_TOKEN_EQUAL_EQUAL: return VITTE_HIR_BINARY_EQUAL;
        case VITTE_TOKEN_BANG_EQUAL: return VITTE_HIR_BINARY_NOT_EQUAL;
        case VITTE_TOKEN_LESS: return VITTE_HIR_BINARY_LESS;
        case VITTE_TOKEN_LESS_EQUAL: return VITTE_HIR_BINARY_LESS_EQUAL;
        case VITTE_TOKEN_GREATER: return VITTE_HIR_BINARY_GREATER;
        case VITTE_TOKEN_GREATER_EQUAL: return VITTE_HIR_BINARY_GREATER_EQUAL;
        case VITTE_TOKEN_KW_AND:
        case VITTE_TOKEN_AMP_AMP: return VITTE_HIR_BINARY_AND;
        case VITTE_TOKEN_KW_OR:
        case VITTE_TOKEN_PIPE_PIPE: return VITTE_HIR_BINARY_OR;
        default: return VITTE_HIR_BINARY_INVALID;
    }
}

static bool
vitte_hir_lower_is_contextual_literal(const vitte_hir_node_t *node)
{
    return node != NULL && node->kind == VITTE_HIR_NODE_LITERAL &&
        (node->as.literal.value.kind == VITTE_HIR_LITERAL_SIGNED_INTEGER ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_UNSIGNED_INTEGER ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_F32 ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_F64 ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_NULL);
}

static vitte_hir_type_id_t
vitte_hir_lower_infer_expr_type(vitte_hir_lower_context_t *context,
                                vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    const vitte_ast_node_t *child;
    vitte_hir_type_id_t left_type;
    vitte_hir_string_id_t name;

    if (node == NULL) return VITTE_HIR_INVALID_ID;
    switch (node->kind) {
        case VITTE_AST_NODE_INTEGER_LITERAL: {
            const vitte_token_t *token = vitte_hir_lower_token(context, node);
            uint64_t value;
            return token != NULL &&
                vitte_hir_lower_parse_integer(token, &value) &&
                value > (uint64_t)INT64_MAX
                ? context->u64_type : context->i64_type;
        }
        case VITTE_AST_NODE_FLOAT_LITERAL: return context->f64_type;
        case VITTE_AST_NODE_STRING_LITERAL: return context->string_type;
        case VITTE_AST_NODE_CHARACTER_LITERAL:
            return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_CHAR);
        case VITTE_AST_NODE_BOOL_LITERAL: return context->bool_type;
        case VITTE_AST_NODE_IDENTIFIER:
        case VITTE_AST_NODE_PATH: {
            vitte_hir_symbol_id_t symbol;
            const vitte_hir_symbol_t *entry;
            name = vitte_hir_lower_intern_node_text(context, node);
            symbol = vitte_hir_lower_find_symbol(context, name);
            entry = vitte_hir_get_symbol(context->hir, symbol);
            if (entry == NULL) return VITTE_HIR_INVALID_ID;
            return entry->kind == VITTE_HIR_SYMBOL_CONST
                ? vitte_hir_lower_infer_global_type(context, symbol)
                : entry->type;
        }
        case VITTE_AST_NODE_GROUP_EXPR:
            return node->child_count == 1u
                ? vitte_hir_lower_infer_expr_type(context, node->children[0])
                : VITTE_HIR_INVALID_ID;
        case VITTE_AST_NODE_CAST_EXPR:
            return node->child_count == 2u
                ? vitte_hir_lower_type(context, node->children[1])
                : VITTE_HIR_INVALID_ID;
        case VITTE_AST_NODE_SIZEOF_EXPR:
        case VITTE_AST_NODE_ALIGNOF_EXPR:
            return context->i64_type;
        case VITTE_AST_NODE_UNARY_EXPR:
            if (node->child_count != 1u) return VITTE_HIR_INVALID_ID;
            left_type = vitte_hir_lower_infer_expr_type(context, node->children[0]);
            if (node->operator_kind == VITTE_TOKEN_STAR) {
                const vitte_hir_type_t *type = vitte_hir_get_type(
                    context->hir, left_type);
                return type != NULL &&
                    (type->kind == VITTE_HIR_TYPE_POINTER ||
                     type->kind == VITTE_HIR_TYPE_REFERENCE)
                    ? type->element_type : VITTE_HIR_INVALID_ID;
            }
            return left_type;
        case VITTE_AST_NODE_BINARY_EXPR:
        case VITTE_AST_NODE_ASSIGN_EXPR: {
            vitte_hir_binary_operator_t op;
            const vitte_hir_type_t *left_hir_type;
            vitte_hir_type_id_t right_type;
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            left_type = vitte_hir_lower_infer_expr_type(context, node->children[0]);
            if (node->kind == VITTE_AST_NODE_ASSIGN_EXPR) return left_type;
            op = vitte_hir_lower_binary(node->operator_kind);
            switch (op) {
                case VITTE_HIR_BINARY_EQUAL:
                case VITTE_HIR_BINARY_NOT_EQUAL:
                case VITTE_HIR_BINARY_LESS:
                case VITTE_HIR_BINARY_LESS_EQUAL:
                case VITTE_HIR_BINARY_GREATER:
                case VITTE_HIR_BINARY_GREATER_EQUAL:
                case VITTE_HIR_BINARY_AND:
                case VITTE_HIR_BINARY_OR:
                    return context->bool_type;
                default:
                    break;
            }
            if (op == VITTE_HIR_BINARY_ADD) {
                right_type = vitte_hir_lower_infer_expr_type(
                    context, node->children[1]);
                left_hir_type = vitte_hir_get_type(context->hir, left_type);
                if (left_hir_type != NULL &&
                    left_hir_type->kind == VITTE_HIR_TYPE_STRING &&
                    right_type == context->string_type) {
                    return context->string_type;
                }
            }
            return left_type;
        }
        case VITTE_AST_NODE_CALL_EXPR: {
            const vitte_ast_node_t *callee;
            const vitte_hir_type_t *callee_type;
            vitte_hir_type_id_t return_type;
            if (node->child_count == 0u) return VITTE_HIR_INVALID_ID;
            callee = vitte_hir_lower_node(context, node->children[0]);
            if (callee != NULL && callee->kind == VITTE_AST_NODE_MEMBER_EXPR &&
                callee->child_count == 2u) {
                const vitte_token_t *member = vitte_hir_lower_token(
                    context, vitte_hir_lower_node(context, callee->children[1]));
                if (member != NULL && member->length == 3u &&
                    memcmp(member->lexeme, "len", 3u) == 0) return context->u64_type;
                if (member != NULL && member->length == 5u &&
                    memcmp(member->lexeme, "slice", 5u) == 0) return context->string_type;
            }
            name = vitte_hir_lower_intern_node_text(context, callee);
            return_type = vitte_hir_lower_find_proc_return(context, name);
            if (return_type != VITTE_HIR_INVALID_ID) return return_type;
            left_type = vitte_hir_lower_infer_expr_type(context, node->children[0]);
            callee_type = vitte_hir_get_type(context->hir, left_type);
            return callee_type != NULL && callee_type->kind == VITTE_HIR_TYPE_FUNCTION
                ? callee_type->return_type : VITTE_HIR_INVALID_ID;
        }
        case VITTE_AST_NODE_MEMBER_EXPR:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            child = vitte_hir_lower_node(context, node->children[1]);
            {
                const vitte_token_t *member = vitte_hir_lower_token(context, child);
                return member != NULL && member->length == 6u &&
                    memcmp(member->lexeme, "length", 6u) == 0
                    ? context->u64_type : VITTE_HIR_INVALID_ID;
            }
        case VITTE_AST_NODE_INDEX_EXPR:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            left_type = vitte_hir_lower_infer_expr_type(context, node->children[0]);
            {
                const vitte_hir_type_t *type = vitte_hir_get_type(
                    context->hir, left_type);
                if (type == NULL) return VITTE_HIR_INVALID_ID;
                if (type->kind == VITTE_HIR_TYPE_STRING) {
                    return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_U8);
                }
                return type->kind == VITTE_HIR_TYPE_ARRAY ||
                       type->kind == VITTE_HIR_TYPE_SLICE ||
                       type->kind == VITTE_HIR_TYPE_POINTER ||
                       type->kind == VITTE_HIR_TYPE_REFERENCE
                    ? type->element_type : VITTE_HIR_INVALID_ID;
            }
        default:
            return VITTE_HIR_INVALID_ID;
    }
}

static vitte_hir_type_id_t
vitte_hir_lower_infer_global_type(vitte_hir_lower_context_t *context,
                                  vitte_hir_symbol_id_t symbol)
{
    size_t index;

    if (context == NULL || symbol == VITTE_HIR_INVALID_ID) {
        return VITTE_HIR_INVALID_ID;
    }
    for (index = 0u; index < context->global_type_count; ++index) {
        vitte_hir_lower_global_type_t *global = &context->global_types[index];
        const vitte_ast_node_t *declaration;
        const vitte_ast_node_t *annotation;
        vitte_hir_type_id_t type;
        size_t initializer_index;

        if (global->symbol != symbol) continue;
        if (global->state == 2u) {
            const vitte_hir_symbol_t *entry = vitte_hir_get_symbol(
                context->hir, symbol);
            return entry == NULL ? VITTE_HIR_INVALID_ID : entry->type;
        }
        if (global->state == 1u) {
            context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
            return VITTE_HIR_INVALID_ID;
        }
        declaration = vitte_hir_lower_node(context, global->declaration);
        if (declaration == NULL || declaration->child_count < 2u ||
            declaration->child_count > 3u) {
            context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
            return VITTE_HIR_INVALID_ID;
        }
        global->state = 1u;
        annotation = declaration->child_count == 3u
            ? vitte_hir_lower_node(context, declaration->children[1]) : NULL;
        initializer_index = declaration->child_count - 1u;
        if (declaration->child_count == 3u && annotation == NULL) {
            context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
            global->state = 0u;
            return VITTE_HIR_INVALID_ID;
        }
        if (context->global_type_depth >= VITTE_HIR_MAX_RECURSION_DEPTH) {
            context->hir->last_error = VITTE_HIR_ERROR_RECURSION_LIMIT;
            global->state = 0u;
            return VITTE_HIR_INVALID_ID;
        }
        ++context->global_type_depth;
        type = annotation != NULL
            ? vitte_hir_lower_type(context, declaration->children[1])
            : vitte_hir_lower_infer_expr_type(
                context, declaration->children[initializer_index]);
        --context->global_type_depth;
        if (type == VITTE_HIR_INVALID_ID || symbol > context->hir->symbol_count) {
            if (context->hir->last_error == VITTE_HIR_ERROR_NONE) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
            }
            global->state = 0u;
            return VITTE_HIR_INVALID_ID;
        }
        context->hir->symbols[symbol - 1u].type = type;
        global->state = 2u;
        return type;
    }
    return VITTE_HIR_INVALID_ID;
}

static vitte_hir_binary_operator_t
vitte_hir_lower_compound_assignment(vitte_token_kind_t kind)
{
    switch (kind) {
        case VITTE_TOKEN_PLUS_EQUAL: return VITTE_HIR_BINARY_ADD;
        case VITTE_TOKEN_MINUS_EQUAL: return VITTE_HIR_BINARY_SUBTRACT;
        case VITTE_TOKEN_STAR_EQUAL: return VITTE_HIR_BINARY_MULTIPLY;
        case VITTE_TOKEN_SLASH_EQUAL: return VITTE_HIR_BINARY_DIVIDE;
        case VITTE_TOKEN_PERCENT_EQUAL: return VITTE_HIR_BINARY_REMAINDER;
        case VITTE_TOKEN_AMP_EQUAL: return VITTE_HIR_BINARY_BIT_AND;
        case VITTE_TOKEN_PIPE_EQUAL: return VITTE_HIR_BINARY_BIT_OR;
        case VITTE_TOKEN_CARET_EQUAL: return VITTE_HIR_BINARY_BIT_XOR;
        case VITTE_TOKEN_SHIFT_LEFT_EQUAL: return VITTE_HIR_BINARY_SHIFT_LEFT;
        case VITTE_TOKEN_SHIFT_RIGHT_EQUAL: return VITTE_HIR_BINARY_SHIFT_RIGHT;
        default: return VITTE_HIR_BINARY_INVALID;
    }
}

static vitte_hir_unary_operator_t
vitte_hir_lower_unary(vitte_token_kind_t kind)
{
    switch (kind) {
        case VITTE_TOKEN_PLUS: return VITTE_HIR_UNARY_PLUS;
        case VITTE_TOKEN_MINUS: return VITTE_HIR_UNARY_NEGATE;
        case VITTE_TOKEN_KW_NOT:
        case VITTE_TOKEN_BANG: return VITTE_HIR_UNARY_NOT;
        case VITTE_TOKEN_TILDE: return VITTE_HIR_UNARY_BIT_NOT;
        default: return VITTE_HIR_UNARY_INVALID;
    }
}

static vitte_hir_node_id_t vitte_hir_lower_expr(vitte_hir_lower_context_t *, vitte_ast_node_id_t);
static vitte_hir_node_id_t vitte_hir_lower_statement(vitte_hir_lower_context_t *, vitte_ast_node_id_t);

static vitte_hir_string_id_t
vitte_hir_lower_string_literal(vitte_hir_lower_context_t *context,
                               const vitte_token_t *token)
{
    char *decoded;
    size_t begin = 0u;
    size_t end;
    size_t read;
    size_t write = 0u;
    vitte_hir_string_id_t result;
    if (context == NULL || token == NULL) return VITTE_HIR_INVALID_ID;
    end = token->length;
    if (end >= 2u && token->lexeme[0] == '"' && token->lexeme[end - 1u] == '"') {
        begin = 1u;
        --end;
    }
    decoded = (char *)malloc(end - begin + 1u);
    if (decoded == NULL) return VITTE_HIR_INVALID_ID;
    for (read = begin; read < end; ++read) {
        if (token->lexeme[read] == '\\' && read + 1u < end) {
            ++read;
            switch (token->lexeme[read]) {
                case 'n': decoded[write++] = '\n'; break;
                case 'r': decoded[write++] = '\r'; break;
                case 't': decoded[write++] = '\t'; break;
                case '0': decoded[write++] = '\0'; break;
                default: decoded[write++] = token->lexeme[read]; break;
            }
        } else {
            decoded[write++] = token->lexeme[read];
        }
    }
    result = vitte_hir_intern_string(context->hir, decoded, write);
    free(decoded);
    return result;
}

static bool
vitte_hir_lower_parse_integer(const vitte_token_t *token, uint64_t *value)
{
    size_t index = 0u;
    unsigned int base = 10u;
    uint64_t result = 0u;
    bool has_digit = false;

    if (token == NULL || value == NULL || token->length == 0u) return false;
    if (token->length > 2u && token->lexeme[0] == '0') {
        switch (token->lexeme[1]) {
            case 'b': case 'B': base = 2u; index = 2u; break;
            case 'o': case 'O': base = 8u; index = 2u; break;
            case 'x': case 'X': base = 16u; index = 2u; break;
            default: break;
        }
    }
    for (; index < token->length; ++index) {
        unsigned int digit;
        const unsigned char byte = (unsigned char)token->lexeme[index];
        if (byte == (unsigned char)'_') continue;
        if (byte >= (unsigned char)'0' && byte <= (unsigned char)'9') {
            digit = (unsigned int)(byte - (unsigned char)'0');
        } else if (byte >= (unsigned char)'a' && byte <= (unsigned char)'f') {
            digit = 10u + (unsigned int)(byte - (unsigned char)'a');
        } else if (byte >= (unsigned char)'A' && byte <= (unsigned char)'F') {
            digit = 10u + (unsigned int)(byte - (unsigned char)'A');
        } else {
            return false;
        }
        if (digit >= base || result > (UINT64_MAX - digit) / base) return false;
        result = result * base + digit;
        has_digit = true;
    }
    if (!has_digit) return false;
    *value = result;
    return true;
}

static size_t
vitte_hir_lower_integer_width(vitte_hir_type_kind_t kind)
{
    switch (kind) {
        case VITTE_HIR_TYPE_I8:
        case VITTE_HIR_TYPE_U8: return 8u;
        case VITTE_HIR_TYPE_I16:
        case VITTE_HIR_TYPE_U16: return 16u;
        case VITTE_HIR_TYPE_I32:
        case VITTE_HIR_TYPE_U32: return 32u;
        case VITTE_HIR_TYPE_I64:
        case VITTE_HIR_TYPE_U64: return 64u;
        default: return 0u;
    }
}

static bool
vitte_hir_lower_integer_literal_fits(const vitte_hir_literal_t *literal,
                                    vitte_hir_type_kind_t destination_kind)
{
    const size_t width = vitte_hir_lower_integer_width(destination_kind);
    const bool signed_destination =
        vitte_hir_type_kind_is_signed_integer(destination_kind);
    uint64_t unsigned_value;

    if (literal == NULL || width == 0u ||
        (literal->kind != VITTE_HIR_LITERAL_SIGNED_INTEGER &&
         literal->kind != VITTE_HIR_LITERAL_UNSIGNED_INTEGER)) return false;
    if (literal->kind == VITTE_HIR_LITERAL_SIGNED_INTEGER) {
        const int64_t value = literal->as.signed_integer;
        if (signed_destination) {
            const int64_t minimum = width == 64u
                ? INT64_MIN : -(INT64_C(1) << (width - 1u));
            const int64_t maximum = width == 64u
                ? INT64_MAX : (INT64_C(1) << (width - 1u)) - 1;
            return value >= minimum && value <= maximum;
        }
        if (value < 0) return false;
        unsigned_value = (uint64_t)value;
    } else {
        unsigned_value = literal->as.unsigned_integer;
    }
    if (signed_destination) {
        const uint64_t maximum = width == 64u
            ? (uint64_t)INT64_MAX
            : (UINT64_C(1) << (width - 1u)) - 1u;
        return unsigned_value <= maximum;
    }
    return width == 64u || unsigned_value <= (UINT64_C(1) << width) - 1u;
}

static bool
vitte_hir_lower_parse_float(const vitte_token_t *token, double *value)
{
    char *normalized;
    char *end;
    size_t read;
    size_t write = 0u;
    double parsed;
    bool valid;

    if (token == NULL || value == NULL || token->length == 0u ||
        token->length == SIZE_MAX) return false;
    normalized = (char *)malloc(token->length + 1u);
    if (normalized == NULL) return false;
    for (read = 0u; read < token->length; ++read) {
        if (token->lexeme[read] != '_') normalized[write++] = token->lexeme[read];
    }
    normalized[write] = '\0';
    errno = 0;
    parsed = strtod(normalized, &end);
    valid = errno == 0 && end != normalized && end == normalized + write;
    free(normalized);
    if (!valid) return false;
    *value = parsed;
    return true;
}

static vitte_hir_type_id_t
vitte_hir_lower_numeric_result(vitte_hir_lower_context_t *context,
                               vitte_ast_node_id_t id,
                               vitte_hir_type_id_t fallback)
{
    const vitte_sema_type_t *type;

    if (context->sema == NULL) return fallback;
    type = vitte_sema_get_type(context->sema, vitte_sema_node_type(context->sema, id));
    if (type == NULL) return fallback;
    switch (type->kind) {
        case VITTE_SEMA_TYPE_I8: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_I8);
        case VITTE_SEMA_TYPE_I16: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_I16);
        case VITTE_SEMA_TYPE_INT: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_I32);
        case VITTE_SEMA_TYPE_I64: return context->i64_type;
        case VITTE_SEMA_TYPE_U8: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_U8);
        case VITTE_SEMA_TYPE_U16: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_U16);
        case VITTE_SEMA_TYPE_U32: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_U32);
        case VITTE_SEMA_TYPE_U64: return context->u64_type;
        case VITTE_SEMA_TYPE_F32: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_F32);
        case VITTE_SEMA_TYPE_F64: return context->f64_type;
        case VITTE_SEMA_TYPE_CHAR: return vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_CHAR);
        default: return fallback;
    }
}

static vitte_hir_node_id_t
vitte_hir_lower_expr(vitte_hir_lower_context_t *context, vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    vitte_hir_node_t result;
    vitte_hir_node_id_t child;
    vitte_hir_string_id_t name;
    const vitte_token_t *token;
    size_t index;
    char *end;
    uint64_t integer;
    double floating;

    if (node == NULL) {
        context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
        return VITTE_HIR_INVALID_ID;
    }
    memset(&result, 0, sizeof(result));
    result.span = vitte_hir_lower_span(&node->span);
    result.type = context->i64_type;
    token = vitte_hir_lower_token(context, node);
    switch (node->kind) {
        case VITTE_AST_NODE_INTEGER_LITERAL:
            result.kind = VITTE_HIR_NODE_LITERAL;
            if (token == NULL) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (!vitte_hir_lower_parse_integer(token, &integer)) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (integer > (uint64_t)INT64_MAX) {
                result.type = context->u64_type;
                result.as.literal.value.kind =
                    VITTE_HIR_LITERAL_UNSIGNED_INTEGER;
                result.as.literal.value.as.unsigned_integer = integer;
            } else {
                result.as.literal.value.kind =
                    VITTE_HIR_LITERAL_SIGNED_INTEGER;
                result.as.literal.value.as.signed_integer = (int64_t)integer;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_FLOAT_LITERAL:
            result.kind = VITTE_HIR_NODE_LITERAL;
            result.type = context->f64_type;
            result.as.literal.value.kind = VITTE_HIR_LITERAL_F64;
            if (token == NULL) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (!vitte_hir_lower_parse_float(token, &floating)) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            result.as.literal.value.as.f64 = floating;
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_STRING_LITERAL:
            result.kind = VITTE_HIR_NODE_LITERAL;
            result.type = context->string_type;
            result.as.literal.value.kind = VITTE_HIR_LITERAL_STRING;
            result.as.literal.value.as.string = vitte_hir_lower_string_literal(context, token);
            if (result.as.literal.value.as.string == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_CHARACTER_LITERAL:
            result.kind = VITTE_HIR_NODE_LITERAL;
            result.type = vitte_hir_lower_primitive(context, VITTE_HIR_TYPE_CHAR);
            result.as.literal.value.kind = VITTE_HIR_LITERAL_SIGNED_INTEGER;
            if (token == NULL || token->length < 3u ||
                token->lexeme[0] != '\'' ||
                token->lexeme[token->length - 1u] != '\'') {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            {
                uint32_t character;
                if (token->lexeme[1] == '\\') {
                    unsigned int digits;
                    size_t position;
                    character = 0u;
                    switch (token->lexeme[2]) {
                        case '0': character = 0u; break;
                        case 'a': character = 7u; break;
                        case 'b': character = 8u; break;
                        case 'f': character = 12u; break;
                        case 'n': character = 10u; break;
                        case 'r': character = 13u; break;
                        case 't': character = 9u; break;
                        case 'v': character = 11u; break;
                        case '\\': character = '\\'; break;
                        case '\'': character = '\''; break;
                        case '"': character = '"'; break;
                        case 'x': digits = 2u; goto parse_character_hex;
                        case 'u': digits = 4u;
parse_character_hex:
                            if (token->length != (size_t)digits + 4u) {
                                context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                                return VITTE_HIR_INVALID_ID;
                            }
                            for (position = 0u; position < digits; ++position) {
                                const unsigned char byte =
                                    (unsigned char)token->lexeme[3u + position];
                                unsigned int digit;
                                if (byte >= (unsigned char)'0' && byte <= (unsigned char)'9') {
                                    digit = (unsigned int)(byte - (unsigned char)'0');
                                } else if (byte >= (unsigned char)'a' && byte <= (unsigned char)'f') {
                                    digit = 10u + (unsigned int)(byte - (unsigned char)'a');
                                } else if (byte >= (unsigned char)'A' && byte <= (unsigned char)'F') {
                                    digit = 10u + (unsigned int)(byte - (unsigned char)'A');
                                } else {
                                    context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                                    return VITTE_HIR_INVALID_ID;
                                }
                                character = character * 16u + digit;
                            }
                            break;
                        default:
                            context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                            return VITTE_HIR_INVALID_ID;
                    }
                } else {
                    if (token->length != 3u ||
                        (unsigned char)token->lexeme[1] >= 0x80u) {
                        context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                        return VITTE_HIR_INVALID_ID;
                    }
                    character = (unsigned char)token->lexeme[1];
                }
                if (character > 0x7fu) {
                    context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                    return VITTE_HIR_INVALID_ID;
                }
                result.as.literal.value.as.signed_integer = (int64_t)character;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_BOOL_LITERAL:
            result.kind = VITTE_HIR_NODE_LITERAL;
            result.type = context->bool_type;
            result.as.literal.value.kind = VITTE_HIR_LITERAL_BOOL;
            if (token == NULL) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (!((token->length == 4u &&
                   memcmp(token->lexeme, "true", 4u) == 0) ||
                  (token->length == 5u &&
                   memcmp(token->lexeme, "false", 5u) == 0))) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            result.as.literal.value.as.boolean = token != NULL && token->length == 4u &&
                memcmp(token->lexeme, "true", 4u) == 0;
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_NULL_LITERAL:
            result.kind = VITTE_HIR_NODE_LITERAL;
            result.as.literal.value.kind = VITTE_HIR_LITERAL_NULL;
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_IDENTIFIER:
        case VITTE_AST_NODE_PATH:
            name = vitte_hir_lower_intern_node_text(context, node);
            if (name == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            child = vitte_hir_lower_find_symbol(context, name);
            if (child == VITTE_HIR_INVALID_ID) {
                context->hir->last_error = VITTE_HIR_ERROR_UNRESOLVED_SYMBOL;
                return VITTE_HIR_INVALID_ID;
            }
            {
                const vitte_hir_symbol_t *referenced =
                    vitte_hir_get_symbol(context->hir, child);
                if (referenced == NULL) return VITTE_HIR_INVALID_ID;
                result.type = referenced->type;
            }
            result.kind = VITTE_HIR_NODE_SYMBOL;
            result.as.symbol_ref.symbol = child;
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_GROUP_EXPR:
            if (node->child_count != 1u) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            child = vitte_hir_lower_expr(context, node->children[0]);
            if (child == VITTE_HIR_INVALID_ID || child > context->hir->node_count) {
                return VITTE_HIR_INVALID_ID;
            }
            /* Keep the complete source range, including parentheses, on the
             * lowered expression because HIR has no separate grouping node. */
            context->hir->nodes[child - 1u].span = result.span;
            return child;
        case VITTE_AST_NODE_SIZEOF_EXPR: {
            vitte_hir_type_id_t queried_type;

            if (node->child_count != 1u) return VITTE_HIR_INVALID_ID;
            if ((node->flags &
                 VITTE_AST_FLAG_TYPE_QUERY_TYPE_OPERAND) != 0u) {
                queried_type = vitte_hir_lower_type(
                    context,
                    node->children[0]);
            } else {
                const vitte_hir_node_t *operand;

                child = vitte_hir_lower_expr(
                    context,
                    node->children[0]);
                operand = vitte_hir_get_node(context->hir, child);
                if (operand == NULL) return VITTE_HIR_INVALID_ID;
                queried_type = operand->type;
            }
            if (queried_type == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            result.kind = VITTE_HIR_NODE_SIZEOF;
            result.type = context->i64_type;
            result.as.type_query.queried_type = queried_type;
            return vitte_hir_lower_add(context, &result);
        }
        case VITTE_AST_NODE_ALIGNOF_EXPR: {
            vitte_hir_type_id_t queried_type;

            if (node->child_count != 1u) return VITTE_HIR_INVALID_ID;
            queried_type = vitte_hir_lower_type(
                context,
                node->children[0]);
            if (queried_type == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            result.kind = VITTE_HIR_NODE_ALIGNOF;
            result.type = context->i64_type;
            result.as.type_query.queried_type = queried_type;
            return vitte_hir_lower_add(context, &result);
        }
        case VITTE_AST_NODE_UNARY_EXPR:
            if (node->child_count != 1u) return VITTE_HIR_INVALID_ID;
            if (node->operator_kind == VITTE_TOKEN_STAR) {
                const vitte_hir_node_t *operand;
                const vitte_hir_type_t *operand_type;

                result.kind = VITTE_HIR_NODE_DEREF;
                result.as.unary_expression.expression = vitte_hir_lower_expr(
                    context, node->children[0]);
                operand = vitte_hir_get_node(
                    context->hir, result.as.unary_expression.expression);
                operand_type = operand == NULL
                    ? NULL : vitte_hir_get_type(context->hir, operand->type);
                if (operand_type == NULL ||
                    (operand_type->kind != VITTE_HIR_TYPE_POINTER &&
                     operand_type->kind != VITTE_HIR_TYPE_REFERENCE) ||
                    operand_type->element_type == VITTE_HIR_INVALID_ID) {
                    return VITTE_HIR_INVALID_ID;
                }
                result.type = operand_type->element_type;
                return vitte_hir_lower_add(context, &result);
            }
            result.kind = VITTE_HIR_NODE_UNARY;
            result.as.unary.op = vitte_hir_lower_unary(node->operator_kind);
            result.as.unary.operand = vitte_hir_lower_expr(context, node->children[0]);
            if (result.as.unary.op == VITTE_HIR_UNARY_INVALID ||
                result.as.unary.operand == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            {
                const vitte_hir_node_t *operand = vitte_hir_get_node(
                    context->hir, result.as.unary.operand);
                if (operand == NULL) return VITTE_HIR_INVALID_ID;
                result.type = result.as.unary.op == VITTE_HIR_UNARY_NOT
                    ? context->bool_type
                    : vitte_hir_lower_numeric_result(context, id, operand->type);
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_BINARY_EXPR:
        case VITTE_AST_NODE_ASSIGN_EXPR:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            result.kind = node->kind == VITTE_AST_NODE_ASSIGN_EXPR
                ? VITTE_HIR_NODE_ASSIGN : VITTE_HIR_NODE_BINARY;
            if (result.kind == VITTE_HIR_NODE_ASSIGN) {
                result.as.assignment.target = vitte_hir_lower_expr(context, node->children[0]);
                result.as.assignment.value = vitte_hir_lower_expr(context, node->children[1]);
                if (result.as.assignment.target == VITTE_HIR_INVALID_ID ||
                    result.as.assignment.value == VITTE_HIR_INVALID_ID) {
                    return VITTE_HIR_INVALID_ID;
                }
                {
                    const vitte_hir_node_t *target = vitte_hir_get_node(
                        context->hir, result.as.assignment.target);
                    if (target == NULL) return VITTE_HIR_INVALID_ID;
                    result.type = target->type;
                }
                if (node->operator_kind != VITTE_TOKEN_EQUAL) {
                    vitte_hir_node_t compound;
                    vitte_hir_binary_operator_t compound_operator =
                        vitte_hir_lower_compound_assignment(node->operator_kind);
                    const vitte_hir_node_t *target = vitte_hir_get_node(
                        context->hir, result.as.assignment.target);
                    if (compound_operator == VITTE_HIR_BINARY_INVALID || target == NULL) {
                        return VITTE_HIR_INVALID_ID;
                    }
                    memset(&compound, 0, sizeof(compound));
                    compound.kind = VITTE_HIR_NODE_BINARY;
                    compound.span = result.span;
                    compound.type = target->type;
                    compound.as.binary.op = compound_operator;
                    compound.as.binary.left = result.as.assignment.target;
                    compound.as.binary.right = result.as.assignment.value;
                    result.as.assignment.value = vitte_hir_lower_add(context, &compound);
                    if (result.as.assignment.value == VITTE_HIR_INVALID_ID) {
                        return VITTE_HIR_INVALID_ID;
                    }
                }
                return vitte_hir_lower_add(context, &result);
            }
            result.as.binary.op = vitte_hir_lower_binary(node->operator_kind);
            result.as.binary.left = vitte_hir_lower_expr(context, node->children[0]);
            result.as.binary.right = vitte_hir_lower_expr(context, node->children[1]);
            if (result.as.binary.op == VITTE_HIR_BINARY_INVALID ||
                result.as.binary.left == VITTE_HIR_INVALID_ID ||
                result.as.binary.right == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            if (result.as.binary.op == VITTE_HIR_BINARY_ADD) {
                const vitte_hir_node_t *left = vitte_hir_get_node(
                    context->hir, result.as.binary.left);
                const vitte_hir_node_t *right = vitte_hir_get_node(
                    context->hir, result.as.binary.right);
                const vitte_hir_type_t *left_type = left == NULL
                    ? NULL : vitte_hir_get_type(context->hir, left->type);
                const vitte_hir_type_t *right_type = right == NULL
                    ? NULL : vitte_hir_get_type(context->hir, right->type);
                if (left_type != NULL && right_type != NULL &&
                    left_type->kind == VITTE_HIR_TYPE_STRING &&
                    right_type->kind == VITTE_HIR_TYPE_STRING) {
                    result.type = context->string_type;
                }
            }
            {
                const vitte_hir_node_t *left = vitte_hir_get_node(
                    context->hir, result.as.binary.left);
                const vitte_hir_node_t *right = vitte_hir_get_node(
                    context->hir, result.as.binary.right);
                switch (result.as.binary.op) {
                    case VITTE_HIR_BINARY_EQUAL:
                    case VITTE_HIR_BINARY_NOT_EQUAL:
                    case VITTE_HIR_BINARY_LESS:
                    case VITTE_HIR_BINARY_LESS_EQUAL:
                    case VITTE_HIR_BINARY_GREATER:
                    case VITTE_HIR_BINARY_GREATER_EQUAL:
                    case VITTE_HIR_BINARY_AND:
                    case VITTE_HIR_BINARY_OR:
                        result.type = context->bool_type;
                        break;
                    default:
                        if (left != NULL && right != NULL) {
                            result.type =
                                vitte_hir_lower_is_contextual_literal(left) &&
                                !vitte_hir_lower_is_contextual_literal(right)
                                ? right->type : left->type;
                        }
                        result.type = vitte_hir_lower_numeric_result(context, id, result.type);
                        break;
                }
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_CALL_EXPR:
            if (node->child_count == 0u) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_CALL;
            {
                const vitte_ast_node_t *callee = vitte_hir_lower_node(context, node->children[0]);
                vitte_hir_string_id_t callee_name = vitte_hir_lower_intern_node_text(context, callee);
                vitte_hir_type_id_t return_type = vitte_hir_lower_find_proc_return(context, callee_name);
                if (return_type != VITTE_HIR_INVALID_ID) result.type = return_type;
                if (callee != NULL && callee->kind == VITTE_AST_NODE_MEMBER_EXPR &&
                    callee->child_count >= 2u) {
                    const vitte_token_t *member_token = vitte_hir_lower_token(
                        context, vitte_hir_lower_node(context, callee->children[1]));
                    if (member_token != NULL && member_token->length == 3u &&
                        memcmp(member_token->lexeme, "len", 3u) == 0) {
                        result.type = context->u64_type;
                    } else if (member_token != NULL && member_token->length == 5u &&
                               memcmp(member_token->lexeme, "slice", 5u) == 0) {
                        result.type = context->string_type;
                    }
                }
            }
            result.as.call.callee = vitte_hir_lower_expr(context, node->children[0]);
            if (result.as.call.callee == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            for (index = 1u; index < node->child_count; ++index) {
                child = vitte_hir_lower_expr(context, node->children[index]);
                if (!vitte_hir_lower_list_push(&result.as.call.arguments, child)) {
                    vitte_hir_lower_list_destroy(&result.as.call.arguments);
                    return VITTE_HIR_INVALID_ID;
                }
            }
            child = vitte_hir_lower_add(context, &result);
            vitte_hir_lower_list_destroy(&result.as.call.arguments);
            return child;
        case VITTE_AST_NODE_INDEX_EXPR:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_INDEX;
            result.as.index.object = vitte_hir_lower_expr(context, node->children[0]);
            result.as.index.index = vitte_hir_lower_expr(context, node->children[1]);
            if (result.as.index.object == VITTE_HIR_INVALID_ID ||
                result.as.index.index == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            {
                const vitte_hir_node_t *object = vitte_hir_get_node(
                    context->hir, result.as.index.object);
                const vitte_hir_type_t *object_type = object == NULL
                    ? NULL : vitte_hir_get_type(context->hir, object->type);
                if (object_type != NULL &&
                    (object_type->kind == VITTE_HIR_TYPE_POINTER ||
                     object_type->kind == VITTE_HIR_TYPE_REFERENCE ||
                     object_type->kind == VITTE_HIR_TYPE_ARRAY ||
                     object_type->kind == VITTE_HIR_TYPE_SLICE)) {
                    result.type = object_type->element_type;
                } else if (object_type != NULL &&
                           object_type->kind == VITTE_HIR_TYPE_STRING) {
                    result.type = vitte_hir_lower_primitive(
                        context, VITTE_HIR_TYPE_U8);
                } else {
                    context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                    return VITTE_HIR_INVALID_ID;
                }
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_MEMBER_EXPR:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_MEMBER;
            {
                const vitte_token_t *member_token = vitte_hir_lower_token(
                    context, vitte_hir_lower_node(context, node->children[1]));
                if (member_token != NULL && member_token->length == 6u &&
                    memcmp(member_token->lexeme, "length", 6u) == 0) {
                    result.type = context->u64_type;
                } else if (member_token == NULL ||
                    !((member_token->length == 3u &&
                       memcmp(member_token->lexeme, "len", 3u) == 0) ||
                      (member_token->length == 5u &&
                       memcmp(member_token->lexeme, "slice", 5u) == 0))) {
                    context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                    return VITTE_HIR_INVALID_ID;
                }
            }
            result.as.member.object = vitte_hir_lower_expr(context, node->children[0]);
            result.as.member.member = vitte_hir_lower_member_symbol(
                context, node->children[1]);
            if (result.as.member.object == VITTE_HIR_INVALID_ID ||
                result.as.member.member == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_CAST_EXPR:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_CAST;
            result.as.cast.expression = vitte_hir_lower_expr(context, node->children[0]);
            result.as.cast.destination_type = vitte_hir_lower_type(context, node->children[1]);
            if (result.as.cast.expression == VITTE_HIR_INVALID_ID ||
                result.as.cast.destination_type == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            result.type = result.as.cast.destination_type;
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_ARRAY_EXPR:
            result.kind = VITTE_HIR_NODE_ARRAY;
            for (index = 0u; index < node->child_count; ++index) {
                child = vitte_hir_lower_expr(context, node->children[index]);
                if (!vitte_hir_lower_list_push(&result.as.aggregate.elements, child)) {
                    vitte_hir_lower_list_destroy(&result.as.aggregate.elements);
                    return VITTE_HIR_INVALID_ID;
                }
            }
            child = vitte_hir_lower_add(context, &result);
            vitte_hir_lower_list_destroy(&result.as.aggregate.elements);
            return child;
        default:
            context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
            return VITTE_HIR_INVALID_ID;
    }
}

static vitte_hir_node_id_t
vitte_hir_lower_statement(vitte_hir_lower_context_t *context, vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    vitte_hir_node_t result;
    vitte_hir_node_id_t child;
    size_t index;
    if (node == NULL) {
        context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
        return VITTE_HIR_INVALID_ID;
    }
    memset(&result, 0, sizeof(result));
    result.span = vitte_hir_lower_span(&node->span);
    switch (node->kind) {
        case VITTE_AST_NODE_BLOCK: {
            const size_t symbol_mark = context->symbol_count;
            result.kind = VITTE_HIR_NODE_BLOCK;
            for (index = 0u; index < node->child_count; ++index) {
                child = vitte_hir_lower_statement(context, node->children[index]);
                if (child == VITTE_HIR_INVALID_ID ||
                    !vitte_hir_lower_list_push(&result.as.block.statements, child)) {
                    vitte_hir_lower_list_destroy(&result.as.block.statements);
                    context->symbol_count = symbol_mark;
                    return VITTE_HIR_INVALID_ID;
                }
            }
            child = vitte_hir_lower_add(context, &result);
            vitte_hir_lower_list_destroy(&result.as.block.statements);
            context->symbol_count = symbol_mark;
            return child;
        }
        case VITTE_AST_NODE_LET_STMT: {
            vitte_hir_type_id_t type = context->i64_type;
            vitte_hir_symbol_id_t symbol;
            vitte_hir_node_id_t initializer = VITTE_HIR_INVALID_ID;
            const vitte_ast_node_t *annotation = node->child_count > 1u
                ? vitte_hir_lower_node(context, node->children[1]) : NULL;
            bool has_annotation = annotation != NULL &&
                vitte_ast_node_kind_is_type(annotation->kind);

            if (node->child_count == 0u || node->child_count > 3u ||
                (node->child_count == 3u && !has_annotation)) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (has_annotation) {
                type = vitte_hir_lower_type(context, node->children[1]);
                if (type == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            }
            if (node->child_count > 1u) {
                const vitte_ast_node_t *last = vitte_hir_lower_node(context,
                    node->children[node->child_count - 1u]);
                if (last != NULL && vitte_ast_node_kind_is_expression(last->kind)) {
                    initializer = vitte_hir_lower_expr(
                        context, node->children[node->child_count - 1u]);
                    if (initializer == VITTE_HIR_INVALID_ID) {
                        return VITTE_HIR_INVALID_ID;
                    }
                }
            }
            if (!has_annotation && initializer != VITTE_HIR_INVALID_ID) {
                const vitte_hir_node_t *initializer_node = vitte_hir_get_node(
                    context->hir, initializer);
                if (initializer_node == NULL ||
                    initializer_node->type == VITTE_HIR_INVALID_ID) {
                    return VITTE_HIR_INVALID_ID;
                }
                type = initializer_node->type;
            }
            if (!has_annotation && initializer == VITTE_HIR_INVALID_ID) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
                return VITTE_HIR_INVALID_ID;
            }
            symbol = vitte_hir_lower_symbol(context, node->children[0],
                VITTE_HIR_SYMBOL_LOCAL, type, VITTE_HIR_VISIBILITY_PRIVATE,
                (node->flags & VITTE_AST_FLAG_MUTABLE) != 0u
                    ? VITTE_HIR_MUTABILITY_MUTABLE
                    : VITTE_HIR_MUTABILITY_IMMUTABLE);
            if (symbol == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_LET;
            result.as.let_stmt.symbol = symbol;
            result.as.let_stmt.declared_type = type;
            result.as.let_stmt.initializer = initializer;
            result.as.let_stmt.mutability = (node->flags & VITTE_AST_FLAG_MUTABLE) != 0u
                ? VITTE_HIR_MUTABILITY_MUTABLE : VITTE_HIR_MUTABILITY_IMMUTABLE;
            return vitte_hir_lower_add(context, &result);
        }
        case VITTE_AST_NODE_RETURN_STMT:
            result.kind = VITTE_HIR_NODE_RETURN;
            if (node->child_count > 1u) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (node->child_count != 0u) {
                result.as.return_stmt.value = vitte_hir_lower_expr(context, node->children[0]);
                if (result.as.return_stmt.value == VITTE_HIR_INVALID_ID) {
                    return VITTE_HIR_INVALID_ID;
                }
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_EXPR_STMT:
            if (node->child_count == 0u) return VITTE_HIR_INVALID_ID;
            {
                const vitte_ast_node_t *expression = vitte_hir_lower_node(
                    context, node->children[0]);
                if (expression != NULL &&
                    expression->kind == VITTE_AST_NODE_ASSIGN_EXPR) {
                    return vitte_hir_lower_expr(context, node->children[0]);
                }
            }
            result.kind = VITTE_HIR_NODE_EXPR_STMT;
            result.as.expression_statement.expression = vitte_hir_lower_expr(context, node->children[0]);
            if (node->child_count != 1u ||
                result.as.expression_statement.expression == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_IF_STMT:
            if (node->child_count < 2u || node->child_count > 3u) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            result.kind = VITTE_HIR_NODE_IF;
            result.as.if_expr.condition = vitte_hir_lower_expr(context, node->children[0]);
            result.as.if_expr.then_branch = vitte_hir_lower_statement(context, node->children[1]);
            if (node->child_count > 2u) result.as.if_expr.else_branch = vitte_hir_lower_statement(context, node->children[2]);
            if (result.as.if_expr.condition == VITTE_HIR_INVALID_ID ||
                result.as.if_expr.then_branch == VITTE_HIR_INVALID_ID ||
                (node->child_count > 2u &&
                 result.as.if_expr.else_branch == VITTE_HIR_INVALID_ID)) {
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_WHILE_STMT:
            if (node->child_count != 2u) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_WHILE;
            result.as.while_stmt.condition = vitte_hir_lower_expr(context, node->children[0]);
            result.as.while_stmt.body = vitte_hir_lower_statement(context, node->children[1]);
            if (result.as.while_stmt.condition == VITTE_HIR_INVALID_ID ||
                result.as.while_stmt.body == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_LOOP_STMT:
            if (node->child_count != 1u) return VITTE_HIR_INVALID_ID;
            result.kind = VITTE_HIR_NODE_LOOP;
            result.as.loop_stmt.body = vitte_hir_lower_statement(context, node->children[0]);
            if (result.as.loop_stmt.body == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_FOR_STMT: {
            const vitte_hir_node_t *iterator;
            const vitte_hir_type_t *iterator_type;
            const vitte_ast_node_t *pattern_node;
            vitte_hir_node_t pattern;
            vitte_hir_symbol_id_t symbol;
            const size_t symbol_mark = context->symbol_count;
            if (node->child_count != 3u) return VITTE_HIR_INVALID_ID;
            result.as.for_stmt.iterator =
                vitte_hir_lower_expr(context, node->children[1]);
            iterator = vitte_hir_get_node(
                context->hir, result.as.for_stmt.iterator);
            iterator_type = iterator == NULL
                ? NULL : vitte_hir_get_type(context->hir, iterator->type);
            pattern_node = vitte_hir_lower_node(context, node->children[0]);
            if (iterator_type == NULL ||
                iterator_type->kind != VITTE_HIR_TYPE_ARRAY ||
                pattern_node == NULL ||
                (pattern_node->kind != VITTE_AST_NODE_IDENTIFIER &&
                 pattern_node->kind != VITTE_AST_NODE_PATH)) {
                return VITTE_HIR_INVALID_ID;
            }
            symbol = vitte_hir_lower_symbol(
                context, node->children[0], VITTE_HIR_SYMBOL_LOCAL,
                iterator_type->element_type, VITTE_HIR_VISIBILITY_PRIVATE,
                VITTE_HIR_MUTABILITY_IMMUTABLE);
            if (symbol == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            memset(&pattern, 0, sizeof(pattern));
            pattern.kind = VITTE_HIR_NODE_PATTERN_BINDING;
            pattern.span = vitte_hir_lower_span(&pattern_node->span);
            pattern.as.binding_pattern.symbol = symbol;
            result.as.for_stmt.pattern = vitte_hir_lower_add(context, &pattern);
            result.as.for_stmt.body =
                vitte_hir_lower_statement(context, node->children[2]);
            if (result.as.for_stmt.pattern == VITTE_HIR_INVALID_ID ||
                result.as.for_stmt.body == VITTE_HIR_INVALID_ID) {
                context->symbol_count = symbol_mark;
                return VITTE_HIR_INVALID_ID;
            }
            result.kind = VITTE_HIR_NODE_FOR;
            child = vitte_hir_lower_add(context, &result);
            context->symbol_count = symbol_mark;
            return child;
        }
        case VITTE_AST_NODE_BREAK_STMT:
            result.kind = VITTE_HIR_NODE_BREAK;
            if (node->child_count != 0u) {
                context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_CONTINUE_STMT:
            result.kind = VITTE_HIR_NODE_CONTINUE;
            return vitte_hir_lower_add(context, &result);
        default:
            if (!vitte_ast_node_kind_is_expression(node->kind)) {
                context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                return VITTE_HIR_INVALID_ID;
            }
            return vitte_hir_lower_expr(context, id);
    }
}

static bool
vitte_hir_lower_is_constant_expression(const vitte_hir_t *hir,
                                      vitte_hir_node_id_t id,
                                      size_t depth)
{
    const vitte_hir_node_t *node;
    const vitte_hir_symbol_t *symbol;

    if (hir == NULL || id == VITTE_HIR_INVALID_ID ||
        depth >= VITTE_HIR_MAX_RECURSION_DEPTH) return false;
    node = vitte_hir_get_node(hir, id);
    if (node == NULL) return false;
    switch (node->kind) {
        case VITTE_HIR_NODE_LITERAL:
            return true;
        case VITTE_HIR_NODE_SYMBOL:
            symbol = vitte_hir_get_symbol(hir, node->as.symbol_ref.symbol);
            return symbol != NULL && symbol->kind == VITTE_HIR_SYMBOL_CONST;
        case VITTE_HIR_NODE_UNARY:
            return node->as.unary.op != VITTE_HIR_UNARY_INVALID &&
                vitte_hir_lower_is_constant_expression(
                    hir, node->as.unary.operand, depth + 1u);
        case VITTE_HIR_NODE_BINARY:
            return node->as.binary.op != VITTE_HIR_BINARY_INVALID &&
                vitte_hir_lower_is_constant_expression(
                    hir, node->as.binary.left, depth + 1u) &&
                vitte_hir_lower_is_constant_expression(
                    hir, node->as.binary.right, depth + 1u);
        case VITTE_HIR_NODE_CAST:
            return node->as.cast.destination_type != VITTE_HIR_INVALID_ID &&
                vitte_hir_lower_is_constant_expression(
                    hir, node->as.cast.expression, depth + 1u);
        default:
            return false;
    }
}

static vitte_hir_node_id_t
vitte_hir_lower_declaration(vitte_hir_lower_context_t *context, vitte_ast_node_id_t id)
{
    const vitte_ast_node_t *node = vitte_hir_lower_node(context, id);
    vitte_hir_node_t result;
    vitte_hir_node_id_t child;
    vitte_hir_symbol_id_t symbol;
    size_t index;
    if (node == NULL) return VITTE_HIR_INVALID_ID;
    memset(&result, 0, sizeof(result));
    result.span = vitte_hir_lower_span(&node->span);
    switch (node->kind) {
        case VITTE_AST_NODE_USE_DECL: {
            const vitte_ast_node_t *path = node->child_count == 0u ? NULL :
                vitte_hir_lower_node(context, node->children[0]);
            if (path == NULL || node->child_count != 1u) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            result.kind = VITTE_HIR_NODE_USE;
            result.as.use_decl.path = vitte_hir_lower_intern_node_text(context, path);
            if (result.as.use_decl.path == VITTE_HIR_INVALID_ID) return VITTE_HIR_INVALID_ID;
            return vitte_hir_lower_add(context, &result);
        }
        case VITTE_AST_NODE_CONST_DECL:
        case VITTE_AST_NODE_STATIC_DECL: {
            vitte_hir_type_id_t declared_type = VITTE_HIR_INVALID_ID;
            vitte_hir_node_id_t initializer;
            vitte_hir_node_t *value;
            size_t initializer_index;
            const vitte_ast_node_t *annotation = NULL;
            if (node->child_count < 2u || node->child_count > 3u) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (node->child_count == 3u) {
                annotation = vitte_hir_lower_node(context, node->children[1]);
                if (annotation == NULL ||
                    !vitte_ast_node_kind_is_type(annotation->kind)) {
                    context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
                    return VITTE_HIR_INVALID_ID;
                }
            }
            initializer_index = node->child_count - 1u;
            initializer = vitte_hir_lower_expr(
                context, node->children[initializer_index]);
            if (initializer == VITTE_HIR_INVALID_ID) return initializer;
            if (annotation != NULL && vitte_ast_node_kind_is_type(annotation->kind)) {
                declared_type = vitte_hir_lower_type(
                    context, node->children[1]);
                if (declared_type == VITTE_HIR_INVALID_ID) return declared_type;
            } else {
                const vitte_hir_node_t *value = vitte_hir_get_node(
                    context->hir, initializer);
                if (value == NULL || value->type == VITTE_HIR_INVALID_ID) {
                    context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
                    return VITTE_HIR_INVALID_ID;
                }
                declared_type = value->type;
            }
            value = vitte_hir_get_node_mut(context->hir, initializer);
            if (value == NULL) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            if (node->kind == VITTE_AST_NODE_CONST_DECL) {
                if (!vitte_hir_lower_is_constant_expression(
                        context->hir, initializer, 0u)) {
                    context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                    return VITTE_HIR_INVALID_ID;
                }
            } else if (value->kind != VITTE_HIR_NODE_LITERAL) {
                context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                return VITTE_HIR_INVALID_ID;
            }
            if (value->kind != VITTE_HIR_NODE_LITERAL &&
                value->type != declared_type) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
                return VITTE_HIR_INVALID_ID;
            }
            if (value->kind == VITTE_HIR_NODE_LITERAL &&
                value->type != declared_type) {
                const vitte_hir_type_t *target_type = vitte_hir_get_type(
                    context->hir, declared_type);
                bool compatible = false;
                if (target_type != NULL) {
                    if ((value->as.literal.value.kind ==
                             VITTE_HIR_LITERAL_SIGNED_INTEGER ||
                         value->as.literal.value.kind ==
                             VITTE_HIR_LITERAL_UNSIGNED_INTEGER) &&
                        vitte_hir_type_kind_is_integer(target_type->kind)) {
                        compatible = vitte_hir_lower_integer_literal_fits(
                            &value->as.literal.value, target_type->kind);
                    } else if ((value->as.literal.value.kind ==
                                    VITTE_HIR_LITERAL_F32 ||
                                value->as.literal.value.kind ==
                                    VITTE_HIR_LITERAL_F64) &&
                               vitte_hir_type_kind_is_float(target_type->kind)) {
                        compatible = true;
                    } else if (value->as.literal.value.kind ==
                                   VITTE_HIR_LITERAL_NULL &&
                               (target_type->kind == VITTE_HIR_TYPE_POINTER ||
                                target_type->kind == VITTE_HIR_TYPE_REFERENCE)) {
                        compatible = true;
                    }
                }
                if (!compatible) {
                    context->hir->last_error = VITTE_HIR_ERROR_INVALID_TYPE;
                    return VITTE_HIR_INVALID_ID;
                }
                value->type = declared_type;
            }
            symbol = vitte_hir_lower_symbol(context, node->children[0],
                node->kind == VITTE_AST_NODE_CONST_DECL ? VITTE_HIR_SYMBOL_CONST : VITTE_HIR_SYMBOL_STATIC,
                declared_type, (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                    ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE,
                node->kind == VITTE_AST_NODE_STATIC_DECL ? VITTE_HIR_MUTABILITY_MUTABLE : VITTE_HIR_MUTABILITY_IMMUTABLE);
            if (symbol == VITTE_HIR_INVALID_ID) return symbol;
            if (symbol <= context->hir->symbol_count) {
                context->hir->symbols[symbol - 1u].type = declared_type;
            }
            result.kind = node->kind == VITTE_AST_NODE_CONST_DECL
                ? VITTE_HIR_NODE_CONST_DECL : VITTE_HIR_NODE_STATIC_DECL;
            if (result.kind == VITTE_HIR_NODE_CONST_DECL) {
                result.as.constant.symbol = symbol;
                result.as.constant.value = initializer;
                result.as.constant.visibility = (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                    ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE;
            } else {
                result.as.static_decl.symbol = symbol;
                result.as.static_decl.value = initializer;
                result.as.static_decl.visibility = (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                    ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE;
                result.as.static_decl.mutability = VITTE_HIR_MUTABILITY_MUTABLE;
            }
            return vitte_hir_lower_add(context, &result);
        }
        case VITTE_AST_NODE_TYPE_DECL:
            if (node->child_count != 2u) {
                context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                return VITTE_HIR_INVALID_ID;
            }
            symbol = vitte_hir_lower_symbol(context, node->children[0], VITTE_HIR_SYMBOL_TYPE,
                context->i64_type, (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                    ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE,
                VITTE_HIR_MUTABILITY_IMMUTABLE);
            if (symbol == VITTE_HIR_INVALID_ID) return symbol;
            result.kind = VITTE_HIR_NODE_TYPE_DECL;
            result.as.type_decl.symbol = symbol;
            result.as.type_decl.aliased_type =
                vitte_hir_lower_resolve_type_alias(context, symbol);
            if (result.as.type_decl.aliased_type == VITTE_HIR_INVALID_ID) {
                return VITTE_HIR_INVALID_ID;
            }
            context->hir->symbols[symbol - 1u].type = result.as.type_decl.aliased_type;
            result.as.type_decl.visibility = (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE;
            return vitte_hir_lower_add(context, &result);
        case VITTE_AST_NODE_PROC_DECL:
        case VITTE_AST_NODE_EXTERN_PROC_DECL: {
            size_t symbol_mark;
            bool return_type_seen = false;
            bool body_seen = false;
            if (node->child_count == 0u) return VITTE_HIR_INVALID_ID;
            symbol = vitte_hir_lower_symbol(context, node->children[0], VITTE_HIR_SYMBOL_PROC,
                context->i64_type, (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                    ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE,
                VITTE_HIR_MUTABILITY_IMMUTABLE);
            if (symbol == VITTE_HIR_INVALID_ID) return symbol;
            symbol_mark = context->symbol_count;
            result.kind = node->kind == VITTE_AST_NODE_PROC_DECL
                ? VITTE_HIR_NODE_PROC_DECL : VITTE_HIR_NODE_EXTERN_PROC_DECL;
            result.as.procedure.symbol = symbol;
            result.as.procedure.return_type = context->unit_type;
            result.as.procedure.visibility = (node->flags & VITTE_AST_FLAG_PUBLIC) != 0u
                ? VITTE_HIR_VISIBILITY_PUBLIC : VITTE_HIR_VISIBILITY_PRIVATE;
            result.as.procedure.is_extern = node->kind == VITTE_AST_NODE_EXTERN_PROC_DECL;
            for (index = 1u; index < node->child_count; ++index) {
                const vitte_ast_node_t *part = vitte_hir_lower_node(context, node->children[index]);
                if (part == NULL) {
                    context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                    goto failure;
                }
                if (part->kind == VITTE_AST_NODE_PARAMETER && part->child_count == 2u) {
                    vitte_hir_type_id_t parameter_type = vitte_hir_lower_type(
                        context, part->children[1]);
                    vitte_hir_symbol_id_t parameter;
                    vitte_hir_node_t pattern;
                    if (parameter_type == VITTE_HIR_INVALID_ID) goto failure;
                    parameter = vitte_hir_lower_symbol(context, part->children[0],
                        VITTE_HIR_SYMBOL_PARAMETER, parameter_type,
                        VITTE_HIR_VISIBILITY_PRIVATE, VITTE_HIR_MUTABILITY_IMMUTABLE);
                    if (parameter == VITTE_HIR_INVALID_ID) goto failure;
                    memset(&pattern, 0, sizeof(pattern)); pattern.kind = VITTE_HIR_NODE_PATTERN_BINDING;
                    pattern.span = vitte_hir_lower_span(&part->span); pattern.as.binding_pattern.symbol = parameter;
                    child = vitte_hir_lower_add(context, &pattern);
                    if (child == VITTE_HIR_INVALID_ID ||
                        !vitte_hir_lower_list_push(&result.as.procedure.parameters, child)) goto failure;
                } else if (vitte_ast_node_kind_is_type(part->kind)) {
                    if (return_type_seen) {
                        context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                        goto failure;
                    }
                    result.as.procedure.return_type = vitte_hir_lower_type(context, node->children[index]);
                    if (result.as.procedure.return_type == VITTE_HIR_INVALID_ID) goto failure;
                    return_type_seen = true;
                    if (!vitte_hir_lower_set_proc_return(
                            context,
                            vitte_hir_get_symbol(context->hir, symbol)->name,
                            result.as.procedure.return_type)) goto failure;
                } else if (part->kind == VITTE_AST_NODE_BLOCK) {
                    if (body_seen || result.as.procedure.is_extern) {
                        context->hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
                        goto failure;
                    }
                    result.as.procedure.body = vitte_hir_lower_statement(context, node->children[index]);
                    if (result.as.procedure.body == VITTE_HIR_INVALID_ID) goto failure;
                    body_seen = true;
                } else {
                    context->hir->last_error = VITTE_HIR_ERROR_UNSUPPORTED;
                    goto failure;
                }
            }
            child = vitte_hir_lower_add(context, &result);
            vitte_hir_lower_list_destroy(&result.as.procedure.parameters);
            context->symbol_count = symbol_mark;
            return child;
        }
        default:
            return VITTE_HIR_INVALID_ID;
    }
failure:
    vitte_hir_lower_list_destroy(&result.as.procedure.parameters);
    return VITTE_HIR_INVALID_ID;
}

bool
vitte_hir_lower_ast(vitte_hir_t *hir, const vitte_parser_t *parser)
{
    return vitte_hir_lower_ast_with_sema(hir, parser, NULL);
}

bool
vitte_hir_lower_ast_with_sema(
    vitte_hir_t *hir, const vitte_parser_t *parser, const vitte_sema_t *sema)
{
    vitte_hir_lower_context_t context;
    vitte_hir_node_t module;
    vitte_hir_node_id_t root;
    vitte_hir_node_id_t child;
    size_t index;
    const vitte_ast_node_t *translation;
    bool module_name_set = false;

    if (hir == NULL || parser == NULL || !vitte_parser_is_valid(parser) ||
        !vitte_parser_has_root(parser) || !vitte_hir_is_valid(hir) ||
        hir->state != VITTE_HIR_STATE_BUILDING) {
        if (hir != NULL && vitte_hir_is_valid(hir)) {
            hir->last_error = VITTE_HIR_ERROR_INVALID_ARGUMENT;
        }
        return false;
    }
    memset(&context, 0, sizeof(context));
    memset(&module, 0, sizeof(module));
    context.hir = hir;
    context.parser = parser;
    context.sema = sema;
    hir->last_error = VITTE_HIR_ERROR_NONE;
    if (!vitte_hir_lower_validate_ast(&context)) goto failure;
    context.unit_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_UNIT);
    context.never_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_NEVER);
    context.bool_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_BOOL);
    context.i64_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_I64);
    context.u64_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_U64);
    context.f64_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_F64);
    context.string_type = vitte_hir_lower_primitive(&context, VITTE_HIR_TYPE_STRING);
    if (context.unit_type == 0u || context.never_type == 0u || context.bool_type == 0u || context.i64_type == 0u ||
        context.u64_type == 0u ||
        context.f64_type == 0u || context.string_type == 0u) goto failure;
    translation = vitte_hir_lower_node(&context, vitte_parser_root(parser));
    if (translation == NULL ||
        translation->kind != VITTE_AST_NODE_TRANSLATION_UNIT) {
        hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
        goto failure;
    }
    for (index = 0u; index < translation->child_count; ++index) {
        if (!vitte_hir_lower_predeclare_node(
                &context, translation->children[index])) goto failure;
    }
    for (index = 0u; index < translation->child_count; ++index) {
        const vitte_ast_node_t *item = vitte_hir_lower_node(
            &context, translation->children[index]);
        if (item != NULL && item->kind == VITTE_AST_NODE_SPACE_DECL &&
            !vitte_hir_lower_bind_space_aliases(
                &context, item->id, VITTE_HIR_INVALID_ID)) goto failure;
    }
    for (index = 0u; index < translation->child_count; ++index) {
        if (!vitte_hir_lower_collect_proc_returns(
                &context, translation->children[index])) goto failure;
    }
    for (index = 0u; index < context.global_type_count; ++index) {
        if (vitte_hir_lower_infer_global_type(
                &context, context.global_types[index].symbol) ==
            VITTE_HIR_INVALID_ID) goto failure;
    }
    module.kind = VITTE_HIR_NODE_MODULE;
    module.span = vitte_hir_lower_span(&translation->span);
    module.as.module.name = vitte_hir_intern_string(hir, "main", 4u);
    for (index = 0u; index < translation->child_count; ++index) {
        const vitte_ast_node_t *source_item = vitte_hir_lower_node(&context, translation->children[index]);
        if (source_item != NULL && source_item->kind == VITTE_AST_NODE_SPACE_DECL) {
            if (!module_name_set && source_item->child_count != 0u) {
                vitte_hir_string_id_t module_name = vitte_hir_lower_intern_node_text(
                    &context, vitte_hir_lower_node(&context, source_item->children[0]));
                if (module_name != VITTE_HIR_INVALID_ID) {
                    module.as.module.name = module_name;
                    module_name_set = true;
                }
            }
            if (!vitte_hir_lower_append_declarations(
                    &context, &module, translation->children[index])) goto failure;
            continue;
        }
        child = vitte_hir_lower_declaration(&context, translation->children[index]);
        if (child == VITTE_HIR_INVALID_ID ||
            !vitte_hir_lower_list_push(&module.as.module.items, child)) goto failure;
    }
    root = vitte_hir_lower_add(&context, &module);
    vitte_hir_lower_list_destroy(&module.as.module.items);
    free(context.symbols);
    free(context.proc_returns);
    free(context.type_aliases);
    free(context.global_types);
    if (root == VITTE_HIR_INVALID_ID || !vitte_hir_add_root(hir, root)) {
        if (hir->last_error == VITTE_HIR_ERROR_NONE) {
            hir->last_error = VITTE_HIR_ERROR_OUT_OF_MEMORY;
        }
        return false;
    }
    return vitte_hir_seal(hir);
failure:
    vitte_hir_lower_list_destroy(&module.as.module.items);
    free(context.symbols);
    free(context.proc_returns);
    free(context.type_aliases);
    free(context.global_types);
    if (hir->last_error == VITTE_HIR_ERROR_NONE) {
        hir->last_error = VITTE_HIR_ERROR_INVALID_NODE;
    }
    return false;
}
