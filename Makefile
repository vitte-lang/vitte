.POSIX:

all:

include config.mk

PYTHON = python3

all: $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-lsp $(BINOUT)/vitte-fmt $(BINOUT)/vitte-dbg

C_DEFINES = \
	-DVERSION='"'"$(VERSION)"'"' \
	-DDEFAULT_TARGET='"$(DEFAULT_TARGET)"'

headers = \
	include/ast.h \
	include/check.h \
	include/diagnostic.h \
	include/emit.h \
	include/eval.h \
	include/expr.h \
	include/gen.h \
	include/identifier.h \
	include/lex.h \
	include/mod.h \
	include/parse.h \
	include/qbe.h \
	include/scope.h \
	include/type_store.h \
	include/types.h \
	include/utf8.h \
	include/util.h

vitte_objects = \
	src/ast.o \
	src/check.o \
	src/diagnostic.o \
	src/emit.o \
	src/eval.o \
	src/expr.o \
	src/gen.o \
	src/genutil.o \
	src/identifier.o \
	src/lex.o \
	src/main.o \
	src/mod.o \
	src/parse.o \
	src/qbe.o \
	src/qinstr.o \
	src/qtype.o \
	src/scope.o \
	src/type_store.o \
	src/types.o \
	src/utf8.o \
	src/util.o

lsp_objects = \
	lsp/main.o \
	lsp/server.o \
	lsp/json.o \
	lsp/transport.o

version_stamp = $(VITTECACHE)/version
build_stamp = $(VITTECACHE)/build-inputs
driver_stamp = $(VITTECACHE)/driver

# Object files are tracked in this repository, so timestamps alone can hide a
# source change after a checkout or generated-file restore. Hash the actual
# compiler inputs and relevant flags to keep incremental builds correct.
$(vitte_objects): $(build_stamp)

$(BINOUT)/vittec: $(vitte_objects)
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ $(vitte_objects) $(LIBS)

$(BINOUT)/vitte-lsp: $(lsp_objects)
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ $(lsp_objects) formatter/formatter.o $(formatter_dependencies) $(LIBS)

formatter_objects = \
	formatter/main.o \
	formatter/formatter.o

formatter_dependencies = \
	src/ast.o \
	src/diagnostic.o \
	src/parse.o \
	src/lex.o \
	src/identifier.o \
	src/utf8.o \
	src/util.o

$(BINOUT)/vitte-lsp: formatter/formatter.o $(formatter_dependencies)

formatter/main.o formatter/formatter.o: formatter/formatter.h $(headers)

$(BINOUT)/vitte-fmt: $(formatter_objects) $(formatter_dependencies)
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ $(formatter_objects) $(formatter_dependencies) $(LIBS)

$(BINOUT)/vitte-dbg: debugger/main.c debugger/dwarf/line_info.c debugger/dwarf/line_info.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) $(C_DEFINES) $(LDFLAGS) -o $@ debugger/main.c debugger/dwarf/line_info.c

# The copied driver is tiny, and timestamp skew can otherwise leave an old
# installation path in .bin/vitte after the source script changes.
$(BINOUT)/vitte: scripts/vitte $(driver_stamp)
	@mkdir -p -- $(BINOUT)
	@cp scripts/vitte $@
	@chmod 755 $@

$(BINOUT)/vitte-lexer-test: tests/lexer.o src/diagnostic.o src/lex.o src/identifier.o src/utf8.o src/util.o
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ tests/lexer.o src/diagnostic.o src/lex.o src/identifier.o src/utf8.o src/util.o $(LIBS)

$(BINOUT)/vitte-parser-test: tests/parser.o src/diagnostic.o src/ast.o src/parse.o src/lex.o src/identifier.o src/utf8.o src/util.o
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ tests/parser.o src/diagnostic.o src/ast.o src/parse.o src/lex.o src/identifier.o src/utf8.o src/util.o $(LIBS)

.SUFFIXES:
.SUFFIXES: .ssa .c .o .s

src/ast.o: $(headers)
src/check.o: $(headers)
src/emit.o: $(headers)
src/eval.o: $(headers)
src/expr.o: $(headers)
src/gen.o: $(headers)
src/genutil.o: $(headers)
src/identifier.o: $(headers)
src/lex.o: $(headers)
src/main.o: $(headers) $(version_stamp)
src/mod.o: $(headers)
src/parse.o: $(headers)
src/qbe.o: $(headers)
src/qinstr.o: $(headers)
src/qtype.o: $(headers)
src/scope.o: $(headers)
src/type_store.o: $(headers)
src/types.o: $(headers)
src/utf8.o: $(headers)
src/util.o: $(headers)

lsp/main.o: lsp/main.c lsp/server.h
lsp/server.o: lsp/server.c lsp/server.h lsp/json.h lsp/transport.h formatter/formatter.h
lsp/json.o: lsp/json.c lsp/json.h
lsp/transport.o: lsp/transport.c lsp/transport.h
tests/lexer.o: include/identifier.h include/lex.h include/types.h include/utf8.h include/util.h
tests/parser.o: include/ast.h include/identifier.h include/lex.h include/parse.h include/util.h

.c.o:
	@printf 'CC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) $(C_DEFINES) -o $@ $<

.s.o:
	@printf 'AS\t%s\n' '$@'
	@$(AS) $(ASFLAGS) -o $@ $<

.ssa.s:
	@printf 'QBE\t%s\n' '$@'
	@$(QBE) $(QBEFLAGS) -o $@.tmp $<
	@mv $@.tmp $@

clean:
	@rm -rf -- $(VITTECACHE) $(BINOUT) $(vitte_objects) $(lsp_objects) $(formatter_objects) tests/lexer.o tests/parser.o tests/runtime.o

.PHONY: FORCE
FORCE:

$(version_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@value='$(VERSION)'; \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		printf '%s\n' "$$value" > "$@.tmp"; \
		mv "$@.tmp" "$@"

$(build_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@value=$$( { \
		find src include lsp -type f \( -name '*.c' -o -name '*.h' \) -print | LC_ALL=C sort | \
		while IFS= read -r source; do cksum "$$source"; done; \
		printf '%s\n' '$(CC)' '$(CFLAGS)' '$(LDFLAGS)' '$(LIBS)' '$(ARCH)' '$(DEFAULT_TARGET)'; \
	} | cksum); \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		printf '%s\n' "$$value" > "$@.tmp"; \
		mv "$@.tmp" "$@"

$(driver_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@value=$$(cksum scripts/vitte | cksum); \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		printf '%s\n' "$$value" > "$@.tmp"; \
		mv "$@.tmp" "$@"

$(BINOUT)/vitte-runtime.o: rt/vitte.c rt/vitte.h
	@mkdir -p -- $(BINOUT)
	@printf 'CC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) -o $@ rt/vitte.c

$(BINOUT)/vitte-runtime-io.o: rt/vitte_io.c rt/vitte.h
	@mkdir -p -- $(BINOUT)
	@printf 'CC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) -o $@ rt/vitte_io.c

tests/runtime.o: rt/vitte.h

$(BINOUT)/vitte-runtime-test: tests/runtime.o $(BINOUT)/vitte-runtime.o $(BINOUT)/vitte-runtime-io.o
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ tests/runtime.o $(BINOUT)/vitte-runtime.o $(BINOUT)/vitte-runtime-io.o

$(BINOUT)/vitte-memory-runtime-test: tests/memory_runtime.c rt/vitte.c rt/vitte.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) -DVITTE_MEMORY_TESTING -o $@ tests/memory_runtime.c rt/vitte.c

runtime: $(BINOUT)/vitte-runtime.o $(BINOUT)/vitte-runtime-io.o

check:
	@mkdir -p .cache/test-reports
	@set +e; \
		$(MAKE) --no-print-directory $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-lsp $(BINOUT)/vitte-fmt $(BINOUT)/vitte-dbg \
			$(BINOUT)/vitte-runtime-test $(BINOUT)/vitte-memory-runtime-test \
			$(BINOUT)/vitte-lexer-test $(BINOUT)/vitte-parser-test \
			> .cache/test-reports/build.log 2>&1; build_status=$$?; \
		$(PYTHON) tests/infrastructure/run.py --root "$(CURDIR)" --qbe "$(QBE)" --cc "$(CC)" \
			--compiler "$(BINOUT)/vittec" --driver "$(BINOUT)/vitte" \
			--formatter "$(BINOUT)/vitte-fmt" --debugger "$(BINOUT)/vitte-dbg" \
			--lexer-test "$(BINOUT)/vitte-lexer-test" --parser-test "$(BINOUT)/vitte-parser-test" \
			--runtime-test "$(BINOUT)/vitte-runtime-test" --memory-runtime-test "$(BINOUT)/vitte-memory-runtime-test" \
			--build-status "$$build_status"; test_status=$$?; \
		[ "$$build_status" -eq 0 ] && [ "$$test_status" -eq 0 ]

test: check

native-check: $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-runtime-test
	@UBSAN_OPTIONS="$${UBSAN_OPTIONS:+$${UBSAN_OPTIONS}:}halt_on_error=1" VITTE_RUNTIME_TEST_ENV=present $(BINOUT)/vitte-runtime-test
	@UBSAN_OPTIONS="$${UBSAN_OPTIONS:+$${UBSAN_OPTIONS}:}halt_on_error=1" VITTE_ROOT="$(CURDIR)" VITTEC="$(CURDIR)/$(BINOUT)/vittec" \
		QBE="$(QBE)" CC="$(CC)" ./tests/vitte/native "$(CURDIR)/$(BINOUT)/vitte"
	@UBSAN_OPTIONS="$${UBSAN_OPTIONS:+$${UBSAN_OPTIONS}:}halt_on_error=1" VITTE_ROOT="$(CURDIR)" ./tests/stdlib/run "$(CURDIR)/$(BINOUT)/vitte"

install: $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-lsp $(BINOUT)/vitte-fmt $(BINOUT)/vitte-dbg
	mkdir -p "$(DESTDIR)$(BINDIR)" "$(DESTDIR)$(PREFIX)/lib/vitte/package" "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys" "$(DESTDIR)$(PREFIX)/share/doc/vitte"
	install -m 755 $(BINOUT)/vittec "$(DESTDIR)$(BINDIR)/vittec"
	install -m 755 $(BINOUT)/vitte "$(DESTDIR)$(BINDIR)/vitte"
	install -m 755 $(BINOUT)/vitte-lsp "$(DESTDIR)$(BINDIR)/vitte-lsp"
	install -m 755 $(BINOUT)/vitte-fmt "$(DESTDIR)$(BINDIR)/vitte-fmt"
	install -m 755 $(BINOUT)/vitte-dbg "$(DESTDIR)$(BINDIR)/vitte-dbg"
	install -m 644 rt/vitte.c rt/vitte_io.c rt/vitte.h "$(DESTDIR)$(PREFIX)/lib/vitte"
	install -m 644 scripts/vitte_cli.py scripts/vitte_packages.py "$(DESTDIR)$(PREFIX)/lib/vitte/cli/"
	@if [ -d scripts/package-keys ]; then for key in scripts/package-keys/*.pem; do [ -f "$$key" ] || continue; install -m 644 "$$key" "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys/"; done; fi
	install -m 644 VERSION "$(DESTDIR)$(PREFIX)/lib/vitte/VERSION"
	@find package -type f -name '*.vitl' -print | while IFS= read -r source; do \
		destination="$(DESTDIR)$(PREFIX)/lib/vitte/package/$${source#package/}"; \
		mkdir -p "$$(dirname "$$destination")"; \
		install -m 644 "$$source" "$$destination"; \
	done
	install -m 644 package/README.md "$(DESTDIR)$(PREFIX)/lib/vitte/package/README.md"
	install -m 644 package/io/README.md "$(DESTDIR)$(PREFIX)/lib/vitte/package/io/README.md"
	install -m 644 STDLIB.md "$(DESTDIR)$(PREFIX)/lib/vitte/package/STDLIB.md"
	install -m 644 STDLIB.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/STDLIB.md"
	install -m 644 CLI_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/CLI_SYSTEM.md"
	install -m 644 DEBUGGER_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/DEBUGGER_SYSTEM.md"
	install -m 644 PACKAGE_MANAGER.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/PACKAGE_MANAGER.md"
	install -m 644 LSP_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/LSP_SYSTEM.md"
	install -m 644 FORMATTER_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/FORMATTER_SYSTEM.md"
	mkdir -p "$(DESTDIR)$(PREFIX)/share/doc/vitte/lsp" "$(DESTDIR)$(PREFIX)/share/doc/vitte/formatter" "$(DESTDIR)$(PREFIX)/share/doc/vitte/debugger" "$(DESTDIR)$(PREFIX)/share/vitte/editors"
	@find docs/lsp -type f -print | while IFS= read -r source; do \
		destination="$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}"; \
		mkdir -p "$$(dirname "$$destination")"; \
		install -m 644 "$$source" "$$destination"; \
	done
	@find docs/formatter -type f -print | while IFS= read -r source; do \
		destination="$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}"; \
		mkdir -p "$$(dirname "$$destination")"; \
		install -m 644 "$$source" "$$destination"; \
	done
	@find docs/debugger -type f -print | while IFS= read -r source; do \
		destination="$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}"; \
		mkdir -p "$$(dirname "$$destination")"; \
		install -m 644 "$$source" "$$destination"; \
	done
	@find editors -type f \
		! -path '*/.build/*' ! -path '*/build/*' ! -path '*/target/*' \
		! -path '*/node_modules/*' ! -path '*/__pycache__/*' \
		! -name '*.pyc' ! -name '*.o' ! -name '*.a' ! -name '*.so' \
		! -name '*.dylib' ! -name '*.dll' -print | while IFS= read -r source; do \
		destination="$(DESTDIR)$(PREFIX)/share/vitte/$$source"; \
		mkdir -p "$$(dirname "$$destination")"; \
		mode=644; test ! -x "$$source" || mode=755; \
		install -m "$$mode" "$$source" "$$destination"; \
	done

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/vittec" "$(DESTDIR)$(BINDIR)/vitte" "$(DESTDIR)$(BINDIR)/vitte-lsp" "$(DESTDIR)$(BINDIR)/vitte-fmt" "$(DESTDIR)$(BINDIR)/vitte-dbg"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/vitte.c" "$(DESTDIR)$(PREFIX)/lib/vitte/vitte.h"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/vitte_io.c"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/cli/vitte_cli.py" "$(DESTDIR)$(PREFIX)/lib/vitte/cli/vitte_packages.py" "$(DESTDIR)$(PREFIX)/lib/vitte/VERSION"
	@if [ -d scripts/package-keys ]; then for key in scripts/package-keys/*.pem; do [ -f "$$key" ] || continue; rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys/$${key##*/}"; done; fi
	rmdir "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys" 2>/dev/null || true
	rmdir "$(DESTDIR)$(PREFIX)/lib/vitte/cli" 2>/dev/null || true
	@find package -type f -name '*.vitl' -print | while IFS= read -r source; do \
		rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/package/$${source#package/}"; \
	done
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/package/README.md"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/package/io/README.md"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/package/STDLIB.md"
	rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/STDLIB.md"
	rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/CLI_SYSTEM.md"
	rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/DEBUGGER_SYSTEM.md"
	rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/PACKAGE_MANAGER.md"
	rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/LSP_SYSTEM.md"
	rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/FORMATTER_SYSTEM.md"
	@find docs/lsp -type f -print | while IFS= read -r source; do \
		rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}"; \
	done
	@find docs/formatter -type f -print | while IFS= read -r source; do \
		rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}"; \
	done
	@find docs/debugger -type f -print | while IFS= read -r source; do \
		rm -f "$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}"; \
	done
	@find editors -type f \
		! -path '*/.build/*' ! -path '*/build/*' ! -path '*/target/*' \
		! -path '*/node_modules/*' ! -path '*/__pycache__/*' \
		! -name '*.pyc' ! -name '*.o' ! -name '*.a' ! -name '*.so' \
		! -name '*.dylib' ! -name '*.dll' -print | while IFS= read -r source; do \
		rm -f "$(DESTDIR)$(PREFIX)/share/vitte/$$source"; \
	done
	@find docs/lsp -type d -print | sort -r | while IFS= read -r source; do \
		rmdir "$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}" 2>/dev/null || true; \
	done
	@find docs/formatter -type d -print | sort -r | while IFS= read -r source; do \
		rmdir "$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}" 2>/dev/null || true; \
	done
	@find docs/debugger -type d -print | sort -r | while IFS= read -r source; do \
		rmdir "$(DESTDIR)$(PREFIX)/share/doc/vitte/$${source#docs/}" 2>/dev/null || true; \
	done
	@find editors -type d -print | sort -r | while IFS= read -r source; do \
		rmdir "$(DESTDIR)$(PREFIX)/share/vitte/$$source" 2>/dev/null || true; \
	done

.PHONY: FORCE clean check test native-check install uninstall runtime installer-test installer-test-integration diagnose-macos

installer-test:
	@bash installer/tests/run.sh

installer-test-integration:
	@bash installer/tests/run.sh --integration

diagnose-macos:
	@case $$(uname -s) in \
		Darwin) bash installer/macos/diagnose.sh ;; \
		*) printf 'diagnose-macos: only available on macOS\n' >&2; exit 1 ;; \
	esac
