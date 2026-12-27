#include "compat/windows.h"
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#endif
#include "ast.h"
#include "check.h"
#include "diagnostic.h"
#include "emit.h"
#include "editor.h"
#include "gen.h"
#include "lex.h"
#include "parse.h"
#include "qbe.h"
#include "type_store.h"
#include "util.h"

static void
usage(const char *argv_0)
{
	xfprintf(stderr,
		"Usage: %s [--check | --editor-json | --editor-query LINE CHARACTER] [--editor-source-path PATH] [--emit-ir] [-a arch] [-D ident[:type]=value] [-e symbol] [-M path] [-m symbol] [-o output] [-v] input.vit...\n\n",
		argv_0);
	xfprintf(stderr,
		"--check: validate source without generating QBE IL\n"
		"--editor-json: validate source and write the resolved semantic scope as JSON\n"
		"--editor-query LINE CHARACTER: resolve the symbol at a zero-based source position and list its references\n"
		"--editor-source-path PATH: use PATH as the import context for an editor query read from stdin\n"
		"--source-map-output PATH: write compiler-resolved Vitte source files and locations as JSON\n"
		"--emit-ir: emit QBE IL (the default)\n"
		"-a: set target architecture\n"
		"-D: define a constant\n"
		"-e: export a Vitte procedure with the same C symbol name (repeatable)\n"
		"-h: print this help text\n"
		"-M: set module path prefix, to be stripped from error messages\n"
		"-m: set symbol of hosted main function\n"
		"-o: set output file name\n"
		"-v: print version and exit\n");
	(void)fprintf(stderr,
		"--diagnostic-format: text, simple, json, or sarif\n"
		"--color: auto, always, or never\n"
		"--max-errors: stop recording after a positive error count\n"
		"explain CODE: describe a stable diagnostic code\n");
}

static bool
take_diagnostic_option(int *argc, char **argv, int *index,
	const char *name, const char **value)
{
	static char option_value[64];
	size_t length = strlen(name);
	if (strncmp(argv[*index], name, length) != 0) return false;
	bool separate_value = false;
	if (argv[*index][length] == '=') {
		*value = argv[*index] + length + 1;
	} else if (argv[*index][length] == '\0') {
		if (*index + 1 >= *argc) return false;
		*value = argv[*index + 1];
		separate_value = true;
	} else {
		return false;
	}
	size_t value_length = strlen(*value);
	if (value_length >= sizeof(option_value)) return false;
	memcpy(option_value, *value, value_length + 1);
	*value = option_value;
	if (separate_value) {
		memmove(&argv[*index + 1], &argv[*index + 2],
			(size_t)(*argc - *index - 1) * sizeof(argv[0]));
		--*argc;
	}
	memmove(&argv[*index], &argv[*index + 1],
		(size_t)(*argc - *index) * sizeof(argv[0]));
	--*argc;
	return true;
}

static void
driver_diagnostic(const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	diagnostic_vemitf(DIAGNOSTIC_DRIVER, (struct location){0}, format, arguments);
	va_end(arguments);
	diagnostic_flush();
}

static bool
valid_linker_identifier(const char *name)
{
	if (!name || !(isalpha((unsigned char)name[0]) || name[0] == '_')) {
		return false;
	}
	for (const unsigned char *p = (const unsigned char *)name + 1; *p; ++p) {
		if (!(isalnum(*p) || *p == '_')) return false;
	}
	return true;
}

static bool
parse_editor_position(const char *text, int *out)
{
	if (!text || !*text || !out) return false;
	errno = 0;
	char *end = NULL;
	long value = strtol(text, &end, 10);
	if (errno || !end || *end || value < 0 || value > INT_MAX) return false;
	*out = (int)value;
	return true;
}

static FILE *
open_source_map_temporary(const char *destination, char **temporary_path)
{
	size_t path_length = strlen(destination);
	if (path_length > SIZE_MAX - 64) {
		errno = ENAMETOOLONG;
		return NULL;
	}
	size_t capacity = path_length + 64;
	char *path = xcalloc(capacity, 1);
	for (unsigned int attempt = 0; attempt < 100; ++attempt) {
		int length = snprintf(path, capacity, "%s.tmp.%ld.%u",
			destination, (long)getpid(), attempt);
		if (length < 0 || (size_t)length >= capacity) {
			free(path);
			errno = ENAMETOOLONG;
			return NULL;
		}
		FILE *file = fopen(path, "wbx");
		if (file) {
			*temporary_path = path;
			return file;
		}
		if (errno != EEXIST) {
			int error = errno;
			free(path);
			errno = error;
			return NULL;
		}
	}
	free(path);
	errno = EEXIST;
	return NULL;
}

static int
replace_source_map(const char *temporary_path, const char *destination)
{
#if defined(_WIN32)
	if (MoveFileExA(temporary_path, destination,
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		return 0;
	}
	DWORD error = GetLastError();
	errno = error == ERROR_ACCESS_DENIED ? EACCES
		: error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND
		? ENOENT : EIO;
	return -1;
#else
	return rename(temporary_path, destination);
#endif
}

static int
write_source_map(const struct qbe_program *program, const char *destination)
{
	char *temporary_path = NULL;
	FILE *map = open_source_map_temporary(destination, &temporary_path);
	if (!map) return -1;
	errno = 0;
	int result = emit_source_map_json(program, map);
	int error = result != 0 ? (errno ? errno : EIO) : 0;
	if (fclose(map) == EOF) {
		if (result == 0) error = errno ? errno : EIO;
		result = -1;
	}
	if (result == 0 && replace_source_map(temporary_path, destination) != 0) {
		result = -1;
		error = errno ? errno : EIO;
	}
	if (result != 0) {
		if (remove(temporary_path) != 0 && errno != ENOENT) {
			int cleanup_error = errno;
			driver_diagnostic("Unable to remove temporary source map %s: %s",
				temporary_path, strerror(cleanup_error));
		}
		errno = error ? error : EIO;
	}
	free(temporary_path);
	return result;
}

static void mark_exported_type(struct ast_unit *unit, struct ast_type *type);

static void
mark_exported_type_fields(struct ast_unit *unit,
	struct ast_struct_union_field *field)
{
	for (; field; field = field->next) {
		mark_exported_type(unit, field->type);
	}
}

static void
mark_exported_type(struct ast_unit *unit, struct ast_type *type)
{
	if (!type) return;
	switch (type->storage) {
	case STORAGE_ALIAS:
	case STORAGE_ENUM:
		for (struct ast_subunit *subunit = &unit->subunits;
				subunit; subunit = subunit->next) {
			for (struct ast_decls *item = subunit->decls;
					item; item = item->next) {
				struct ast_decl *decl = &item->decl;
				if (decl->decl_type != ADECL_TYPE
						|| !ident_equal(decl->type.ident, type->alias)) {
					continue;
				}
				if (!decl->exported) {
					decl->exported = true;
					mark_exported_type(unit, decl->type.type);
				}
				return;
			}
		}
		break;
	case STORAGE_POINTER:
		mark_exported_type(unit, type->pointer.referent);
		break;
	case STORAGE_ARRAY:
		mark_exported_type(unit, type->array.members);
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		mark_exported_type_fields(unit, &type->struct_union.fields);
		break;
	case STORAGE_TAGGED:
		for (struct ast_tagged_union_type *member = &type->tagged;
				member; member = member->next) {
			mark_exported_type(unit, member->type);
		}
		break;
	case STORAGE_TUPLE:
		for (struct ast_tuple_type *member = &type->tuple;
				member; member = member->next) {
			mark_exported_type(unit, member->type);
		}
		break;
	case STORAGE_FUNCTION:
		for (struct ast_function_parameters *param = type->func.params;
				param; param = param->next) {
			mark_exported_type(unit, param->type);
		}
		mark_exported_type(unit, type->func.result);
		break;
	default:
		break;
	}
}

static void
mark_exported_signature_types(struct ast_unit *unit,
	struct ast_function_type *signature)
{
	for (struct ast_function_parameters *param = signature->params;
			param; param = param->next) {
		mark_exported_type(unit, param->type);
	}
	mark_exported_type(unit, signature->result);
}

/* Apply CLI-selected C exports without changing Vitte's source grammar. */
static int
mark_export(struct ast_unit *unit, const char *name)
{
	for (struct ast_subunit *subunit = &unit->subunits;
			subunit; subunit = subunit->next) {
		for (struct ast_decls *item = subunit->decls;
				item; item = item->next) {
			struct ast_decl *decl = &item->decl;
			if (decl->decl_type != ADECL_FUNC
					|| strcmp(decl->function.ident->name, name) != 0) {
				continue;
			}
			if (!decl->function.body) return -1;
			decl->exported = true;
			decl->function.symbol = name;
			mark_exported_signature_types(unit, &decl->function.prototype);
			return 1;
		}
	}
	return 0;
}

static struct ast_decls *
parse_define(const char *argv_0, const char *in, struct intern_table *itbl,
	struct ast_decls *prior)
{
	if (*in == '\0') {
		ast_destroy_decls(prior);
		intern_finish(itbl);
		usage(argv_0);
		exit(EXIT_USER);
	}
	struct ast_decls *decls = xcalloc(1, sizeof(struct ast_decls));
	decls->decl.decl_type = ADECL_CONST;
	struct ast_global_decl *def = &decls->decl.constant;

	struct token tok;
	struct lexer lexer;
	#ifdef _WIN32
    FILE *f = vitte_fmemopen_read(in, strlen(in));
#else
    FILE *f = fmemopen((char *)in, strlen(in), "r");
#endif
	if (f == NULL) {
		perror("fmemopen");
		ast_destroy_decls(decls);
		ast_destroy_decls(prior);
		intern_finish(itbl);
		exit(EXIT_ABNORMAL);
	}
	const char *d = "-D";
	const char **saved_sources = sources;
	const char **saved_full_sources = full_sources;
	sources = &d;
	full_sources = &d;
	lex_init(&lexer, f, 0, itbl);

	decls->decl.loc = lexer.loc;

	def->ident = parse_identifier(&lexer, NULL, NULL);
	def->type = NULL;
	if (lex(&lexer, &tok) == T_COLON) {
		def->type = parse_type(&lexer);
		lex(&lexer, &tok);
	}

	if (tok.token != T_EQUAL) {
		lex_finish(&lexer);
		sources = saved_sources;
		full_sources = saved_full_sources;
		ast_destroy_decls(decls);
		ast_destroy_decls(prior);
		intern_finish(itbl);
		usage(argv_0);
		exit(EXIT_USER);
	}
	def->init = parse_expression(&lexer);
	enum lexical_token end = lex(&lexer, &tok);
	if (end == T_NEWLINE) {
		end = lex(&lexer, &tok);
	}
	if (end != T_EOF) {
		lex_finish(&lexer);
		sources = saved_sources;
		full_sources = saved_full_sources;
		ast_destroy_decls(decls);
		ast_destroy_decls(prior);
		intern_finish(itbl);
		usage(argv_0);
		exit(EXIT_USER);
	}

	lex_finish(&lexer);
	sources = saved_sources;
	full_sources = saved_full_sources;

	return decls;
}

int
main(int argc, char *argv[])
{
	const char *output = NULL;
	const char *target = DEFAULT_TARGET;
	const char *modpath = NULL;
	bool check_only = false, emit_ir = false, editor_json = false;
	bool editor_query = false;
	int editor_line = -1, editor_character = -1;
	const char *editor_source_path = NULL;
	const char *source_map_output = NULL;
	struct unit unit = {0};
	struct lexer lexer;
	struct ast_decls *defines = NULL, **next_def = &defines;
	struct intern_table itbl;

	intern_init(&itbl);
	const char *env_format = getenv("VITTEC_DIAGNOSTIC_FORMAT");
	if (env_format && !diagnostic_set_format(env_format)) {
		fprintf(stderr, "vittec: invalid diagnostic environment setting\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	const char *env_max_errors = getenv("VITTEC_MAX_ERRORS");
	if (env_max_errors) {
		char *end = NULL;
		errno = 0;
		unsigned long long parsed = strtoull(env_max_errors, &end, 10);
		if (errno || !*env_max_errors || !end || *end || parsed == 0
				|| parsed > SIZE_MAX
				|| !diagnostic_set_max_errors((size_t)parsed)) {
			fprintf(stderr, "vittec: invalid VITTEC_MAX_ERRORS setting\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}
	for (int i = 1; i < argc;) {
		const char *value = NULL;
		if (take_diagnostic_option(&argc, argv, &i,
				"--diagnostic-format", &value)) {
			if (!diagnostic_set_format(value)) {
				fprintf(stderr, "vittec: invalid --diagnostic-format: %s\n", value);
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_diagnostic_option(&argc, argv, &i, "--color", &value)) {
			if (!diagnostic_set_color(value)) {
				fprintf(stderr, "vittec: invalid --color: %s\n", value);
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_diagnostic_option(&argc, argv, &i, "--max-errors", &value)) {
			char *end = NULL;
			errno = 0;
			unsigned long long parsed = strtoull(value, &end, 10);
			if (errno || !*value || !end || *end || parsed == 0
					|| parsed > SIZE_MAX
					|| !diagnostic_set_max_errors((size_t)parsed)) {
				fprintf(stderr, "vittec: invalid --max-errors: %s\n", value);
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (strcmp(argv[i], "--editor-query") == 0) {
			if (editor_query || i + 2 >= argc
					|| !parse_editor_position(argv[i + 1], &editor_line)
					|| !parse_editor_position(argv[i + 2], &editor_character)) {
				fprintf(stderr, "vittec: --editor-query requires non-negative LINE and CHARACTER values\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			editor_query = true;
			check_only = true;
			memmove(&argv[i], &argv[i + 3],
				(size_t)(argc - i - 3) * sizeof(argv[0]));
			argc -= 3;
			continue;
		} else if (strcmp(argv[i], "--editor-source-path") == 0) {
			if (editor_source_path || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: --editor-source-path requires one non-empty path\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			editor_source_path = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 2) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strcmp(argv[i], "--source-map-output") == 0) {
			if (source_map_output || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: --source-map-output requires one non-empty path and may be specified once\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			source_map_output = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 2) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strcmp(argv[i], "--check") == 0) {
			check_only = true;
		} else if (strcmp(argv[i], "--editor-json") == 0) {
			check_only = true;
			editor_json = true;
		} else if (strcmp(argv[i], "--emit-ir") == 0) {
			emit_ir = true;
		} else {
			++i;
			continue;
		}
		memmove(&argv[i], &argv[i + 1],
			(size_t)(argc - i) * sizeof(argv[0]));
		--argc;
	}
	if ((editor_json && editor_query)
			|| (editor_source_path && !editor_query)) {
		fprintf(stderr, "vittec: editor JSON and cursor query modes cannot be combined, and --editor-source-path requires --editor-query\n");
		usage(argv[0]);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (source_map_output && (check_only || emit_ir)) {
		fprintf(stderr, "vittec: --source-map-output requires a normal code-generation invocation\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (argc == 3 && strcmp(argv[1], "explain") == 0) {
		const char *description = diagnostic_explain(argv[2]);
		if (!description) {
			fprintf(stderr, "vittec: unknown diagnostic code: %s\n", argv[2]);
			intern_finish(&itbl);
			return EXIT_USER;
		}
		printf("%s: %s\n", argv[2], description);
		intern_finish(&itbl);
		return EXIT_SUCCESS;
	}
	if (check_only && emit_ir) {
		usage(argv[0]);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	const char *mainsym = "main";
	struct ident *mainident;
	const char **exports = NULL;
	size_t nexports = 0;

	int c;
	while ((c = getopt(argc, argv, "a:D:e:hM:m:o:v")) != -1) {
		switch (c) {
		case 'a':
			target = optarg;
			break;
		case 'D':
			*next_def = parse_define(argv[0], optarg, &itbl, defines);
			next_def = &(*next_def)->next;
			break;
		case 'e':
			if (!valid_linker_identifier(optarg)) {
				driver_diagnostic("invalid exported C symbol '%s'", optarg);
				free(exports);
				ast_destroy_decls(defines);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			exports = xrealloc(exports, (nexports + 1) * sizeof(*exports));
			exports[nexports++] = intern_copy(&itbl, optarg);
			break;
		case 'h':
			usage(argv[0]);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_SUCCESS;
		case 'M':
			modpath = optarg;
			break;
		case 'm':
			mainsym = optarg;
			break;
		case 'o':
			output = optarg;
			break;
		case 'v':
			xfprintf(stdout, "vittec %s\n", VERSION);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_SUCCESS;
		default:
			usage(argv[0]);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}

	mainsym = intern_copy(&itbl, mainsym);
	mainident = intern_name(&itbl, mainsym);

	builtin_types_init(target);

	nsources = argc - optind;
	if (nsources == 0) {
		usage(argv[0]);
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (editor_query && nsources != 1) {
		fprintf(stderr, "vittec: --editor-query requires exactly one source file\n");
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (editor_source_path && (nsources != 1 || strcmp(argv[optind], "-") != 0)) {
		fprintf(stderr, "vittec: --editor-source-path is valid only for one stdin source ('-')\n");
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}

	struct ast_unit aunit = {0};
	unit.ast = &aunit;
	struct ast_subunit *subunit = &aunit.subunits;

	sources = xcalloc(nsources + 2, sizeof(char **));
	memcpy((char **)sources + 1, argv + optind, sizeof(char **) * nsources);
	sources[0] = "<unknown>";

	full_sources = xcalloc(nsources + 2, sizeof(char **));
	memcpy((char **)full_sources, sources, sizeof(char **) * (nsources + 1));
	if (editor_source_path) {
		sources[1] = editor_source_path;
		full_sources[1] = editor_source_path;
	}
	source_registry_set_capacity(nsources + 2);

	if (modpath) {
		size_t modlen = strlen(modpath);
		for (size_t i = 1; i <= nsources; i++) {
			if (strncmp(sources[i], modpath, modlen) == 0) {
				sources[i] += modlen;
			}
		}
	}

	for (size_t i = 0; i < nsources; ++i) {
		FILE *in;
		const char *path = argv[optind + i];
		if (strcmp(path, "-") == 0) {
			in = stdin;
			sources[i + 1] = "<stdin>";
		} else {
			in = fopen(path, "r");
			struct stat buf;
			if (in && fstat(fileno(in), &buf) == 0
				&& S_ISDIR(buf.st_mode) != 0) {
				driver_diagnostic("Unable to open %s for reading: Is a directory", path);
				ast_destroy(&aunit.subunits);
				ast_destroy_decls(defines);
				free((void *)sources);
				free((void *)full_sources);
				intern_finish(&itbl);
				return EXIT_USER;
			}
		}

		if (!in) {
			driver_diagnostic("Unable to open %s for reading: %s",
				path, strerror(errno));
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			free((void *)sources);
			free((void *)full_sources);
			intern_finish(&itbl);
			return EXIT_ABNORMAL;
		}

		lex_init(&lexer, in,  i + 1, &itbl);
		parse(&lexer, subunit);
		if (i + 1 < nsources) {
			subunit->next = xcalloc(1, sizeof(struct ast_subunit));
			subunit = subunit->next;
		}
		lex_finish(&lexer);
	}

	for (size_t i = 0; i < nexports; ++i) {
		int result = mark_export(&aunit, exports[i]);
		if (result <= 0) {
			driver_diagnostic(result < 0
				? "cannot export external declaration '%s'"
				: "no Vitte procedure named '%s' to export", exports[i]);
			free(exports);
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			free((void *)sources);
			free((void *)full_sources);
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}
	free(exports);

	static type_store ts = {0};
	struct scope *semantic_scope = check(&ts, false, mainsym,
		mainident, defines, &aunit, &unit, &itbl);
	if (check_only) {
		int editor_status = editor_json
			? editor_analysis_json(stdout, semantic_scope, &unit)
			: editor_query
				? editor_query_json(stdout, semantic_scope, &unit, 1,
					editor_line, editor_character)
				: 0;
		unit_destroy(&unit);
		ast_destroy(&aunit.subunits);
		ast_destroy_decls(defines);
		scope_free_all(semantic_scope->arena_head);
		types_finish();
		free((void *)sources);
		free((void *)full_sources);
		intern_finish(&itbl);
		if (editor_status != 0) {
			fprintf(stderr, "vittec: cannot write semantic editor JSON\n");
			return EXIT_ABNORMAL;
		}
		return EXIT_SUCCESS;
	}

	struct qbe_program prog = {0};
	gen(&unit, &prog, &itbl);

	FILE *out;
	if (!output) {
		out = stdout;
	} else {
		out = fopen(output, "w");
		if (!out) {
			driver_diagnostic("Unable to open %s for writing: %s",
				output, strerror(errno));
			qbe_program_destroy(&prog);
			unit_destroy(&unit);
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			scope_free_all(semantic_scope->arena_head);
			types_finish();
			free((void *)sources);
			free((void *)full_sources);
			intern_finish(&itbl);
			return EXIT_ABNORMAL;
		}
	}
	emit(&prog, out);
	int write_error = ferror(out);
	if (out == stdout) {
		if (fflush(out) == EOF) {
			write_error = 1;
		}
	} else if (fclose(out) == EOF) {
		write_error = 1;
	}
	if (write_error) {
		qbe_program_destroy(&prog);
		driver_diagnostic("Unable to write QBE IL: %s",
			strerror(errno ? errno : EIO));
		unit_destroy(&unit);
		ast_destroy(&aunit.subunits);
		ast_destroy_decls(defines);
		scope_free_all(semantic_scope->arena_head);
		types_finish();
		free((void *)sources);
		free((void *)full_sources);
		intern_finish(&itbl);
		return EXIT_ABNORMAL;
	}
	if (source_map_output) {
		if (write_source_map(&prog, source_map_output) != 0) {
			driver_diagnostic("Unable to write source map %s: %s",
				source_map_output, strerror(errno ? errno : EIO));
			qbe_program_destroy(&prog);
			unit_destroy(&unit);
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			scope_free_all(semantic_scope->arena_head);
			types_finish();
			free((void *)sources);
			free((void *)full_sources);
			intern_finish(&itbl);
			return EXIT_ABNORMAL;
		}
	}
	qbe_program_destroy(&prog);
	unit_destroy(&unit);
	ast_destroy(&aunit.subunits);
	ast_destroy_decls(defines);
	scope_free_all(semantic_scope->arena_head);
	types_finish();
	free((void *)sources);
	free((void *)full_sources);
	intern_finish(&itbl);
	return EXIT_SUCCESS;
}
