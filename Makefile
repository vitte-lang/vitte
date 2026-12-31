all:

include config.mk

PYTHON = python3
AR ?= ar

VITTE_COMPILER_SANITIZER ?= none
sanitizer_modes = address undefined leak thread memory
ifneq ($(words $(VITTE_COMPILER_SANITIZER)),1)
$(error VITTE_COMPILER_SANITIZER accepts exactly one sanitizer mode)
endif
ifeq ($(VITTE_COMPILER_SANITIZER),none)
compiler_sanitizer_check =
else ifneq ($(filter $(VITTE_COMPILER_SANITIZER),$(sanitizer_modes)),)
override CFLAGS += -fsanitize=$(VITTE_COMPILER_SANITIZER)
override LDFLAGS += -fsanitize=$(VITTE_COMPILER_SANITIZER)
compiler_sanitizer_check = sanitizer-runtime-check
else
$(error VITTE_COMPILER_SANITIZER must be none, address, undefined, leak, thread, or memory)
endif

.PHONY: sanitizer-runtime-check
sanitizer-runtime-check:
	@if [ "$(VITTE_COMPILER_SANITIZER)" = none ]; then \
		echo 'sanitizer-runtime-check: set VITTE_COMPILER_SANITIZER to a sanitizer name' >&2; exit 2; \
	fi
	@$(PYTHON) scripts/check_sanitizer_runtime.py \
		--cc '$(CC)' --cxx '$(CXX)' --sanitizer '$(VITTE_COMPILER_SANITIZER)'

fuzz_dir = $(VITTECACHE)/fuzz/libfuzzer
fuzz_build_stamp = $(fuzz_dir)/build-inputs
fuzz_source_objects = $(addprefix $(fuzz_dir)/src-,ast.o check.o diagnostic.o \
	editor.o eval.o expr.o identifier.o hir.o hardware_profile.o incremental.o profile_metrics.o \
	lex.o main.o mod.o parse.o llvm_backend.o llvm_driver.o mir.o scope.o \
	type_store.o types.o semantic_ids.o semantic_index.o semantic_index_hir.o \
	vfs.o utf8.o util.o)
fuzz_objects = $(fuzz_source_objects) $(fuzz_dir)/llvm-target.o \
	$(fuzz_dir)/lsp-json.o $(fuzz_dir)/lsp-transport.o $(fuzz_dir)/fuzz-all.o
$(fuzz_objects): Makefile

$(fuzz_build_stamp): FORCE
	@mkdir -p -- $(fuzz_dir)
	@value=$$(python3 scripts/build_fingerprint.py --root . \
		--tree src --tree include --tree lsp --tree tests --suffix .c --suffix .h \
		--file Makefile --file config.mk --file scripts/build_fingerprint.py \
		--value "CC=$(CC)" --value "CC_VERSION=$$($(CC) --version 2>/dev/null | sed -n '1p')" \
		--value "CXX=$(CXX)" --value "CXX_VERSION=$$($(CXX) --version 2>/dev/null | sed -n '1p')" \
		--value "CFLAGS=$(CFLAGS)" --value "LLVM_CONFIG=$(LLVM_CONFIG)" \
		--value "LLVM_VERSION=$$($(LLVM_CONFIG) --version)" \
		--value "LLVM_LINK_MODE=$(LLVM_LINK_MODE)" --value "LLVM_JIT=$(LLVM_JIT)"); \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		temporary="$@.tmp.$$$$"; printf '%s\n' "$$value" > "$$temporary"; \
		mv "$$temporary" "$@"

$(fuzz_dir)/src-%.o: src/%.c $(headers) $(fuzz_build_stamp) $(llvm_build_stamp)
	@mkdir -p -- $(fuzz_dir)
	@printf 'FUZZCC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) -fsanitize=fuzzer-no-link,address,undefined \
		$(C_DEFINES) $(llvm_target_init_define) $(llvm_jit_define) \
		$$($(LLVM_CONFIG) --cflags) -o $@ $<

$(fuzz_dir)/src-main.o: src/main.c $(headers) $(fuzz_build_stamp) $(llvm_build_stamp)
	@mkdir -p -- $(fuzz_dir)
	@printf 'FUZZCC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) -fsanitize=fuzzer-no-link,address,undefined \
		$(C_DEFINES) -DVITTE_HAS_LLVM -DVITTE_FUZZING \
		$(llvm_target_init_define) $(llvm_jit_define) \
		$$($(LLVM_CONFIG) --cflags) -Dmain=vittec_fuzz_main -o $@ $<

$(fuzz_dir)/llvm-target.o: src/llvm_target.cpp include/llvm_target.h $(fuzz_build_stamp) $(llvm_build_stamp)
	@mkdir -p -- $(fuzz_dir)
	@printf 'FUZZCXX\t%s\n' '$@'
	@$(CXX) -c $(filter-out -std=%,$(CFLAGS)) \
		-fsanitize=fuzzer-no-link,address,undefined $(llvm_target_init_define) \
		$$($(LLVM_CONFIG) --cxxflags | sed 's/-I/-isystem /g') -o $@ $<

$(fuzz_dir)/lsp-json.o: lsp/json.c lsp/json.h $(fuzz_build_stamp)
	@mkdir -p -- $(fuzz_dir)
	@$(CC) -c $(CFLAGS) -fsanitize=fuzzer-no-link,address,undefined \
		-Ilsp -o $@ $<

$(fuzz_dir)/lsp-transport.o: lsp/transport.c lsp/transport.h $(fuzz_build_stamp)
	@mkdir -p -- $(fuzz_dir)
	@$(CC) -c $(CFLAGS) -fsanitize=fuzzer-no-link,address,undefined \
		-Ilsp -o $@ $<

$(fuzz_dir)/fuzz-all.o: tests/fuzz/fuzz_all.c $(fuzz_build_stamp)
	@mkdir -p -- $(fuzz_dir)
	@$(CC) -c $(CFLAGS) -fsanitize=fuzzer-no-link,address,undefined \
		-Iinclude -Ilsp -o $@ $<

$(fuzz_dir)/vitte-fuzz: $(fuzz_objects)
	@printf 'FUZZLD\t%s\n' '$@'
	@$(CXX) -fsanitize=fuzzer,address,undefined -pthread \
		$(llvm_system_link_dirs) -o $@ $(fuzz_objects) $(LIBS) \
		$$($(LLVM_CONFIG) $(llvm_link_flag) --ldflags --system-libs --libs $(llvm_link_components))

fuzz-libfuzzer: $(fuzz_dir)/vitte-fuzz

fuzz-libfuzzer-smoke: fuzz-libfuzzer
	@mkdir -p -- $(fuzz_dir)/artifacts
	@python3 -c 'from pathlib import Path; import shutil; target = Path("$(fuzz_dir)/smoke-corpus"); shutil.rmtree(target, ignore_errors=True); shutil.copytree("tests/fuzz/corpus/all", target)'
	@$(fuzz_dir)/vitte-fuzz -runs=100 -max_len=65536 -timeout=10 \
		-artifact_prefix=$(fuzz_dir)/artifacts/ $(fuzz_dir)/smoke-corpus

host_os = $(shell uname -s 2>/dev/null)
ifeq ($(host_os),Darwin)
archive_flags = rcs
archive_environment = ZERO_AR_DATE=1
else
archive_flags = rcsD
archive_environment =
endif
ifeq ($(host_os),Darwin)
libvitte_shared = $(BINOUT)/libvitte.dylib
else ifneq ($(filter Windows_NT MINGW% MSYS%,$(OS) $(host_os)),)
libvitte_shared =
else
libvitte_shared = $(BINOUT)/libvitte.so
endif
libvitte_static = $(BINOUT)/libvitte.a
$(libvitte_static): Makefile
libvitte_pic_objects = $(VITTECACHE)/libvitte/libvitte.o \
	$(VITTECACHE)/libvitte/vfs.o $(VITTECACHE)/libvitte/semantic_ids.o

all: $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-lsp $(BINOUT)/vitte-fmt $(BINOUT)/vitte-dbg $(libvitte_static) $(libvitte_shared)

C_DEFINES = \
	-DVERSION='"'"$(VERSION)"'"' \
	-DDEFAULT_TARGET='"$(DEFAULT_TARGET)"'

headers = \
	include/build_security.h \
	include/ast.h \
	include/check.h \
	include/diagnostic.h \
	include/editor.h \
	include/eval.h \
	include/expr.h \
	include/hir.h \
	include/hardware_profile.h \
	include/llvm_backend.h \
	include/llvm_driver.h \
	include/llvm_target.h \
	include/libvitte.h \
	include/identifier.h \
	include/incremental.h \
	include/lex.h \
	include/mir.h \
	include/mod.h \
	include/parse.h \
	include/profile_metrics.h \
	include/scope.h \
	include/semantic_index.h \
	include/type_store.h \
	include/types.h \
	include/vfs.h \
	include/utf8.h \
	include/util.h

vitte_objects = \
	src/ast.o \
	src/check.o \
	src/diagnostic.o \
	src/editor.o \
	src/eval.o \
	src/expr.o \
	src/identifier.o \
	src/hir.o \
	src/hardware_profile.o \
	src/incremental.o \
	src/lex.o \
	src/main.o \
	src/mod.o \
	src/parse.o \
	src/profile_metrics.o \
	src/llvm_backend.o \
	src/llvm_driver.o \
	src/llvm_target.o \
	src/mir.o \
	src/scope.o \
	src/type_store.o \
	src/types.o \
	src/semantic_ids.o \
	src/semantic_index.o \
	src/semantic_index_hir.o \
	src/vfs.o \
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
llvm_build_stamp = $(VITTECACHE)/llvm-build-inputs
llvm_link_flag = $(if $(filter static,$(LLVM_LINK_MODE)),--link-static,--link-shared)
llvm_link_driver = $(CXX)
llvm_orc_available = $(shell $(LLVM_CONFIG) --components 2>/dev/null | tr ' ' '\n' | grep -Fx orcjit >/dev/null && printf yes)
ifeq ($(filter $(LLVM_JIT),auto on off),)
$(error LLVM_JIT must be auto, on, or off)
endif
ifeq ($(LLVM_JIT),on)
ifneq ($(llvm_orc_available),yes)
$(error LLVM_JIT=on requires the LLVM orcjit component)
endif
llvm_jit_enabled = 1
else ifeq ($(LLVM_JIT),off)
llvm_jit_enabled = 0
else
llvm_jit_enabled = $(if $(filter yes,$(llvm_orc_available)),1,0)
endif
llvm_jit_component = $(if $(filter 1,$(llvm_jit_enabled)),orcjit,)
llvm_jit_define = $(if $(filter 1,$(llvm_jit_enabled)),-DVITTE_HAS_LLVM_ORC,)
llvm_link_components = core analysis bitwriter mc $(llvm_jit_component) passes native target targetparser nativecodegen
thread_link_flag = $(if $(filter Windows_NT,$(OS)),,-pthread)
llvm_target_init_define = $(if $(filter shared,$(LLVM_LINK_MODE)),-DVITTE_LLVM_SHARED_TARGETS,)
llvm_abi_exports = \
	-e vitte_abi_echo_bool -e vitte_abi_echo_i8 -e vitte_abi_echo_u8 \
	-e vitte_abi_echo_i16 -e vitte_abi_echo_u16 \
	-e vitte_abi_echo_i32 -e vitte_abi_echo_u32 \
	-e vitte_abi_echo_i64 -e vitte_abi_echo_u64 \
	-e vitte_abi_echo_f32 -e vitte_abi_echo_f64 -e vitte_abi_echo_string \
	-e vitte_abi_from_c_bool -e vitte_abi_from_c_i8 -e vitte_abi_from_c_u8 \
	-e vitte_abi_from_c_i16 -e vitte_abi_from_c_u16 \
	-e vitte_abi_from_c_i32 -e vitte_abi_from_c_u32 \
	-e vitte_abi_from_c_i64 -e vitte_abi_from_c_u64 \
	-e vitte_abi_from_c_f32 -e vitte_abi_from_c_f64 -e vitte_abi_from_c_string
llvm_system_link_dirs = $(shell python3 scripts/llvm_toolchain.py \
	--llvm-config "$(LLVM_CONFIG)" --llvm-dir "$(LLVM_DIR)" \
	--link-mode "$(LLVM_LINK_MODE)" --system-link-dirs)

$(BINOUT)/vittec: $(vitte_objects)
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(llvm_link_driver) $(LDFLAGS) $(thread_link_flag) $(llvm_system_link_dirs) -o $@ $(vitte_objects) $(LIBS) \
			$$($(LLVM_CONFIG) $(llvm_link_flag) --ldflags --system-libs --libs $(llvm_link_components))

ifneq ($(compiler_sanitizer_check),)
$(BINOUT)/vittec: | $(compiler_sanitizer_check)
endif

$(libvitte_static): src/libvitte.o src/vfs.o src/semantic_ids.o
	@mkdir -p -- $(BINOUT)
	@printf 'AR\t%s\n' '$@'
	@$(archive_environment) $(AR) $(archive_flags) $@ src/libvitte.o src/vfs.o src/semantic_ids.o

$(VITTECACHE)/libvitte/%.o: src/%.c $(build_stamp) $(headers)
	@mkdir -p -- $(VITTECACHE)/libvitte
	@printf 'PIC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) -fPIC -DVITTE_BUILD_SHARED -DVITTE_LIB_BUILD -o $@ $<

$(VITTECACHE)/libvitte/vfs.o: include/vfs.h include/semantic_ids.h
$(VITTECACHE)/libvitte/semantic_ids.o: include/semantic_ids.h
$(VITTECACHE)/libvitte/libvitte.o: include/libvitte.h include/vfs.h

ifeq ($(host_os),Darwin)
$(libvitte_shared): $(libvitte_pic_objects)
	@mkdir -p -- $(BINOUT)
	@printf 'DYLIB\t%s\n' '$@'
	@$(CC) -dynamiclib -Wl,-install_name,@rpath/libvitte.dylib \
		-Wl,-compatibility_version,1.0 -Wl,-current_version,1.0 \
		-o $@ $(libvitte_pic_objects) $(LIBS)
else ifeq ($(libvitte_shared),$(BINOUT)/libvitte.so)
$(libvitte_shared): $(libvitte_pic_objects)
	@mkdir -p -- $(BINOUT)
	@printf 'SHLIB\t%s\n' '$@'
	@$(CC) -shared -Wl,-soname,libvitte.so -o $@ $(libvitte_pic_objects) $(LIBS)
endif

libvitte: $(libvitte_static) $(libvitte_shared)

$(BINOUT)/vitte-lsp: $(lsp_objects) src/vfs.o src/semantic_ids.o
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ $(lsp_objects) src/vfs.o src/semantic_ids.o formatter/formatter.o $(formatter_dependencies) $(LIBS)

formatter_objects = \
	formatter/main.o \
	formatter/formatter.o

test_objects = \
	tests/lexer.o \
	tests/parser.o \
	tests/runtime.o

# Object files and test binaries are tracked in this repository, so
# timestamps alone can hide source or header changes after a checkout.
$(vitte_objects) $(lsp_objects) $(formatter_objects) $(test_objects): $(build_stamp)
$(vitte_objects): $(llvm_build_stamp)
$(BINOUT)/vitte-dbg $(BINOUT)/vitte-runtime.o \
		$(BINOUT)/vitte-runtime-io.o $(BINOUT)/vitte-memory-runtime-test: $(build_stamp)

formatter_dependencies = \
	src/ast.o \
	src/diagnostic.o \
	src/profile_metrics.o \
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

$(BINOUT)/vitte-dbg: debugger/main.c
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) $(C_DEFINES) $(LDFLAGS) -o $@ debugger/main.c

# The copied driver is tiny, and timestamp skew can otherwise leave an old
# installation path in .bin/vitte after the source script changes.
$(BINOUT)/vitte: scripts/vitte $(driver_stamp)
	@mkdir -p -- $(BINOUT)
	@cp scripts/vitte $@
	@chmod 755 $@

$(BINOUT)/vitte-lexer-test: tests/lexer.o src/diagnostic.o src/lex.o src/profile_metrics.o src/identifier.o src/utf8.o src/util.o
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ tests/lexer.o src/diagnostic.o src/lex.o src/profile_metrics.o src/identifier.o src/utf8.o src/util.o $(LIBS)

$(BINOUT)/vitte-parser-test: tests/parser.o src/diagnostic.o src/ast.o src/parse.o src/lex.o src/profile_metrics.o src/identifier.o src/utf8.o src/util.o
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(LDFLAGS) -o $@ tests/parser.o src/diagnostic.o src/ast.o src/parse.o src/lex.o src/profile_metrics.o src/identifier.o src/utf8.o src/util.o $(LIBS)

.SUFFIXES:
.SUFFIXES: .ssa .c .o .s

src/ast.o: $(headers)
src/check.o: $(headers)
src/eval.o: $(headers)
src/expr.o: $(headers)
src/identifier.o: $(headers)
src/hir.o: $(headers)
src/incremental.o: $(headers)
src/lex.o: $(headers)
src/main.o: $(headers) $(version_stamp)
src/mod.o: $(headers)
src/parse.o: $(headers)
src/llvm_backend.o: $(headers) $(llvm_build_stamp)
src/llvm_driver.o: $(headers)
src/scope.o: $(headers)
src/type_store.o: $(headers)
src/types.o: $(headers)
src/vfs.o: include/vfs.h include/compat/windows.h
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

clean:
	@python3 scripts/clean_build.py --root . --path "$(VITTECACHE)" --path "$(BINOUT)"

.PHONY: FORCE
FORCE:

$(version_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@value='$(VERSION)'; \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		temporary="$@.tmp.$$$$"; printf '%s\n' "$$value" > "$$temporary"; \
		mv "$$temporary" "$@"

$(build_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@value=$$(python3 scripts/build_fingerprint.py --root . \
		--tree src --tree include --tree lsp --tree formatter --tree tests --tree rt --tree debugger \
		--suffix .c --suffix .h --file Makefile --file config.mk \
		--file scripts/build_fingerprint.py \
		--value "CC=$(CC)" --value "CC_VERSION=$$($(CC) --version 2>/dev/null | sed -n '1p')" \
		--value "CXX=$(CXX)" --value "CXX_VERSION=$$($(CXX) --version 2>/dev/null | sed -n '1p')" \
		--value "CFLAGS=$(CFLAGS)" --value "LDFLAGS=$(LDFLAGS)" --value "LIBS=$(LIBS)" \
		--value "AR=$(AR)" --value "ARCH=$(ARCH)" --value "DEFAULT_TARGET=$(DEFAULT_TARGET)"); \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		temporary="$@.tmp.$$$$"; printf '%s\n' "$$value" > "$$temporary"; \
		mv "$$temporary" "$@"

$(driver_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@value=$$(python3 scripts/build_fingerprint.py --root . \
		--file Makefile --file scripts/vitte --file scripts/build_fingerprint.py \
		--value "VERSION=$(VERSION)"); \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		temporary="$@.tmp.$$$$"; printf '%s\n' "$$value" > "$$temporary"; \
		mv "$$temporary" "$@"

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
	@$(CC) $(LDFLAGS) $(if $(filter Windows_NT,$(OS)),,-pthread) -o $@ tests/runtime.o $(BINOUT)/vitte-runtime.o $(BINOUT)/vitte-runtime-io.o

$(BINOUT)/vitte-memory-runtime-test: tests/memory_runtime.c rt/vitte.c rt/vitte.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) -DVITTE_MEMORY_TESTING -o $@ tests/memory_runtime.c rt/vitte.c

$(BINOUT)/vitte-incremental-test: tests/incremental.c src/incremental.c src/hardware_profile.c include/incremental.h include/hardware_profile.h include/util.h include/compat/windows.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) $(C_DEFINES) $(LDFLAGS) $(thread_link_flag) -o $@ tests/incremental.c src/incremental.c src/hardware_profile.c

$(BINOUT)/vitte-semantic-index-test: tests/semantic_index.c src/semantic_index.c src/hardware_profile.c src/util.c include/semantic_index.h include/semantic_ids.h include/hardware_profile.h include/diagnostic.h include/util.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/semantic_index.c src/semantic_index.c src/hardware_profile.c src/util.c

$(BINOUT)/vitte-semantic-index-hir-test: tests/semantic_index_hir.c src/semantic_index.c src/semantic_index_hir.c src/hardware_profile.c src/util.c include/semantic_index.h include/hir.h include/semantic_ids.h include/hardware_profile.h include/diagnostic.h include/util.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/semantic_index_hir.c src/semantic_index.c src/semantic_index_hir.c src/hardware_profile.c src/util.c

$(BINOUT)/vitte-hardware-profile-test: tests/hardware_profile.c src/hardware_profile.c include/hardware_profile.h
	@mkdir -p -- $(BINOUT)
	@printf 'CCLD\t%s\n' '$@'
	@$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/hardware_profile.c src/hardware_profile.c

hardware-profile-check: $(BINOUT)/vitte-hardware-profile-test
	@$(BINOUT)/vitte-hardware-profile-test

semantic-index-check: $(BINOUT)/vitte-semantic-index-test $(BINOUT)/vitte-semantic-index-hir-test
	@$(BINOUT)/vitte-semantic-index-test
	@$(BINOUT)/vitte-semantic-index-hir-test

incremental-check: $(BINOUT)/vitte-incremental-test
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-incremental-engine.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		$(BINOUT)/vitte-incremental-test "$$tmpdir"; \
		echo 'incremental-check: content queries, transitive invalidation, persistent payloads, bounded DAG scheduling, priorities, memory reservations, cancellation, and parallel work passed'

runtime: $(BINOUT)/vitte-runtime.o $(BINOUT)/vitte-runtime-io.o

check:
	@mkdir -p .cache/test-reports
	@set +e; \
		$(MAKE) --no-print-directory $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-lsp $(BINOUT)/vitte-fmt $(BINOUT)/vitte-dbg \
			$(BINOUT)/vitte-runtime-test $(BINOUT)/vitte-memory-runtime-test \
			$(BINOUT)/vitte-incremental-test $(BINOUT)/vitte-semantic-index-test \
			$(BINOUT)/vitte-semantic-index-hir-test \
			$(BINOUT)/vitte-lexer-test $(BINOUT)/vitte-parser-test \
			> .cache/test-reports/build.log 2>&1; build_status=$$?; \
		$(PYTHON) tests/infrastructure/run.py --root "$(CURDIR)" --llvm-config "$(LLVM_CONFIG)" --cc "$(CC)" \
			--compiler "$(BINOUT)/vittec" --driver "$(BINOUT)/vitte" \
			--formatter "$(BINOUT)/vitte-fmt" --debugger "$(BINOUT)/vitte-dbg" \
			--lexer-test "$(BINOUT)/vitte-lexer-test" --parser-test "$(BINOUT)/vitte-parser-test" \
			--runtime-test "$(BINOUT)/vitte-runtime-test" --memory-runtime-test "$(BINOUT)/vitte-memory-runtime-test" \
			--build-status "$$build_status"; test_status=$$?; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-check-incremental.XXXXXX"); incremental_status=$$?; \
		if [ "$$incremental_status" -eq 0 ]; then $(BINOUT)/vitte-incremental-test "$$tmpdir" || incremental_status=$$?; rm -rf "$$tmpdir"; fi; \
		semantic_index_status=0; $(BINOUT)/vitte-semantic-index-test || semantic_index_status=$$?; \
		$(BINOUT)/vitte-semantic-index-hir-test || semantic_index_status=$$?; \
		[ "$$build_status" -eq 0 ] && [ "$$test_status" -eq 0 ] && [ "$$incremental_status" -eq 0 ] && [ "$$semantic_index_status" -eq 0 ]

test: check

# LLVM C API integration check for the production compiler backend.
llvm-check: llvm-verifier-check
	@set -eu; \
		python3 scripts/llvm_toolchain.py --llvm-config "$(LLVM_CONFIG)" \
			--llvm-dir "$(LLVM_DIR)" --minimum "$(LLVM_MIN_VERSION)" \
			--llvm-version "$(LLVM_VERSION)" \
			--link-mode "$(LLVM_LINK_MODE)" --jit "$(LLVM_JIT)" >/dev/null; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-llvm-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		$(CC) $(CFLAGS) $$($(LLVM_CONFIG) --cflags) -c -o "$$tmpdir/llvm-smoke.o" tests/llvm/smoke.c; \
		$(llvm_link_driver) $(LDFLAGS) $(llvm_system_link_dirs) \
			-o "$$tmpdir/llvm-smoke" "$$tmpdir/llvm-smoke.o" \
			$$($(LLVM_CONFIG) $(llvm_link_flag) --ldflags --system-libs --libs core analysis bitwriter passes native target nativecodegen); \
		"$$tmpdir/llvm-smoke"

$(BINOUT)/vitte-llvm-verifier-test: tests/llvm/verifier-invalid.c $(llvm_build_stamp)
	@mkdir -p -- $(BINOUT) $(VITTECACHE)
	@printf 'CC\t%s\n' '$(VITTECACHE)/llvm-verifier-invalid.o'
	@$(CC) -c $(CFLAGS) $$($(LLVM_CONFIG) --cflags) \
		-o $(VITTECACHE)/llvm-verifier-invalid.o tests/llvm/verifier-invalid.c
	@printf 'CXXLD\t%s\n' '$@'
	@$(llvm_link_driver) $(LDFLAGS) $(llvm_system_link_dirs) -o $@ \
		$(VITTECACHE)/llvm-verifier-invalid.o \
		$$($(LLVM_CONFIG) $(llvm_link_flag) --ldflags --system-libs --libs core analysis)

llvm-verifier-check: $(BINOUT)/vittec $(BINOUT)/vitte-llvm-verifier-test
	@set -eu; \
		$(BINOUT)/vitte-llvm-verifier-test; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-llvm-verifier.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		llvm_bindir=$$($(LLVM_CONFIG) --bindir); \
		opt="$$llvm_bindir/opt"; \
		if [ ! -x "$$opt" ] && [ -x "$$llvm_bindir/opt.exe" ]; then opt="$$llvm_bindir/opt.exe"; fi; \
		if [ -x "$$opt" ]; then \
			for optimization in O0 O1 O2 O3 Os Oz; do \
				ir="$$tmpdir/fixture-$$optimization.ll"; \
				bitcode="$$tmpdir/fixture-$$optimization.bc"; \
				$(BINOUT)/vittec -$$optimization --emit=llvm-ir \
					-o "$$ir" tests/llvm/llvm-native.vit; \
				"$$opt" -passes=verify -disable-output "$$ir"; \
				$(BINOUT)/vittec -$$optimization --emit=llvm-bc \
					-o "$$bitcode" tests/llvm/llvm-native.vit; \
				"$$opt" -passes=verify -disable-output "$$bitcode"; \
			done; \
			echo 'LLVM verifier: emitted IR and bitcode passed at O0/O1/O2/O3/Os/Oz'; \
		else \
			echo 'LLVM verifier: opt unavailable; in-process LLVM C API verifier checks passed'; \
		fi

# Compile-only AOT reproducibility check. It never launches generated programs.
llvm-repro-check: $(BINOUT)/vittec $(libvitte_static)
	@python3 tests/llvm/repro-check.py --compiler "$(BINOUT)/vittec" \
		--llvm-config "$(LLVM_CONFIG)" --make-archive "$(libvitte_static)"

differential-check: llvm-native-check llvm-incremental-check llvm-jit-check \
		$(BINOUT)/vitte-lsp
	@python3 tests/llvm/differential-check.py "$(BINOUT)/vittec" \
		"$(BINOUT)/vitte-lsp" "$(CC)" "$(LLVM_CONFIG)" \
		"$(llvm_jit_enabled)"

benchmark-industrial: $(BINOUT)/vittec $(BINOUT)/vitte-lsp
	@python3 benchmarks/compiler/industrial.py --root "$(CURDIR)" \
		--compiler "$(CURDIR)/$(BINOUT)/vittec" --server "$(CURDIR)/$(BINOUT)/vitte-lsp" \
		--cc "$(CC)" --llvm-config "$(LLVM_CONFIG)" $(BENCH_ARGS)

# The conformance corpus is mapped to the active grammar and documented
# semantics. Run every mapped suite even after a failure so one invocation
# reports the full state without maintaining a second set of golden results.
conformance-check:
	@python3 tests/conformance/run.py --root "$(CURDIR)"
	@set +e; failed=0; \
	for target in check native-check llvm-native-check llvm-abi-check \
		llvm-target-matrix-check llvm-os-matrix-check llvm-verifier-check \
		differential-check; do \
		echo "conformance-check: running $$target"; \
		$(MAKE) --no-print-directory "$$target"; result=$$?; \
		if [ "$$result" -ne 0 ]; then failed=1; echo "conformance-check: $$target failed"; fi; \
	done; \
	if [ "$$failed" -ne 0 ]; then \
		echo 'conformance-check: one or more mapped suites failed' >&2; exit 1; \
	fi; \
	echo 'conformance-check: all mapped suites passed'

src/main.o: src/main.c $(headers) $(version_stamp) $(llvm_build_stamp)
	@printf 'CC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) $(C_DEFINES) -DVITTE_HAS_LLVM \
		$$($(LLVM_CONFIG) --cflags) -o $@ src/main.c

src/llvm_backend.o: src/llvm_backend.c include/llvm_backend.h $(headers)
	@printf 'CC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) $(llvm_target_init_define) $(llvm_jit_define) $$($(LLVM_CONFIG) --cflags) -o $@ src/llvm_backend.c

src/llvm_driver.o: src/llvm_driver.c include/llvm_driver.h
	@printf 'CC\t%s\n' '$@'
	@$(CC) -c $(CFLAGS) -o $@ src/llvm_driver.c

src/llvm_target.o: src/llvm_target.cpp include/llvm_target.h
	@printf 'CXX\t%s\n' '$@'
	@$(CXX) -c $(filter-out -std=%,$(CFLAGS)) $(llvm_target_init_define) \
		$$($(LLVM_CONFIG) --cxxflags | sed 's/-I/-isystem /g') -o $@ src/llvm_target.cpp

$(llvm_build_stamp): FORCE
	@mkdir -p -- $(VITTECACHE)
	@command -v "$(LLVM_CONFIG)" >/dev/null 2>&1 || { echo "llvm-build: llvm-config not found: $(LLVM_CONFIG)" >&2; exit 1; }
	@python3 scripts/llvm_toolchain.py --llvm-config "$(LLVM_CONFIG)" \
		--llvm-dir "$(LLVM_DIR)" --minimum "$(LLVM_MIN_VERSION)" \
		--llvm-version "$(LLVM_VERSION)" --link-mode "$(LLVM_LINK_MODE)" \
		--jit "$(LLVM_JIT)" >/dev/null
	@value=$$(python3 scripts/build_fingerprint.py --root . \
		--file Makefile --file config.mk --file scripts/build_fingerprint.py \
		--value "CC=$(CC)" --value "CC_VERSION=$$($(CC) --version 2>/dev/null | sed -n '1p')" \
		--value "CXX=$(CXX)" --value "CXX_VERSION=$$($(CXX) --version 2>/dev/null | sed -n '1p')" \
		--value "CFLAGS=$(CFLAGS)" --value "LDFLAGS=$(LDFLAGS)" --value "LIBS=$(LIBS)" \
		--value "LLVM_CONFIG=$(LLVM_CONFIG)" --value "LLVM_VERSION=$$($(LLVM_CONFIG) --version)" \
		--value "LLVM_TARGET=$$($(LLVM_CONFIG) --host-target)" \
		--value "LLVM_TARGETS=$$($(LLVM_CONFIG) --targets-built)" \
		--value "LLVM_CFLAGS=$$($(LLVM_CONFIG) --cflags)" \
		--value "LLVM_LINK_FLAGS=$$($(LLVM_CONFIG) $(llvm_link_flag) --ldflags --system-libs --libs $(llvm_link_components))" \
		--value "LLVM_DIR=$(LLVM_DIR)" --value "LLVM_MIN_VERSION=$(LLVM_MIN_VERSION)" \
		--value "LLVM_VERSION_PIN=$(LLVM_VERSION)" --value "LLVM_LINK_MODE=$(LLVM_LINK_MODE)" \
		--value "LLVM_JIT=$(LLVM_JIT)"); \
		if [ -f "$@" ] && [ "$$(cat "$@")" = "$$value" ]; then exit 0; fi; \
		temporary="$@.tmp.$$$$"; printf '%s\n' "$$value" > "$$temporary"; \
		mv "$$temporary" "$@"

llvm-info:
	@python3 scripts/llvm_toolchain.py --llvm-config "$(LLVM_CONFIG)" \
		--llvm-dir "$(LLVM_DIR)" --minimum "$(LLVM_MIN_VERSION)" \
		--llvm-version "$(LLVM_VERSION)" \
		--link-mode "$(LLVM_LINK_MODE)" --jit "$(LLVM_JIT)"

llvm-abi-check: $(BINOUT)/vittec $(BINOUT)/vitte-runtime.o
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-abi-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		printf '#include "rt/vitte.h"\nint main() { return vitte_os_process_id() == 0; }\n' | \
			$(CXX) -std=c++17 -x c++ -I. - -x none $(BINOUT)/vitte-runtime.o \
			-o "$$tmpdir/runtime-header-cxx"; \
		"$$tmpdir/runtime-header-cxx"; \
		case "$$(uname -s)" in \
			Darwin) shared_suffix=.dylib; library_path=DYLD_LIBRARY_PATH ;; \
			Linux) shared_suffix=.so; library_path=LD_LIBRARY_PATH ;; \
			*) echo "llvm-abi-check: shared ABI execution needs macOS or Linux" >&2; exit 1 ;; \
		esac; \
		$(BINOUT)/vittec build $(llvm_abi_exports) \
			--relocation-model=pic tests/llvm/abi.vit \
			--emit=staticlib -o "$$tmpdir/libvitte-abi.a"; \
		$(CC) -std=c11 -I. tests/llvm/abi_host.c \
			"$$tmpdir/libvitte-abi.a" -o "$$tmpdir/abi-static"; \
		"$$tmpdir/abi-static" > "$$tmpdir/c-abi-layout.txt"; \
		$(BINOUT)/vittec build \
			-e vitte_abi_echo_bool -e vitte_abi_echo_i8 -e vitte_abi_echo_u8 \
			-e vitte_abi_echo_i16 -e vitte_abi_echo_u16 \
			-e vitte_abi_echo_i32 -e vitte_abi_echo_u32 \
			-e vitte_abi_echo_i64 -e vitte_abi_echo_u64 \
			-e vitte_abi_echo_f32 -e vitte_abi_echo_f64 -e vitte_abi_echo_string \
			tests/llvm/abi-export.vit --emit=sharedlib \
			-o "$$tmpdir/libvitte-abi$$shared_suffix"; \
		$(CC) -std=c11 -DVITTE_ABI_EXPORTS_ONLY -I. tests/llvm/abi_host.c \
			"$$tmpdir/libvitte-abi$$shared_suffix" -Wl,-rpath,"$$tmpdir" \
			-o "$$tmpdir/abi-shared"; \
		if [ "$$library_path" = DYLD_LIBRARY_PATH ]; then \
			DYLD_LIBRARY_PATH="$$tmpdir$${DYLD_LIBRARY_PATH:+:$$DYLD_LIBRARY_PATH}" "$$tmpdir/abi-shared"; \
		else \
			LD_LIBRARY_PATH="$$tmpdir$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}" "$$tmpdir/abi-shared"; \
		fi; \
		target_triple=$$($(LLVM_CONFIG) --host-target); \
		$(BINOUT)/vittec --target-info="$$target_triple" > "$$tmpdir/target-info.txt"; \
		grep -F 'endianness: ' "$$tmpdir/target-info.txt" >/dev/null; \
		grep -F 'abi-type i8/u8: size=1 align=1' "$$tmpdir/target-info.txt" >/dev/null; \
		grep -F 'vitte-string: size=' "$$tmpdir/target-info.txt" >/dev/null; \
		expected_string_layout=$$(grep '^vitte-string:' "$$tmpdir/target-info.txt"); \
		grep -Fx "$$expected_string_layout" "$$tmpdir/c-abi-layout.txt" >/dev/null; \
		if [ "$(LLVM_LINK_MODE)" = shared ]; then \
			$(BINOUT)/vittec --target-info=powerpc64-unknown-linux-gnu > "$$tmpdir/powerpc-abi.txt"; \
			grep -F 'endianness: big' "$$tmpdir/powerpc-abi.txt" >/dev/null; \
			$(BINOUT)/vittec --target-info=i386-unknown-linux-gnu > "$$tmpdir/i386-abi.txt"; \
			grep -F 'pointer-size: 4 bytes' "$$tmpdir/i386-abi.txt" >/dev/null; \
			$(BINOUT)/vittec --target=i386-unknown-linux-gnu \
				-e vitte_abi_echo_i32 --emit=obj -o "$$tmpdir/i386-abi.o" \
				tests/llvm/abi-export.vit; \
			elf_class=$$(od -An -tu1 -j4 -N1 "$$tmpdir/i386-abi.o" | tr -d ' \n'); \
			[ "$$elf_class" = 1 ] || { echo 'llvm-abi-check: i386 did not emit ELF32' >&2; exit 1; }; \
		fi; \
		for aggregate_fixture in tests/llvm/unsupported-abi-aggregate.vit \
			tests/llvm/unsupported-abi-aggregate-return.vit; do \
			if $(BINOUT)/vittec --emit=obj "$$aggregate_fixture" \
				-o "$$tmpdir/unsupported-abi.o" > "$$tmpdir/unsupported-abi.stdout" \
				2> "$$tmpdir/unsupported-abi.stderr"; then \
				echo "llvm-abi-check: aggregate C ABI was silently accepted" >&2; exit 1; \
			fi; \
			grep -F "C ABI lowering for this by-value Vitte structure is not implemented for the current target" \
				"$$tmpdir/unsupported-abi.stderr" >/dev/null; \
		done; \
		$(BINOUT)/vittec --emit-llvm-ir tests/llvm/abi-string.vit \
			-o "$$tmpdir/string-abi.ll"; \
		host_triple=$$($(LLVM_CONFIG) --host-target); \
		case "$$host_triple" in \
			x86_64-*) grep -F 'ptr byval({ ptr, i64, i64 }) align 8' "$$tmpdir/string-abi.ll" >/dev/null ;; \
			*) grep -F 'ptr align 8)' "$$tmpdir/string-abi.ll" >/dev/null ;; \
		esac || { echo 'llvm-abi-check: String parameter ABI classification mismatch' >&2; exit 1; }; \
		grep -F 'ptr sret({ ptr, i64, i64 }) align 8' \
			"$$tmpdir/string-abi.ll" >/dev/null || { \
			echo 'llvm-abi-check: String result is missing its sret ABI representation' >&2; exit 1; \
		}; \
		if printf '%s\n' "$$($(LLVM_CONFIG) --targets-built)" | tr ' ' '\n' | grep -Fx X86 >/dev/null; then \
			$(BINOUT)/vittec --target=x86_64-apple-darwin \
				--emit-llvm-ir tests/llvm/abi-string.vit \
				-o "$$tmpdir/string-x86_64-abi.ll"; \
			grep -F 'ptr byval({ ptr, i64, i64 }) align 8' \
				"$$tmpdir/string-x86_64-abi.ll" >/dev/null || { \
				echo 'llvm-abi-check: x86_64 String parameter lost byval classification' >&2; exit 1; \
			}; \
		fi; \
		echo 'llvm-abi-check: scalar C ABI, C++ header linkage, supported small aggregates, String indirect parameter and sret layouts passed'

llvm-native-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-native-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		VITTE_PATH="$(CURDIR)/package" $(BINOUT)/vittec --check \
			tests/llvm/import-memory-prototype.vit; \
		for optimization in O0 O1 O2 O3 Os Oz; do \
			object="$$tmpdir/$$optimization.o"; executable="$$tmpdir/native-$$optimization"; \
			$(BINOUT)/vittec -e vitte_answer -e vitte_wide -e vitte_float -e vitte_negative \
				-e vitte_negative_float -e vitte_arithmetic -e vitte_divide \
				-e vitte_remainder -e vitte_multiply \
				-e vitte_signed_compare -e vitte_float_compare \
				-e vitte_float_not_equal -e vitte_not \
				-e vitte_local_branch \
				-e vitte_if_without_else -e vitte_early_return \
				-e vitte_cast_narrow -e vitte_cast_wide -e vitte_cast_float \
				-e vitte_cast_float_narrow -e vitte_cast_float_to_i32 \
				-e vitte_cast_float_to_u8 -e vitte_struct_temporary_field \
				-e vitte_and_skips_rhs -e vitte_or_skips_rhs \
				-e vitte_and_calls_rhs -e vitte_or_calls_rhs \
				-$$optimization --relocation-model=pic --emit-llvm-obj \
				-o "$$object" tests/llvm/llvm-native.vit; \
			$(CC) -o "$$executable" tests/llvm/native_host.c "$$object"; \
			"$$executable" > "$$tmpdir/$$optimization.output"; \
			if [ "$$optimization" = O0 ]; then \
				cp "$$tmpdir/O0.output" "$$tmpdir/reference.output"; \
			elif ! cmp -s "$$tmpdir/reference.output" "$$tmpdir/$$optimization.output"; then \
				echo "llvm-native-check: $$optimization behavior differs from -O0" >&2; exit 1; \
			fi; \
		done; \
		$(BINOUT)/vittec -e vitte_divide -e vitte_remainder \
			-e vitte_float_not_equal -e vitte_and_skips_rhs -e vitte_or_calls_rhs \
			-O0 --emit=llvm-ir \
			-o "$$tmpdir/ssa-phi.ll" tests/llvm/llvm-native.vit; \
		grep -F 'phi i1' "$$tmpdir/ssa-phi.ll" >/dev/null || { \
			echo 'llvm-native-check: short-circuit logic did not lower to a PHI node' >&2; exit 1; \
		}; \
		grep -F 'call void @llvm.trap' "$$tmpdir/ssa-phi.ll" >/dev/null || { \
			echo 'llvm-native-check: dynamic invalid integer division is not trapped' >&2; exit 1; \
		}; \
		grep -F 'div.zero' "$$tmpdir/ssa-phi.ll" >/dev/null && \
			grep -F 'div.signed_overflow' "$$tmpdir/ssa-phi.ll" >/dev/null || { \
			echo 'llvm-native-check: zero and signed-overflow guards are incomplete' >&2; exit 1; \
		}; \
		grep -E ' = sdiv | = srem ' "$$tmpdir/ssa-phi.ll" >/dev/null || { \
			echo 'llvm-native-check: dynamic signed division or remainder is missing' >&2; exit 1; \
		}; \
		if grep -E '(^|[[:space:]])(add|sub|mul|shl)[[:space:]]+(nsw|nuw)|(^|[[:space:]])(fadd|fsub|fmul|fdiv|frem)[[:space:]]+fast|(^|[[:space:],])(noalias|nonnull|dereferenceable|noundef)([[:space:],]|$$)' \
			"$$tmpdir/ssa-phi.ll" >/dev/null; then \
			echo 'llvm-native-check: backend emitted an unsupported arithmetic or aliasing promise' >&2; exit 1; \
		fi; \
		for optimization in O0 O1 O2 O3 Os Oz; do \
			object="$$tmpdir/loops-$$optimization.o"; \
		executable="$$tmpdir/loops-$$optimization"; \
			$(BINOUT)/vittec -e vitte_range_loop -e vitte_while_loop \
				-e vitte_break_loop -e vitte_continue_loop -$$optimization \
				--relocation-model=pic --emit=obj -o "$$object" \
				tests/llvm/llvm-loop.vit; \
			$(CC) -o "$$executable" tests/llvm/loop_host.c "$$object"; \
			"$$executable"; \
		done; \
		for optimization in O0 O1 O2 O3 Os Oz; do \
			object="$$tmpdir/globals-$$optimization.o"; \
			executable="$$tmpdir/globals-$$optimization"; \
			$(BINOUT)/vittec -e vitte_global_read -e vitte_global_add \
				-e vitte_global_reset -$$optimization --relocation-model=pic \
				--emit=obj \
				-o "$$object" tests/llvm/llvm-global.vit; \
			$(CC) -o "$$executable" tests/llvm/global_host.c "$$object"; \
			"$$executable"; \
		done; \
		$(BINOUT)/vittec --lto=off --emit=llvm-bc \
			-o "$$tmpdir/module.bc" tests/llvm/llvm-native.vit; \
		bitcode_magic=$$(od -An -tx1 -N4 "$$tmpdir/module.bc" | tr -d ' \n'); \
		case "$$bitcode_magic" in dec0170b|4243c0de) ;; \
			*) echo "llvm-native-check: bad LLVM bitcode magic ($$bitcode_magic)" >&2; exit 1 ;; \
		esac; \
		$(BINOUT)/vittec --emit=asm \
			-o "$$tmpdir/module.s" tests/llvm/llvm-native.vit; \
		test -s "$$tmpdir/module.s" || { echo "llvm-native-check: empty assembly output" >&2; exit 1; }; \
		if [ "$(LLVM_LINK_MODE)" = shared ]; then \
			$(BINOUT)/vittec --list-targets > "$$tmpdir/targets.txt"; \
			grep -F 'x86-64' "$$tmpdir/targets.txt" >/dev/null || { echo "llvm-native-check: target registry omitted x86-64" >&2; exit 1; }; \
			$(BINOUT)/vittec --target-info=x86_64-unknown-linux-gnu > "$$tmpdir/target-info.txt"; \
			grep -F 'object-emission: available' "$$tmpdir/target-info.txt" >/dev/null || { echo "llvm-native-check: target info missed object emission" >&2; exit 1; }; \
			$(BINOUT)/vittec --target=x86_64-unknown-linux-gnu \
				--cpu=x86-64 --features=+sse2 --abi=sysv \
				--relocation-model=pic --code-model=small --emit=obj \
				tests/llvm/llvm-native.vit -o "$$tmpdir/cross-x86_64.o"; \
			cross_magic=$$(od -An -tx1 -N4 "$$tmpdir/cross-x86_64.o" | tr -d ' \n'); \
			[ "$$cross_magic" = 7f454c46 ] || { echo "llvm-native-check: cross target did not emit ELF" >&2; exit 1; }; \
			for triple in i386-unknown-linux-gnu i686-unknown-linux-gnu \
				armv6-unknown-linux-gnueabihf armv7-unknown-linux-gnueabihf \
				riscv32-unknown-linux-gnu wasm32-unknown-wasi; do \
				object="$$tmpdir/target-$$triple.o"; \
				$(BINOUT)/vittec build tests/llvm/llvm-native.vit \
					--target="$$triple" --emit=obj -o "$$object"; \
				test -s "$$object" || { echo "llvm-native-check: empty object for $$triple" >&2; exit 1; }; \
			done; \
		fi; \
		$(BINOUT)/vittec build tests/llvm/llvm-main.vit \
			--emit=exe -o "$$tmpdir/vitte-main"; \
		"$$tmpdir/vitte-main"; \
		$(BINOUT)/vittec build -e answer tests/llvm/llvm-library.vit \
			--emit=staticlib -o "$$tmpdir/libanswer.a"; \
		archive_magic=$$(od -An -tx1 -N8 "$$tmpdir/libanswer.a" | tr -d ' \n'); \
		[ "$$archive_magic" = 213c617263683e0a ] || { echo "llvm-native-check: bad static archive format" >&2; exit 1; }; \
		$(BINOUT)/vittec build -e answer tests/llvm/llvm-library.vit \
			--emit=sharedlib -o "$$tmpdir/libanswer"; \
		test -s "$$tmpdir/libanswer" || { echo "llvm-native-check: empty shared library" >&2; exit 1; }; \
		printf 'preserve-link-output\n' > "$$tmpdir/link-failure"; \
		if $(BINOUT)/vittec build tests/llvm/llvm-main.vit \
			--target=arm64-apple-darwin --linker=/vitte/no-such-linker \
			--emit=exe -o "$$tmpdir/link-failure" \
			>"$$tmpdir/link.stdout" 2>"$$tmpdir/link.stderr"; then \
			echo "llvm-native-check: missing target linker unexpectedly succeeded" >&2; exit 1; \
		fi; \
		grep -F "cannot start target link driver" "$$tmpdir/link.stderr" >/dev/null || { \
			cat "$$tmpdir/link.stderr" >&2; echo "llvm-native-check: missing target-linker diagnostic" >&2; exit 1; \
		}; \
		printf 'preserve-link-output\n' > "$$tmpdir/link.expected"; \
		cmp -s "$$tmpdir/link.expected" "$$tmpdir/link-failure" || { echo "llvm-native-check: failed link replaced existing output" >&2; exit 1; }; \
		$(BINOUT)/vittec --emit-llvm-ir \
			-o "$$tmpdir/small-aggregate.ll" tests/llvm/small-aggregate.vit; \
		grep -F 'define internal i32 @small_aggregate(' \
			"$$tmpdir/small-aggregate.ll" >/dev/null || { \
			echo "llvm-native-check: small aggregate parameter was not lowered" >&2; exit 1; \
		}; \
		$(BINOUT)/vittec --emit-llvm-ir \
			-o "$$tmpdir/float-cast.ll" tests/llvm/float-cast.vit; \
		grep -F 'fptosi double' "$$tmpdir/float-cast.ll" >/dev/null || { \
			echo "llvm-native-check: float-to-integer cast did not lower to LLVM's defined conversion instruction" >&2; exit 1; \
		}; \
		echo 'llvm-native-check: O0/O1/O2/O3/Os/Oz matched, including float-to-integer casts, with LLVM artifacts and loop/global checks passed'

llvm-lto-check: $(BINOUT)/vittec
	@python3 tests/llvm/lto-check.py --llvm-config "$(LLVM_CONFIG)" --compiler "$(BINOUT)/vittec"

llvm-target-matrix-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-target-matrix.XXXXXX"); \
		for triple in i386-unknown-linux-gnu i686-unknown-linux-gnu x86_64-unknown-linux-gnu \
			armv6-unknown-linux-gnueabihf armv7-unknown-linux-gnueabihf aarch64-unknown-linux-gnu \
			riscv32-unknown-linux-gnu riscv64-unknown-linux-gnu powerpc-unknown-linux-gnu \
			powerpc64-unknown-linux-gnu powerpc64le-unknown-linux-gnu mips-unknown-linux-gnu \
			mips64-unknown-linux-gnu sparc-unknown-linux-gnu sparcv9-unknown-linux-gnu \
			s390x-unknown-linux-gnu loongarch64-unknown-linux-gnu wasm32-unknown-wasi \
			wasm64-unknown-wasi x86_64-pc-windows-msvc; do \
			object="$$tmpdir/$$triple.o"; \
			if $(BINOUT)/vittec --target="$$triple" --emit=obj \
				-o "$$object" tests/llvm/llvm-native.vit >"$$tmpdir/out" 2>"$$tmpdir/err"; then \
				test -s "$$object" || { echo "llvm-target-matrix-check: empty object for $$triple" >&2; exit 1; }; \
			else \
				case "$$triple" in \
					powerpc-unknown-linux-gnu|mips-unknown-linux-gnu|sparc-unknown-linux-gnu) \
						grep -F 'has 4-byte pointers but this compiler frontend was built for 8-byte size/uintptr types' "$$tmpdir/err" >/dev/null || { cat "$$tmpdir/err" >&2; exit 1; } ;; \
					*) cat "$$tmpdir/err" >&2; echo "llvm-target-matrix-check: unexpected object failure for $$triple" >&2; exit 1 ;; \
				esac; \
			fi; \
		done; \
		echo 'llvm-target-matrix-check: object emission passed for 17 triples; three 32-bit ABI-model gaps reported as expected'

llvm-os-matrix-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-os-matrix.XXXXXX"); \
		for triple in x86_64-unknown-linux-gnu arm64-apple-macosx \
			aarch64-apple-ios x86_64-pc-windows-msvc x86_64-unknown-freebsd \
			x86_64-unknown-openbsd x86_64-unknown-netbsd \
			x86_64-unknown-dragonfly x86_64-pc-solaris2.11 \
			x86_64-unknown-illumos x86_64-unknown-haiku \
			aarch64-linux-android wasm32-unknown-wasi \
			x86_64-unknown-none armv7-none-eabi; do \
			object="$$tmpdir/$$triple.o"; \
			$(BINOUT)/vittec --target="$$triple" --emit=obj \
				-o "$$object" tests/llvm/llvm-native.vit; \
			test -s "$$object" || { echo "llvm-os-matrix-check: empty object for $$triple" >&2; exit 1; }; \
			magic=$$(od -An -tx1 -N4 "$$object" | tr -d ' \n'); \
			case "$$triple" in \
				arm64-apple-macosx|aarch64-apple-ios) expected=cffaedfe ;; \
				x86_64-pc-windows-msvc) expected=6486 ;; \
				wasm32-unknown-wasi) expected=0061736d ;; \
				*) expected=7f454c46 ;; \
			esac; \
			case "$$magic" in "$$expected"*) ;; \
				*) echo "llvm-os-matrix-check: $$triple emitted unexpected object magic $$magic" >&2; exit 1 ;; \
			esac; \
		done; \
		echo 'llvm-os-matrix-check: object format emitted for all 15 OS/ABI triples; no cross link was attempted'

llvm-cpu-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-cpu-check.XXXXXX"); \
		host_triple=$$($(LLVM_CONFIG) --host-target); \
		for mode in generic native; do \
			program="$$tmpdir/$$mode"; \
			$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
				--emit=exe --cpu="$$mode" -o "$$program"; \
				"$$program" > "$$tmpdir/$$mode.out"; \
			grep -Fx '24995000' "$$tmpdir/$$mode.out" >/dev/null || { echo "llvm-cpu-check: $$mode CPU output mismatch" >&2; exit 1; }; \
		done; \
		program="$$tmpdir/explicit-host-target"; \
		$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--target="$$host_triple" --cpu=generic --emit=exe -o "$$program"; \
		"$$program" > "$$tmpdir/explicit-host-target.out"; \
		grep -Fx '24995000' "$$tmpdir/explicit-host-target.out" >/dev/null || { echo 'llvm-cpu-check: explicit host triple link failed' >&2; exit 1; }; \
		case "$$host_triple" in \
			x86_64-*|i386-*|i486-*|i586-*|i686-*) host_feature=+sse2 ;; \
			aarch64-*|arm64-*) host_feature=+neon ;; \
			*) host_feature= ;; \
		esac; \
		if [ -n "$$host_feature" ]; then \
			program="$$tmpdir/feature"; \
			$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
				--emit=exe --cpu=generic --features="$$host_feature" -o "$$program"; \
			"$$program" > "$$tmpdir/feature.out"; \
			grep -Fx '24995000' "$$tmpdir/feature.out" >/dev/null || { echo 'llvm-cpu-check: explicit host feature output mismatch' >&2; exit 1; }; \
		fi; \
		$(BINOUT)/vittec --target=x86_64-unknown-linux-gnu --cpu=haswell \
			--features=+avx2 --emit=obj -o "$$tmpdir/haswell.o" tests/llvm/llvm-native.vit; \
		test -s "$$tmpdir/haswell.o" || { echo 'llvm-cpu-check: valid x86 CPU/feature pair emitted no object' >&2; exit 1; }; \
		if $(BINOUT)/vittec --target=x86_64-unknown-linux-gnu --cpu=haswell \
			--features=+avx512f --emit=obj -o "$$tmpdir/incompatible.o" \
			tests/llvm/llvm-native.vit >"$$tmpdir/incompatible.out" 2>"$$tmpdir/incompatible.err"; then \
			echo 'llvm-cpu-check: incompatible CPU feature was accepted' >&2; exit 1; \
		fi; \
		grep -F "not part of CPU 'haswell'" "$$tmpdir/incompatible.err" >/dev/null || { cat "$$tmpdir/incompatible.err" >&2; exit 1; }; \
		if $(BINOUT)/vittec --target=x86_64-unknown-linux-gnu --cpu=not_a_real_cpu \
			--emit=obj -o "$$tmpdir/invalid-cpu.o" tests/llvm/llvm-native.vit \
			>"$$tmpdir/invalid-cpu.out" 2>"$$tmpdir/invalid-cpu.err"; then \
			echo 'llvm-cpu-check: invalid CPU was accepted' >&2; exit 1; \
		fi; \
		grep -F "CPU 'not_a_real_cpu' is not available" "$$tmpdir/invalid-cpu.err" >/dev/null || { cat "$$tmpdir/invalid-cpu.err" >&2; exit 1; }; \
		if $(BINOUT)/vittec --target=x86_64-unknown-linux-gnu \
			--features=+feature_that_does_not_exist --emit=obj \
			-o "$$tmpdir/invalid-feature.o" tests/llvm/llvm-native.vit \
			>"$$tmpdir/invalid-feature.out" 2>"$$tmpdir/invalid-feature.err"; then \
			echo 'llvm-cpu-check: invalid target feature was accepted' >&2; exit 1; \
		fi; \
		grep -F "is not available for LLVM target 'x86_64-unknown-linux-gnu'" \
			"$$tmpdir/invalid-feature.err" >/dev/null || { cat "$$tmpdir/invalid-feature.err" >&2; exit 1; }; \
		if $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--target=x86_64-pc-windows-msvc --emit=exe \
			-o "$$tmpdir/msvc.exe" >"$$tmpdir/msvc.out" 2>"$$tmpdir/msvc.err"; then \
			echo 'llvm-cpu-check: unsupported MSVC executable link was accepted' >&2; exit 1; \
		fi; \
		grep -F 'clang-cl/MSVC SDK and CRT link path is not' "$$tmpdir/msvc.err" >/dev/null || { cat "$$tmpdir/msvc.err" >&2; exit 1; }; \
		if $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--target="$$host_triple" --linker=/vitte-test-no-such-driver \
			--emit=exe -o "$$tmpdir/missing-driver" >"$$tmpdir/driver.out" 2>"$$tmpdir/driver.err"; then \
			echo 'llvm-cpu-check: missing target link driver was accepted' >&2; exit 1; \
		fi; \
		grep -F "cannot start target link driver '/vitte-test-no-such-driver'" \
			"$$tmpdir/driver.err" >/dev/null || { cat "$$tmpdir/driver.err" >&2; exit 1; }; \
		case "$$host_triple" in \
			x86_64-*|i386-*|i486-*|i586-*|i686-*) \
				same_arch_triple=x86_64-unknown-linux-gnu; other_triple=aarch64-unknown-linux-gnu ;; \
			*) same_arch_triple=aarch64-unknown-linux-gnu; other_triple=x86_64-unknown-linux-gnu ;; \
		esac; \
		$(BINOUT)/vittec --target="$$same_arch_triple" --cpu=native \
			--emit=obj -o "$$tmpdir/native-same-arch.o" tests/llvm/llvm-native.vit; \
		test -s "$$tmpdir/native-same-arch.o" || { echo 'llvm-cpu-check: native CPU rejected a target with the same architecture' >&2; exit 1; }; \
		if $(BINOUT)/vittec --target="$$other_triple" --cpu=native --emit=obj \
			-o "$$tmpdir/native-cross.o" tests/llvm/llvm-native.vit \
			>"$$tmpdir/native-cross.out" 2>"$$tmpdir/native-cross.err"; then \
			echo 'llvm-cpu-check: native CPU was accepted for a cross target' >&2; exit 1; \
		fi; \
		grep -F -- '--cpu=native requires the host architecture' "$$tmpdir/native-cross.err" >/dev/null || { cat "$$tmpdir/native-cross.err" >&2; exit 1; }; \
		echo 'llvm-cpu-check: generic/native modes, host features, CPU compatibility, and clear rejection diagnostics passed'

llvm-link-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-link-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		host_triple=$$($(LLVM_CONFIG) --host-target); \
		mkdir -p "$$tmpdir/lib with spaces"; \
		program="$$tmpdir/linked program"; \
		set -- --target="$$host_triple" --cpu=generic --linker=lld \
			--emit=exe --pie --rpath="$$tmpdir/runtime path" -L "$$tmpdir/lib with spaces" -l m; \
		i=0; while [ "$$i" -lt 600 ]; do \
			set -- "$$@" -L "$$tmpdir/lib with spaces"; \
			i=$$((i + 1)); \
		done; \
		$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit "$$@" -o "$$program"; \
		"$$program" > "$$tmpdir/output"; \
		grep -Fx '24995000' "$$tmpdir/output" >/dev/null || { echo 'llvm-link-check: linked executable output mismatch' >&2; exit 1; }; \
		default_program="$$tmpdir/default executable"; \
		$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--emit=exe -o "$$default_program"; \
		"$$default_program" > "$$tmpdir/default.out"; \
		grep -Fx '24995000' "$$tmpdir/default.out" >/dev/null || { echo 'llvm-link-check: default executable output mismatch' >&2; exit 1; }; \
		case "$$host_triple" in x86_64-*|i386-*|i486-*|i586-*|i686-*) host_feature=+sse2 ;; *) host_feature=+neon ;; esac; \
		cc_program="$$tmpdir/cc executable"; \
		CC=cc $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--cpu=generic --features="$$host_feature" --emit=exe -o "$$cc_program"; \
		"$$cc_program" > "$$tmpdir/cc.out"; \
		grep -Fx '24995000' "$$tmpdir/cc.out" >/dev/null || { echo 'llvm-link-check: GCC-compatible driver output mismatch' >&2; exit 1; }; \
		link_file_program="$$tmpdir/link-file"; \
		$(BINOUT)/vittec build tests/llvm/link-input.vit \
			--target="$$host_triple" --linker=auto \
			--link-file=tests/llvm/link-input.c --emit=exe -o "$$link_file_program"; \
		"$$link_file_program" > "$$tmpdir/link-file.out"; \
		grep -Fx '73' "$$tmpdir/link-file.out" >/dev/null || { echo 'llvm-link-check: --link-file input was not linked' >&2; exit 1; }; \
		if command -v otool >/dev/null 2>&1; then \
			otool -l "$$program" | grep -F "$$tmpdir/runtime path" >/dev/null || { echo 'llvm-link-check: Mach-O RPATH was not emitted' >&2; exit 1; }; \
		fi; \
		case "$$host_triple" in arm64-apple-*|aarch64-apple-*) \
			if $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
				--target="$$host_triple" --linker=auto --no-pie --emit=exe \
				-o "$$tmpdir/non-pie" >"$$tmpdir/non-pie.out" 2>"$$tmpdir/non-pie.err"; then \
				echo 'llvm-link-check: Apple ARM64 accepted non-PIE mode' >&2; exit 1; \
			fi; \
			grep -F 'non-PIE executable mode is not supported for Apple ARM64' \
				"$$tmpdir/non-pie.err" >/dev/null || { cat "$$tmpdir/non-pie.err" >&2; exit 1; } ;; \
			*) \
				nopie="$$tmpdir/non-pie"; \
				$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
					--target="$$host_triple" --linker=auto --no-pie --emit=exe -o "$$nopie"; \
				"$$nopie" > "$$tmpdir/non-pie.out"; \
				grep -Fx '24995000' "$$tmpdir/non-pie.out" >/dev/null || { echo 'llvm-link-check: non-PIE executable output mismatch' >&2; exit 1; } ;; \
		esac; \
		if $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--linker=/vitte-test-no-such-driver --emit=exe \
			-o "$$tmpdir/no-driver" >"$$tmpdir/no-driver.out" 2>"$$tmpdir/no-driver.err"; then \
			echo 'llvm-link-check: missing explicit driver was accepted' >&2; exit 1; \
		fi; \
		grep -F "cannot start target link driver '/vitte-test-no-such-driver'" \
			"$$tmpdir/no-driver.err" >/dev/null || { cat "$$tmpdir/no-driver.err" >&2; exit 1; }; \
		if ! command -v ld.gold >/dev/null 2>&1; then \
			if $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
				--linker=gold --emit=exe -o "$$tmpdir/missing-gold" \
				>"$$tmpdir/gold.out" 2>"$$tmpdir/gold.err"; then \
				echo 'llvm-link-check: missing gold linker was accepted' >&2; exit 1; \
			fi; \
			grep -F "gold was requested but 'ld.gold' was not found on PATH" \
				"$$tmpdir/gold.err" >/dev/null || { cat "$$tmpdir/gold.err" >&2; exit 1; }; \
		fi; \
		project_program="$$tmpdir/project-driver"; \
		scripts/vitte build tests/llvm/llvm-lto-workload.vit \
			--linker=lld -o "$$project_program"; \
		"$$project_program" > "$$tmpdir/project.out"; \
		grep -Fx '24995000' "$$tmpdir/project.out" >/dev/null || { echo 'llvm-link-check: project-driver LLD output mismatch' >&2; exit 1; }; \
		echo 'llvm-link-check: link-driver selection, Clang/GCC feature compatibility, libraries, RPATH, PIE, response files, and diagnostics passed'

llvm-hardening-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-hardening-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		$(BINOUT)/vittec --stack-protector=strong --emit=llvm-ir \
			-o "$$tmpdir/strong.ll" tests/llvm/llvm-native.vit; \
		grep -F 'sspstrong' "$$tmpdir/strong.ll" >/dev/null || { \
			echo 'llvm-hardening-check: strong LLVM stack protection attribute is missing' >&2; exit 1; \
		}; \
		$(BINOUT)/vittec --stack-protector=all --emit=llvm-ir \
			-o "$$tmpdir/all.ll" tests/llvm/llvm-native.vit; \
		grep -F 'sspreq' "$$tmpdir/all.ll" >/dev/null || { \
			echo 'llvm-hardening-check: required LLVM stack protection attribute is missing' >&2; exit 1; \
		}; \
		program="$$tmpdir/stack-protected"; \
		$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
			--stack-protector=strong --emit=exe -o "$$program"; \
		"$$program" > "$$tmpdir/stack.out"; \
		grep -Fx '24995000' "$$tmpdir/stack.out" >/dev/null || { \
			echo 'llvm-hardening-check: stack-protected output changed' >&2; exit 1; \
		}; \
		host_triple=$$($(LLVM_CONFIG) --host-target); \
		case "$$host_triple" in \
			*-apple-*) \
				for option in --relro=full --nx-stack --fortify=2; do \
					if $(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
						"$$option" --emit=exe -o "$$tmpdir/unsupported" \
						>"$$tmpdir/unsupported.out" 2>"$$tmpdir/unsupported.err"; then \
						echo "llvm-hardening-check: Apple target accepted ELF option $$option" >&2; exit 1; \
					fi; \
					case "$$option" in \
						--fortify=2) expected_message='_FORTIFY_SOURCE is only exposed for ELF toolchains' ;; \
						*) expected_message='RELRO and NX stack flags require an ELF target' ;; \
					esac; \
					grep -F "$$expected_message" "$$tmpdir/unsupported.err" >/dev/null || { \
						cat "$$tmpdir/unsupported.err" >&2; \
						echo "llvm-hardening-check: missing target diagnostic for $$option" >&2; exit 1; \
					}; \
					done ;; \
			*linux*|*freebsd*|*openbsd*|*netbsd*|*dragonfly*|*solaris*|*illumos*|*haiku*) \
				program="$$tmpdir/elf-hardened"; \
				$(BINOUT)/vittec build tests/llvm/llvm-lto-workload.vit \
					--relro=full --nx-stack --fortify=2 --emit=exe -o "$$program"; \
				"$$program" > "$$tmpdir/elf.out"; \
				grep -Fx '24995000' "$$tmpdir/elf.out" >/dev/null || { \
					echo 'llvm-hardening-check: ELF hardened output changed' >&2; exit 1; \
				}; \
				readelf_tool=$$(command -v readelf || command -v llvm-readelf || true); \
				if [ -n "$$readelf_tool" ]; then \
					"$$readelf_tool" -W -l "$$program" | grep -F GNU_RELRO >/dev/null || { \
						echo 'llvm-hardening-check: ELF GNU_RELRO segment is missing' >&2; exit 1; \
					}; \
					"$$readelf_tool" -W -d "$$program" | grep -E 'BIND_NOW|FLAGS.*NOW' >/dev/null || { \
						echo 'llvm-hardening-check: full RELRO NOW flag is missing' >&2; exit 1; \
					}; \
					"$$readelf_tool" -W -l "$$program" | awk '$$1 == "GNU_STACK" { found = 1; if ($$7 ~ /E/) bad = 1 } END { exit !found || bad }' || { \
						echo 'llvm-hardening-check: ELF stack remains executable' >&2; exit 1; \
					}; \
				fi ;; \
			*) echo "llvm-hardening-check: target-link checks skipped for $$host_triple" ;; \
		esac; \
		echo 'llvm-hardening-check: stack protector, target rejection, and supported ELF hardening passed'

llvm-sanitizer-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-sanitizer-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		$(BINOUT)/vittec --sanitize=thread --emit=llvm-ir \
			-o "$$tmpdir/thread.ll" tests/llvm/llvm-global.vit; \
		grep -F '__tsan_write' "$$tmpdir/thread.ll" >/dev/null || { \
			echo 'llvm-sanitizer-check: TSan did not instrument generated global writes' >&2; exit 1; \
		}; \
		$(BINOUT)/vittec --target=x86_64-unknown-linux-gnu --sanitize=memory \
			--emit=llvm-ir -o "$$tmpdir/memory.ll" tests/llvm/llvm-global.vit; \
		grep -F '__msan_init' "$$tmpdir/memory.ll" >/dev/null || { \
			echo 'llvm-sanitizer-check: MSan initialization is missing for Linux IR' >&2; exit 1; \
		}; \
		if $(BINOUT)/vittec --sanitize=memory --emit=llvm-ir \
			-o "$$tmpdir/memory-host.ll" tests/llvm/llvm-global.vit \
			>"$$tmpdir/memory-host.out" 2>"$$tmpdir/memory-host.err"; then \
			echo 'llvm-sanitizer-check: MSan accepted the unsupported host target' >&2; exit 1; \
		fi; \
		grep -F 'MemorySanitizer supports Linux on' \
			"$$tmpdir/memory-host.err" >/dev/null || { cat "$$tmpdir/memory-host.err" >&2; exit 1; }; \
		if $(BINOUT)/vittec --target=riscv64-unknown-linux-gnu \
			--sanitize=memory --emit=llvm-ir -o "$$tmpdir/memory-riscv.ll" \
			tests/llvm/llvm-global.vit >"$$tmpdir/memory-riscv.out" \
			2>"$$tmpdir/memory-riscv.err"; then \
			echo 'llvm-sanitizer-check: unsupported Linux MSan architecture was accepted' >&2; exit 1; \
		fi; \
		grep -F 'MemorySanitizer supports Linux on' "$$tmpdir/memory-riscv.err" >/dev/null || { \
			cat "$$tmpdir/memory-riscv.err" >&2; exit 1; \
		}; \
		for sanitizer in address undefined; do \
			if $(BINOUT)/vittec --sanitize=$$sanitizer --emit=llvm-ir \
				-o "$$tmpdir/$$sanitizer.ll" tests/llvm/llvm-global.vit \
				>"$$tmpdir/$$sanitizer.out" 2>"$$tmpdir/$$sanitizer.err"; then \
				echo "llvm-sanitizer-check: generated $$sanitizer instrumentation was unexpectedly accepted" >&2; exit 1; \
			fi; \
			grep -F 'instrumentation is unavailable' "$$tmpdir/$$sanitizer.err" >/dev/null || { \
				cat "$$tmpdir/$$sanitizer.err" >&2; exit 1; \
			}; \
		done; \
		echo 'llvm-sanitizer-check: TSan/MSan instrumentation and unsupported-mode diagnostics passed'

llvm-debug-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir="$(VITTECACHE)/llvm-debug-check"; \
		mkdir -p "$$tmpdir"; \
		target_triple=$$($(LLVM_CONFIG) --host-target); \
		llvm_bindir=$$($(LLVM_CONFIG) --bindir); \
		program="$$tmpdir/vitte-debug-o0"; \
		optimized_program="$$tmpdir/vitte-debug-o2"; \
		line_object="$$tmpdir/vitte-lines.o"; \
		$(BINOUT)/vittec -g1 --target="$$target_triple" \
			-O0 --emit=obj -o "$$line_object" tests/llvm/debug.vit; \
		"$$llvm_bindir/llvm-dwarfdump" --verify "$$line_object"; \
		"$$llvm_bindir/llvm-dwarfdump" --debug-line "$$line_object" \
			> "$$tmpdir/line-tables.txt"; \
		grep -F 'debug.vit' "$$tmpdir/line-tables.txt" >/dev/null; \
		$(BINOUT)/vittec build tests/llvm/debug.vit \
			--target="$$target_triple" -g -O0 --emit=exe -o "$$program"; \
		"$$program"; \
		case $$(uname -s) in \
			Darwin) debug_symbols="$$program.dSYM/Contents/Resources/DWARF/$${program##*/}" ;; \
			*) debug_symbols="$$program" ;; \
		esac; \
		"$$llvm_bindir/llvm-dwarfdump" --verify "$$debug_symbols"; \
		"$$llvm_bindir/llvm-dwarfdump" --debug-info "$$debug_symbols" > "$$tmpdir/debug-info.txt"; \
		grep -F 'DW_TAG_formal_parameter' "$$tmpdir/debug-info.txt" >/dev/null; \
		grep -F 'DW_TAG_variable' "$$tmpdir/debug-info.txt" >/dev/null; \
		grep -F 'left' "$$tmpdir/debug-info.txt" >/dev/null; \
		grep -F 'total' "$$tmpdir/debug-info.txt" >/dev/null; \
		lldb_tool=$$(command -v lldb || true); \
		if [ -z "$$lldb_tool" ] && [ -x "$$llvm_bindir/lldb" ]; then \
			lldb_tool="$$llvm_bindir/lldb"; fi; \
		if [ -n "$$lldb_tool" ]; then \
			"$$lldb_tool" --batch -f "$$program" -o 'image lookup -v -n add' \
				-o 'breakpoint set --name add' > "$$tmpdir/lldb.txt"; \
			grep -F 'add at debug.vit:2' "$$tmpdir/lldb.txt" >/dev/null; \
			grep -F 'name = "left"' "$$tmpdir/lldb.txt" >/dev/null; \
		else echo 'llvm-debug-check: LLDB unavailable; debugger lookup skipped'; fi; \
		$(BINOUT)/vittec build tests/llvm/debug.vit \
			--target="$$target_triple" -g -O2 --emit=exe \
			-o "$$optimized_program"; \
		"$$optimized_program"; \
		if [ "$$(uname -s)" = Darwin ]; then \
			optimized_symbols="$$optimized_program.dSYM/Contents/Resources/DWARF/$${optimized_program##*/}"; \
		else optimized_symbols="$$optimized_program"; fi; \
		"$$llvm_bindir/llvm-dwarfdump" --verify "$$optimized_symbols"; \
		"$$llvm_bindir/llvm-dwarfdump" --debug-line "$$optimized_symbols" \
			> "$$tmpdir/optimized-line-tables.txt"; \
		grep -F 'debug.vit' "$$tmpdir/optimized-line-tables.txt" >/dev/null; \
		coff_object="$$tmpdir/vitte-debug.obj"; \
		$(BINOUT)/vittec -g -O0 --target=x86_64-pc-windows-msvc \
			--emit=obj -o "$$coff_object" tests/llvm/debug.vit; \
		if [ -x "$$llvm_bindir/llvm-readobj" ]; then \
			"$$llvm_bindir/llvm-readobj" --codeview "$$coff_object" \
				> "$$tmpdir/codeview.txt"; \
			grep -F 'VarName: left' "$$tmpdir/codeview.txt" >/dev/null; \
			grep -F 'VarName: total' "$$tmpdir/codeview.txt" >/dev/null; \
			grep -F 'FunctionLineTable' "$$tmpdir/codeview.txt" >/dev/null; \
			grep -F 'Filename: tests' "$$tmpdir/codeview.txt" >/dev/null; \
			grep -F 'debug.vit' "$$tmpdir/codeview.txt" >/dev/null; \
		else echo 'llvm-debug-check: llvm-readobj unavailable; CodeView inspection skipped'; fi; \
		case $$(uname -s) in \
			Darwin) otool -L "$$program" > "$$tmpdir/dependencies.txt"; \
				if grep -i 'libLLVM' "$$tmpdir/dependencies.txt" >/dev/null; then \
					echo 'llvm-debug-check: AOT executable unexpectedly depends on LLVM' >&2; exit 1; \
				fi ;; \
			Linux) ldd "$$program" > "$$tmpdir/dependencies.txt"; \
				if grep -i 'libLLVM' "$$tmpdir/dependencies.txt" >/dev/null; then \
					echo 'llvm-debug-check: AOT executable unexpectedly depends on LLVM' >&2; exit 1; \
				fi ;; \
		esac; \
		if command -v gdb >/dev/null 2>&1; then \
			gdb --batch -q -ex "file $$program" -ex 'info line add' \
				> "$$tmpdir/gdb.txt"; \
			grep -F 'debug.vit' "$$tmpdir/gdb.txt" >/dev/null; \
		else echo 'llvm-debug-check: GDB unavailable; GDB validation skipped'; fi; \
		echo 'llvm-debug-check: DWARF at -O0/-O2, scalar locals, LLDB source lookup, CodeView object records, and AOT linkage passed'

llvm-jit-check: $(BINOUT)/vittec
	@if [ "$(llvm_jit_enabled)" = 1 ]; then \
	if [ "$${VITTE_ALLOW_JIT_TEST_EXECUTION:-0}" != 1 ]; then \
		echo 'llvm-jit-check: skipped; set VITTE_ALLOW_JIT_TEST_EXECUTION=1 to execute the JIT fixtures'; \
		exit 0; \
	fi; \
	set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-jit-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		set +e; \
		$(BINOUT)/vittec jit -g tests/llvm/jit.vit > "$$tmpdir/jit.stdout" 2> "$$tmpdir/jit.stderr"; \
		status=$$?; \
		set -e; \
		[ "$$status" -eq 0 ] || { cat "$$tmpdir/jit.stderr" >&2; echo "llvm-jit-check: JIT process failed with status $$status" >&2; exit 1; }; \
		if $(BINOUT)/vittec jit tests/llvm/jit-unresolved.vit \
			> "$$tmpdir/unresolved.stdout" 2> "$$tmpdir/unresolved.stderr"; then \
			echo 'llvm-jit-check: unresolved external symbol unexpectedly executed' >&2; exit 1; \
		fi; \
		grep -F 'LLVM ORC entry lookup failed' "$$tmpdir/unresolved.stderr" >/dev/null || { cat "$$tmpdir/unresolved.stderr" >&2; echo 'llvm-jit-check: missing unresolved-symbol diagnostic' >&2; exit 1; }; \
		if $(BINOUT)/vittec repl > "$$tmpdir/repl.stdout" 2> "$$tmpdir/repl.stderr"; then \
			echo 'llvm-jit-check: unavailable REPL unexpectedly succeeded' >&2; exit 1; \
		fi; \
		grep -F 'persistent interactive sessions' "$$tmpdir/repl.stderr" >/dev/null; \
		echo 'llvm-jit-check: LLJIT invocation, unresolved-symbol failure, and REPL diagnostic passed'; \
	else \
		echo 'llvm-jit-check: skipped because LLVM_JIT=off or ORC is unavailable'; \
	fi

llvm-incremental-check: $(BINOUT)/vittec
	@set -eu; \
		tmpdir=$$(mktemp -d "$${TMPDIR:-/tmp}/vitte-incremental-check.XXXXXX"); \
		trap 'rm -rf "$$tmpdir"' EXIT HUP INT TERM; \
		source="$$tmpdir/main.vit"; cached="$$tmpdir/cached.o"; full="$$tmpdir/full.o"; \
		if printf 'proc main() -> i32 { return 0 }\n' | $(BINOUT)/vittec --emit=obj --incremental -o "$$tmpdir/stdin.o" - >"$$tmpdir/stdin.stdout" 2>"$$tmpdir/stdin.stderr"; then echo 'llvm-incremental-check: stdin input was accepted by the persistent cache' >&2; exit 1; fi; \
		grep -F 'file-backed source inputs' "$$tmpdir/stdin.stderr" >/dev/null || { cat "$$tmpdir/stdin.stderr" >&2; echo 'llvm-incremental-check: stdin rejection lacks an explanation' >&2; exit 1; }; \
		cp tests/llvm/jit.vit "$$source"; \
		$(BINOUT)/vittec --emit=obj --incremental -o "$$cached" "$$source"; \
		cp "$$cached" "$$tmpdir/first.o"; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=obj --incremental -o "$$cached" "$$source" \
			> "$$tmpdir/hit.stdout" 2> "$$tmpdir/hit.stderr"; \
		grep -F 'incremental artifact cache hit' "$$tmpdir/hit.stderr" >/dev/null; \
		cmp -s "$$tmpdir/first.o" "$$cached" || { echo 'llvm-incremental-check: cache hit changed the object' >&2; exit 1; }; \
		printf 'corrupted-output\n' > "$$cached"; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=obj --incremental -o "$$cached" "$$source" \
			> "$$tmpdir/repair.stdout" 2> "$$tmpdir/repair.stderr"; \
		if grep -F 'incremental artifact cache hit' "$$tmpdir/repair.stderr" >/dev/null; then \
			echo 'llvm-incremental-check: corrupted output was accepted as a cache hit' >&2; exit 1; fi; \
		cmp -s "$$tmpdir/first.o" "$$cached" || { echo 'llvm-incremental-check: corrupted output was not rebuilt' >&2; exit 1; }; \
		sed 's/add(19, 23)/add(20, 23)/' "$$source" > "$$tmpdir/updated.vit"; \
		mv "$$tmpdir/updated.vit" "$$source"; \
		$(BINOUT)/vittec --emit=obj --incremental -o "$$cached" "$$source"; \
		$(BINOUT)/vittec --emit=obj -o "$$full" "$$source"; \
		cmp -s "$$cached" "$$full" || { echo 'llvm-incremental-check: updated artifact differs from full compilation' >&2; exit 1; }; \
		if cmp -s "$$tmpdir/first.o" "$$cached"; then echo 'llvm-incremental-check: changed source reused the old object' >&2; exit 1; fi; \
		mkdir -p "$$tmpdir/project"; \
		cp tests/llvm/incremental/main.vit tests/llvm/incremental/a.vitl tests/llvm/incremental/b.vitl tests/llvm/incremental/c.vitl "$$tmpdir/project/"; \
		module_main="$$tmpdir/project/main.vit"; module_output="$$tmpdir/project/program"; \
		VITTEC_JOBS=4 VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-first.stderr"; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-hit.stderr"; \
		grep -F 'green (object and bitcode reused)' "$$tmpdir/modules-hit.stderr" >/dev/null || { cat "$$tmpdir/modules-hit.stderr" >&2; echo 'llvm-incremental-check: unchanged modules were not reused' >&2; exit 1; }; \
		grep -F 'green (analysis reused)' "$$tmpdir/modules-hit.stderr" >/dev/null || { cat "$$tmpdir/modules-hit.stderr" >&2; echo 'llvm-incremental-check: unchanged interface analyses were not reused' >&2; exit 1; }; \
		cache_entry=$$(find "$$module_output.vitte-modcache" -type f -name '*.cache' ! -name '*.interface.cache' | sort | head -n 1); \
		cache_size=$$(wc -c < "$$cache_entry"); cache_size=$$((cache_size - 1)); \
		printf 'X' | dd of="$$cache_entry" bs=1 seek="$$cache_size" conv=notrunc 2>/dev/null; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-corrupt-cache.stderr"; \
		grep -F 'red (object and bitcode rebuilt)' "$$tmpdir/modules-corrupt-cache.stderr" >/dev/null || { cat "$$tmpdir/modules-corrupt-cache.stderr" >&2; echo 'llvm-incremental-check: corrupt cached artifact was reused' >&2; exit 1; }; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental --linker auto -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-linker-change.stderr"; \
		grep -F 'green (object and bitcode reused)' "$$tmpdir/modules-linker-change.stderr" >/dev/null || { cat "$$tmpdir/modules-linker-change.stderr" >&2; echo 'llvm-incremental-check: linker-only change invalidated module objects' >&2; exit 1; }; \
		$(BINOUT)/vittec --emit=exe --linker auto -o "$$tmpdir/project/full-linker-program" "$$module_main"; \
		incremental_status=0; if "$$module_output"; then :; else incremental_status=$$?; fi; \
		full_status=0; if "$$tmpdir/project/full-linker-program"; then :; else full_status=$$?; fi; \
		[ "$$incremental_status" -eq "$$full_status" ] && [ "$$incremental_status" -eq 4 ] || { echo 'llvm-incremental-check: linker-only incremental result differs from a full build' >&2; exit 1; }; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental --runtime "$(CURDIR)/rt" -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-runtime-change.stderr"; \
		grep -F 'incremental module <root>: red' "$$tmpdir/modules-runtime-change.stderr" >/dev/null || { cat "$$tmpdir/modules-runtime-change.stderr" >&2; echo 'llvm-incremental-check: runtime change did not invalidate objects' >&2; exit 1; }; \
		$(BINOUT)/vittec --emit=exe --runtime "$(CURDIR)/rt" -o "$$tmpdir/project/full-runtime-program" "$$module_main"; \
		incremental_status=0; if "$$module_output"; then :; else incremental_status=$$?; fi; \
		full_status=0; if "$$tmpdir/project/full-runtime-program"; then :; else full_status=$$?; fi; \
		[ "$$incremental_status" -eq "$$full_status" ] && [ "$$incremental_status" -eq 4 ] || { echo 'llvm-incremental-check: runtime change differs from a full build' >&2; exit 1; }; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -O2 -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-optimization-change.stderr"; \
		grep -F 'incremental module <root>: red' "$$tmpdir/modules-optimization-change.stderr" >/dev/null || { cat "$$tmpdir/modules-optimization-change.stderr" >&2; echo 'llvm-incremental-check: optimization change did not invalidate root object' >&2; exit 1; }; \
		grep -F '/a.vitl: red' "$$tmpdir/modules-optimization-change.stderr" >/dev/null || { cat "$$tmpdir/modules-optimization-change.stderr" >&2; echo 'llvm-incremental-check: optimization change did not invalidate dependent module object' >&2; exit 1; }; \
		$(BINOUT)/vittec --emit=exe -O2 -o "$$tmpdir/project/full-optimized-program" "$$module_main"; \
		incremental_status=0; if "$$module_output"; then :; else incremental_status=$$?; fi; \
		full_status=0; if "$$tmpdir/project/full-optimized-program"; then :; else full_status=$$?; fi; \
		[ "$$incremental_status" -eq "$$full_status" ] && [ "$$incremental_status" -eq 4 ] || { echo 'llvm-incremental-check: optimization change differs from a full build' >&2; exit 1; }; \
		target_triple=$$($(LLVM_CONFIG) --host-target); \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental --target "$$target_triple" -O2 -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-target-change.stderr"; \
		grep -F 'incremental module <root>: red' "$$tmpdir/modules-target-change.stderr" >/dev/null || { cat "$$tmpdir/modules-target-change.stderr" >&2; echo 'llvm-incremental-check: target change did not invalidate root object' >&2; exit 1; }; \
		$(BINOUT)/vittec --emit=exe --target "$$target_triple" -O2 -o "$$tmpdir/project/full-target-program" "$$module_main"; \
		incremental_status=0; if "$$module_output"; then :; else incremental_status=$$?; fi; \
		full_status=0; if "$$tmpdir/project/full-target-program"; then :; else full_status=$$?; fi; \
		[ "$$incremental_status" -eq "$$full_status" ] && [ "$$incremental_status" -eq 4 ] || { echo 'llvm-incremental-check: target change differs from a full build' >&2; exit 1; }; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-reset-default.stderr"; \
		grep -F 'incremental module <root>: red' "$$tmpdir/modules-reset-default.stderr" >/dev/null || { cat "$$tmpdir/modules-reset-default.stderr" >&2; echo 'llvm-incremental-check: returning to the default configuration did not invalidate objects' >&2; exit 1; }; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-reset-hit.stderr"; \
		grep -F 'green (object and bitcode reused)' "$$tmpdir/modules-reset-hit.stderr" >/dev/null || { cat "$$tmpdir/modules-reset-hit.stderr" >&2; echo 'llvm-incremental-check: default configuration was not reusable after reset' >&2; exit 1; }; \
		sed 's/return 1/return 2/' "$$tmpdir/project/c.vitl" > "$$tmpdir/project/c.updated.vitl"; mv "$$tmpdir/project/c.updated.vitl" "$$tmpdir/project/c.vitl"; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-body-change.stderr"; \
		grep -F 'incremental module <root>: green' "$$tmpdir/modules-body-change.stderr" >/dev/null || { cat "$$tmpdir/modules-body-change.stderr" >&2; echo 'llvm-incremental-check: body-only edit invalidated the root module' >&2; exit 1; }; \
		grep -F '/c.vitl: red' "$$tmpdir/modules-body-change.stderr" >/dev/null || { cat "$$tmpdir/modules-body-change.stderr" >&2; echo 'llvm-incremental-check: changed transitive module was not rebuilt' >&2; exit 1; }; \
		grep -F '/c.vitl: red (analysis recomputed)' "$$tmpdir/modules-body-change.stderr" >/dev/null || { cat "$$tmpdir/modules-body-change.stderr" >&2; echo 'llvm-incremental-check: changed interface input reused stale analysis' >&2; exit 1; }; \
		grep -F '/a.vitl: green (analysis reused)' "$$tmpdir/modules-body-change.stderr" >/dev/null || { cat "$$tmpdir/modules-body-change.stderr" >&2; echo 'llvm-incremental-check: unchanged interface analysis was not reused' >&2; exit 1; }; \
		grep -F '/a.vitl: green' "$$tmpdir/modules-body-change.stderr" >/dev/null || { cat "$$tmpdir/modules-body-change.stderr" >&2; echo 'llvm-incremental-check: unchanged transitive caller was invalidated' >&2; exit 1; }; \
		grep -F '/b.vitl: green' "$$tmpdir/modules-body-change.stderr" >/dev/null || { cat "$$tmpdir/modules-body-change.stderr" >&2; echo 'llvm-incremental-check: unrelated module was invalidated' >&2; exit 1; }; \
		$(BINOUT)/vittec --emit=exe -o "$$tmpdir/project/full-program" "$$module_main"; \
		incremental_status=0; if "$$module_output"; then :; else incremental_status=$$?; fi; \
		full_status=0; if "$$tmpdir/project/full-program"; then :; else full_status=$$?; fi; \
		[ "$$incremental_status" -eq "$$full_status" ] && [ "$$incremental_status" -eq 5 ] || { echo 'llvm-incremental-check: body edit differs from clean-build result' >&2; exit 1; }; \
		sed 's/alpha() -> i32/alpha() -> i64/;s/return child()/return child() as i64/' "$$tmpdir/project/a.vitl" > "$$tmpdir/project/a.updated.vitl"; mv "$$tmpdir/project/a.updated.vitl" "$$tmpdir/project/a.vitl"; \
		VITTEC_JOBS=4 VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$module_main" 2>"$$tmpdir/modules-interface-change.stderr"; \
		grep -F 'incremental module <root>: red' "$$tmpdir/modules-interface-change.stderr" >/dev/null || { cat "$$tmpdir/modules-interface-change.stderr" >&2; echo 'llvm-incremental-check: interface edit did not invalidate its caller' >&2; exit 1; }; \
		grep -F '/a.vitl: red' "$$tmpdir/modules-interface-change.stderr" >/dev/null || { cat "$$tmpdir/modules-interface-change.stderr" >&2; echo 'llvm-incremental-check: changed interface module was not rebuilt' >&2; exit 1; }; \
		$(BINOUT)/vittec --emit=exe -o "$$tmpdir/project/full-interface-program" "$$module_main"; \
		incremental_status=0; if "$$module_output"; then :; else incremental_status=$$?; fi; \
		full_status=0; if "$$tmpdir/project/full-interface-program"; then :; else full_status=$$?; fi; \
		[ "$$incremental_status" -eq "$$full_status" ] && [ "$$incremental_status" -eq 5 ] || { echo 'llvm-incremental-check: interface edit differs from clean-build result' >&2; exit 1; }; \
		VITTEC_JOBS=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$tmpdir/project/serial-program" "$$module_main"; \
		cmp -s "$$module_output" "$$tmpdir/project/serial-program" || { echo 'llvm-incremental-check: parallel and serial module builds are not byte-deterministic' >&2; exit 1; }; \
		cp tests/llvm/jit.vit "$$tmpdir/other-project.vit"; \
		VITTEC_INCREMENTAL_TRACE=1 $(BINOUT)/vittec --emit=exe --incremental -o "$$module_output" "$$tmpdir/other-project.vit" 2>"$$tmpdir/other-project.stderr"; \
		grep -F 'incremental module <root>: red' "$$tmpdir/other-project.stderr" >/dev/null || { cat "$$tmpdir/other-project.stderr" >&2; echo 'llvm-incremental-check: separate project reused the previous root cache' >&2; exit 1; }; \
		project_cache_count=$$(find "$$module_output.vitte-modcache" -mindepth 1 -maxdepth 1 -type d -name 'project-*' | wc -l); \
		[ "$$project_cache_count" -ge 2 ] || { echo 'llvm-incremental-check: project caches were not isolated' >&2; exit 1; }; \
		mkdir -p "$$tmpdir/maintenance.vitte-modcache/project-demo"; printf 'cached' > "$$tmpdir/maintenance.vitte-modcache/project-demo/entry.bin"; \
		$(BINOUT)/vittec cache status "$$tmpdir/maintenance.vitte-modcache" > "$$tmpdir/cache-status.txt"; \
		grep -F 'entries: 1' "$$tmpdir/cache-status.txt" >/dev/null || { cat "$$tmpdir/cache-status.txt" >&2; echo 'llvm-incremental-check: cache status omitted entries' >&2; exit 1; }; \
		$(BINOUT)/vittec cache clean "$$tmpdir/maintenance.vitte-modcache"; \
		$(BINOUT)/vittec cache status "$$tmpdir/maintenance.vitte-modcache" > "$$tmpdir/cache-clean-status.txt"; \
		grep -F 'entries: 0' "$$tmpdir/cache-clean-status.txt" >/dev/null || { cat "$$tmpdir/cache-clean-status.txt" >&2; echo 'llvm-incremental-check: cache clean left an entry' >&2; exit 1; }; \
		echo 'llvm-incremental-check: interface and object reuse, target/runtime keys, project isolation, LRU management, diagnostics, clean-build equivalence, and serial/parallel determinism passed'

native-check: $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-runtime-test
	@UBSAN_OPTIONS="$${UBSAN_OPTIONS:+$${UBSAN_OPTIONS}:}halt_on_error=1" VITTE_RUNTIME_TEST_ENV=present $(BINOUT)/vitte-runtime-test
	@UBSAN_OPTIONS="$${UBSAN_OPTIONS:+$${UBSAN_OPTIONS}:}halt_on_error=1" VITTE_ROOT="$(CURDIR)" VITTEC="$(CURDIR)/$(BINOUT)/vittec" \
		CC="$(CC)" ./tests/vitte/native "$(CURDIR)/$(BINOUT)/vitte"
	@UBSAN_OPTIONS="$${UBSAN_OPTIONS:+$${UBSAN_OPTIONS}:}halt_on_error=1" VITTE_ROOT="$(CURDIR)" ./tests/stdlib/run "$(CURDIR)/$(BINOUT)/vitte"

install: $(BINOUT)/vittec $(BINOUT)/vitte $(BINOUT)/vitte-lsp $(BINOUT)/vitte-fmt $(BINOUT)/vitte-dbg $(libvitte_static) $(libvitte_shared)
	mkdir -p "$(DESTDIR)$(BINDIR)" "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys" "$(DESTDIR)$(PREFIX)/lib" "$(DESTDIR)$(PREFIX)/include/vitte" "$(DESTDIR)$(PREFIX)/share/doc/vitte"
	install -m 755 $(BINOUT)/vittec "$(DESTDIR)$(BINDIR)/vittec"
	install -m 755 $(BINOUT)/vitte "$(DESTDIR)$(BINDIR)/vitte"
	install -m 755 $(BINOUT)/vitte-lsp "$(DESTDIR)$(BINDIR)/vitte-lsp"
	install -m 755 $(BINOUT)/vitte-fmt "$(DESTDIR)$(BINDIR)/vitte-fmt"
	install -m 755 $(BINOUT)/vitte-dbg "$(DESTDIR)$(BINDIR)/vitte-dbg"
	install -m 644 $(libvitte_static) "$(DESTDIR)$(PREFIX)/lib/libvitte.a"
	@if [ -n "$(libvitte_shared)" ]; then install -m 755 "$(libvitte_shared)" "$(DESTDIR)$(PREFIX)/lib/$(notdir $(libvitte_shared))"; fi
	install -m 644 include/libvitte.h "$(DESTDIR)$(PREFIX)/include/vitte/libvitte.h"
	install -m 644 rt/vitte.c rt/vitte_io.c rt/vitte.h "$(DESTDIR)$(PREFIX)/lib/vitte"
	install -m 644 scripts/vitte_cli.py scripts/vitte_packages.py "$(DESTDIR)$(PREFIX)/lib/vitte/cli/"
	@if [ -d scripts/package-keys ]; then for key in scripts/package-keys/*.pem; do [ -f "$$key" ] || continue; install -m 644 "$$key" "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys/"; done; fi
	install -m 644 VERSION "$(DESTDIR)$(PREFIX)/lib/vitte/VERSION"
	install -m 644 STDLIB.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/STDLIB.md"
	install -m 644 CLI_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/CLI_SYSTEM.md"
	install -m 644 DEBUGGER_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/DEBUGGER_SYSTEM.md"
	install -m 644 PACKAGE_MANAGER.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/PACKAGE_MANAGER.md"
	install -m 644 LSP_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/LSP_SYSTEM.md"
	install -m 644 FORMATTER_SYSTEM.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/FORMATTER_SYSTEM.md"
	install -m 644 docs/libvitte.md "$(DESTDIR)$(PREFIX)/share/doc/vitte/libvitte.md"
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
	rm -f "$(DESTDIR)$(PREFIX)/lib/libvitte.a" "$(DESTDIR)$(PREFIX)/lib/libvitte.so" "$(DESTDIR)$(PREFIX)/lib/libvitte.dylib" "$(DESTDIR)$(PREFIX)/include/vitte/libvitte.h" "$(DESTDIR)$(PREFIX)/share/doc/vitte/libvitte.md"
	rmdir "$(DESTDIR)$(PREFIX)/include/vitte" 2>/dev/null || true
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/vitte.c" "$(DESTDIR)$(PREFIX)/lib/vitte/vitte.h"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/vitte_io.c"
	rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/cli/vitte_cli.py" "$(DESTDIR)$(PREFIX)/lib/vitte/cli/vitte_packages.py" "$(DESTDIR)$(PREFIX)/lib/vitte/VERSION"
	@if [ -d scripts/package-keys ]; then for key in scripts/package-keys/*.pem; do [ -f "$$key" ] || continue; rm -f "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys/$${key##*/}"; done; fi
	rmdir "$(DESTDIR)$(PREFIX)/lib/vitte/cli/package-keys" 2>/dev/null || true
	rmdir "$(DESTDIR)$(PREFIX)/lib/vitte/cli" 2>/dev/null || true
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

.PHONY: FORCE clean check test conformance-check benchmark-industrial libvitte llvm-info llvm-check llvm-verifier-check llvm-repro-check llvm-native-check differential-check llvm-lto-check llvm-target-matrix-check llvm-os-matrix-check llvm-cpu-check llvm-link-check llvm-hardening-check llvm-sanitizer-check llvm-debug-check llvm-jit-check llvm-incremental-check llvm-abi-check native-check incremental-check semantic-index-check hardware-profile-check sanitizer-runtime-check fuzz-libfuzzer fuzz-libfuzzer-smoke install uninstall runtime installer-test installer-test-integration diagnose-macos

installer-test:
	@bash installer/tests/run.sh

installer-test-integration:
	@bash installer/tests/run.sh --integration

diagnose-macos:
	@case $$(uname -s) in \
		Darwin) bash installer/macos/diagnose.sh ;; \
		*) printf 'diagnose-macos: only available on macOS\n' >&2; exit 1 ;; \
	esac
