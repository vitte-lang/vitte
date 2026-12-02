#include "diagnostic/source_map.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t
next_random(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static size_t
iteration_limit(size_t fallback)
{
    const char *text = getenv("VITTE_FUZZ_ITERATIONS");
    size_t value = 0u;

    if (text == NULL || text[0] == '\0') {
        return fallback;
    }
    while (*text >= '0' && *text <= '9') {
        const size_t digit = (size_t)(*text - '0');
        if (value > (SIZE_MAX - digit) / 10u) {
            return fallback;
        }
        value = value * 10u + digit;
        ++text;
    }
    return *text == '\0' && value <= 100000u ? value : fallback;
}

static vitte_ast_span_t
make_span(uint64_t source_id, const char *source_name,
          size_t begin, size_t end)
{
    vitte_ast_span_t span;

    (void)memset(&span, 0, sizeof(span));
    span.file_id = (uint32_t)source_id;
    span.begin = begin;
    span.end = end;
    span.source_id = source_id;
    span.source_name = source_name;
    span.start_offset = begin;
    span.end_offset = end;
    span.valid = true;
    return span;
}

static void
test_provenance_chain(void)
{
    static const char generated_name[] = "generated.c";
    static const char ir_name[] = "module.ir";
    static const char source_name[] = "main.vit";
    vitte_source_map_t map;
    vitte_ast_span_t generated = make_span(30u, generated_name, 10u, 20u);
    vitte_ast_span_t ir = make_span(20u, ir_name, 100u, 110u);
    vitte_ast_span_t source = make_span(10u, source_name, 5u, 15u);
    vitte_ast_span_t root;
    vitte_source_map_position_t position;
    vitte_source_map_trace_t trace;

    vitte_source_map_init(&map);
    assert(vitte_source_map_add(&map, VITTE_SOURCE_MAP_EXACT,
                                &generated, &ir) == VITTE_STATUS_OK);
    assert(vitte_source_map_add(&map, VITTE_SOURCE_MAP_LOWERED,
                                &ir, &source) == VITTE_STATUS_OK);
    assert(vitte_source_map_add(&map, VITTE_SOURCE_MAP_EXACT,
                                &generated, &ir) == VITTE_STATUS_OK);
    assert(vitte_source_map_count(&map) == 2u);
    assert(vitte_source_map_normalize(&map) == VITTE_STATUS_OK);
    assert(vitte_source_map_validate(&map).valid);

    (void)memset(&position, 0, sizeof(position));
    assert(vitte_source_map_remap_offset(
        &map, 30u, generated_name, 15u, &position));
    assert(position.mapped);
    assert(position.source_id == 20u);
    assert(strcmp(position.source_name, ir_name) == 0);
    assert(position.offset == 105u);

    assert(vitte_source_map_remap_to_root(&map, &generated, &root));
    assert(root.source_id == 10u);
    assert(root.source_name == source_name);
    assert(root.start_offset == 5u);
    assert(root.end_offset == 15u);

    (void)memset(&trace, 0, sizeof(trace));
    assert(vitte_source_map_trace(&map, &generated, &trace) == 2u);
    assert(trace.has_final_span);
    assert(trace.final_span.source_id == 10u);
    assert(!trace.truncated);
    vitte_source_map_destroy(&map);
}

static void
test_invalid_span_rejected(void)
{
    static const char generated_name[] = "bad-generated.c";
    static const char source_name[] = "bad-source.vit";
    vitte_source_map_t map;
    vitte_ast_span_t generated = make_span(2u, generated_name, 10u, 5u);
    vitte_ast_span_t original = make_span(1u, source_name, 0u, 3u);

    vitte_source_map_init(&map);
    assert(vitte_source_map_add(&map, VITTE_SOURCE_MAP_EXACT,
                                &generated, &original) != VITTE_STATUS_OK);
    assert(vitte_source_map_empty(&map));
    assert(!vitte_source_map_remap_to_root(&map, &generated, &original));
    vitte_source_map_destroy(&map);
}

static void
fuzz_bounded_maps(void)
{
    static const char *const names[] = {
        "fuzz-0.vit", "fuzz-1.vit", "fuzz-2.vit", "fuzz-3.vit",
        "fuzz-4.vit", "fuzz-5.vit", "fuzz-6.vit", "fuzz-7.vit"
    };
    uint32_t state = UINT32_C(0x534D4150);
    const size_t iterations = iteration_limit(2000u);
    size_t iteration;

    for (iteration = 0u; iteration < iterations; ++iteration) {
        vitte_source_map_t map;
        vitte_source_map_trace_t trace;
        size_t count = (size_t)(next_random(&state) % UINT32_C(129));
        size_t index;

        vitte_source_map_init(&map);
        for (index = 0u; index < count; ++index) {
            const size_t generated_index =
                (size_t)(next_random(&state) % UINT32_C(8));
            const size_t original_index =
                (size_t)(next_random(&state) % UINT32_C(8));
            const size_t generated_start =
                (size_t)(next_random(&state) % UINT32_C(4096));
            const size_t generated_length =
                (size_t)(next_random(&state) % UINT32_C(64));
            const size_t original_start =
                (size_t)(next_random(&state) % UINT32_C(4096));
            const size_t original_length =
                (size_t)(next_random(&state) % UINT32_C(64));
            const vitte_source_map_kind_t kind =
                (vitte_source_map_kind_t)(next_random(&state) %
                                          UINT32_C(8));
            vitte_ast_span_t generated = make_span(
                (uint64_t)(generated_index + 1u), names[generated_index],
                generated_start, generated_start + generated_length);
            vitte_ast_span_t original = make_span(
                (uint64_t)(original_index + 1u), names[original_index],
                original_start, original_start + original_length);

            assert(vitte_source_map_add(&map, kind, &generated, &original) ==
                   VITTE_STATUS_OK);
        }

        assert(vitte_source_map_validate(&map).valid);
        assert(vitte_source_map_normalize(&map) == VITTE_STATUS_OK);
        assert(vitte_source_map_validate(&map).valid);
        (void)vitte_source_map_fingerprint(&map);
        (void)vitte_source_map_statistics(&map);

        if (!vitte_source_map_empty(&map)) {
            const size_t generated_index =
                (size_t)(next_random(&state) % UINT32_C(8));
            const size_t offset =
                (size_t)(next_random(&state) % UINT32_C(4160));
            vitte_source_map_position_t position;
            vitte_ast_span_t query = make_span(
                (uint64_t)(generated_index + 1u), names[generated_index],
                offset, offset);
            vitte_ast_span_t root;

            (void)memset(&position, 0, sizeof(position));
            (void)vitte_source_map_remap_offset(
                &map, query.source_id, query.source_name, offset, &position);
            (void)vitte_source_map_remap_span(&map, &query, &root);
            (void)vitte_source_map_remap_to_root(&map, &query, &root);
            (void)vitte_source_map_trace(&map, &query, &trace);
        }

        vitte_source_map_destroy(&map);
    }
}

int
main(void)
{
    test_provenance_chain();
    test_invalid_span_rejected();
    fuzz_bounded_maps();
    return 0;
}
