// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#define _POSIX_C_SOURCE 200809L

#include "incremental.h"
#include "semantic_ids.h"
#include "vfs.h"
#include "json.h"
#include "transport.h"
#include "ast.h"
#include "diagnostic.h"
#include "identifier.h"
#include "lex.h"
#include "parse.h"

extern const char **sources;
extern const char **full_sources;
extern size_t nsources;

#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <getopt.h>

int vittec_fuzz_main(int argc, char **argv);
void vitte_fuzz_release_source_tables(void);

#define FUZZ_INPUT_LIMIT (64u * 1024u)

static char cache_root[96];
static bool cache_root_ready;

static void
cleanup_cache(void)
{
	if (!cache_root_ready) return;
	char query_path[sizeof(cache_root) + 32];
	char module_path[sizeof(cache_root) + 32];
	(void)snprintf(query_path, sizeof(query_path), "%s/query.cache", cache_root);
	(void)snprintf(module_path, sizeof(module_path), "%s/module.cache", cache_root);
	(void)unlink(query_path);
	(void)unlink(module_path);
	(void)rmdir(cache_root);
}

static bool
write_all(int descriptor, const uint8_t *bytes, size_t length)
{
	size_t offset = 0;
	while (offset < length) {
		ssize_t count = write(descriptor, bytes + offset, length - offset);
		if (count <= 0) return false;
		offset += (size_t)count;
	}
	return true;
}

static size_t
make_codegen_source(char *output, size_t capacity,
	const uint8_t *bytes, size_t length)
{
	int written = snprintf(output, capacity,
		"proc main()\n    mut value: i64 = 0\n");
	if (written < 0 || (size_t)written >= capacity) return 0;
	size_t used = (size_t)written;
	if (length > 128) length = 128;
	for (size_t index = 0; index < length; ++index) {
		unsigned value = bytes[index];
		switch (bytes[index] % 5) {
		case 0:
			written = snprintf(output + used, capacity - used,
				"    value += %u\n", value);
			break;
		case 1:
			written = snprintf(output + used, capacity - used,
				"    value -= %u\n", value);
			break;
		case 2:
			written = snprintf(output + used, capacity - used,
				"    value *= %u\n", value + 1);
			break;
		case 3:
			written = snprintf(output + used, capacity - used,
				"    if value < %u\n        value += %u\n",
				value, value);
			break;
		default:
			written = snprintf(output + used, capacity - used,
				"    value = value / %u\n", value + 1);
			break;
		}
		if (written < 0 || (size_t)written >= capacity - used) return 0;
		used += (size_t)written;
	}
	written = snprintf(output + used, capacity - used, "    println(value)\n");
	if (written < 0 || (size_t)written >= capacity - used) return 0;
	return used + (size_t)written;
}

static void
fuzz_parser(const uint8_t *source, size_t length)
{
	FILE *input = tmpfile();
	if (!input) return;
	if (length && fwrite(source, 1, length, input) != length) {
		fclose(input);
		return;
	}
	if (fseek(input, 0, SEEK_SET) != 0) {
		fclose(input);
		return;
	}
	struct intern_table identifiers;
	intern_init(&identifiers);
	struct lexer lexer;
	struct ast_subunit unit = {0};
	(void)diagnostic_set_max_errors(1);
	(void)diagnostic_set_format("simple");
	lex_init_tolerant(&lexer, input, 1, &identifiers);
	parse(&lexer, &unit);
	diagnostic_flush();
	lex_finish(&lexer);
	ast_destroy(&unit);
	intern_finish(&identifiers);
	fclose(input);
}

static void
fuzz_compiler(const uint8_t *source, size_t length, bool emit_llvm)
{
	char source_path[] = "/tmp/vitte-fuzz-source-XXXXXX";
	char output_path[] = "/tmp/vitte-fuzz-output-XXXXXX";
	char generated[32768];
	length = make_codegen_source(generated, sizeof(generated), source, length);
	if (!length) return;
	source = (const uint8_t *)generated;
	int source_fd = mkstemp(source_path);
	if (source_fd < 0) return;
	if (!write_all(source_fd, source, length)) {
		close(source_fd);
		unlink(source_path);
		return;
	}
	close(source_fd);
	char *arguments_check[] = {
		"vittec-fuzz", "--max-errors=1", "--editor-json", source_path, NULL,
	};
	char *arguments_llvm[] = {
		"vittec-fuzz", "--max-errors=1", "--emit=llvm-ir", "-o", output_path,
		source_path, NULL,
	};
	int output_fd = -1;
	if (emit_llvm) {
		output_fd = mkstemp(output_path);
		if (output_fd < 0) {
			unlink(source_path);
			return;
		}
		close(output_fd);
	}
	int null_fd = open("/dev/null", O_WRONLY);
	int saved_stdout = dup(STDOUT_FILENO);
	if (null_fd >= 0) (void)dup2(null_fd, STDOUT_FILENO);
	optind = 1;
	opterr = 0;
	(void)vittec_fuzz_main(emit_llvm ? 6 : 4,
		emit_llvm ? arguments_llvm : arguments_check);
	fflush(stdout);
	fflush(stderr);
	if (saved_stdout >= 0) {
		(void)dup2(saved_stdout, STDOUT_FILENO);
		close(saved_stdout);
	}
	if (null_fd >= 0) close(null_fd);
	unlink(source_path);
	if (emit_llvm) unlink(output_path);
}

static void
fuzz_json(const uint8_t *bytes, size_t length)
{
	struct json_document document = {0};
	if (json_parse((const char *)bytes, length, &document)) {
		(void)json_raw(&document, document.root, NULL);
		if (document.root >= 0 && document.root < (int)document.token_count
				&& document.tokens[document.root].kind == JSON_OBJECT)
			(void)json_object_get(&document, document.root, "method");
		json_document_destroy(&document);
	}
}

static void
fuzz_transport(const uint8_t *bytes, size_t length, bool framed)
{
	FILE *input = tmpfile();
	if (!input) return;
	int descriptor = fileno(input);
	if (framed) {
		char header[64];
		int count = snprintf(header, sizeof(header),
			"Content-Length: %zu\r\n\r\n", length);
		if (count < 0 || (size_t)count >= sizeof(header)
				|| write(descriptor, header, (size_t)count) != count) {
			fclose(input);
			return;
		}
	}
	if (!write_all(descriptor, bytes, length) || lseek(descriptor, 0, SEEK_SET) < 0) {
		fclose(input);
		return;
	}
	int saved_stdin = dup(STDIN_FILENO);
	if (saved_stdin < 0 || dup2(descriptor, STDIN_FILENO) < 0) {
		if (saved_stdin >= 0) close(saved_stdin);
		fclose(input);
		return;
	}
	char *body = NULL;
	size_t body_length = 0;
	if (lsp_read_message(&body, &body_length) == LSP_READ_MESSAGE) {
		fuzz_json((const uint8_t *)body, body_length);
		free(body);
	}
	(void)dup2(saved_stdin, STDIN_FILENO);
	close(saved_stdin);
	fclose(input);
}

static void
fuzz_vfs(const uint8_t *bytes, size_t length)
{
	char *raw_uri = malloc(length + 1);
	if (!raw_uri) return;
	if (length) memcpy(raw_uri, bytes, length);
	raw_uri[length] = '\0';
	char *canonical = vfs_uri_canonicalize(raw_uri);
	free(canonical);
	canonical = vfs_path_canonicalize(raw_uri);
	free(canonical);
	free(raw_uri);

	vitte_vfs *filesystem = vfs_create();
	if (!filesystem) return;
	(void)vfs_add_workspace(filesystem, "file:///tmp/vitte-fuzz-workspace");
	char uri[96];
	(void)snprintf(uri, sizeof(uri), "file:///tmp/vitte-fuzz-%08x.vit",
		length ? (unsigned)bytes[0] : 0u);
	(void)vfs_open_document(filesystem, uri, (const char *)bytes, length, 1, true);
	(void)vfs_update_document(filesystem, uri, (const char *)bytes, length, 2, true);
	FileId file_id;
	DocumentId document_id;
	RevisionId revision_id;
	(void)vfs_document_ids(filesystem, uri, &file_id, &document_id,
		&revision_id);
	char *contents = NULL;
	size_t content_length = 0;
	bool from_editor = false;
	if (vfs_read_uri(filesystem, uri, &contents, &content_length, &from_editor))
		free(contents);
	vitte_vfs *snapshot = vfs_snapshot(filesystem);
	if (snapshot) {
		FILE *snapshot_file = tmpfile();
		if (snapshot_file) {
			(void)vfs_snapshot_write(snapshot, snapshot_file);
			fclose(snapshot_file);
		}
		vfs_destroy(snapshot);
	}
	char renamed_uri[112];
	(void)snprintf(renamed_uri, sizeof(renamed_uri),
		"file:///tmp/vitte-fuzz-%08x-renamed.vit",
		length ? (unsigned)bytes[0] : 0u);
	(void)vfs_rename_uri(filesystem, uri, renamed_uri);
	(void)vfs_note_external_change(filesystem, renamed_uri, VFS_FILE_CHANGED);
	(void)vfs_delete_uri(filesystem, renamed_uri);
	(void)vfs_close_document(filesystem, renamed_uri);
	(void)vfs_remove_workspace(filesystem,
		"file:///tmp/vitte-fuzz-workspace");
	vfs_destroy(filesystem);
}

static void
fuzz_ids(const uint8_t *bytes, size_t length)
{
	static const char hex[] = "0123456789abcdef";
	size_t count = length < 128 ? length : 128;
	char key[sizeof("fuzz:") + 256];
	memcpy(key, "fuzz:", 5);
	for (size_t index = 0; index < count; ++index) {
		key[5 + index * 2] = hex[bytes[index] >> 4];
		key[6 + index * 2] = hex[bytes[index] & 15];
	}
	key[5 + count * 2] = '\0';
	semantic_id_registry *registry = semantic_ids_create();
	if (!registry) return;
	FileId file;
	DocumentId document;
	ModuleId module;
	RevisionId revision;
	SymbolId symbol;
	TypeId type;
	ScopeId scope;
	FunctionId function;
	FieldId field;
	SyntaxNodeId syntax;
	GenericParameterId generic;
	QueryId query;
	(void)semantic_file_id(registry, key, &file);
	(void)semantic_document_id(registry, key, &document);
	(void)semantic_module_id(registry, key, &module);
	(void)semantic_revision_id(registry, key, &revision);
	(void)semantic_symbol_id(registry, key, &symbol);
	(void)semantic_type_id(registry, key, &type);
	(void)semantic_scope_id(registry, key, &scope);
	(void)semantic_function_id(registry, key, &function);
	(void)semantic_field_id(registry, key, &field);
	(void)semantic_syntax_node_id(registry, key, &syntax);
	(void)semantic_generic_parameter_id(registry, key, &generic);
	(void)semantic_query_id(registry, key, &query);
	semantic_ids_destroy(registry);
}

static void
fuzz_cache(const uint8_t *bytes, size_t length)
{
	if (!cache_root_ready) {
		(void)snprintf(cache_root, sizeof(cache_root),
			"/tmp/vitte-fuzz-cache-%ld", (long)getpid());
		if (mkdir(cache_root, 0700) != 0 && errno != EEXIST) return;
		cache_root_ready = true;
		(void)atexit(cleanup_cache);
	}
	char query_path[sizeof(cache_root) + 32];
	char module_path[sizeof(cache_root) + 32];
	(void)snprintf(query_path, sizeof(query_path), "%s/query.cache", cache_root);
	(void)snprintf(module_path, sizeof(module_path), "%s/module.cache", cache_root);
	(void)unlink(query_path);
	(void)unlink(module_path);
	incremental_fingerprint fingerprint = {{0}};
	for (size_t index = 0; index < sizeof(fingerprint.bytes); ++index)
		fingerprint.bytes[index] = length ? bytes[index % length] : (uint8_t)index;
	char fingerprint_text[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
	incremental_fingerprint_hex(&fingerprint, fingerprint_text);
	char project_key[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
	(void)incremental_project_key(fingerprint_text, project_key);
	FILE *payload = tmpfile();
	FILE *loaded = tmpfile();
	if (!payload || !loaded) {
		if (payload) fclose(payload);
		if (loaded) fclose(loaded);
		return;
	}
	if (length) (void)fwrite(bytes, 1, length, payload);
	(void)incremental_query_cache_publish(query_path, &fingerprint, payload);
	(void)incremental_query_cache_load(query_path, &fingerprint, loaded);
	fclose(payload);
	fclose(loaded);
	int corrupt_fd = open(query_path, O_WRONLY | O_TRUNC);
	if (corrupt_fd >= 0) {
		if (length) (void)write_all(corrupt_fd, bytes, length);
		close(corrupt_fd);
	}
	loaded = tmpfile();
	if (loaded) {
		(void)incremental_query_cache_load(query_path, &fingerprint, loaded);
		fclose(loaded);
	}
	FILE *object = tmpfile();
	FILE *bitcode = tmpfile();
	FILE *object_loaded = tmpfile();
	FILE *bitcode_loaded = tmpfile();
	if (object && bitcode && object_loaded && bitcode_loaded) {
		if (length) {
			(void)fwrite(bytes, 1, length, object);
			(void)fwrite(bytes, 1, length, bitcode);
		}
		(void)incremental_module_cache_publish(module_path, &fingerprint,
			object, bitcode);
		(void)incremental_module_cache_load(module_path, &fingerprint,
			object_loaded, bitcode_loaded);
	}
	if (object) fclose(object);
	if (bitcode) fclose(bitcode);
	if (object_loaded) fclose(object_loaded);
	if (bitcode_loaded) fclose(bitcode_loaded);
	corrupt_fd = open(module_path, O_WRONLY | O_TRUNC);
	if (corrupt_fd >= 0) {
		if (length) (void)write_all(corrupt_fd, bytes, length);
		close(corrupt_fd);
	}
	object_loaded = tmpfile();
	bitcode_loaded = tmpfile();
	if (object_loaded && bitcode_loaded)
		(void)incremental_module_cache_load(module_path, &fingerprint,
			object_loaded, bitcode_loaded);
	if (object_loaded) fclose(object_loaded);
	if (bitcode_loaded) fclose(bitcode_loaded);
	incremental_cache_stats stats;
	char error[128];
	(void)incremental_cache_status(cache_root, &stats, error, sizeof(error));
	(void)incremental_cache_prune(cache_root, 1024 * 1024, &stats,
		error, sizeof(error));
}

static void
fuzz_diagnostic_lifetime(const uint8_t *bytes, size_t length)
{
	static const char source_path[] = "/tmp/vitte-fuzz-diagnostic-lifetime.vit";
	const char **source_table = calloc(2, sizeof(*source_table));
	const char **full_source_table = calloc(2, sizeof(*full_source_table));
	if (!source_table || !full_source_table) {
		free(source_table);
		free(full_source_table);
		return;
	}
	source_table[1] = source_path;
	full_source_table[1] = source_path;
	sources = source_table;
	full_sources = full_source_table;
	nsources = 1;
	diagnostic_emit_coded_message(DIAGNOSTIC_SEMANTIC,
		(struct location){ .file = 1, .lineno = 1, .colno = 1 },
		"E0300", "fuzzed diagnostic lifetime");

	int null_fd = open("/dev/null", O_WRONLY);
	int saved_stderr = dup(STDERR_FILENO);
	if (null_fd >= 0) (void)dup2(null_fd, STDERR_FILENO);
	vitte_fuzz_release_source_tables();
	if (saved_stderr >= 0) {
		(void)dup2(saved_stderr, STDERR_FILENO);
		close(saved_stderr);
	}
	if (null_fd >= 0) close(null_fd);

	/* A later parser diagnostic must see an empty source registry. */
	fuzz_parser(bytes, length);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (!size || size > FUZZ_INPUT_LIMIT) return 0;
	const uint8_t *payload = data + 1;
	size_t payload_length = size - 1;
	switch (data[0] % 8) {
	case 0: fuzz_parser(payload, payload_length); break;
	case 1: fuzz_compiler(payload, payload_length, false); break;
	case 2: fuzz_compiler(payload, payload_length, true); break;
	case 3: fuzz_json(payload, payload_length); break;
	case 4: fuzz_transport(payload, payload_length,
		payload_length && (payload[0] & 1)); break;
	case 5: fuzz_vfs(payload, payload_length); fuzz_ids(payload, payload_length); break;
	case 6: fuzz_cache(payload, payload_length); break;
	case 7:
		fuzz_diagnostic_lifetime(payload, payload_length);
		break;
	}
	return 0;
}
