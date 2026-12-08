#include "lower.h"

#include "../constant_fold/constant.h"

#include <stdlib.h>
#include <string.h>

#define VITTE_IR_LOWER_TYPE_IN_PROGRESS UINT64_MAX

typedef struct vitte_ir_lower_symbol_value {
    vitte_hir_symbol_id_t symbol;
    vitte_ir_value_id_t value;
    bool is_address;
} vitte_ir_lower_symbol_value_t;

typedef struct vitte_ir_lower_function {
    vitte_hir_symbol_id_t symbol;
    vitte_ir_function_id_t function;
    vitte_ir_value_id_t function_value;
    vitte_ir_type_id_t return_type;
} vitte_ir_lower_function_t;

typedef struct vitte_ir_lower_loop {
    vitte_ir_block_id_t break_target;
    vitte_ir_block_id_t continue_target;
} vitte_ir_lower_loop_t;

typedef struct vitte_ir_lower_constant {
    vitte_hir_symbol_id_t symbol;
    vitte_hir_node_id_t initializer;
    vitte_ir_value_id_t value;
    unsigned char state;
} vitte_ir_lower_constant_t;

typedef struct vitte_ir_lower_context {
    vitte_ir_context_t *ir;
    const vitte_hir_t *hir;
    vitte_ir_type_id_t *types;
    size_t type_count;
    vitte_ir_lower_function_t *functions;
    size_t function_count;
    vitte_ir_lower_symbol_value_t *values;
    size_t value_count;
    size_t value_capacity;
    vitte_ir_lower_loop_t *loops;
    size_t loop_count;
    size_t loop_capacity;
    vitte_ir_lower_constant_t *constants;
    size_t constant_count;
    size_t constant_depth;
    size_t expression_depth;
    vitte_ir_block_id_t active_block;
} vitte_ir_lower_context_t;

static vitte_ir_span_t
vitte_ir_lower_span(const vitte_hir_span_t *span)
{
    vitte_ir_span_t result;
    memset(&result, 0, sizeof(result));
    if (span != NULL) {
        result.file_id = span->file_id;
        result.begin = span->begin;
        result.end = span->end;
        result.valid = span->valid;
    }
    return result;
}

static void
vitte_ir_lower_set_error_span(vitte_ir_lower_context_t *context,
                              const vitte_hir_span_t *span)
{
    if (context != NULL && context->ir != NULL && span != NULL &&
        span->valid && !context->ir->last_error_span.valid) {
        context->ir->last_error_span = vitte_ir_lower_span(span);
    }
}

static vitte_ir_type_id_t
vitte_ir_lower_type(vitte_ir_lower_context_t *context,
                    vitte_hir_type_id_t id)
{
    const vitte_hir_type_t *source;
    vitte_ir_type_desc_t description;
    vitte_ir_type_id_t element;
    size_t index;
    if (id == VITTE_HIR_INVALID_ID || id > context->type_count) return VITTE_IR_INVALID_ID;
    if (context->types[id - 1u] == VITTE_IR_LOWER_TYPE_IN_PROGRESS) {
        context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
        return VITTE_IR_INVALID_ID;
    }
    if (context->types[id - 1u] != VITTE_IR_INVALID_ID) return context->types[id - 1u];
    source = vitte_hir_get_type(context->hir, id);
    if (source == NULL) return VITTE_IR_INVALID_ID;
    context->types[id - 1u] = VITTE_IR_LOWER_TYPE_IN_PROGRESS;
    memset(&description, 0, sizeof(description));
    switch (source->kind) {
        case VITTE_HIR_TYPE_UNIT: description.kind = VITTE_IR_TYPE_VOID; break;
        case VITTE_HIR_TYPE_NEVER:
            context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            return VITTE_IR_INVALID_ID;
        case VITTE_HIR_TYPE_BOOL: description.kind = VITTE_IR_TYPE_BOOL; break;
        case VITTE_HIR_TYPE_CHAR: description.kind = VITTE_IR_TYPE_CHAR; break;
        case VITTE_HIR_TYPE_I8: description.kind = VITTE_IR_TYPE_I8; break;
        case VITTE_HIR_TYPE_I16: description.kind = VITTE_IR_TYPE_I16; break;
        case VITTE_HIR_TYPE_I32: description.kind = VITTE_IR_TYPE_I32; break;
        case VITTE_HIR_TYPE_I64: description.kind = VITTE_IR_TYPE_I64; break;
        case VITTE_HIR_TYPE_U8: description.kind = VITTE_IR_TYPE_U8; break;
        case VITTE_HIR_TYPE_U16: description.kind = VITTE_IR_TYPE_U16; break;
        case VITTE_HIR_TYPE_U32: description.kind = VITTE_IR_TYPE_U32; break;
        case VITTE_HIR_TYPE_U64: description.kind = VITTE_IR_TYPE_U64; break;
        case VITTE_HIR_TYPE_F32: description.kind = VITTE_IR_TYPE_F32; break;
        case VITTE_HIR_TYPE_F64: description.kind = VITTE_IR_TYPE_F64; break;
        case VITTE_HIR_TYPE_STRING: {
            vitte_ir_type_desc_t byte_desc;
            vitte_ir_type_id_t byte;
            memset(&byte_desc, 0, sizeof(byte_desc)); byte_desc.kind = VITTE_IR_TYPE_U8;
            byte = vitte_ir_intern_type(context->ir, &byte_desc);
            description.kind = VITTE_IR_TYPE_POINTER; description.element_type = byte;
            break;
        }
        case VITTE_HIR_TYPE_POINTER:
        case VITTE_HIR_TYPE_REFERENCE:
            element = vitte_ir_lower_type(context, source->element_type);
            if (element == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
            description.kind = VITTE_IR_TYPE_POINTER; description.element_type = element;
            break;
        case VITTE_HIR_TYPE_SLICE:
            element = vitte_ir_lower_type(context, source->element_type);
            if (element == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
            description.kind = VITTE_IR_TYPE_SLICE;
            description.element_type = element;
            break;
        case VITTE_HIR_TYPE_ARRAY:
            element = vitte_ir_lower_type(context, source->element_type);
            if (element == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
            description.kind = VITTE_IR_TYPE_ARRAY; description.element_type = element;
            description.array_length = source->array_length; break;
        case VITTE_HIR_TYPE_FUNCTION:
            description.kind = VITTE_IR_TYPE_FUNCTION;
            break;
        default:
            context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            return VITTE_IR_INVALID_ID;
    }
    if (description.kind == VITTE_IR_TYPE_FUNCTION) {
        if ((source->parameter_count != 0u && source->parameters == NULL) ||
            source->parameter_count >
                SIZE_MAX / sizeof(*description.parameter_types)) {
            context->ir->last_error = VITTE_IR_ERROR_CORRUPTION;
            return VITTE_IR_INVALID_ID;
        }
        description.parameter_count = source->parameter_count;
        description.is_variadic = source->variadic;
        description.parameter_types = (vitte_ir_type_id_t *)calloc(
            source->parameter_count, sizeof(*description.parameter_types));
        if (source->parameter_count != 0u && description.parameter_types == NULL) return VITTE_IR_INVALID_ID;
        for (index = 0u; index < source->parameter_count; ++index) {
            ((vitte_ir_type_id_t *)description.parameter_types)[index] =
                vitte_ir_lower_type(context, source->parameters[index]);
            if (((vitte_ir_type_id_t *)description.parameter_types)[index] ==
                VITTE_IR_INVALID_ID) {
                free((void *)description.parameter_types);
                return VITTE_IR_INVALID_ID;
            }
        }
        description.return_type = vitte_ir_lower_type(context, source->return_type);
        if (description.return_type == VITTE_IR_INVALID_ID) {
            free((void *)description.parameter_types);
            return VITTE_IR_INVALID_ID;
        }
    }
    context->types[id - 1u] = vitte_ir_intern_type(context->ir, &description);
    if (description.kind == VITTE_IR_TYPE_FUNCTION) free((void *)description.parameter_types);
    return context->types[id - 1u];
}

static vitte_ir_type_id_t
vitte_ir_lower_default_type(vitte_ir_lower_context_t *context)
{
    size_t index;
    if (context == NULL) return VITTE_IR_INVALID_ID;
    for (index = 1u; index <= context->type_count; ++index) {
        const vitte_hir_type_t *type = vitte_hir_get_type(context->hir, index);
        if (type != NULL && type->kind == VITTE_HIR_TYPE_I64) {
            return vitte_ir_lower_type(context, index);
        }
    }
    return VITTE_IR_INVALID_ID;
}

static vitte_ir_type_id_t
vitte_ir_lower_bool_type(vitte_ir_lower_context_t *context)
{
    vitte_ir_type_desc_t description;
    memset(&description, 0, sizeof(description));
    description.kind = VITTE_IR_TYPE_BOOL;
    return vitte_ir_intern_type(context->ir, &description);
}

static vitte_ir_value_id_t
vitte_ir_lower_lookup_value(const vitte_ir_lower_context_t *context,
                            vitte_hir_symbol_id_t symbol,
                            bool *is_address)
{
    size_t index;
    for (index = context->value_count; index > 0u; --index) {
        if (context->values[index - 1u].symbol == symbol) {
            if (is_address != NULL) {
                *is_address = context->values[index - 1u].is_address;
            }
            return context->values[index - 1u].value;
        }
    }
    return VITTE_IR_INVALID_ID;
}

static bool
vitte_ir_lower_bind_value(vitte_ir_lower_context_t *context,
                          vitte_hir_symbol_id_t symbol,
                          vitte_ir_value_id_t value)
{
    vitte_ir_lower_symbol_value_t *values;
    size_t capacity;
    if (symbol == VITTE_HIR_INVALID_ID || value == VITTE_IR_INVALID_ID) return false;
    if (context->value_count == context->value_capacity) {
        capacity = context->value_capacity == 0u ? 16u : context->value_capacity * 2u;
        if (capacity < context->value_count + 1u ||
            capacity > SIZE_MAX / sizeof(*values)) {
            context->ir->last_error = VITTE_IR_ERROR_OVERFLOW;
            return false;
        }
        values = (vitte_ir_lower_symbol_value_t *)realloc(
            context->values, capacity * sizeof(*values));
        if (values == NULL) {
            context->ir->last_error = VITTE_IR_ERROR_OUT_OF_MEMORY;
            return false;
        }
        context->values = values; context->value_capacity = capacity;
    }
    context->values[context->value_count].symbol = symbol;
    context->values[context->value_count].value = value;
    context->values[context->value_count].is_address = false;
    ++context->value_count;
    return true;
}

static bool
vitte_ir_lower_bind_address(vitte_ir_lower_context_t *context,
                            vitte_hir_symbol_id_t symbol,
                            vitte_ir_value_id_t address)
{
    if (!vitte_ir_lower_bind_value(context, symbol, address)) return false;
    context->values[context->value_count - 1u].is_address = true;
    return true;
}

static vitte_ir_value_id_t
vitte_ir_lower_alloca(vitte_ir_lower_context_t *context,
                      vitte_ir_block_id_t block,
                      vitte_ir_type_id_t object_type,
                      const vitte_hir_span_t *span)
{
    vitte_ir_type_desc_t pointer_description;
    vitte_ir_instruction_desc_t description;
    vitte_ir_instruction_id_t instruction;

    memset(&pointer_description, 0, sizeof(pointer_description));
    pointer_description.kind = VITTE_IR_TYPE_POINTER;
    pointer_description.element_type = object_type;
    {
        vitte_ir_type_id_t pointer_type = vitte_ir_intern_type(
            context->ir, &pointer_description);
        if (pointer_type == VITTE_IR_INVALID_ID) return pointer_type;
        memset(&description, 0, sizeof(description));
        description.opcode = VITTE_IR_OP_ALLOCA;
        description.block = block;
        description.result_type = pointer_type;
        description.span = vitte_ir_lower_span(span);
        instruction = vitte_ir_add_instruction(context->ir, &description);
    }
    return vitte_ir_instruction_result(context->ir, instruction);
}

static bool
vitte_ir_lower_store(vitte_ir_lower_context_t *context,
                     vitte_ir_block_id_t block,
                     vitte_ir_value_id_t address,
                     vitte_ir_value_id_t value,
                     const vitte_hir_span_t *span)
{
    vitte_ir_instruction_desc_t description;
    const vitte_ir_value_id_t operands[2] = { address, value };

    if (address == VITTE_IR_INVALID_ID || value == VITTE_IR_INVALID_ID) {
        return false;
    }
    memset(&description, 0, sizeof(description));
    description.opcode = VITTE_IR_OP_STORE;
    description.block = block;
    description.operands = operands;
    description.operand_count = 2u;
    description.span = vitte_ir_lower_span(span);
    return vitte_ir_add_instruction(context->ir, &description) !=
        VITTE_IR_INVALID_ID;
}

static vitte_ir_opcode_t
vitte_ir_lower_binary(vitte_hir_binary_operator_t op,
                      bool floating,
                      bool unsigned_integer)
{
    switch (op) {
        case VITTE_HIR_BINARY_ADD: return floating ? VITTE_IR_OP_FADD : VITTE_IR_OP_ADD;
        case VITTE_HIR_BINARY_SUBTRACT: return floating ? VITTE_IR_OP_FSUB : VITTE_IR_OP_SUB;
        case VITTE_HIR_BINARY_MULTIPLY: return floating ? VITTE_IR_OP_FMUL : VITTE_IR_OP_MUL;
        case VITTE_HIR_BINARY_DIVIDE: return floating ? VITTE_IR_OP_FDIV :
            (unsigned_integer ? VITTE_IR_OP_UDIV : VITTE_IR_OP_SDIV);
        case VITTE_HIR_BINARY_REMAINDER: return floating ? VITTE_IR_OP_FREM :
            (unsigned_integer ? VITTE_IR_OP_UREM : VITTE_IR_OP_SREM);
        case VITTE_HIR_BINARY_BIT_AND: return VITTE_IR_OP_AND;
        case VITTE_HIR_BINARY_BIT_OR: return VITTE_IR_OP_OR;
        case VITTE_HIR_BINARY_BIT_XOR: return VITTE_IR_OP_XOR;
        case VITTE_HIR_BINARY_SHIFT_LEFT: return VITTE_IR_OP_SHL;
        case VITTE_HIR_BINARY_SHIFT_RIGHT: return unsigned_integer ? VITTE_IR_OP_LSHR : VITTE_IR_OP_ASHR;
        case VITTE_HIR_BINARY_EQUAL: return floating ? VITTE_IR_OP_FCMP_EQ : VITTE_IR_OP_ICMP_EQ;
        case VITTE_HIR_BINARY_NOT_EQUAL: return floating ? VITTE_IR_OP_FCMP_NE : VITTE_IR_OP_ICMP_NE;
        case VITTE_HIR_BINARY_LESS: return floating ? VITTE_IR_OP_FCMP_LT :
            (unsigned_integer ? VITTE_IR_OP_ICMP_ULT : VITTE_IR_OP_ICMP_SLT);
        case VITTE_HIR_BINARY_LESS_EQUAL: return floating ? VITTE_IR_OP_FCMP_LE :
            (unsigned_integer ? VITTE_IR_OP_ICMP_ULE : VITTE_IR_OP_ICMP_SLE);
        case VITTE_HIR_BINARY_GREATER: return floating ? VITTE_IR_OP_FCMP_GT :
            (unsigned_integer ? VITTE_IR_OP_ICMP_UGT : VITTE_IR_OP_ICMP_SGT);
        case VITTE_HIR_BINARY_GREATER_EQUAL: return floating ? VITTE_IR_OP_FCMP_GE :
            (unsigned_integer ? VITTE_IR_OP_ICMP_UGE : VITTE_IR_OP_ICMP_SGE);
        case VITTE_HIR_BINARY_AND: return VITTE_IR_OP_AND;
        case VITTE_HIR_BINARY_OR: return VITTE_IR_OP_OR;
        default: return VITTE_IR_OP_INVALID;
    }
}

static vitte_ir_value_id_t vitte_ir_lower_expr(vitte_ir_lower_context_t *, vitte_ir_function_id_t,
                                                vitte_ir_block_id_t, vitte_hir_node_id_t);

static size_t
vitte_ir_lower_integer_width(vitte_ir_type_kind_t kind)
{
    switch (kind) {
        case VITTE_IR_TYPE_I8:
        case VITTE_IR_TYPE_U8: return 8u;
        case VITTE_IR_TYPE_I16:
        case VITTE_IR_TYPE_U16: return 16u;
        case VITTE_IR_TYPE_I32:
        case VITTE_IR_TYPE_U32: return 32u;
        case VITTE_IR_TYPE_I64:
        case VITTE_IR_TYPE_U64: return 64u;
        default: return 0u;
    }
}

static vitte_ir_opcode_t
vitte_ir_lower_cast_opcode(const vitte_ir_type_t *source,
                           const vitte_ir_type_t *destination)
{
    size_t source_width;
    size_t destination_width;

    if (source == NULL || destination == NULL) return VITTE_IR_OP_INVALID;
    if (source->id == destination->id) return VITTE_IR_OP_INVALID;
    if (vitte_ir_type_kind_is_integer(source->kind) &&
        vitte_ir_type_kind_is_integer(destination->kind)) {
        source_width = vitte_ir_lower_integer_width(source->kind);
        destination_width = vitte_ir_lower_integer_width(destination->kind);
        if (source_width == 0u || destination_width == 0u) {
            return VITTE_IR_OP_INVALID;
        }
        if (source_width > destination_width) return VITTE_IR_OP_TRUNC;
        if (source_width == destination_width) return VITTE_IR_OP_BITCAST;
        return vitte_ir_type_kind_is_unsigned_integer(source->kind)
            ? VITTE_IR_OP_ZEXT : VITTE_IR_OP_SEXT;
    }
    if (vitte_ir_type_kind_is_float(source->kind) &&
        vitte_ir_type_kind_is_float(destination->kind)) {
        return source->kind == VITTE_IR_TYPE_F64
            ? VITTE_IR_OP_FP_TRUNC : VITTE_IR_OP_FP_EXT;
    }
    if (vitte_ir_type_kind_is_integer(source->kind) &&
        vitte_ir_type_kind_is_float(destination->kind)) {
        return vitte_ir_type_kind_is_unsigned_integer(source->kind)
            ? VITTE_IR_OP_UI_TO_FP : VITTE_IR_OP_SI_TO_FP;
    }
    if (vitte_ir_type_kind_is_float(source->kind) &&
        vitte_ir_type_kind_is_integer(destination->kind)) {
        return vitte_ir_type_kind_is_unsigned_integer(destination->kind)
            ? VITTE_IR_OP_FP_TO_UI : VITTE_IR_OP_FP_TO_SI;
    }
    if (source->kind == VITTE_IR_TYPE_POINTER &&
        destination->kind == VITTE_IR_TYPE_POINTER) {
        return VITTE_IR_OP_BITCAST;
    }
    if (source->kind == VITTE_IR_TYPE_POINTER &&
        vitte_ir_type_kind_is_integer(destination->kind)) {
        return VITTE_IR_OP_PTR_TO_INT;
    }
    if (vitte_ir_type_kind_is_integer(source->kind) &&
        destination->kind == VITTE_IR_TYPE_POINTER) {
        return VITTE_IR_OP_INT_TO_PTR;
    }
    return VITTE_IR_OP_INVALID;
}

static bool
vitte_ir_lower_is_contextual_literal(const vitte_hir_node_t *node)
{
    return node != NULL && node->kind == VITTE_HIR_NODE_LITERAL &&
        (node->as.literal.value.kind == VITTE_HIR_LITERAL_SIGNED_INTEGER ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_UNSIGNED_INTEGER ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_F32 ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_F64 ||
         node->as.literal.value.kind == VITTE_HIR_LITERAL_NULL);
}

static bool
vitte_ir_lower_integer_literal_fits(const vitte_hir_literal_t *literal,
                                   vitte_ir_type_kind_t destination_kind)
{
    const size_t width = vitte_ir_lower_integer_width(destination_kind);
    const bool signed_destination =
        vitte_ir_type_kind_is_signed_integer(destination_kind);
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

static vitte_ir_value_id_t
vitte_ir_lower_expr_as(vitte_ir_lower_context_t *context,
                       vitte_ir_function_id_t function,
                       vitte_ir_block_id_t block,
                       vitte_hir_node_id_t id,
                       vitte_ir_type_id_t expected_type)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    const vitte_ir_type_t *type = vitte_ir_get_type(context->ir, expected_type);
    vitte_ir_value_id_t value;
    const vitte_ir_value_t *lowered_value;

    if (context->expression_depth == 0u) context->active_block = block;
    if (node == NULL || type == NULL) return VITTE_IR_INVALID_ID;
    if (node->kind == VITTE_HIR_NODE_LITERAL) {
        if (node->as.literal.value.kind == VITTE_HIR_LITERAL_NULL &&
            type->kind == VITTE_IR_TYPE_POINTER) {
            return vitte_ir_null(context->ir, expected_type);
        }
        if (node->as.literal.value.kind == VITTE_HIR_LITERAL_SIGNED_INTEGER &&
            vitte_ir_type_kind_is_integer(type->kind)) {
            if (!vitte_ir_lower_integer_literal_fits(
                    &node->as.literal.value, type->kind)) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            return vitte_ir_const_integer(
                context->ir,
                expected_type,
                (uint64_t)node->as.literal.value.as.signed_integer);
        }
        if (node->as.literal.value.kind == VITTE_HIR_LITERAL_UNSIGNED_INTEGER &&
            vitte_ir_type_kind_is_integer(type->kind)) {
            if (!vitte_ir_lower_integer_literal_fits(
                    &node->as.literal.value, type->kind)) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            return vitte_ir_const_integer(
                context->ir,
                expected_type,
                node->as.literal.value.as.unsigned_integer);
        }
        if ((node->as.literal.value.kind == VITTE_HIR_LITERAL_F32 ||
             node->as.literal.value.kind == VITTE_HIR_LITERAL_F64) &&
            (type->kind == VITTE_IR_TYPE_F32 ||
             type->kind == VITTE_IR_TYPE_F64)) {
            return vitte_ir_const_float(
                context->ir,
                expected_type,
                node->as.literal.value.as.f64);
        }
    }
    if (node->kind == VITTE_HIR_NODE_UNARY &&
        node->as.unary.op == VITTE_HIR_UNARY_NEGATE) {
        const vitte_hir_node_t *operand = vitte_hir_get_node(
            context->hir, node->as.unary.operand);
        if (operand != NULL && operand->kind == VITTE_HIR_NODE_LITERAL &&
            vitte_ir_type_kind_is_integer(type->kind) &&
            (operand->as.literal.value.kind ==
                 VITTE_HIR_LITERAL_SIGNED_INTEGER ||
             operand->as.literal.value.kind ==
                 VITTE_HIR_LITERAL_UNSIGNED_INTEGER)) {
            int64_t negative_value;
            vitte_hir_literal_t folded;
            memset(&folded, 0, sizeof(folded));
            folded.kind = VITTE_HIR_LITERAL_SIGNED_INTEGER;
            if (operand->as.literal.value.kind ==
                VITTE_HIR_LITERAL_SIGNED_INTEGER) {
                const int64_t magnitude =
                    operand->as.literal.value.as.signed_integer;
                if (magnitude < 0) return VITTE_IR_INVALID_ID;
                negative_value = -magnitude;
            } else {
                const uint64_t magnitude =
                    operand->as.literal.value.as.unsigned_integer;
                if (magnitude > (uint64_t)INT64_MAX + 1u) {
                    context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                    return VITTE_IR_INVALID_ID;
                }
                negative_value = magnitude == (uint64_t)INT64_MAX + 1u
                    ? INT64_MIN : -(int64_t)magnitude;
            }
            folded.as.signed_integer = negative_value;
            if (!vitte_ir_type_kind_is_signed_integer(type->kind) ||
                !vitte_ir_lower_integer_literal_fits(&folded, type->kind)) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            return vitte_ir_const_integer(
                context->ir, expected_type, (uint64_t)negative_value);
        }
    }
    if (node->kind == VITTE_HIR_NODE_UNARY &&
        node->as.unary.op == VITTE_HIR_UNARY_NEGATE &&
        (type->kind == VITTE_IR_TYPE_F32 ||
         type->kind == VITTE_IR_TYPE_F64)) {
        const vitte_hir_node_t *operand = vitte_hir_get_node(
            context->hir, node->as.unary.operand);
        if (operand != NULL && operand->kind == VITTE_HIR_NODE_LITERAL &&
            (operand->as.literal.value.kind == VITTE_HIR_LITERAL_F32 ||
             operand->as.literal.value.kind == VITTE_HIR_LITERAL_F64)) {
            return vitte_ir_const_float(
                context->ir,
                expected_type,
                -operand->as.literal.value.as.f64);
        }
    }
    if (node->kind == VITTE_HIR_NODE_UNARY &&
        node->as.unary.op == VITTE_HIR_UNARY_PLUS) {
        const vitte_hir_node_t *operand = vitte_hir_get_node(
            context->hir, node->as.unary.operand);
        if (operand != NULL && operand->kind == VITTE_HIR_NODE_LITERAL &&
            (operand->as.literal.value.kind == VITTE_HIR_LITERAL_F32 ||
             operand->as.literal.value.kind == VITTE_HIR_LITERAL_F64) &&
            (type->kind == VITTE_IR_TYPE_F32 ||
             type->kind == VITTE_IR_TYPE_F64)) {
            return vitte_ir_const_float(
                context->ir, expected_type,
                operand->as.literal.value.as.f64);
        }
        if (operand != NULL && operand->kind == VITTE_HIR_NODE_LITERAL &&
            (operand->as.literal.value.kind ==
                 VITTE_HIR_LITERAL_SIGNED_INTEGER ||
             operand->as.literal.value.kind ==
                 VITTE_HIR_LITERAL_UNSIGNED_INTEGER)) {
            uint64_t bits;
            if (!vitte_ir_lower_integer_literal_fits(
                    &operand->as.literal.value, type->kind)) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            bits = operand->as.literal.value.kind ==
                    VITTE_HIR_LITERAL_SIGNED_INTEGER
                ? (uint64_t)operand->as.literal.value.as.signed_integer
                : operand->as.literal.value.as.unsigned_integer;
            return vitte_ir_const_integer(context->ir, expected_type, bits);
        }
    }
    if (node->kind == VITTE_HIR_NODE_UNARY &&
        node->as.unary.op == VITTE_HIR_UNARY_BIT_NOT &&
        vitte_ir_type_kind_is_integer(type->kind)) {
        const vitte_hir_node_t *operand = vitte_hir_get_node(
            context->hir, node->as.unary.operand);
        if (operand != NULL && operand->kind == VITTE_HIR_NODE_LITERAL &&
            (operand->as.literal.value.kind ==
                 VITTE_HIR_LITERAL_SIGNED_INTEGER ||
             operand->as.literal.value.kind ==
                 VITTE_HIR_LITERAL_UNSIGNED_INTEGER)) {
            const size_t width = vitte_ir_lower_integer_width(type->kind);
            uint64_t bits;
            uint64_t mask;
            if (width == 0u || !vitte_ir_lower_integer_literal_fits(
                    &operand->as.literal.value, type->kind)) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            bits = operand->as.literal.value.kind ==
                    VITTE_HIR_LITERAL_SIGNED_INTEGER
                ? (uint64_t)operand->as.literal.value.as.signed_integer
                : operand->as.literal.value.as.unsigned_integer;
            mask = width == 64u
                ? UINT64_MAX : (UINT64_C(1) << width) - 1u;
            return vitte_ir_const_integer(
                context->ir, expected_type, (~bits) & mask);
        }
    }
    value = vitte_ir_lower_expr(context, function, block, id);
    lowered_value = value == VITTE_IR_INVALID_ID
        ? NULL : vitte_ir_get_value(context->ir, value);
    if (lowered_value != NULL) {
        if (lowered_value->type == expected_type) {
            return value;
        }
        /* Lowering the value can grow the type table. */
        type = vitte_ir_get_type(context->ir, expected_type);
        const vitte_ir_type_t *source = vitte_ir_get_type(context->ir, lowered_value->type);
        if (source != NULL && type != NULL &&
            (vitte_ir_type_kind_is_integer(source->kind) || vitte_ir_type_kind_is_float(source->kind)) &&
            (vitte_ir_type_kind_is_integer(type->kind) || vitte_ir_type_kind_is_float(type->kind))) {
            const vitte_ir_opcode_t opcode = vitte_ir_lower_cast_opcode(source, type);
            const vitte_ir_instruction_id_t instruction = vitte_ir_build_unary(
                context->ir, opcode, context->active_block, expected_type, value,
                vitte_ir_lower_span(&node->span));
            return vitte_ir_instruction_result(context->ir, instruction);
        }
    }
    if (context->ir->last_error == VITTE_IR_ERROR_NONE) {
        context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
    }
    return VITTE_IR_INVALID_ID;
}

static vitte_ir_value_id_t
vitte_ir_lower_resolve_constant(vitte_ir_lower_context_t *context,
                                vitte_hir_symbol_id_t symbol);

static vitte_constant_kind_t
vitte_ir_lower_constant_kind_from_hir(vitte_hir_type_kind_t kind)
{
    switch (kind) {
        case VITTE_HIR_TYPE_BOOL: return VITTE_CONSTANT_KIND_BOOL;
        case VITTE_HIR_TYPE_I8: return VITTE_CONSTANT_KIND_I8;
        case VITTE_HIR_TYPE_I16: return VITTE_CONSTANT_KIND_I16;
        case VITTE_HIR_TYPE_I32: return VITTE_CONSTANT_KIND_I32;
        case VITTE_HIR_TYPE_I64: return VITTE_CONSTANT_KIND_I64;
        case VITTE_HIR_TYPE_U8: return VITTE_CONSTANT_KIND_U8;
        case VITTE_HIR_TYPE_U16: return VITTE_CONSTANT_KIND_U16;
        case VITTE_HIR_TYPE_U32: return VITTE_CONSTANT_KIND_U32;
        case VITTE_HIR_TYPE_U64: return VITTE_CONSTANT_KIND_U64;
        case VITTE_HIR_TYPE_F32: return VITTE_CONSTANT_KIND_F32;
        case VITTE_HIR_TYPE_F64: return VITTE_CONSTANT_KIND_F64;
        case VITTE_HIR_TYPE_CHAR: return VITTE_CONSTANT_KIND_CHAR;
        case VITTE_HIR_TYPE_STRING: return VITTE_CONSTANT_KIND_STRING;
        case VITTE_HIR_TYPE_POINTER:
        case VITTE_HIR_TYPE_REFERENCE:
            return VITTE_CONSTANT_KIND_NULL;
        default: return VITTE_CONSTANT_KIND_INVALID;
    }
}

static vitte_constant_kind_t
vitte_ir_lower_constant_kind_from_ir(vitte_ir_type_kind_t kind)
{
    switch (kind) {
        case VITTE_IR_TYPE_BOOL: return VITTE_CONSTANT_KIND_BOOL;
        case VITTE_IR_TYPE_I8: return VITTE_CONSTANT_KIND_I8;
        case VITTE_IR_TYPE_I16: return VITTE_CONSTANT_KIND_I16;
        case VITTE_IR_TYPE_I32: return VITTE_CONSTANT_KIND_I32;
        case VITTE_IR_TYPE_I64: return VITTE_CONSTANT_KIND_I64;
        case VITTE_IR_TYPE_U8: return VITTE_CONSTANT_KIND_U8;
        case VITTE_IR_TYPE_U16: return VITTE_CONSTANT_KIND_U16;
        case VITTE_IR_TYPE_U32: return VITTE_CONSTANT_KIND_U32;
        case VITTE_IR_TYPE_U64: return VITTE_CONSTANT_KIND_U64;
        case VITTE_IR_TYPE_F32: return VITTE_CONSTANT_KIND_F32;
        case VITTE_IR_TYPE_F64: return VITTE_CONSTANT_KIND_F64;
        case VITTE_IR_TYPE_CHAR: return VITTE_CONSTANT_KIND_CHAR;
        case VITTE_IR_TYPE_POINTER: return VITTE_CONSTANT_KIND_NULL;
        default: return VITTE_CONSTANT_KIND_INVALID;
    }
}

static int64_t
vitte_ir_lower_signed_constant(uint64_t bits, size_t width)
{
    const uint64_t mask = width == 64u
        ? UINT64_MAX : (UINT64_C(1) << width) - 1u;
    const uint64_t sign_bit = UINT64_C(1) << (width - 1u);
    uint64_t magnitude;

    bits &= mask;
    if ((bits & sign_bit) == 0u) return (int64_t)bits;
    magnitude = ((~bits) & mask) + 1u;
    if (width == 64u && magnitude == (UINT64_C(1) << 63u)) {
        return INT64_MIN;
    }
    return -(int64_t)magnitude;
}

static bool
vitte_ir_lower_constant_from_ir(vitte_ir_lower_context_t *context,
                                vitte_ir_value_id_t id,
                                vitte_constant_t *constant)
{
    const vitte_ir_value_t *value = vitte_ir_get_value(context->ir, id);
    const vitte_ir_type_t *type = value == NULL
        ? NULL : vitte_ir_get_type(context->ir, value->type);
    vitte_constant_kind_t kind;
    size_t width;

    if (value == NULL || type == NULL || constant == NULL) return false;
    memset(constant, 0, sizeof(*constant));
    kind = vitte_ir_lower_constant_kind_from_ir(type->kind);
    if (value->kind == VITTE_IR_VALUE_NULL) {
        if (type->kind != VITTE_IR_TYPE_POINTER) return false;
        constant->kind = VITTE_CONSTANT_KIND_NULL;
        return true;
    }
    if (value->kind == VITTE_IR_VALUE_CONSTANT_BOOL &&
        kind == VITTE_CONSTANT_KIND_BOOL) {
        constant->kind = kind;
        constant->as.boolean = value->bool_value;
        return true;
    }
    if (value->kind == VITTE_IR_VALUE_CONSTANT_INTEGER &&
        kind != VITTE_CONSTANT_KIND_INVALID) {
        constant->kind = kind;
        if (kind == VITTE_CONSTANT_KIND_CHAR) {
            constant->as.character = (uint32_t)value->integer_value;
            return true;
        }
        width = vitte_ir_lower_integer_width(type->kind);
        if (width == 0u) return false;
        if (vitte_ir_type_kind_is_signed_integer(type->kind)) {
            const int64_t signed_value = vitte_ir_lower_signed_constant(
                value->integer_value, width);
            switch (kind) {
                case VITTE_CONSTANT_KIND_I8: constant->as.i8 = (int8_t)signed_value; break;
                case VITTE_CONSTANT_KIND_I16: constant->as.i16 = (int16_t)signed_value; break;
                case VITTE_CONSTANT_KIND_I32: constant->as.i32 = (int32_t)signed_value; break;
                case VITTE_CONSTANT_KIND_I64: constant->as.i64 = signed_value; break;
                default: return false;
            }
        } else {
            const uint64_t unsigned_value = width == 64u
                ? value->integer_value
                : value->integer_value & ((UINT64_C(1) << width) - 1u);
            switch (kind) {
                case VITTE_CONSTANT_KIND_U8: constant->as.u8 = (uint8_t)unsigned_value; break;
                case VITTE_CONSTANT_KIND_U16: constant->as.u16 = (uint16_t)unsigned_value; break;
                case VITTE_CONSTANT_KIND_U32: constant->as.u32 = (uint32_t)unsigned_value; break;
                case VITTE_CONSTANT_KIND_U64: constant->as.u64 = unsigned_value; break;
                default: return false;
            }
        }
        return true;
    }
    if (value->kind == VITTE_IR_VALUE_CONSTANT_FLOAT &&
        (kind == VITTE_CONSTANT_KIND_F32 || kind == VITTE_CONSTANT_KIND_F64)) {
        constant->kind = kind;
        if (kind == VITTE_CONSTANT_KIND_F32) {
            constant->as.f32 = (float)value->float_value;
        } else {
            constant->as.f64 = value->float_value;
        }
        return true;
    }
    if (value->kind == VITTE_IR_VALUE_CONSTANT_STRING) {
        const vitte_ir_string_t *string = vitte_ir_get_string(
            context->ir, value->string_value);
        if (string == NULL || type->kind != VITTE_IR_TYPE_POINTER) return false;
        constant->kind = VITTE_CONSTANT_KIND_STRING;
        constant->as.string.data = string->data;
        constant->as.string.length = string->length;
        return true;
    }
    return false;
}

static vitte_constant_binary_operator_t
vitte_ir_lower_constant_binary(vitte_hir_binary_operator_t op)
{
    switch (op) {
        case VITTE_HIR_BINARY_ADD: return VITTE_CONSTANT_BINARY_ADD;
        case VITTE_HIR_BINARY_SUBTRACT: return VITTE_CONSTANT_BINARY_SUBTRACT;
        case VITTE_HIR_BINARY_MULTIPLY: return VITTE_CONSTANT_BINARY_MULTIPLY;
        case VITTE_HIR_BINARY_DIVIDE: return VITTE_CONSTANT_BINARY_DIVIDE;
        case VITTE_HIR_BINARY_REMAINDER: return VITTE_CONSTANT_BINARY_REMAINDER;
        case VITTE_HIR_BINARY_BIT_AND: return VITTE_CONSTANT_BINARY_BIT_AND;
        case VITTE_HIR_BINARY_BIT_OR: return VITTE_CONSTANT_BINARY_BIT_OR;
        case VITTE_HIR_BINARY_BIT_XOR: return VITTE_CONSTANT_BINARY_BIT_XOR;
        case VITTE_HIR_BINARY_SHIFT_LEFT: return VITTE_CONSTANT_BINARY_SHIFT_LEFT;
        case VITTE_HIR_BINARY_SHIFT_RIGHT: return VITTE_CONSTANT_BINARY_SHIFT_RIGHT;
        case VITTE_HIR_BINARY_EQUAL: return VITTE_CONSTANT_BINARY_EQUAL;
        case VITTE_HIR_BINARY_NOT_EQUAL: return VITTE_CONSTANT_BINARY_NOT_EQUAL;
        case VITTE_HIR_BINARY_LESS: return VITTE_CONSTANT_BINARY_LESS;
        case VITTE_HIR_BINARY_LESS_EQUAL: return VITTE_CONSTANT_BINARY_LESS_EQUAL;
        case VITTE_HIR_BINARY_GREATER: return VITTE_CONSTANT_BINARY_GREATER;
        case VITTE_HIR_BINARY_GREATER_EQUAL: return VITTE_CONSTANT_BINARY_GREATER_EQUAL;
        case VITTE_HIR_BINARY_AND: return VITTE_CONSTANT_BINARY_LOGICAL_AND;
        case VITTE_HIR_BINARY_OR: return VITTE_CONSTANT_BINARY_LOGICAL_OR;
        default: return VITTE_CONSTANT_BINARY_INVALID;
    }
}

static bool
vitte_ir_lower_constant_eval(vitte_ir_lower_context_t *context,
                             vitte_hir_node_id_t id,
                             vitte_hir_type_id_t expected_type,
                             size_t depth,
                             vitte_constant_t *result)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    const vitte_hir_type_t *expected_hir_type;
    vitte_constant_kind_t expected_kind;

    if (node == NULL || result == NULL) {
        context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
        return false;
    }
    if (depth >= VITTE_HIR_MAX_RECURSION_DEPTH) {
        context->ir->last_error = VITTE_IR_ERROR_LIMIT;
        return false;
    }
    if (expected_type == VITTE_HIR_INVALID_ID) expected_type = node->type;
    expected_hir_type = vitte_hir_get_type(context->hir, expected_type);
    expected_kind = expected_hir_type == NULL
        ? VITTE_CONSTANT_KIND_INVALID
        : vitte_ir_lower_constant_kind_from_hir(expected_hir_type->kind);
    if (expected_kind == VITTE_CONSTANT_KIND_INVALID) {
        context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
        return false;
    }

    if (node->kind == VITTE_HIR_NODE_LITERAL) {
        vitte_constant_t literal;
        vitte_constant_result_t conversion;
        memset(&literal, 0, sizeof(literal));
        switch (node->as.literal.value.kind) {
            case VITTE_HIR_LITERAL_BOOL:
                literal.kind = VITTE_CONSTANT_KIND_BOOL;
                literal.as.boolean = node->as.literal.value.as.boolean;
                break;
            case VITTE_HIR_LITERAL_SIGNED_INTEGER:
            case VITTE_HIR_LITERAL_UNSIGNED_INTEGER:
                if (expected_hir_type->kind == VITTE_HIR_TYPE_CHAR) {
                    int64_t character_value;
                    if (node->as.literal.value.kind ==
                        VITTE_HIR_LITERAL_UNSIGNED_INTEGER) {
                        if (node->as.literal.value.as.unsigned_integer > 0x7fu) {
                            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                            return false;
                        }
                        character_value = (int64_t)
                            node->as.literal.value.as.unsigned_integer;
                    } else {
                        character_value = node->as.literal.value.as.signed_integer;
                    }
                    if (character_value < 0 || character_value > 0x7f) {
                        context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                        return false;
                    }
                    literal.kind = VITTE_CONSTANT_KIND_CHAR;
                    literal.as.character = (uint32_t)character_value;
                } else {
                    const vitte_hir_type_t *source_type = vitte_hir_get_type(
                        context->hir, node->type);
                    const vitte_constant_kind_t source_kind = source_type == NULL
                        ? VITTE_CONSTANT_KIND_INVALID
                        : vitte_ir_lower_constant_kind_from_hir(source_type->kind);
                    literal.kind = source_kind;
                    if (literal.kind >= VITTE_CONSTANT_KIND_I8 &&
                        literal.kind <= VITTE_CONSTANT_KIND_I64) {
                        switch (literal.kind) {
                            case VITTE_CONSTANT_KIND_I8: literal.as.i8 = (int8_t)node->as.literal.value.as.signed_integer; break;
                            case VITTE_CONSTANT_KIND_I16: literal.as.i16 = (int16_t)node->as.literal.value.as.signed_integer; break;
                            case VITTE_CONSTANT_KIND_I32: literal.as.i32 = (int32_t)node->as.literal.value.as.signed_integer; break;
                            case VITTE_CONSTANT_KIND_I64: literal.as.i64 = node->as.literal.value.as.signed_integer; break;
                            default: break;
                        }
                    } else if (literal.kind >= VITTE_CONSTANT_KIND_U8 &&
                               literal.kind <= VITTE_CONSTANT_KIND_U64) {
                        const uint64_t unsigned_value =
                            node->as.literal.value.kind ==
                                VITTE_HIR_LITERAL_SIGNED_INTEGER
                            ? (uint64_t)node->as.literal.value.as.signed_integer
                            : node->as.literal.value.as.unsigned_integer;
                        switch (literal.kind) {
                            case VITTE_CONSTANT_KIND_U8: literal.as.u8 = (uint8_t)unsigned_value; break;
                            case VITTE_CONSTANT_KIND_U16: literal.as.u16 = (uint16_t)unsigned_value; break;
                            case VITTE_CONSTANT_KIND_U32: literal.as.u32 = (uint32_t)unsigned_value; break;
                            case VITTE_CONSTANT_KIND_U64: literal.as.u64 = unsigned_value; break;
                            default: break;
                        }
                    } else {
                        context->ir->last_error = VITTE_IR_ERROR_INVALID_TYPE;
                        return false;
                    }
                }
                break;
            case VITTE_HIR_LITERAL_F32:
            case VITTE_HIR_LITERAL_F64:
                literal.kind = node->as.literal.value.kind == VITTE_HIR_LITERAL_F32
                    ? VITTE_CONSTANT_KIND_F32 : VITTE_CONSTANT_KIND_F64;
                if (literal.kind == VITTE_CONSTANT_KIND_F32) {
                    literal.as.f32 = (float)node->as.literal.value.as.f64;
                } else {
                    literal.as.f64 = node->as.literal.value.as.f64;
                }
                break;
            case VITTE_HIR_LITERAL_CHAR:
                literal.kind = VITTE_CONSTANT_KIND_CHAR;
                literal.as.character = node->as.literal.value.as.character;
                break;
            case VITTE_HIR_LITERAL_STRING: {
                const vitte_hir_string_t *string = vitte_hir_get_string(
                    context->hir, node->as.literal.value.as.string);
                if (string == NULL) {
                    context->ir->last_error = VITTE_IR_ERROR_INVALID_STRING;
                    return false;
                }
                literal.kind = VITTE_CONSTANT_KIND_STRING;
                literal.as.string.data = string->data;
                literal.as.string.length = string->length;
                break;
            }
            case VITTE_HIR_LITERAL_NULL:
                literal.kind = VITTE_CONSTANT_KIND_NULL;
                break;
            default:
                context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                return false;
        }
        if (literal.kind == expected_kind) {
            *result = literal;
            return true;
        }
        conversion = vitte_constant_cast(&literal, expected_kind);
        if (conversion.status != VITTE_CONSTANT_FOLD_SUCCESS) {
            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
            return false;
        }
        *result = conversion.value;
        return true;
    }

    if (node->kind == VITTE_HIR_NODE_SYMBOL) {
        const vitte_hir_symbol_t *symbol = vitte_hir_get_symbol(
            context->hir, node->as.symbol_ref.symbol);
        vitte_ir_value_id_t value;
        if (symbol == NULL || symbol->kind != VITTE_HIR_SYMBOL_CONST) {
            context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            return false;
        }
        value = vitte_ir_lower_resolve_constant(
            context, node->as.symbol_ref.symbol);
        if (value == VITTE_IR_INVALID_ID &&
            context->ir->last_error == VITTE_IR_ERROR_CONSTANT_CYCLE) {
            vitte_ir_lower_set_error_span(context, &node->span);
        }
        if (value == VITTE_IR_INVALID_ID ||
            !vitte_ir_lower_constant_from_ir(context, value, result)) {
            if (context->ir->last_error == VITTE_IR_ERROR_NONE) {
                context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
            }
            return false;
        }
        if (result->kind != expected_kind) {
            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
            return false;
        }
        return true;
    }

    if (node->kind == VITTE_HIR_NODE_UNARY) {
        const vitte_hir_node_t *operand_node = vitte_hir_get_node(
            context->hir, node->as.unary.operand);
        vitte_constant_t operand;
        vitte_constant_result_t folded;
        vitte_constant_unary_operator_t op;
        if (operand_node == NULL || !vitte_ir_lower_constant_eval(
                context, node->as.unary.operand, operand_node->type,
                depth + 1u, &operand)) return false;
        switch (node->as.unary.op) {
            case VITTE_HIR_UNARY_PLUS: op = VITTE_CONSTANT_UNARY_PLUS; break;
            case VITTE_HIR_UNARY_NEGATE: op = VITTE_CONSTANT_UNARY_NEGATE; break;
            case VITTE_HIR_UNARY_NOT: op = VITTE_CONSTANT_UNARY_LOGICAL_NOT; break;
            case VITTE_HIR_UNARY_BIT_NOT: op = VITTE_CONSTANT_UNARY_BITWISE_NOT; break;
            default:
                context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                return false;
        }
        folded = vitte_constant_fold_unary(op, &operand);
        if (folded.status != VITTE_CONSTANT_FOLD_SUCCESS) {
            context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
            return false;
        }
        if (folded.value.kind != expected_kind) {
            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
            return false;
        }
        *result = folded.value;
        return true;
    }

    if (node->kind == VITTE_HIR_NODE_BINARY) {
        const vitte_hir_node_t *left_node = vitte_hir_get_node(
            context->hir, node->as.binary.left);
        const vitte_hir_node_t *right_node = vitte_hir_get_node(
            context->hir, node->as.binary.right);
        vitte_hir_type_id_t operand_type;
        vitte_constant_t left;
        vitte_constant_t right;
        vitte_constant_result_t folded;
        vitte_constant_binary_operator_t op =
            vitte_ir_lower_constant_binary(node->as.binary.op);
        bool is_and = node->as.binary.op == VITTE_HIR_BINARY_AND;
        bool is_or = node->as.binary.op == VITTE_HIR_BINARY_OR;

        if (left_node == NULL || right_node == NULL ||
            op == VITTE_CONSTANT_BINARY_INVALID) {
            context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            return false;
        }
        if (is_and || is_or) {
            operand_type = node->type;
        } else if (vitte_ir_lower_is_contextual_literal(left_node) &&
                   !vitte_ir_lower_is_contextual_literal(right_node)) {
            operand_type = right_node->type;
        } else if (vitte_ir_lower_is_contextual_literal(right_node)) {
            operand_type = left_node->type;
        } else {
            operand_type = left_node->type;
        }
        if (!vitte_ir_lower_constant_eval(
                context, node->as.binary.left, operand_type,
                depth + 1u, &left)) return false;
        if (is_and || is_or) {
            if (left.kind != VITTE_CONSTANT_KIND_BOOL) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return false;
            }
            if ((is_and && !left.as.boolean) || (is_or && left.as.boolean)) {
                *result = left;
                return true;
            }
        }
        if (!vitte_ir_lower_constant_eval(
                context, node->as.binary.right, operand_type,
                depth + 1u, &right)) return false;
        if (op == VITTE_CONSTANT_BINARY_ADD &&
            left.kind == VITTE_CONSTANT_KIND_STRING &&
            right.kind == VITTE_CONSTANT_KIND_STRING) {
            char *joined;
            size_t length;
            vitte_ir_string_id_t joined_id;
            const vitte_ir_string_t *joined_string;
            if (right.as.string.length > SIZE_MAX - left.as.string.length) {
                context->ir->last_error = VITTE_IR_ERROR_OVERFLOW;
                return false;
            }
            length = left.as.string.length + right.as.string.length;
            joined = (char *)malloc(length == 0u ? 1u : length);
            if (joined == NULL) {
                context->ir->last_error = VITTE_IR_ERROR_OUT_OF_MEMORY;
                return false;
            }
            if (left.as.string.length != 0u) {
                memcpy(joined, left.as.string.data,
                    left.as.string.length);
            }
            if (right.as.string.length != 0u) {
                memcpy(joined + left.as.string.length,
                    right.as.string.data, right.as.string.length);
            }
            joined_id = vitte_ir_intern_string(context->ir, joined, length);
            free(joined);
            joined_string = vitte_ir_get_string(context->ir, joined_id);
            if (joined_id == VITTE_IR_INVALID_ID || joined_string == NULL) {
                return false;
            }
            result->kind = VITTE_CONSTANT_KIND_STRING;
            result->as.string.data = joined_string->data;
            result->as.string.length = joined_string->length;
            return true;
        }
        folded = vitte_constant_fold_binary(op, &left, &right);
        if (folded.status != VITTE_CONSTANT_FOLD_SUCCESS) {
            context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
            return false;
        }
        if (folded.value.kind != expected_kind) {
            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
            return false;
        }
        *result = folded.value;
        return true;
    }

    if (node->kind == VITTE_HIR_NODE_CAST) {
        const vitte_hir_node_t *operand_node = vitte_hir_get_node(
            context->hir, node->as.cast.expression);
        const vitte_hir_type_t *destination = vitte_hir_get_type(
            context->hir, node->as.cast.destination_type);
        vitte_constant_t operand;
        vitte_constant_result_t converted;
        const vitte_constant_kind_t destination_kind = destination == NULL
            ? VITTE_CONSTANT_KIND_INVALID
            : vitte_ir_lower_constant_kind_from_hir(destination->kind);
        if (operand_node == NULL || destination_kind == VITTE_CONSTANT_KIND_INVALID ||
            !vitte_ir_lower_constant_eval(
                context, node->as.cast.expression, operand_node->type,
                depth + 1u, &operand)) return false;
        converted = vitte_constant_cast(&operand, destination_kind);
        if (converted.status != VITTE_CONSTANT_FOLD_SUCCESS ||
            converted.value.kind != expected_kind) {
            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
            return false;
        }
        *result = converted.value;
        return true;
    }

    context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
    return false;
}

static vitte_ir_value_id_t
vitte_ir_lower_constant_value(vitte_ir_lower_context_t *context,
                              vitte_hir_node_id_t id,
                              vitte_ir_type_id_t expected_type)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    vitte_constant_t folded;
    vitte_ir_type_id_t type = expected_type;
    vitte_ir_value_id_t value = VITTE_IR_INVALID_ID;
    const vitte_hir_type_t *hir_type;
    const vitte_ir_type_t *ir_type;
    vitte_constant_kind_t target_kind;

    if (node == NULL) {
        context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
        return VITTE_IR_INVALID_ID;
    }
    if (type == VITTE_IR_INVALID_ID ||
        !vitte_ir_lower_constant_eval(
            context, id, VITTE_HIR_INVALID_ID, 0u, &folded)) {
        return VITTE_IR_INVALID_ID;
    }
    ir_type = vitte_ir_get_type(context->ir, type);
    hir_type = vitte_hir_get_type(context->hir, node->type);
    target_kind = hir_type == NULL
        ? VITTE_CONSTANT_KIND_INVALID
        : vitte_ir_lower_constant_kind_from_hir(hir_type->kind);
    if (ir_type == NULL || target_kind == VITTE_CONSTANT_KIND_INVALID ||
        folded.kind != target_kind) {
        context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
        return VITTE_IR_INVALID_ID;
    }
    switch (folded.kind) {
        case VITTE_CONSTANT_KIND_BOOL:
            value = vitte_ir_const_bool(
                context->ir, type, folded.as.boolean);
            break;
        case VITTE_CONSTANT_KIND_I8: value = vitte_ir_const_integer(context->ir, type, (uint64_t)(int64_t)folded.as.i8); break;
        case VITTE_CONSTANT_KIND_I16: value = vitte_ir_const_integer(context->ir, type, (uint64_t)(int64_t)folded.as.i16); break;
        case VITTE_CONSTANT_KIND_I32: value = vitte_ir_const_integer(context->ir, type, (uint64_t)(int64_t)folded.as.i32); break;
        case VITTE_CONSTANT_KIND_I64: value = vitte_ir_const_integer(context->ir, type, (uint64_t)folded.as.i64); break;
        case VITTE_CONSTANT_KIND_U8: value = vitte_ir_const_integer(context->ir, type, folded.as.u8); break;
        case VITTE_CONSTANT_KIND_U16: value = vitte_ir_const_integer(context->ir, type, folded.as.u16); break;
        case VITTE_CONSTANT_KIND_U32: value = vitte_ir_const_integer(context->ir, type, folded.as.u32); break;
        case VITTE_CONSTANT_KIND_U64: value = vitte_ir_const_integer(context->ir, type, folded.as.u64); break;
        case VITTE_CONSTANT_KIND_F32: value = vitte_ir_const_float(context->ir, type, folded.as.f32); break;
        case VITTE_CONSTANT_KIND_F64: value = vitte_ir_const_float(context->ir, type, folded.as.f64); break;
        case VITTE_CONSTANT_KIND_CHAR: value = vitte_ir_const_integer(context->ir, type, folded.as.character); break;
        case VITTE_CONSTANT_KIND_STRING: {
            const vitte_ir_string_id_t string = vitte_ir_intern_string(
                context->ir, folded.as.string.data, folded.as.string.length);
            value = string == VITTE_IR_INVALID_ID
                ? VITTE_IR_INVALID_ID
                : vitte_ir_const_string(context->ir, type, string);
            break;
        }
        case VITTE_CONSTANT_KIND_NULL:
            value = vitte_ir_null(context->ir, type);
            break;
        default:
            context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            return VITTE_IR_INVALID_ID;
    }
    if (value != VITTE_IR_INVALID_ID && value <= context->ir->value_count) {
        context->ir->values[(size_t)(value - UINT64_C(1))].span =
            vitte_ir_lower_span(&node->span);
    }
    return value;
}

static vitte_ir_value_id_t
vitte_ir_lower_resolve_constant(vitte_ir_lower_context_t *context,
                                vitte_hir_symbol_id_t symbol)
{
    size_t index;
    const vitte_hir_symbol_t *hir_symbol;
    vitte_ir_type_id_t expected_type;
    vitte_ir_value_id_t value;

    for (index = 0u; index < context->constant_count; ++index) {
        vitte_ir_lower_constant_t *constant = &context->constants[index];
        if (constant->symbol != symbol) continue;
        if (constant->state == 2u) return constant->value;
        if (constant->state == 1u) {
            const vitte_hir_node_t *initializer = vitte_hir_get_node(
                context->hir, constant->initializer);
            context->ir->last_error = VITTE_IR_ERROR_CONSTANT_CYCLE;
            if (initializer != NULL) {
                vitte_ir_lower_set_error_span(context, &initializer->span);
            }
            return VITTE_IR_INVALID_ID;
        }
        if (context->constant_depth >= VITTE_HIR_MAX_RECURSION_DEPTH) {
            context->ir->last_error = VITTE_IR_ERROR_LIMIT;
            return VITTE_IR_INVALID_ID;
        }
        hir_symbol = vitte_hir_get_symbol(context->hir, symbol);
        if (hir_symbol == NULL || hir_symbol->kind != VITTE_HIR_SYMBOL_CONST) {
            context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
            return VITTE_IR_INVALID_ID;
        }
        expected_type = vitte_ir_lower_type(context, hir_symbol->type);
        if (expected_type == VITTE_IR_INVALID_ID) return expected_type;
        constant->state = 1u;
        ++context->constant_depth;
        value = vitte_ir_lower_constant_value(
            context, constant->initializer, expected_type);
        --context->constant_depth;
        if (value == VITTE_IR_INVALID_ID ||
            vitte_ir_get_value(context->ir, value) == NULL ||
            vitte_ir_get_value(context->ir, value)->type != expected_type ||
            !vitte_ir_lower_bind_value(context, symbol, value)) {
            constant->state = 0u;
            if (context->ir->last_error == VITTE_IR_ERROR_NONE) {
                context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
            }
            return VITTE_IR_INVALID_ID;
        }
        constant->value = value;
        constant->state = 2u;
        return value;
    }
    context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
    return VITTE_IR_INVALID_ID;
}

static bool
vitte_ir_lower_add_loop(vitte_ir_lower_context_t *context,
                        vitte_ir_block_id_t break_target,
                        vitte_ir_block_id_t continue_target)
{
    vitte_ir_lower_loop_t *loops;
    size_t capacity;
    if (context->loop_count == context->loop_capacity) {
        capacity = context->loop_capacity == 0u ? 4u : context->loop_capacity * 2u;
        if (capacity < context->loop_count + 1u ||
            capacity > SIZE_MAX / sizeof(*loops)) {
            context->ir->last_error = VITTE_IR_ERROR_OVERFLOW;
            return false;
        }
        loops = (vitte_ir_lower_loop_t *)realloc(
            context->loops, capacity * sizeof(*loops));
        if (loops == NULL) return false;
        context->loops = loops;
        context->loop_capacity = capacity;
    }
    context->loops[context->loop_count].break_target = break_target;
    context->loops[context->loop_count].continue_target = continue_target;
    ++context->loop_count;
    return true;
}

static vitte_ir_block_id_t
vitte_ir_lower_new_block(vitte_ir_lower_context_t *context,
                         vitte_ir_function_id_t function,
                         const char *name)
{
    vitte_ir_string_id_t string;
    if (name == NULL) return VITTE_IR_INVALID_ID;
    string = vitte_ir_intern_string(context->ir, name, strlen(name));
    if (string == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
    return vitte_ir_add_block(context->ir, function, string, (vitte_ir_span_t){0});
}

static vitte_ir_value_id_t
vitte_ir_lower_expr(vitte_ir_lower_context_t *context,
                    vitte_ir_function_id_t function,
                    vitte_ir_block_id_t block,
                    vitte_hir_node_id_t id);

static bool
vitte_ir_lower_member_is(const vitte_ir_lower_context_t *context,
                         vitte_hir_symbol_id_t symbol_id,
                         const char *name,
                         size_t name_length)
{
    const vitte_hir_symbol_t *symbol;
    const vitte_hir_string_t *text;

    if (context == NULL || name == NULL) return false;
    symbol = vitte_hir_get_symbol(context->hir, symbol_id);
    text = symbol == NULL
        ? NULL : vitte_hir_get_string(context->hir, symbol->name);
    return text != NULL && text->length == name_length &&
        memcmp(text->data, name, name_length) == 0;
}

static bool
vitte_ir_lower_is_string(vitte_ir_lower_context_t *context,
                         vitte_hir_node_id_t id)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    const vitte_hir_type_t *type = node == NULL
        ? NULL : vitte_hir_get_type(context->hir, node->type);
    return type != NULL && type->kind == VITTE_HIR_TYPE_STRING;
}

static bool
vitte_ir_lower_is_slice(vitte_ir_lower_context_t *context,
                        vitte_hir_node_id_t id)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    const vitte_hir_type_t *type = node == NULL
        ? NULL : vitte_hir_get_type(context->hir, node->type);
    return type != NULL && type->kind == VITTE_HIR_TYPE_SLICE;
}

static vitte_ir_value_id_t
vitte_ir_lower_string_operation(vitte_ir_lower_context_t *context,
                                vitte_ir_block_id_t block,
                                vitte_ir_opcode_t opcode,
                                vitte_ir_type_id_t result_type,
                                const vitte_ir_value_id_t *operands,
                                size_t operand_count,
                                const vitte_hir_span_t *span)
{
    vitte_ir_instruction_desc_t description;
    vitte_ir_instruction_id_t instruction;

    memset(&description, 0, sizeof(description));
    description.opcode = opcode;
    description.block = block;
    description.result_type = result_type;
    description.operands = operands;
    description.operand_count = operand_count;
    description.span = vitte_ir_lower_span(span);
    instruction = vitte_ir_add_instruction(context->ir, &description);
    return vitte_ir_instruction_result(context->ir, instruction);
}

static vitte_ir_value_id_t
vitte_ir_lower_index_address(vitte_ir_lower_context_t *context,
                             vitte_ir_function_id_t function,
                             vitte_ir_block_id_t block,
                             vitte_hir_node_id_t id);

static vitte_ir_value_id_t
vitte_ir_lower_expr_impl(vitte_ir_lower_context_t *, vitte_ir_function_id_t,
                         vitte_ir_block_id_t, vitte_hir_node_id_t);

static vitte_ir_value_id_t
vitte_ir_lower_expr(vitte_ir_lower_context_t *context,
                    vitte_ir_function_id_t function,
                    vitte_ir_block_id_t block,
                    vitte_hir_node_id_t id)
{
    vitte_ir_value_id_t value;

    if (context == NULL || context->ir == NULL) return VITTE_IR_INVALID_ID;
    if (context->expression_depth == 0u) context->active_block = block;
    if (context->expression_depth >= VITTE_HIR_MAX_RECURSION_DEPTH) {
        context->ir->last_error = VITTE_IR_ERROR_LIMIT;
        return VITTE_IR_INVALID_ID;
    }
    ++context->expression_depth;
    value = vitte_ir_lower_expr_impl(
        context, function, context->active_block, id);
    --context->expression_depth;
    return value;
}

static vitte_ir_value_id_t
vitte_ir_lower_expr_impl(vitte_ir_lower_context_t *context,
                         vitte_ir_function_id_t function,
                         vitte_ir_block_id_t block,
                         vitte_hir_node_id_t id)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    vitte_ir_type_id_t type;
    vitte_ir_value_id_t left, right, callee;
    vitte_ir_instruction_id_t instruction;
    vitte_ir_instruction_desc_t description;
    vitte_ir_value_id_t *operands;
    size_t index;
    if (node == NULL) {
        context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
        return VITTE_IR_INVALID_ID;
    }
    type = vitte_ir_lower_type(context, node->type);
    if (type == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
    switch (node->kind) {
        case VITTE_HIR_NODE_LITERAL:
            switch (node->as.literal.value.kind) {
                case VITTE_HIR_LITERAL_BOOL: return vitte_ir_const_bool(context->ir, type, node->as.literal.value.as.boolean);
                case VITTE_HIR_LITERAL_F32:
                case VITTE_HIR_LITERAL_F64: return vitte_ir_const_float(context->ir, type, node->as.literal.value.as.f64);
                case VITTE_HIR_LITERAL_STRING: {
                    const vitte_hir_string_t *string = vitte_hir_get_string(
                        context->hir, node->as.literal.value.as.string);
                    vitte_ir_string_id_t ir_string;
                    if (string == NULL) return VITTE_IR_INVALID_ID;
                    ir_string = vitte_ir_intern_string(
                        context->ir, string->data, string->length);
                    return ir_string == VITTE_IR_INVALID_ID
                        ? VITTE_IR_INVALID_ID
                        : vitte_ir_const_string(context->ir, type, ir_string);
                }
                case VITTE_HIR_LITERAL_SIGNED_INTEGER:
                    return vitte_ir_const_integer(context->ir, type,
                        (uint64_t)node->as.literal.value.as.signed_integer);
                case VITTE_HIR_LITERAL_UNSIGNED_INTEGER:
                    return vitte_ir_const_integer(context->ir, type,
                        node->as.literal.value.as.unsigned_integer);
                case VITTE_HIR_LITERAL_CHAR: return vitte_ir_const_integer(context->ir, type, node->as.literal.value.as.character);
                case VITTE_HIR_LITERAL_NULL: return vitte_ir_null(context->ir, type);
                default:
                    context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                    return VITTE_IR_INVALID_ID;
            }
        case VITTE_HIR_NODE_SYMBOL: {
            bool is_address = false;
            vitte_ir_value_id_t symbol_value = vitte_ir_lower_lookup_value(
                context, node->as.symbol_ref.symbol, &is_address);
            if (symbol_value == VITTE_IR_INVALID_ID || !is_address) {
                return symbol_value;
            }
            memset(&description, 0, sizeof(description));
            description.opcode = VITTE_IR_OP_LOAD;
            description.block = context->active_block;
            description.result_type = type;
            description.operands = &symbol_value;
            description.operand_count = 1u;
            description.span = vitte_ir_lower_span(&node->span);
            instruction = vitte_ir_add_instruction(context->ir, &description);
            return vitte_ir_instruction_result(context->ir, instruction);
        }
        case VITTE_HIR_NODE_UNARY: {
            const vitte_hir_node_t *operand = vitte_hir_get_node(context->hir, node->as.unary.operand);
            if (node->as.unary.op == VITTE_HIR_UNARY_NEGATE && operand != NULL &&
                operand->kind == VITTE_HIR_NODE_LITERAL &&
                (operand->as.literal.value.kind == VITTE_HIR_LITERAL_SIGNED_INTEGER ||
                 operand->as.literal.value.kind == VITTE_HIR_LITERAL_UNSIGNED_INTEGER)) {
                return vitte_ir_lower_expr_as(context, function, block, id, type);
            }
            left = vitte_ir_lower_expr_as(context, function, block, node->as.unary.operand, type);
            if (left == VITTE_IR_INVALID_ID) return left;
            if (node->as.unary.op == VITTE_HIR_UNARY_PLUS) return left;
            if (node->as.unary.op == VITTE_HIR_UNARY_BIT_NOT) {
                const vitte_ir_type_t *integer_type = vitte_ir_get_type(context->ir, type);
                vitte_ir_value_id_t mask;
                if (integer_type == NULL ||
                    (integer_type->kind < VITTE_IR_TYPE_I8 ||
                     integer_type->kind > VITTE_IR_TYPE_U64)) return VITTE_IR_INVALID_ID;
                mask = vitte_ir_const_integer(context->ir, type, UINT64_MAX);
                if (mask == VITTE_IR_INVALID_ID) return mask;
                instruction = vitte_ir_build_binary(context->ir, VITTE_IR_OP_XOR,
                    context->active_block, type, left, mask,
                    vitte_ir_lower_span(&node->span));
                return vitte_ir_instruction_result(context->ir, instruction);
            }
            {
                const vitte_ir_type_t *operand_type = vitte_ir_get_type(
                    context->ir, type);
                vitte_ir_opcode_t opcode = VITTE_IR_OP_INVALID;
                if (node->as.unary.op == VITTE_HIR_UNARY_NOT) {
                    opcode = VITTE_IR_OP_NOT;
                } else if (node->as.unary.op == VITTE_HIR_UNARY_NEGATE &&
                           operand_type != NULL) {
                    if (vitte_ir_type_kind_is_float(operand_type->kind)) {
                        opcode = VITTE_IR_OP_FNEG;
                    } else if (vitte_ir_type_kind_is_integer(
                                   operand_type->kind)) {
                        opcode = VITTE_IR_OP_NEG;
                    }
                }
                instruction = vitte_ir_build_unary(
                    context->ir, opcode, context->active_block, type, left,
                    vitte_ir_lower_span(&node->span));
            }
            return vitte_ir_instruction_result(context->ir, instruction);
        }
        case VITTE_HIR_NODE_BINARY: {
            const vitte_hir_node_t *left_node = vitte_hir_get_node(
                context->hir, node->as.binary.left);
            const vitte_hir_node_t *right_node = vitte_hir_get_node(
                context->hir, node->as.binary.right);
            const vitte_hir_type_t *operand_hir_type = left_node == NULL
                ? NULL : vitte_hir_get_type(context->hir, left_node->type);
            const vitte_ir_value_t *left_value;
            const vitte_ir_type_t *operand_ir_type;
            vitte_ir_type_id_t expected_type;
            bool floating = operand_hir_type != NULL &&
                (operand_hir_type->kind == VITTE_HIR_TYPE_F32 ||
                 operand_hir_type->kind == VITTE_HIR_TYPE_F64);
            bool unsigned_integer = operand_hir_type != NULL &&
                vitte_hir_type_kind_is_unsigned_integer(operand_hir_type->kind);

            if ((node->as.binary.op == VITTE_HIR_BINARY_EQUAL ||
                 node->as.binary.op == VITTE_HIR_BINARY_NOT_EQUAL ||
                 node->as.binary.op == VITTE_HIR_BINARY_LESS ||
                 node->as.binary.op == VITTE_HIR_BINARY_LESS_EQUAL ||
                 node->as.binary.op == VITTE_HIR_BINARY_GREATER ||
                 node->as.binary.op == VITTE_HIR_BINARY_GREATER_EQUAL) &&
                (vitte_ir_lower_is_string(context, node->as.binary.left) ||
                 vitte_ir_lower_is_string(context, node->as.binary.right))) {
                context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                return VITTE_IR_INVALID_ID;
            }

            if (node->as.binary.op == VITTE_HIR_BINARY_AND ||
                node->as.binary.op == VITTE_HIR_BINARY_OR) {
                const bool is_and = node->as.binary.op == VITTE_HIR_BINARY_AND;
                const vitte_ir_type_t *boolean_type = vitte_ir_get_type(
                    context->ir, type);
                const vitte_ir_value_t *left_ir_value;
                const vitte_ir_value_t *right_ir_value;
                vitte_ir_type_desc_t bool_description;
                vitte_ir_type_id_t bool_type;
                vitte_ir_block_id_t left_end;
                vitte_ir_block_id_t right_block;
                vitte_ir_block_id_t merge_block;
                vitte_ir_value_id_t short_value;
                vitte_ir_value_id_t incoming_values[2];
                vitte_ir_block_id_t incoming_blocks[2];
                vitte_ir_instruction_desc_t phi_description;

                memset(&bool_description, 0, sizeof(bool_description));
                bool_description.kind = VITTE_IR_TYPE_BOOL;
                bool_type = vitte_ir_intern_type(context->ir, &bool_description);
                if (boolean_type == NULL || boolean_type->kind != VITTE_IR_TYPE_BOOL ||
                    bool_type != type) {
                    context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                    return VITTE_IR_INVALID_ID;
                }
                left = vitte_ir_lower_expr(
                    context, function, context->active_block,
                    node->as.binary.left);
                if (left == VITTE_IR_INVALID_ID) return left;
                left_ir_value = vitte_ir_get_value(context->ir, left);
                if (left_ir_value == NULL || left_ir_value->type != bool_type) {
                    context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                    return VITTE_IR_INVALID_ID;
                }
                left_end = context->active_block;
                right_block = vitte_ir_lower_new_block(
                    context, function, "logic.rhs");
                merge_block = vitte_ir_lower_new_block(
                    context, function, "logic.merge");
                if (right_block == VITTE_IR_INVALID_ID ||
                    merge_block == VITTE_IR_INVALID_ID) {
                    return VITTE_IR_INVALID_ID;
                }
                if (vitte_ir_build_cond_br(
                        context->ir, left_end, left,
                        is_and ? right_block : merge_block,
                        is_and ? merge_block : right_block,
                        vitte_ir_lower_span(&node->span)) ==
                    VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;

                context->active_block = right_block;
                right = vitte_ir_lower_expr(
                    context, function, right_block,
                    node->as.binary.right);
                if (right == VITTE_IR_INVALID_ID) return right;
                right_ir_value = vitte_ir_get_value(context->ir, right);
                if (right_ir_value == NULL || right_ir_value->type != bool_type) {
                    context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                    return VITTE_IR_INVALID_ID;
                }
                {
                    const vitte_ir_block_t *right_end_block = vitte_ir_get_block(
                        context->ir, context->active_block);
                    if (right_end_block == NULL || right_end_block->terminated ||
                        vitte_ir_build_br(
                            context->ir, context->active_block, merge_block,
                            vitte_ir_lower_span(&node->span)) ==
                            VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
                }

                short_value = vitte_ir_const_bool(
                    context->ir, bool_type, !is_and);
                if (short_value == VITTE_IR_INVALID_ID) return short_value;
                incoming_values[0] = short_value;
                incoming_blocks[0] = left_end;
                incoming_values[1] = right;
                incoming_blocks[1] = context->active_block;
                context->active_block = merge_block;
                memset(&phi_description, 0, sizeof(phi_description));
                phi_description.opcode = VITTE_IR_OP_PHI;
                phi_description.block = merge_block;
                phi_description.result_type = bool_type;
                phi_description.span = vitte_ir_lower_span(&node->span);
                instruction = vitte_ir_add_instruction(
                    context->ir, &phi_description);
                if (instruction == VITTE_IR_INVALID_ID ||
                    !vitte_ir_phi_add_incoming(
                        context->ir, instruction, incoming_blocks[0],
                        incoming_values[0]) ||
                    !vitte_ir_phi_add_incoming(
                        context->ir, instruction, incoming_blocks[1],
                        incoming_values[1])) return VITTE_IR_INVALID_ID;
                return vitte_ir_instruction_result(context->ir, instruction);
            }

            if (node->as.binary.op == VITTE_HIR_BINARY_ADD &&
                vitte_ir_lower_is_string(context, node->as.binary.left) &&
                vitte_ir_lower_is_string(context, node->as.binary.right)) {
                vitte_ir_value_id_t string_operands[2];
                string_operands[0] = vitte_ir_lower_expr(
                    context, function, block, node->as.binary.left);
                string_operands[1] = vitte_ir_lower_expr(
                    context, function, block, node->as.binary.right);
                if (string_operands[0] == VITTE_IR_INVALID_ID ||
                    string_operands[1] == VITTE_IR_INVALID_ID) {
                    return VITTE_IR_INVALID_ID;
                }
                return vitte_ir_lower_string_operation(
                    context, context->active_block,
                    VITTE_IR_OP_STRING_CONCAT, type,
                    string_operands, 2u, &node->span);
            }

            const vitte_ir_type_t *result_type = vitte_ir_get_type(context->ir, type);
            if (result_type != NULL && (vitte_ir_type_kind_is_integer(result_type->kind) ||
                                       vitte_ir_type_kind_is_float(result_type->kind))) {
                left = vitte_ir_lower_expr_as(context, function, block, node->as.binary.left, type);
                right = node->as.binary.op == VITTE_HIR_BINARY_SHIFT_LEFT ||
                        node->as.binary.op == VITTE_HIR_BINARY_SHIFT_RIGHT
                    ? vitte_ir_lower_expr(context, function, block, node->as.binary.right)
                    : vitte_ir_lower_expr_as(context, function, block, node->as.binary.right, type);
            } else if (vitte_ir_lower_is_contextual_literal(left_node) &&
                !vitte_ir_lower_is_contextual_literal(right_node)) {
                expected_type = right_node == NULL
                    ? VITTE_IR_INVALID_ID
                    : vitte_ir_lower_type(context, right_node->type);
                left = vitte_ir_lower_expr_as(
                    context, function, block, node->as.binary.left,
                    expected_type);
                right = vitte_ir_lower_expr(
                    context, function, block, node->as.binary.right);
            } else {
                left = vitte_ir_lower_expr(
                    context, function, block, node->as.binary.left);
                left_value = left == VITTE_IR_INVALID_ID
                    ? NULL : vitte_ir_get_value(context->ir, left);
                expected_type = left_value == NULL
                    ? VITTE_IR_INVALID_ID : left_value->type;
                if (vitte_ir_lower_is_contextual_literal(right_node)) {
                    right = vitte_ir_lower_expr_as(
                        context, function, block, node->as.binary.right,
                        expected_type);
                } else {
                    right = vitte_ir_lower_expr(
                        context, function, block, node->as.binary.right);
                }
            }
            if (left == VITTE_IR_INVALID_ID || right == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
            left_value = vitte_ir_get_value(context->ir, left);
            operand_ir_type = left_value == NULL
                ? NULL : vitte_ir_get_type(context->ir, left_value->type);
            if (operand_ir_type == NULL) {
                context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
                return VITTE_IR_INVALID_ID;
            }
            floating = vitte_ir_type_kind_is_float(operand_ir_type->kind);
            unsigned_integer =
                vitte_ir_type_kind_is_unsigned_integer(operand_ir_type->kind);
            instruction = vitte_ir_build_binary(context->ir,
                vitte_ir_lower_binary(
                    node->as.binary.op, floating, unsigned_integer),
                context->active_block, type, left, right,
                vitte_ir_lower_span(&node->span));
            return vitte_ir_instruction_result(context->ir, instruction);
        }
        case VITTE_HIR_NODE_CALL: {
            const vitte_ir_value_t *callee_ir_value;
            const vitte_ir_type_t *callee_signature;
            const vitte_hir_node_t *callee_node = vitte_hir_get_node(
                context->hir, node->as.call.callee);
            if (callee_node != NULL && callee_node->kind == VITTE_HIR_NODE_MEMBER) {
                bool receiver_is_string = vitte_ir_lower_is_string(
                    context, callee_node->as.member.object);
                bool receiver_is_slice = vitte_ir_lower_is_slice(
                    context, callee_node->as.member.object);
                if (vitte_ir_lower_member_is(
                        context, callee_node->as.member.member, "len", 3u) &&
                    node->as.call.arguments.count == 0u &&
                    (receiver_is_string || receiver_is_slice)) {
                    left = vitte_ir_lower_expr(
                        context, function, block, callee_node->as.member.object);
                    if (left == VITTE_IR_INVALID_ID) return left;
                    if (receiver_is_slice) {
                        return vitte_ir_lower_string_operation(
                            context, context->active_block,
                            VITTE_IR_OP_SLICE_LENGTH, type,
                            &left, 1u, &node->span);
                    }
                    return vitte_ir_lower_string_operation(
                        context, context->active_block,
                        VITTE_IR_OP_STRING_LENGTH, type,
                        &left, 1u, &node->span);
                }
                if (vitte_ir_lower_member_is(
                        context, callee_node->as.member.member, "slice", 5u) &&
                    node->as.call.arguments.count == 2u && receiver_is_string) {
                    vitte_ir_value_id_t arguments[3];
                    arguments[0] = vitte_ir_lower_expr(
                        context, function, block, callee_node->as.member.object);
                    arguments[1] = vitte_ir_lower_expr(
                        context, function, block, node->as.call.arguments.items[0]);
                    arguments[2] = vitte_ir_lower_expr(
                        context, function, block, node->as.call.arguments.items[1]);
                    if (arguments[0] == VITTE_IR_INVALID_ID ||
                        arguments[1] == VITTE_IR_INVALID_ID ||
                        arguments[2] == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
                    return vitte_ir_lower_string_operation(
                        context, context->active_block,
                        VITTE_IR_OP_STRING_SLICE, type,
                        arguments, 3u, &node->span);
                }
            }
            callee = vitte_ir_lower_expr(context, function, block, node->as.call.callee);
            if (callee == VITTE_IR_INVALID_ID) return callee;
            callee_ir_value = vitte_ir_get_value(context->ir, callee);
            callee_signature = callee_ir_value == NULL
                ? NULL : vitte_ir_get_type(context->ir, callee_ir_value->type);
            if (callee_signature == NULL ||
                callee_signature->kind != VITTE_IR_TYPE_FUNCTION) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            if (callee_signature->return_type != type) {
                context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                return VITTE_IR_INVALID_ID;
            }
            type = callee_signature->return_type;
            if (node->as.call.arguments.count == SIZE_MAX ||
                node->as.call.arguments.count + 1u >
                    SIZE_MAX / sizeof(*operands)) {
                context->ir->last_error = VITTE_IR_ERROR_OVERFLOW;
                return VITTE_IR_INVALID_ID;
            }
            operands = (vitte_ir_value_id_t *)calloc(node->as.call.arguments.count + 1u, sizeof(*operands));
            if (operands == NULL) {
                context->ir->last_error = VITTE_IR_ERROR_OUT_OF_MEMORY;
                return VITTE_IR_INVALID_ID;
            }
            operands[0] = callee;
            for (index = 0u; index < node->as.call.arguments.count; ++index) {
                if (callee_signature != NULL &&
                    callee_signature->kind == VITTE_IR_TYPE_FUNCTION &&
                    index < callee_signature->parameter_count) {
                    operands[index + 1u] = vitte_ir_lower_expr_as(
                        context, function, block,
                        node->as.call.arguments.items[index],
                        callee_signature->parameter_types[index]);
                } else {
                    operands[index + 1u] = vitte_ir_lower_expr(
                        context, function, block,
                        node->as.call.arguments.items[index]);
                }
                if (operands[index + 1u] == VITTE_IR_INVALID_ID) { free(operands); return VITTE_IR_INVALID_ID; }
            }
            memset(&description, 0, sizeof(description)); description.opcode = VITTE_IR_OP_CALL;
            description.block = context->active_block;
            description.result_type = type; description.operands = operands;
            description.operand_count = node->as.call.arguments.count + 1u;
            description.span = vitte_ir_lower_span(&node->span);
            instruction = vitte_ir_add_instruction(context->ir, &description);
            free(operands);
            return vitte_ir_instruction_result(context->ir, instruction);
        }
        case VITTE_HIR_NODE_MEMBER:
            if (vitte_ir_lower_member_is(
                    context, node->as.member.member, "length", 6u) &&
                (vitte_ir_lower_is_string(context, node->as.member.object) ||
                 vitte_ir_lower_is_slice(context, node->as.member.object))) {
                left = vitte_ir_lower_expr(
                    context, function, block, node->as.member.object);
                if (left == VITTE_IR_INVALID_ID) return left;
                if (vitte_ir_lower_is_slice(context, node->as.member.object)) {
                    return vitte_ir_lower_string_operation(
                        context, context->active_block,
                        VITTE_IR_OP_SLICE_LENGTH, type,
                        &left, 1u, &node->span);
                }
                return vitte_ir_lower_string_operation(
                    context, context->active_block,
                    VITTE_IR_OP_STRING_LENGTH, type,
                    &left, 1u, &node->span);
            }
            return VITTE_IR_INVALID_ID;
        case VITTE_HIR_NODE_INDEX: {
            vitte_ir_value_id_t address = vitte_ir_lower_index_address(
                context, function, block, id);
            if (address == VITTE_IR_INVALID_ID) return address;
            memset(&description, 0, sizeof(description));
            description.opcode = VITTE_IR_OP_LOAD;
            description.block = context->active_block;
            description.result_type = type;
            description.operands = &address;
            description.operand_count = 1u;
            description.span = vitte_ir_lower_span(&node->span);
            instruction = vitte_ir_add_instruction(context->ir, &description);
            return vitte_ir_instruction_result(context->ir, instruction);
        }
        case VITTE_HIR_NODE_DEREF:
            left = vitte_ir_lower_expr(
                context, function, block,
                node->as.unary_expression.expression);
            if (left == VITTE_IR_INVALID_ID) return left;
            memset(&description, 0, sizeof(description));
            description.opcode = VITTE_IR_OP_LOAD;
            description.block = context->active_block;
            description.result_type = type;
            description.operands = &left;
            description.operand_count = 1u;
            description.span = vitte_ir_lower_span(&node->span);
            instruction = vitte_ir_add_instruction(context->ir, &description);
            return vitte_ir_instruction_result(context->ir, instruction);
        case VITTE_HIR_NODE_CAST: {
            const vitte_ir_value_t *source_value;
            const vitte_ir_type_t *source_type;
            vitte_ir_type_id_t destination_type = vitte_ir_lower_type(
                context, node->as.cast.destination_type);
            const vitte_ir_type_t *destination_description;
            vitte_ir_opcode_t opcode;
            left = vitte_ir_lower_expr(context, function, block, node->as.cast.expression);
            if (left == VITTE_IR_INVALID_ID ||
                destination_type == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
            source_value = vitte_ir_get_value(context->ir, left);
            source_type = source_value == NULL
                ? NULL : vitte_ir_get_type(context->ir, source_value->type);
            destination_description = vitte_ir_get_type(
                context->ir, destination_type);
            if (source_type == NULL || destination_description == NULL) {
                return VITTE_IR_INVALID_ID;
            }
            if (source_type->id == destination_description->id) return left;
            opcode = vitte_ir_lower_cast_opcode(source_type, destination_description);
            if (opcode == VITTE_IR_OP_INVALID) {
                context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                return VITTE_IR_INVALID_ID;
            }
            memset(&description, 0, sizeof(description));
            description.opcode = opcode;
            description.block = context->active_block;
            description.result_type = destination_type;
            description.operands = &left;
            description.operand_count = 1u;
            description.span = vitte_ir_lower_span(&node->span);
            instruction = vitte_ir_add_instruction(context->ir, &description);
            return vitte_ir_instruction_result(context->ir, instruction);
        }
        default:
            context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            return VITTE_IR_INVALID_ID;
    }
}

static vitte_ir_value_id_t
vitte_ir_lower_index_address(vitte_ir_lower_context_t *context,
                             vitte_ir_function_id_t function,
                             vitte_ir_block_id_t block,
                             vitte_hir_node_id_t id)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    const vitte_ir_value_t *object_value;
    const vitte_ir_type_t *object_type;
    vitte_ir_type_id_t address_type;
    vitte_ir_value_id_t operands[2];
    vitte_ir_instruction_desc_t description;
    vitte_ir_instruction_id_t instruction;
    if (node == NULL || node->kind != VITTE_HIR_NODE_INDEX) {
        return VITTE_IR_INVALID_ID;
    }
    operands[0] = vitte_ir_lower_expr(
        context, function, block, node->as.index.object);
    if (operands[0] == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
    block = context->active_block;
    operands[1] = vitte_ir_lower_expr(
        context, function, block, node->as.index.index);
    if (operands[1] == VITTE_IR_INVALID_ID) return VITTE_IR_INVALID_ID;
    block = context->active_block;
    object_value = vitte_ir_get_value(context->ir, operands[0]);
    object_type = object_value == NULL
        ? NULL : vitte_ir_get_type(context->ir, object_value->type);
    if (object_type == NULL) {
        return VITTE_IR_INVALID_ID;
    }
    if (object_type->kind == VITTE_IR_TYPE_POINTER) {
        address_type = object_value->type;
    } else if (object_type->kind == VITTE_IR_TYPE_SLICE) {
        vitte_ir_type_desc_t pointer_description;
        vitte_ir_value_id_t slice_value = operands[0];
        vitte_ir_instruction_desc_t slice_description;
        vitte_ir_instruction_id_t slice_instruction;

        memset(&pointer_description, 0, sizeof(pointer_description));
        pointer_description.kind = VITTE_IR_TYPE_POINTER;
        pointer_description.element_type = object_type->element_type;
        address_type = vitte_ir_intern_type(context->ir, &pointer_description);
        if (address_type == VITTE_IR_INVALID_ID) return address_type;

        memset(&slice_description, 0, sizeof(slice_description));
        slice_description.opcode = VITTE_IR_OP_SLICE_DATA;
        slice_description.block = context->active_block;
        slice_description.result_type = address_type;
        slice_description.operands = &slice_value;
        slice_description.operand_count = 1u;
        slice_description.span = vitte_ir_lower_span(&node->span);
        slice_instruction = vitte_ir_add_instruction(
            context->ir, &slice_description);
        operands[0] = vitte_ir_instruction_result(
            context->ir, slice_instruction);
        if (operands[0] == VITTE_IR_INVALID_ID) return operands[0];
    } else if (object_type->kind == VITTE_IR_TYPE_ARRAY) {
        vitte_ir_type_desc_t pointer_description;
        memset(&pointer_description, 0, sizeof(pointer_description));
        pointer_description.kind = VITTE_IR_TYPE_POINTER;
        pointer_description.element_type = object_type->element_type;
        address_type = vitte_ir_intern_type(context->ir, &pointer_description);
        if (address_type == VITTE_IR_INVALID_ID) return address_type;
    } else {
        return VITTE_IR_INVALID_ID;
    }
    memset(&description, 0, sizeof(description));
    description.opcode = VITTE_IR_OP_GEP;
    description.block = context->active_block;
    description.result_type = address_type;
    description.operands = operands;
    description.operand_count = 2u;
    description.span = vitte_ir_lower_span(&node->span);
    instruction = vitte_ir_add_instruction(context->ir, &description);
    return vitte_ir_instruction_result(context->ir, instruction);
}

static bool vitte_ir_lower_block(vitte_ir_lower_context_t *, vitte_ir_function_id_t,
                                 vitte_ir_block_id_t, vitte_hir_node_id_t, bool,
                                 vitte_ir_block_id_t *);
static bool vitte_ir_lower_if_statement(vitte_ir_lower_context_t *,
                                        vitte_ir_function_id_t,
                                        vitte_ir_block_id_t,
                                        vitte_hir_node_id_t,
                                        vitte_ir_block_id_t *);

static bool
vitte_ir_lower_branch(vitte_ir_lower_context_t *context,
                      vitte_ir_function_id_t function,
                      vitte_ir_block_id_t block,
                      vitte_hir_node_id_t id,
                      vitte_ir_block_id_t *fallthrough)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);

    if (node == NULL) return false;
    if (node->kind == VITTE_HIR_NODE_BLOCK) {
        return vitte_ir_lower_block(
            context, function, block, id, false, fallthrough);
    }
    if (node->kind == VITTE_HIR_NODE_IF) {
        return vitte_ir_lower_if_statement(
            context, function, block, id, fallthrough);
    }
    context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
    return false;
}

static bool
vitte_ir_lower_for_statement(vitte_ir_lower_context_t *context,
                             vitte_ir_function_id_t function,
                             vitte_ir_block_id_t block,
                             const vitte_hir_node_t *statement,
                             vitte_ir_block_id_t *fallthrough)
{
    const vitte_hir_node_t *iterator;
    const vitte_hir_node_t *pattern;
    const vitte_hir_type_t *array_type;
    vitte_ir_type_id_t array_ir_type;
    vitte_ir_type_id_t element_ir_type;
    vitte_ir_type_id_t index_ir_type;
    vitte_ir_type_desc_t pointer_description;
    vitte_ir_value_id_t array_value;
    vitte_ir_value_id_t initial_index;
    vitte_ir_value_id_t end_index;
    vitte_ir_value_id_t index_value;
    vitte_ir_value_id_t condition;
    vitte_ir_value_id_t element_address;
    vitte_ir_value_id_t element_value;
    vitte_ir_value_id_t next_index;
    vitte_ir_instruction_desc_t instruction_description;
    vitte_ir_instruction_id_t phi_instruction;
    vitte_ir_instruction_id_t instruction;
    vitte_ir_block_id_t condition_block;
    vitte_ir_block_id_t body_block;
    vitte_ir_block_id_t increment_block;
    vitte_ir_block_id_t exit_block;
    vitte_ir_block_id_t body_end;
    vitte_ir_value_id_t gep_operands[2];
    vitte_ir_span_t span;

    if (statement == NULL || statement->kind != VITTE_HIR_NODE_FOR ||
        fallthrough == NULL) return false;
    iterator = vitte_hir_get_node(context->hir, statement->as.for_stmt.iterator);
    pattern = vitte_hir_get_node(context->hir, statement->as.for_stmt.pattern);
    array_type = iterator == NULL
        ? NULL : vitte_hir_get_type(context->hir, iterator->type);
    if (array_type == NULL || array_type->kind != VITTE_HIR_TYPE_ARRAY ||
        pattern == NULL || pattern->kind != VITTE_HIR_NODE_PATTERN_BINDING) {
        return false;
    }

    array_ir_type = vitte_ir_lower_type(context, iterator->type);
    element_ir_type = vitte_ir_lower_type(context, array_type->element_type);
    index_ir_type = vitte_ir_lower_default_type(context);
    array_value = vitte_ir_lower_expr(
        context, function, block, statement->as.for_stmt.iterator);
    block = context->active_block;
    if (array_ir_type == VITTE_IR_INVALID_ID ||
        element_ir_type == VITTE_IR_INVALID_ID ||
        index_ir_type == VITTE_IR_INVALID_ID ||
        array_value == VITTE_IR_INVALID_ID) return false;

    condition_block = vitte_ir_lower_new_block(context, function, "for.cond");
    body_block = vitte_ir_lower_new_block(context, function, "for.body");
    increment_block = vitte_ir_lower_new_block(context, function, "for.increment");
    exit_block = vitte_ir_lower_new_block(context, function, "for.exit");
    if (condition_block == VITTE_IR_INVALID_ID ||
        body_block == VITTE_IR_INVALID_ID ||
        increment_block == VITTE_IR_INVALID_ID ||
        exit_block == VITTE_IR_INVALID_ID) return false;
    span = vitte_ir_lower_span(&statement->span);
    initial_index = vitte_ir_const_integer(context->ir, index_ir_type, 0u);
    end_index = vitte_ir_const_integer(
        context->ir, index_ir_type, (uint64_t)array_type->array_length);
    if (initial_index == VITTE_IR_INVALID_ID ||
        end_index == VITTE_IR_INVALID_ID ||
        vitte_ir_build_br(context->ir, block, condition_block, span) ==
            VITTE_IR_INVALID_ID) return false;

    memset(&instruction_description, 0, sizeof(instruction_description));
    instruction_description.opcode = VITTE_IR_OP_PHI;
    instruction_description.block = condition_block;
    instruction_description.result_type = index_ir_type;
    instruction_description.span = span;
    phi_instruction = vitte_ir_add_instruction(
        context->ir, &instruction_description);
    index_value = vitte_ir_instruction_result(context->ir, phi_instruction);
    if (index_value == VITTE_IR_INVALID_ID ||
        !vitte_ir_phi_add_incoming(
            context->ir, phi_instruction, block, initial_index)) return false;
    instruction = vitte_ir_build_binary(
        context->ir, VITTE_IR_OP_ICMP_ULT, condition_block,
        vitte_ir_intern_type(context->ir, &(vitte_ir_type_desc_t){
            .kind = VITTE_IR_TYPE_BOOL
        }), index_value, end_index, span);
    condition = vitte_ir_instruction_result(context->ir, instruction);
    if (condition == VITTE_IR_INVALID_ID ||
        vitte_ir_build_cond_br(
            context->ir, condition_block, condition,
            body_block, exit_block, span) == VITTE_IR_INVALID_ID) return false;

    memset(&pointer_description, 0, sizeof(pointer_description));
    pointer_description.kind = VITTE_IR_TYPE_POINTER;
    pointer_description.element_type = element_ir_type;
    gep_operands[0] = array_value;
    gep_operands[1] = index_value;
    memset(&instruction_description, 0, sizeof(instruction_description));
    instruction_description.opcode = VITTE_IR_OP_GEP;
    instruction_description.block = body_block;
    instruction_description.result_type =
        vitte_ir_intern_type(context->ir, &pointer_description);
    instruction_description.operands = gep_operands;
    instruction_description.operand_count = 2u;
    instruction_description.span = span;
    instruction = vitte_ir_add_instruction(
        context->ir, &instruction_description);
    element_address = vitte_ir_instruction_result(context->ir, instruction);
    if (element_address == VITTE_IR_INVALID_ID) return false;
    memset(&instruction_description, 0, sizeof(instruction_description));
    instruction_description.opcode = VITTE_IR_OP_LOAD;
    instruction_description.block = body_block;
    instruction_description.result_type = element_ir_type;
    instruction_description.operands = &element_address;
    instruction_description.operand_count = 1u;
    instruction_description.span = span;
    instruction = vitte_ir_add_instruction(
        context->ir, &instruction_description);
    element_value = vitte_ir_instruction_result(context->ir, instruction);
    if (element_value == VITTE_IR_INVALID_ID ||
        !vitte_ir_lower_bind_value(
            context, pattern->as.binding_pattern.symbol, element_value) ||
        !vitte_ir_lower_add_loop(context, exit_block, increment_block)) {
        return false;
    }

    body_end = body_block;
    if (!vitte_ir_lower_block(
            context, function, body_block, statement->as.for_stmt.body, false,
            &body_end)) return false;
    --context->loop_count;
    if (!vitte_ir_get_block(context->ir, body_end)->terminated &&
        vitte_ir_build_br(context->ir, body_end, increment_block, span) ==
            VITTE_IR_INVALID_ID) return false;

    next_index = vitte_ir_instruction_result(
        context->ir,
        vitte_ir_build_binary(
            context->ir, VITTE_IR_OP_ADD, increment_block, index_ir_type,
            index_value, vitte_ir_const_integer(context->ir, index_ir_type, 1u),
            span));
    if (next_index == VITTE_IR_INVALID_ID ||
        !vitte_ir_phi_add_incoming(
            context->ir, phi_instruction, increment_block, next_index) ||
        vitte_ir_build_br(
            context->ir, increment_block, condition_block, span) ==
            VITTE_IR_INVALID_ID) return false;
    *fallthrough = exit_block;
    return true;
}

static bool
vitte_ir_lower_if_statement(vitte_ir_lower_context_t *context,
                            vitte_ir_function_id_t function,
                            vitte_ir_block_id_t block,
                            vitte_hir_node_id_t id,
                            vitte_ir_block_id_t *fallthrough)
{
    const vitte_hir_node_t *statement = vitte_hir_get_node(context->hir, id);
    const vitte_hir_node_t *condition_node;
    const vitte_hir_type_t *condition_hir_type;
    vitte_ir_type_id_t bool_type;
    vitte_ir_block_id_t then_block;
    vitte_ir_block_id_t else_block;
    vitte_ir_block_id_t merge_block;
    vitte_ir_block_id_t then_end;
    vitte_ir_block_id_t else_end;
    vitte_ir_value_id_t condition;

    if (statement == NULL || statement->kind != VITTE_HIR_NODE_IF ||
        fallthrough == NULL) return false;
    then_block = vitte_ir_lower_new_block(context, function, "if.then");
    else_block = vitte_ir_lower_new_block(context, function, "if.else");
    merge_block = vitte_ir_lower_new_block(context, function, "if.merge");
    if (then_block == VITTE_IR_INVALID_ID ||
        else_block == VITTE_IR_INVALID_ID ||
        merge_block == VITTE_IR_INVALID_ID) return false;
    condition_node = vitte_hir_get_node(
        context->hir, statement->as.if_expr.condition);
    condition_hir_type = condition_node == NULL ? NULL : vitte_hir_get_type(
        context->hir, condition_node->type);
    bool_type = vitte_ir_lower_bool_type(context);
    if (condition_hir_type == NULL ||
        condition_hir_type->kind != VITTE_HIR_TYPE_BOOL ||
        bool_type == VITTE_IR_INVALID_ID) {
        context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
        return false;
    }
    condition = vitte_ir_lower_expr_as(
        context, function, block, statement->as.if_expr.condition, bool_type);
    if (condition != VITTE_IR_INVALID_ID) {
        const vitte_ir_value_t *condition_value = vitte_ir_get_value(
            context->ir, condition);
        if (condition_value == NULL || condition_value->type != bool_type) {
            context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
            return false;
        }
    }
    block = context->active_block;
    if (condition == VITTE_IR_INVALID_ID ||
        vitte_ir_build_cond_br(
            context->ir, block, condition, then_block, else_block,
            vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) {
        return false;
    }

    then_end = then_block;
    if (!vitte_ir_lower_branch(
            context, function, then_block,
            statement->as.if_expr.then_branch, &then_end)) return false;
    if (!vitte_ir_get_block(context->ir, then_end)->terminated &&
        vitte_ir_build_br(
            context->ir, then_end, merge_block,
            vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) {
        return false;
    }

    else_end = else_block;
    if (statement->as.if_expr.else_branch != VITTE_HIR_INVALID_ID &&
        !vitte_ir_lower_branch(
            context, function, else_block,
            statement->as.if_expr.else_branch, &else_end)) return false;
    if (!vitte_ir_get_block(context->ir, else_end)->terminated &&
        vitte_ir_build_br(
            context->ir, else_end, merge_block,
            vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) {
        return false;
    }

    if (vitte_ir_get_block(context->ir, merge_block)->predecessor_count == 0u &&
        vitte_ir_build_unreachable(
            context->ir, merge_block,
            vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) {
        return false;
    }

    *fallthrough = merge_block;
    return true;
}

static bool
vitte_ir_lower_block(vitte_ir_lower_context_t *context,
                     vitte_ir_function_id_t function,
                     vitte_ir_block_id_t block,
                     vitte_hir_node_id_t id,
                     bool return_tail,
                     vitte_ir_block_id_t *fallthrough)
{
    const vitte_hir_node_t *node = vitte_hir_get_node(context->hir, id);
    size_t index;
    vitte_ir_block_id_t current = block;
    if (node == NULL || node->kind != VITTE_HIR_NODE_BLOCK || fallthrough == NULL) return false;
    for (index = 0u; index < node->as.block.statements.count; ++index) {
        const vitte_hir_node_t *statement = vitte_hir_get_node(context->hir,
            node->as.block.statements.items[index]);
        vitte_ir_value_id_t value;
        if (statement == NULL) return false;
        switch (statement->kind) {
            case VITTE_HIR_NODE_RETURN: {
                const vitte_ir_function_t *current_function =
                    vitte_ir_get_function(context->ir, function);
                const vitte_ir_type_t *signature = current_function == NULL
                    ? NULL : vitte_ir_get_type(context->ir, current_function->type);
                const vitte_ir_type_t *return_type = signature == NULL
                    ? NULL : vitte_ir_get_type(context->ir, signature->return_type);
                if (signature == NULL ||
                    signature->kind != VITTE_IR_TYPE_FUNCTION ||
                    return_type == NULL) {
                    context->ir->last_error = VITTE_IR_ERROR_INVALID_FUNCTION;
                    return false;
                }
                if (statement->as.return_stmt.value != VITTE_HIR_INVALID_ID) {
                    if (return_type->kind == VITTE_IR_TYPE_VOID) {
                        context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                        return false;
                    }
                    value = vitte_ir_lower_expr_as(
                        context, function, current,
                        statement->as.return_stmt.value,
                        signature->return_type);
                    current = context->active_block;
                    if (value == VITTE_IR_INVALID_ID) return false;
                } else {
                    value = VITTE_IR_INVALID_ID;
                    if (return_type->kind != VITTE_IR_TYPE_VOID) {
                        context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                        return false;
                    }
                }
                if (vitte_ir_build_return(
                        context->ir, current, value,
                        vitte_ir_lower_span(&statement->span)) ==
                    VITTE_IR_INVALID_ID) return false;
                break;
            }
            case VITTE_HIR_NODE_LET:
                {
                    vitte_ir_type_id_t local_type = vitte_ir_lower_type(
                        context, statement->as.let_stmt.declared_type);
                    vitte_ir_value_id_t address;
                    if (local_type == VITTE_IR_INVALID_ID) return false;
                    address = vitte_ir_lower_alloca(
                        context, current, local_type, &statement->span);
                    if (address == VITTE_IR_INVALID_ID) return false;
                    if (statement->as.let_stmt.initializer != VITTE_HIR_INVALID_ID) {
                        value = vitte_ir_lower_expr_as(
                            context, function, current,
                            statement->as.let_stmt.initializer, local_type);
                        current = context->active_block;
                        if (value == VITTE_IR_INVALID_ID ||
                            !vitte_ir_lower_store(context, current, address,
                                value, &statement->span)) return false;
                    }
                    if (!vitte_ir_lower_bind_address(
                            context, statement->as.let_stmt.symbol, address)) {
                        return false;
                    }
                }
                break;
            case VITTE_HIR_NODE_EXPR_STMT:
                if (vitte_ir_lower_expr(context, function, current, statement->as.expression_statement.expression) == VITTE_IR_INVALID_ID) return false;
                current = context->active_block;
                break;
            case VITTE_HIR_NODE_ASSIGN:
                {
                    const vitte_hir_node_t *target = vitte_hir_get_node(
                        context->hir, statement->as.assignment.target);
                    if (target == NULL) return false;
                    if (target->kind == VITTE_HIR_NODE_SYMBOL) {
                        bool is_address = false;
                        vitte_ir_type_id_t assigned_type = vitte_ir_lower_type(
                            context, target->type);
                        vitte_ir_value_id_t address = vitte_ir_lower_lookup_value(
                            context, target->as.symbol_ref.symbol, &is_address);
                        if (assigned_type == VITTE_IR_INVALID_ID ||
                            address == VITTE_IR_INVALID_ID || !is_address) {
                            context->ir->last_error = VITTE_IR_ERROR_INVALID_VALUE;
                            return false;
                        }
                        value = vitte_ir_lower_expr_as(
                            context, function, current,
                            statement->as.assignment.value, assigned_type);
                        current = context->active_block;
                        if (value == VITTE_IR_INVALID_ID ||
                            !vitte_ir_lower_store(context, current, address,
                                value, &statement->span)) return false;
                    } else if (target->kind == VITTE_HIR_NODE_DEREF) {
                        vitte_ir_instruction_desc_t description;
                        vitte_ir_value_id_t store_operands[2];
                        const vitte_hir_node_t *assigned = vitte_hir_get_node(
                            context->hir, statement->as.assignment.value);
                        const vitte_hir_type_t *target_type = vitte_hir_get_type(
                            context->hir, target->type);
                        vitte_ir_type_id_t assigned_type = vitte_ir_lower_type(
                            context, target->type);
                        if (assigned_type == VITTE_IR_INVALID_ID) return false;

                        store_operands[0] = vitte_ir_lower_expr(
                            context, function, current,
                            target->as.unary_expression.expression);
                        current = context->active_block;
                        if (store_operands[0] == VITTE_IR_INVALID_ID) return false;
                        if (assigned != NULL &&
                            assigned->kind == VITTE_HIR_NODE_BINARY &&
                            assigned->as.binary.left == target->id) {
                            vitte_ir_instruction_id_t load_instruction;
                            vitte_ir_value_id_t loaded;
                            vitte_ir_value_id_t right;
                            bool floating = target_type != NULL &&
                                (target_type->kind == VITTE_HIR_TYPE_F32 ||
                                 target_type->kind == VITTE_HIR_TYPE_F64);
                            bool unsigned_integer = target_type != NULL &&
                                vitte_hir_type_kind_is_unsigned_integer(
                                    target_type->kind);
                            memset(&description, 0, sizeof(description));
                            description.opcode = VITTE_IR_OP_LOAD;
                            description.block = current;
                            description.result_type = assigned_type;
                            description.operands = &store_operands[0];
                            description.operand_count = 1u;
                            description.span = vitte_ir_lower_span(&target->span);
                            load_instruction = vitte_ir_add_instruction(
                                context->ir, &description);
                            loaded = vitte_ir_instruction_result(
                                context->ir, load_instruction);
                            right = assigned->as.binary.op == VITTE_HIR_BINARY_SHIFT_LEFT ||
                                    assigned->as.binary.op == VITTE_HIR_BINARY_SHIFT_RIGHT
                                ? vitte_ir_lower_expr(context, function, current, assigned->as.binary.right)
                                : vitte_ir_lower_expr_as(context, function, current,
                                      assigned->as.binary.right, assigned_type);
                            current = context->active_block;
                            if (loaded == VITTE_IR_INVALID_ID ||
                                right == VITTE_IR_INVALID_ID) return false;
                            load_instruction = vitte_ir_build_binary(
                                context->ir,
                                vitte_ir_lower_binary(
                                    assigned->as.binary.op, floating,
                                    unsigned_integer),
                                current, assigned_type, loaded, right,
                                vitte_ir_lower_span(&assigned->span));
                            store_operands[1] = vitte_ir_instruction_result(
                                context->ir, load_instruction);
                        } else {
                            store_operands[1] = vitte_ir_lower_expr_as(
                                context, function, current,
                                statement->as.assignment.value, assigned_type);
                            current = context->active_block;
                        }
                        if (store_operands[0] == VITTE_IR_INVALID_ID ||
                            store_operands[1] == VITTE_IR_INVALID_ID) {
                            return false;
                        }
                        if (!vitte_ir_lower_store(
                                context, current, store_operands[0],
                                store_operands[1], &statement->span)) return false;
                    } else if (target->kind == VITTE_HIR_NODE_INDEX) {
                        vitte_ir_instruction_desc_t description;
                        vitte_ir_instruction_id_t instruction;
                        vitte_ir_value_id_t address = vitte_ir_lower_index_address(
                            context, function, current, target->id);
                        const vitte_hir_node_t *assigned = vitte_hir_get_node(
                            context->hir, statement->as.assignment.value);
                        const vitte_hir_type_t *target_type = vitte_hir_get_type(
                            context->hir, target->type);
                        vitte_ir_type_id_t element_type = vitte_ir_lower_type(
                            context, target->type);
                        if (address == VITTE_IR_INVALID_ID ||
                            element_type == VITTE_IR_INVALID_ID) return false;
                        current = context->active_block;
                        if (assigned != NULL &&
                            assigned->kind == VITTE_HIR_NODE_BINARY &&
                            assigned->as.binary.left == target->id) {
                            vitte_ir_value_id_t loaded;
                            vitte_ir_value_id_t right;
                            bool floating = target_type != NULL &&
                                (target_type->kind == VITTE_HIR_TYPE_F32 ||
                                 target_type->kind == VITTE_HIR_TYPE_F64);
                            bool unsigned_integer = target_type != NULL &&
                                vitte_hir_type_kind_is_unsigned_integer(target_type->kind);
                            memset(&description, 0, sizeof(description));
                            description.opcode = VITTE_IR_OP_LOAD;
                            description.block = current;
                            description.result_type = element_type;
                            description.operands = &address;
                            description.operand_count = 1u;
                            description.span = vitte_ir_lower_span(&target->span);
                            instruction = vitte_ir_add_instruction(
                                context->ir, &description);
                            loaded = vitte_ir_instruction_result(
                                context->ir, instruction);
                            right = assigned->as.binary.op == VITTE_HIR_BINARY_SHIFT_LEFT ||
                                    assigned->as.binary.op == VITTE_HIR_BINARY_SHIFT_RIGHT
                                ? vitte_ir_lower_expr(context, function, current, assigned->as.binary.right)
                                : vitte_ir_lower_expr_as(context, function, current,
                                      assigned->as.binary.right, element_type);
                            current = context->active_block;
                            if (loaded == VITTE_IR_INVALID_ID ||
                                right == VITTE_IR_INVALID_ID) return false;
                            instruction = vitte_ir_build_binary(
                                context->ir,
                                vitte_ir_lower_binary(
                                    assigned->as.binary.op, floating,
                                    unsigned_integer),
                                current, element_type, loaded, right,
                                vitte_ir_lower_span(&assigned->span));
                            value = vitte_ir_instruction_result(
                                context->ir, instruction);
                        } else {
                            value = vitte_ir_lower_expr_as(
                                context, function, current,
                                statement->as.assignment.value, element_type);
                            current = context->active_block;
                        }
                        if (value == VITTE_IR_INVALID_ID) return false;
                        {
                            vitte_ir_value_id_t store_operands[2];
                            store_operands[0] = address;
                            store_operands[1] = value;
                            memset(&description, 0, sizeof(description));
                            description.opcode = VITTE_IR_OP_STORE;
                            description.block = current;
                            description.operands = store_operands;
                            description.operand_count = 2u;
                            description.span = vitte_ir_lower_span(&statement->span);
                            if (vitte_ir_add_instruction(
                                    context->ir, &description) == VITTE_IR_INVALID_ID) {
                                return false;
                            }
                        }
                    } else {
                        return false;
                    }
                }
                break;
            case VITTE_HIR_NODE_BLOCK:
                if (!vitte_ir_lower_block(context, function, current,
                    statement->id, false, &current)) return false;
                break;
            case VITTE_HIR_NODE_IF:
                if (!vitte_ir_lower_if_statement(
                        context, function, current, statement->id, &current)) {
                    return false;
                }
                break;
            case VITTE_HIR_NODE_WHILE: {
                vitte_ir_block_id_t condition_block = vitte_ir_lower_new_block(context, function, "while.cond");
                vitte_ir_block_id_t body_block = vitte_ir_lower_new_block(context, function, "while.body");
                vitte_ir_block_id_t exit_block = vitte_ir_lower_new_block(context, function, "while.exit");
                vitte_ir_value_id_t condition;
                const vitte_hir_node_t *condition_node = vitte_hir_get_node(
                    context->hir, statement->as.while_stmt.condition);
                const vitte_hir_type_t *condition_hir_type = condition_node == NULL
                    ? NULL : vitte_hir_get_type(context->hir, condition_node->type);
                vitte_ir_type_id_t bool_type = vitte_ir_lower_bool_type(context);
                vitte_ir_block_id_t body_end = body_block;
                if (condition_hir_type == NULL ||
                    condition_hir_type->kind != VITTE_HIR_TYPE_BOOL ||
                    bool_type == VITTE_IR_INVALID_ID) {
                    context->ir->last_error = VITTE_IR_ERROR_TYPE_MISMATCH;
                    return false;
                }
                if (condition_block == VITTE_IR_INVALID_ID || body_block == VITTE_IR_INVALID_ID ||
                    exit_block == VITTE_IR_INVALID_ID ||
                    vitte_ir_build_br(context->ir, current, condition_block,
                        vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) return false;
                condition = vitte_ir_lower_expr_as(context, function,
                    condition_block, statement->as.while_stmt.condition,
                    bool_type);
                condition_block = context->active_block;
                if (condition == VITTE_IR_INVALID_ID ||
                    vitte_ir_get_value(context->ir, condition) == NULL ||
                    vitte_ir_get_value(context->ir, condition)->type != bool_type ||
                    vitte_ir_build_cond_br(context->ir, condition_block, condition,
                        body_block, exit_block, vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID ||
                    !vitte_ir_lower_add_loop(context, exit_block, condition_block) ||
                    !vitte_ir_lower_block(context, function, body_block,
                        statement->as.while_stmt.body, false, &body_end)) return false;
                --context->loop_count;
                if (!vitte_ir_get_block(context->ir, body_end)->terminated &&
                    vitte_ir_build_br(context->ir, body_end, condition_block,
                        vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) return false;
                current = exit_block;
                break;
            }
            case VITTE_HIR_NODE_LOOP: {
                vitte_ir_block_id_t body_block = vitte_ir_lower_new_block(context, function, "loop.body");
                vitte_ir_block_id_t exit_block = vitte_ir_lower_new_block(context, function, "loop.exit");
                vitte_ir_block_id_t body_end = body_block;
                if (body_block == VITTE_IR_INVALID_ID || exit_block == VITTE_IR_INVALID_ID ||
                    vitte_ir_build_br(context->ir, current, body_block,
                        vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID ||
                    !vitte_ir_lower_add_loop(context, exit_block, body_block) ||
                    !vitte_ir_lower_block(context, function, body_block,
                        statement->as.loop_stmt.body, false, &body_end)) return false;
                --context->loop_count;
                if (!vitte_ir_get_block(context->ir, body_end)->terminated &&
                    vitte_ir_build_br(context->ir, body_end, body_block,
                        vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) return false;
                if (vitte_ir_get_block(context->ir, exit_block)->predecessor_count == 0u &&
                    vitte_ir_build_unreachable(context->ir, exit_block,
                        vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) return false;
                current = exit_block;
                break;
            }
            case VITTE_HIR_NODE_FOR:
                if (!vitte_ir_lower_for_statement(
                        context, function, current, statement, &current)) {
                    return false;
                }
                break;
            case VITTE_HIR_NODE_BREAK:
            case VITTE_HIR_NODE_CONTINUE:
                if (statement->kind == VITTE_HIR_NODE_BREAK &&
                    statement->as.break_stmt.value != VITTE_HIR_INVALID_ID) {
                    context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                    return false;
                }
                if (context->loop_count == 0u ||
                    vitte_ir_build_br(context->ir, current,
                        statement->kind == VITTE_HIR_NODE_BREAK ?
                            context->loops[context->loop_count - 1u].break_target :
                            context->loops[context->loop_count - 1u].continue_target,
                        vitte_ir_lower_span(&statement->span)) == VITTE_IR_INVALID_ID) return false;
                break;
            default:
                context->ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
                return false;
        }
        if (vitte_ir_get_block(context->ir, current)->terminated) break;
    }
    if (!vitte_ir_get_block(context->ir, current)->terminated &&
        node->as.block.tail != VITTE_HIR_INVALID_ID) {
        if (return_tail) {
            const vitte_ir_function_t *current_function =
                vitte_ir_get_function(context->ir, function);
            const vitte_ir_type_t *signature = current_function == NULL
                ? NULL : vitte_ir_get_type(
                    context->ir, current_function->type);
            const vitte_ir_type_t *return_type = signature == NULL
                ? NULL : vitte_ir_get_type(
                    context->ir, signature->return_type);
            vitte_ir_value_id_t tail_value;
            if (return_type == NULL ||
                signature->kind != VITTE_IR_TYPE_FUNCTION) {
                context->ir->last_error = VITTE_IR_ERROR_INVALID_FUNCTION;
                return false;
            }
            if (return_type->kind == VITTE_IR_TYPE_VOID) {
                if (vitte_ir_lower_expr(
                        context, function, current,
                        node->as.block.tail) == VITTE_IR_INVALID_ID) {
                    return false;
                }
                current = context->active_block;
                tail_value = VITTE_IR_INVALID_ID;
            } else {
                tail_value = vitte_ir_lower_expr_as(
                    context, function, current, node->as.block.tail,
                    signature->return_type);
                current = context->active_block;
                if (tail_value == VITTE_IR_INVALID_ID) return false;
            }
            if (vitte_ir_build_return(
                    context->ir, current, tail_value,
                    vitte_ir_lower_span(&node->span)) ==
                VITTE_IR_INVALID_ID) return false;
        } else {
            if (vitte_ir_lower_expr(
                    context, function, current,
                    node->as.block.tail) == VITTE_IR_INVALID_ID) return false;
            current = context->active_block;
        }
    }
    *fallthrough = current;
    return true;
}

bool
vitte_ir_lower_hir(vitte_ir_context_t *ir, const vitte_hir_t *hir)
{
    vitte_ir_lower_context_t context;
    const vitte_hir_node_t *module;
    size_t index, function_capacity = 0u;
    if (ir == NULL || hir == NULL || !vitte_hir_is_valid(hir) ||
        hir->state != VITTE_HIR_STATE_VALIDATED || !vitte_ir_is_valid(ir) ||
        ir->state != VITTE_IR_STATE_BUILDING || hir->roots.count == 0u) {
        if (ir != NULL && vitte_ir_is_valid(ir)) {
            ir->last_error = VITTE_IR_ERROR_INVALID_ARGUMENT;
            if (ir->state == VITTE_IR_STATE_BUILDING) {
                ir->state = VITTE_IR_STATE_FAILED;
            }
        }
        return false;
    }
    ir->last_error = VITTE_IR_ERROR_NONE;
    ir->last_error_invariant = VITTE_IR_INVARIANT_NONE;
    memset(&ir->last_error_span, 0, sizeof(ir->last_error_span));
    ir->last_error_instruction = VITTE_IR_INVALID_ID;
    ir->last_error_block = VITTE_IR_INVALID_ID;
    ir->last_error_function = VITTE_IR_INVALID_ID;
    ir->last_error_opcode = VITTE_IR_OP_INVALID;
    ir->last_error_value = VITTE_IR_INVALID_ID;
    ir->last_error_type = VITTE_IR_INVALID_ID;
    memset(&context, 0, sizeof(context)); context.ir = ir; context.hir = hir;
    if (hir->type_count > SIZE_MAX / sizeof(*context.types)) {
        ir->last_error = VITTE_IR_ERROR_OVERFLOW;
        goto failure;
    }
    context.type_count = hir->type_count; context.types = (vitte_ir_type_id_t *)calloc(hir->type_count, sizeof(*context.types));
    if (hir->type_count != 0u && context.types == NULL) goto failure;
    module = vitte_hir_get_node(hir, hir->roots.items[0]);
    if (module == NULL || module->kind != VITTE_HIR_NODE_MODULE) goto failure;
    for (index = 0u; index < module->as.module.items.count; ++index) {
        const vitte_hir_node_t *item = vitte_hir_get_node(
            hir, module->as.module.items.items[index]);
        if (item == NULL) {
            ir->last_error = VITTE_IR_ERROR_CORRUPTION;
            goto failure;
        }
        if (item->kind == VITTE_HIR_NODE_CONST_DECL) {
            ++context.constant_count;
        } else if (item->kind == VITTE_HIR_NODE_STATIC_DECL) {
            ir->last_error = VITTE_IR_ERROR_UNSUPPORTED;
            goto failure;
        }
    }
    if (context.constant_count >
        SIZE_MAX / sizeof(*context.constants)) {
        ir->last_error = VITTE_IR_ERROR_OVERFLOW;
        goto failure;
    }
    context.constants = (vitte_ir_lower_constant_t *)calloc(
        context.constant_count, sizeof(*context.constants));
    if (context.constant_count != 0u && context.constants == NULL) goto failure;
    for (index = 0u; index < module->as.module.items.count; ++index) {
        const vitte_hir_node_t *item = vitte_hir_get_node(
            hir, module->as.module.items.items[index]);
        if (item->kind == VITTE_HIR_NODE_CONST_DECL) {
            size_t constant_index = 0u;
            vitte_ir_lower_constant_t *constant;
            while (constant_index < context.constant_count &&
                   context.constants[constant_index].symbol !=
                       VITTE_HIR_INVALID_ID) {
                ++constant_index;
            }
            if (constant_index >= context.constant_count) {
                ir->last_error = VITTE_IR_ERROR_CORRUPTION;
                goto failure;
            }
            constant = &context.constants[constant_index];
            constant->symbol = item->as.constant.symbol;
            constant->initializer = item->as.constant.value;
            if (constant->symbol == VITTE_HIR_INVALID_ID ||
                constant->initializer == VITTE_HIR_INVALID_ID) {
                ir->last_error = VITTE_IR_ERROR_CORRUPTION;
                goto failure;
            }
        }
    }
    for (index = 0u; index < context.constant_count; ++index) {
        if (vitte_ir_lower_resolve_constant(
                &context, context.constants[index].symbol) ==
            VITTE_IR_INVALID_ID) {
            goto failure;
        }
    }
    for (index = 0u; index < module->as.module.items.count; ++index) {
        const vitte_hir_node_t *item = vitte_hir_get_node(hir, module->as.module.items.items[index]);
        if (item != NULL && (item->kind == VITTE_HIR_NODE_PROC_DECL || item->kind == VITTE_HIR_NODE_EXTERN_PROC_DECL)) ++function_capacity;
    }
    if (function_capacity > SIZE_MAX / sizeof(*context.functions)) {
        ir->last_error = VITTE_IR_ERROR_OVERFLOW;
        goto failure;
    }
    context.functions = (vitte_ir_lower_function_t *)calloc(function_capacity, sizeof(*context.functions));
    if (function_capacity != 0u && context.functions == NULL) goto failure;
    for (index = 0u; index < module->as.module.items.count; ++index) {
        const vitte_hir_node_t *item = vitte_hir_get_node(hir, module->as.module.items.items[index]);
        vitte_ir_type_id_t *parameters = NULL;
        size_t parameter_count = 0u;
        vitte_ir_type_desc_t type_desc;
        vitte_ir_function_desc_t function_desc;
        vitte_ir_function_id_t function;
        vitte_ir_string_id_t name;
        size_t parameter_index;
        if (item == NULL || (item->kind != VITTE_HIR_NODE_PROC_DECL && item->kind != VITTE_HIR_NODE_EXTERN_PROC_DECL)) continue;
        name = vitte_hir_get_symbol(hir, item->as.procedure.symbol)->name;
        parameter_count = item->as.procedure.parameters.count;
        if (parameter_count > SIZE_MAX / sizeof(*parameters)) {
            ir->last_error = VITTE_IR_ERROR_OVERFLOW;
            goto failure;
        }
        if (parameter_count != 0u) {
            parameters = (vitte_ir_type_id_t *)calloc(parameter_count, sizeof(*parameters));
            if (parameters == NULL) goto failure;
        }
        for (parameter_index = 0u; parameter_index < item->as.procedure.parameters.count; ++parameter_index) {
            const vitte_hir_node_t *parameter = vitte_hir_get_node(hir, item->as.procedure.parameters.items[parameter_index]);
            const vitte_hir_symbol_t *symbol = parameter == NULL ? NULL : vitte_hir_get_symbol(hir, parameter->as.binding_pattern.symbol);
            if (symbol == NULL || parameters == NULL) { free(parameters); goto failure; }
            parameters[parameter_index] = vitte_ir_lower_type(&context, symbol->type);
        }
        memset(&type_desc, 0, sizeof(type_desc)); type_desc.kind = VITTE_IR_TYPE_FUNCTION;
        type_desc.parameter_types = parameters; type_desc.parameter_count = parameter_count;
        type_desc.is_variadic = item->as.procedure.is_variadic;
        type_desc.return_type = vitte_ir_lower_type(&context, item->as.procedure.return_type);
        if (type_desc.return_type == VITTE_IR_INVALID_ID) { free(parameters); goto failure; }
        memset(&function_desc, 0, sizeof(function_desc)); function_desc.name = vitte_ir_intern_string(ir,
            vitte_hir_get_string(hir, name)->data, vitte_hir_get_string(hir, name)->length);
        function_desc.type = vitte_ir_intern_type(ir, &type_desc);
        function_desc.is_declaration = item->kind == VITTE_HIR_NODE_EXTERN_PROC_DECL || item->as.procedure.body == VITTE_HIR_INVALID_ID;
        function_desc.linkage = item->kind == VITTE_HIR_NODE_EXTERN_PROC_DECL
            ? VITTE_IR_LINKAGE_EXTERNAL
            : VITTE_IR_LINKAGE_INTERNAL;
        function_desc.calling_convention =
            item->kind == VITTE_HIR_NODE_EXTERN_PROC_DECL
                ? VITTE_IR_CALL_C
                : VITTE_IR_CALL_DEFAULT;
        function_desc.is_variadic = item->as.procedure.is_variadic;
        function_desc.span = vitte_ir_lower_span(&item->span);
        function = vitte_ir_add_function(ir, &function_desc); free(parameters);
        if (function == VITTE_IR_INVALID_ID) goto failure;
        context.functions[context.function_count].symbol = item->as.procedure.symbol;
        context.functions[context.function_count].function = function;
        context.functions[context.function_count].return_type = type_desc.return_type;
        {
            vitte_ir_value_desc_t value_desc; memset(&value_desc, 0, sizeof(value_desc));
            value_desc.kind = VITTE_IR_VALUE_FUNCTION; value_desc.type = function_desc.type; value_desc.function = function;
            context.functions[context.function_count].function_value = vitte_ir_add_value(ir, &value_desc);
        }
        ++context.function_count;
    }
    /* Bind every procedure before lowering any body so forward calls and
     * mutually recursive procedures resolve through the same symbol table. */
    for (index = 0u; index < context.function_count; ++index) {
        if (!vitte_ir_lower_bind_value(
                &context,
                context.functions[index].symbol,
                context.functions[index].function_value)) {
            goto failure;
        }
    }
    for (index = 0u; index < context.function_count; ++index) {
        vitte_ir_lower_function_t *lowered = &context.functions[index];
        const vitte_ir_function_t *function = vitte_ir_get_function(ir, lowered->function);
        const vitte_hir_node_t *procedure = NULL;
        size_t item_index;
        for (item_index = 0u; item_index < module->as.module.items.count; ++item_index) {
            const vitte_hir_node_t *item = vitte_hir_get_node(hir, module->as.module.items.items[item_index]);
            if (item != NULL &&
                (item->kind == VITTE_HIR_NODE_PROC_DECL ||
                 item->kind == VITTE_HIR_NODE_EXTERN_PROC_DECL) &&
                item->as.procedure.symbol == lowered->symbol) {
                procedure = item;
                break;
            }
        }
        if (procedure == NULL) continue;
        for (item_index = 0u; item_index < procedure->as.procedure.parameters.count; ++item_index) {
            const vitte_hir_node_t *parameter = vitte_hir_get_node(hir, procedure->as.procedure.parameters.items[item_index]);
            const vitte_hir_symbol_t *symbol = parameter == NULL ? NULL : vitte_hir_get_symbol(hir, parameter->as.binding_pattern.symbol);
            vitte_ir_value_id_t value;
            if (symbol == NULL) goto failure;
            value = vitte_ir_add_parameter(ir, lowered->function, vitte_ir_lower_type(&context, symbol->type),
                vitte_ir_intern_string(ir, vitte_hir_get_string(hir, symbol->name)->data, vitte_hir_get_string(hir, symbol->name)->length),
                vitte_ir_lower_span(&parameter->span));
            if (value == VITTE_IR_INVALID_ID || !vitte_ir_lower_bind_value(&context, symbol->id, value)) goto failure;
        }
        if (function == NULL || function->is_declaration) continue;
        {
            vitte_ir_block_id_t block = vitte_ir_add_block(ir, lowered->function,
                vitte_ir_intern_string(ir, "entry", 5u), vitte_ir_lower_span(&procedure->span));
            {
                if (block == VITTE_IR_INVALID_ID) goto failure;
                for (item_index = 0u;
                     item_index < procedure->as.procedure.parameters.count;
                     ++item_index) {
                    const vitte_hir_node_t *parameter = vitte_hir_get_node(
                        hir, procedure->as.procedure.parameters.items[item_index]);
                    const vitte_hir_symbol_t *symbol = parameter == NULL
                        ? NULL : vitte_hir_get_symbol(
                            hir, parameter->as.binding_pattern.symbol);
                    vitte_ir_type_id_t parameter_type;
                    vitte_ir_value_id_t parameter_value;
                    vitte_ir_value_id_t address;
                    bool is_address = false;
                    if (symbol == NULL) goto failure;
                    parameter_type = vitte_ir_lower_type(&context, symbol->type);
                    parameter_value = vitte_ir_lower_lookup_value(
                        &context, symbol->id, &is_address);
                    if (parameter_type == VITTE_IR_INVALID_ID ||
                        parameter_value == VITTE_IR_INVALID_ID || is_address) {
                        goto failure;
                    }
                    address = vitte_ir_lower_alloca(
                        &context, block, parameter_type, &parameter->span);
                    if (address == VITTE_IR_INVALID_ID ||
                        !vitte_ir_lower_store(
                            &context, block, address, parameter_value,
                            &parameter->span) ||
                        !vitte_ir_lower_bind_address(
                            &context, symbol->id, address)) {
                        goto failure;
                    }
                }
                vitte_ir_block_id_t end_block = block;
                if (!vitte_ir_lower_block(
                    &context, lowered->function, block,
                    procedure->as.procedure.body, true, &end_block)) goto failure;
                if (!vitte_ir_get_block(ir, end_block)->terminated) {
                    const vitte_ir_type_t *return_type = vitte_ir_get_type(
                        ir, lowered->return_type);
                    if (return_type == NULL) goto failure;
                    if (return_type->kind != VITTE_IR_TYPE_VOID) {
                        ir->last_error = VITTE_IR_ERROR_MISSING_TERMINATOR;
                        goto failure;
                    }
                    if (vitte_ir_build_return(ir, end_block, VITTE_IR_INVALID_ID,
                        (vitte_ir_span_t){0}) == VITTE_IR_INVALID_ID) goto failure;
                }
            }
        }
    }
    free(context.types); free(context.functions); free(context.values); free(context.loops); free(context.constants);
    return vitte_ir_seal(ir);
failure:
    free(context.types); free(context.functions); free(context.values); free(context.loops); free(context.constants);
    if (ir->last_error == VITTE_IR_ERROR_NONE) {
        ir->last_error = VITTE_IR_ERROR_INVALID_INSTRUCTION;
    }
    ir->state = VITTE_IR_STATE_FAILED;
    return false;
}
