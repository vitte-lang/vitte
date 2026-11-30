#include "../bootstrap/symbol/symbol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_SYMBOL_COUNT 64u
#define TEST_NAME_LENGTH 80u

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            (void)fprintf( \
                stderr, \
                "symbol string reallocation check failed at line %d: %s\n", \
                __LINE__, \
                #condition); \
            goto cleanup; \
        } \
    } while (0)

int
main(void)
{
    vitte_symbol_context_t context;
    vitte_symbol_id_t identifiers[TEST_SYMBOL_COUNT];
    char names[TEST_SYMBOL_COUNT][TEST_NAME_LENGTH + 1u];
    void *allocation_barrier;
    size_t initial_string_capacity;
    size_t index;
    int result;

    memset(&context, 0, sizeof(context));
    memset(identifiers, 0, sizeof(identifiers));
    memset(names, 0, sizeof(names));
    allocation_barrier = NULL;
    initial_string_capacity = 0u;
    result = 1;

    CHECK(vitte_symbol_init(&context));
    CHECK(vitte_symbol_begin_build(&context));

    for (index = 0u; index < TEST_SYMBOL_COUNT; ++index) {
        vitte_symbol_declaration_t declaration;
        size_t prefix_length;

        (void)snprintf(
            names[index],
            sizeof(names[index]),
            "symbol_%03zu_",
            index);
        prefix_length = strlen(names[index]);
        while (prefix_length < TEST_NAME_LENGTH) {
            names[index][prefix_length] =
                (char)('a' + (int)(index % 26u));
            ++prefix_length;
        }
        names[index][TEST_NAME_LENGTH] = '\0';

        memset(&declaration, 0, sizeof(declaration));
        declaration.name = names[index];
        declaration.name_length = TEST_NAME_LENGTH;
        declaration.kind = VITTE_SYMBOL_KIND_LOCAL;
        declaration.name_space = VITTE_SYMBOL_NAMESPACE_VALUE;
        declaration.visibility = VITTE_SYMBOL_VISIBILITY_PRIVATE;
        declaration.storage = VITTE_SYMBOL_STORAGE_LOCAL;
        declaration.scope_id = 1u;

        CHECK(vitte_symbol_declare(
            &context,
            &declaration,
            &identifiers[index]));

        if (index == 0u) {
            initial_string_capacity = context.string_capacity;
            allocation_barrier = malloc(16384u);
            CHECK(allocation_barrier != NULL);
            memset(allocation_barrier, 0xa5, 16384u);
        }
    }

    CHECK(context.string_capacity > initial_string_capacity);
    CHECK(vitte_symbol_validate(&context));
    for (index = 0u; index < TEST_SYMBOL_COUNT; ++index) {
        const vitte_symbol_t *symbol =
            vitte_symbol_get(&context, identifiers[index]);
        const vitte_symbol_t *lookup =
            vitte_symbol_lookup_cstr(
                &context,
                names[index],
                VITTE_SYMBOL_NAMESPACE_VALUE,
                1u);

        CHECK(symbol != NULL);
        CHECK(symbol->name_length == TEST_NAME_LENGTH);
        CHECK(memcmp(symbol->name, names[index], TEST_NAME_LENGTH) == 0);
        CHECK(symbol->name[TEST_NAME_LENGTH] == '\0');
        CHECK(lookup != NULL && lookup->id == identifiers[index]);
    }

    result = 0;

cleanup:
    free(allocation_barrier);
    vitte_symbol_destroy(&context);
    if (result == 0) {
        (void)puts("Symbol names survived string arena growth.");
    }
    return result;
}
