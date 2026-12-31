// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "semantic_index.h"
#include "diagnostic.h"

#include <stdio.h>
#include <string.h>

#define SYNTHETIC_MODULES ((size_t)100000)
#define EXPECT(condition, message) do { \
	if (!(condition)) { fprintf(stderr, "semantic-index-test: %s\n", message); \
		return 1; } \
} while (0)

bool
diagnostic_color_enabled(void)
{
	return false;
}

static bool
cancel_now(void *userdata)
{
	(void)userdata;
	return true;
}

int
main(void)
{
	semantic_index_options options = {
		.max_modules = SYNTHETIC_MODULES,
		.max_records = 600000,
		.max_bytes = (size_t)128 * 1024 * 1024,
	};
	semantic_index *index = semantic_index_create(&options);
	EXPECT(index != NULL, "could not allocate index");

	SymbolId shared_symbol = {.value = UINT64_C(0x10001)};
	for (size_t number = 0; number < SYNTHETIC_MODULES; ++number) {
		char path[80], name[48];
		(void)snprintf(path, sizeof(path), "/synthetic/workspace/file-%06zu.vit", number);
		(void)snprintf(name, sizeof(name), "module_%06zu", number);
		ModuleId module_id = {.value = number + 1};
		FileId file_id = {.value = number + 1};
		RevisionId revision_id = {.value = 1};
		semantic_index_reference reference = {
			.symbol_id = shared_symbol,
			.syntax_id = {.value = number + UINT64_C(0x20000)},
			.kind = SEMANTIC_INDEX_REF_READ,
			.location = {.file_id = file_id, .line = 4, .column = 8, .length = 6},
		};
		semantic_index_declaration declaration = {
			.symbol_id = shared_symbol,
			.function_id = {.value = UINT64_C(0x30001)},
			.type_id = {.value = UINT64_C(0x40001)},
			.kind = SEMANTIC_INDEX_DECL_FUNCTION,
			.name = "entrypoint",
			.qualified_name = "synthetic::entrypoint",
			.location = {.file_id = file_id, .line = 1, .column = 1, .length = 10},
			.exported = true,
			.has_definition = true,
		};
		semantic_index_type type = {
			.type_id = {.value = UINT64_C(0x40001)},
			.kind = SEMANTIC_INDEX_TYPE_FUNCTION,
			.name = "fn() -> i32",
			.exported = true,
		};
		semantic_index_function function = {
			.function_id = {.value = UINT64_C(0x30001)},
			.symbol_id = shared_symbol,
			.type_id = {.value = UINT64_C(0x40001)},
			.location = declaration.location,
			.exported = true,
			.has_definition = true,
		};
		semantic_index_field field = {
			.field_id = {.value = UINT64_C(0x50001)},
			.owner_type_id = {.value = UINT64_C(0x60001)},
			.type_id = {.value = UINT64_C(0x40001)},
			.name = "value",
			.location = {.file_id = file_id, .line = 2, .column = 5, .length = 5},
		};
		semantic_index_call call = {
			.caller_id = {.value = UINT64_C(0x30001)},
			.callee_id = {.value = UINT64_C(0x30002)},
			.target_symbol_id = {.value = UINT64_C(0x10002)},
			.syntax_id = {.value = number + UINT64_C(0x60000)},
			.location = {.file_id = file_id, .line = 5, .column = 3},
			.resolved = true,
		};
		semantic_index_import import = {
			.target_module_id = {.value = number ? number : 1},
			.name = "synthetic::dependency",
			.alias = "dependency",
			.location = {.file_id = file_id, .line = 1, .column = 1},
			.resolved = true,
		};
		ModuleId dependency = {.value = number ? number : 1};
		bool has_reference = number % 10 == 0;
		semantic_index_module_input module = {
			.module_id = module_id,
			.file_id = file_id,
			.revision_id = revision_id,
			.path = path,
			.name = name,
			.complete = true,
			.declarations = number == 0 ? &declaration : NULL,
			.declaration_count = number == 0,
			.references = has_reference ? &reference : NULL,
			.reference_count = has_reference,
			.imports = number > 0 ? &import : NULL,
			.import_count = number > 0,
			.types = number == 0 ? &type : NULL,
			.type_count = number == 0,
			.functions = number == 0 ? &function : NULL,
			.function_count = number == 0,
			.fields = number == 0 ? &field : NULL,
			.field_count = number == 0,
			.calls = number == 0 ? &call : NULL,
			.call_count = number == 0,
			.dependencies = number > 0 ? &dependency : NULL,
			.dependency_count = number > 0,
		};
		if (semantic_index_publish_module(index, &module, NULL) != SEMANTIC_INDEX_OK) {
			fprintf(stderr, "semantic-index-test: failed at synthetic module %zu\n",
				number);
			semantic_index_destroy(index);
			return 1;
		}
	}
	EXPECT(semantic_index_mark_inventory_complete(index),
		"fully indexed synthetic inventory was not marked complete");

	semantic_index_stats stats;
	semantic_index_get_stats(index, &stats);
	EXPECT(stats.module_count == SYNTHETIC_MODULES && stats.complete,
		"100,000-module inventory has wrong count or completeness");
	EXPECT(stats.accounted_bytes <= stats.max_bytes,
		"index exceeded its configured byte budget");

	semantic_index_reference references[10000];
	semantic_index_query_result refs = semantic_index_find_references(index,
		shared_symbol, references, sizeof(references) / sizeof(references[0]), SIZE_MAX);
	EXPECT(refs.complete && refs.count == 10000,
		"complete global reference query returned the wrong result set");
	semantic_index_reference small[2];
	semantic_index_query_result bounded = semantic_index_find_references(index,
		shared_symbol, small, 2, 128);
	EXPECT(!bounded.complete,
		"bounded query was incorrectly reported as exhaustive");
	semantic_index_declaration declarations[4];
	semantic_index_query_result symbols = semantic_index_find_declarations(index,
		"entrypoint", 0, declarations, 4, SIZE_MAX);
	EXPECT(symbols.complete && symbols.count == 1
			&& declarations[0].exported && declarations[0].has_definition,
		"declaration/export query lost semantic flags");
	semantic_index_call calls[4];
	semantic_index_query_result call_result = semantic_index_find_calls(index,
		(FunctionId){.value = UINT64_C(0x30001)}, false,
		calls, 4, SIZE_MAX);
	EXPECT(call_result.complete && call_result.count == 1
			&& calls[0].callee_id.value == UINT64_C(0x30002),
		"call relation query failed");
	semantic_index_module_view last;
	EXPECT(semantic_index_get_module(index,
		(ModuleId){.value = SYNTHETIC_MODULES}, &last)
			&& last.dependency_count == 1 && last.import_count == 1,
		"module/import/dependency records are missing");

	semantic_index_module_view before;
	EXPECT(semantic_index_get_module(index,
		(ModuleId){.value = SYNTHETIC_MODULES}, &before),
		"could not retrieve module before interrupted update");
	semantic_index_module_input interrupted = {
		.module_id = before.module_id, .file_id = before.file_id,
		.revision_id = {.value = 2}, .path = before.path, .name = before.name,
		.complete = true,
	};
	semantic_index_control cancel = {.cancelled = cancel_now};
	EXPECT(semantic_index_publish_module(index, &interrupted, &cancel)
			== SEMANTIC_INDEX_CANCELLED,
		"cooperative cancellation did not stop module publication");
	semantic_index_module_view after;
	EXPECT(semantic_index_get_module(index, before.module_id, &after)
			&& after.revision_id.value == 1,
		"cancelled update replaced the published module snapshot");
	semantic_index_get_stats(index, &stats);
	EXPECT(!stats.complete, "cancelled indexing still claimed a complete workspace");

	semantic_index_destroy(index);
	puts("semantic-index-test: 100,000 synthetic modules, global relations, bounded completeness, and atomic cancellation passed");
	return 0;
}
