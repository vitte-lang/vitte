cmake_minimum_required(VERSION 3.20)
project(VitteLLVM LANGUAGES C CXX)
find_package(Threads REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
	set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

set(VITTE_LLVM_MIN_VERSION "23.1.8" CACHE STRING "Minimum LLVM package version")
set(VITTE_LLVM_VERSION "" CACHE STRING "Exact LLVM package version (optional)")
set(VITTE_LLVM_CONFIG "$ENV{LLVM_CONFIG}" CACHE FILEPATH "Path to the llvm-config matching LLVM_DIR")
set(VITTE_LLVM_LINK_MODE "shared" CACHE STRING "LLVM link mode: shared or static")
set_property(CACHE VITTE_LLVM_LINK_MODE PROPERTY STRINGS shared static)
set(VITTE_LLVM_JIT "AUTO" CACHE STRING "Optional ORC LLJIT support: AUTO, ON, or OFF")
set_property(CACHE VITTE_LLVM_JIT PROPERTY STRINGS AUTO ON OFF)
string(TOUPPER "${VITTE_LLVM_JIT}" VITTE_LLVM_JIT)
if(NOT VITTE_LLVM_JIT MATCHES "^(AUTO|ON|OFF)$")
	message(FATAL_ERROR "VITTE_LLVM_JIT must be AUTO, ON, or OFF")
endif()
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _vitte_default_target_lower)
if(_vitte_default_target_lower MATCHES "^(arm64|aarch64)$")
	set(_vitte_default_target "aarch64")
elseif(_vitte_default_target_lower MATCHES "^(x86_64|amd64)$")
	set(_vitte_default_target "x86_64")
elseif(_vitte_default_target_lower MATCHES "^i[3-6]86$")
	set(_vitte_default_target "i386")
else()
	set(_vitte_default_target "${CMAKE_SYSTEM_PROCESSOR}")
endif()
set(VITTE_DEFAULT_TARGET "${_vitte_default_target}" CACHE STRING "Default Vitte target name")

if(NOT VITTE_LLVM_LINK_MODE STREQUAL "shared"
		AND NOT VITTE_LLVM_LINK_MODE STREQUAL "static")
	message(FATAL_ERROR "VITTE_LLVM_LINK_MODE must be 'shared' or 'static'")
endif()

set(VITTE_COMPILER_SANITIZER "none" CACHE STRING
	"Sanitizer for the Vitte compiler itself: none, address, undefined, leak, thread, or memory")
set_property(CACHE VITTE_COMPILER_SANITIZER PROPERTY STRINGS
	none address undefined leak thread memory)
string(TOLOWER "${VITTE_COMPILER_SANITIZER}" VITTE_COMPILER_SANITIZER)
if(NOT VITTE_COMPILER_SANITIZER MATCHES "^(none|address|undefined|leak|thread|memory)$")
	message(FATAL_ERROR
		"VITTE_COMPILER_SANITIZER must be none, address, undefined, leak, thread, or memory")
endif()

# Keep Make and CMake on the same LLVM selector and C API probe. An explicit
# LLVM_DIR and llvm-config must describe the same installation; otherwise the
# package found below could silently differ from the toolchain that was checked.
if(NOT VITTE_LLVM_CONFIG)
	set(_vitte_select_command
		"${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/llvm_toolchain.py"
		--select)
	if(CMAKE_PREFIX_PATH)
		if(WIN32)
			list(JOIN CMAKE_PREFIX_PATH ";" _vitte_cmake_prefix_path)
			string(REPLACE ";" "\\;" _vitte_cmake_prefix_path "${_vitte_cmake_prefix_path}")
		else()
			list(JOIN CMAKE_PREFIX_PATH ":" _vitte_cmake_prefix_path)
		endif()
		list(APPEND _vitte_select_command --cmake-prefix-path "${_vitte_cmake_prefix_path}")
	endif()
	if(VITTE_LLVM_VERSION)
		list(APPEND _vitte_select_command --llvm-version "${VITTE_LLVM_VERSION}")
	endif()
	if(LLVM_DIR)
		list(APPEND _vitte_select_command --llvm-dir "${LLVM_DIR}")
	endif()
	execute_process(
		COMMAND ${_vitte_select_command}
		RESULT_VARIABLE _vitte_select_result
		OUTPUT_VARIABLE VITTE_LLVM_CONFIG
		ERROR_VARIABLE _vitte_select_error
		OUTPUT_STRIP_TRAILING_WHITESPACE)
	if(NOT _vitte_select_result EQUAL 0 OR NOT VITTE_LLVM_CONFIG)
		message(FATAL_ERROR "Could not select llvm-config: ${_vitte_select_error}")
	endif()
endif()
if(NOT EXISTS "${VITTE_LLVM_CONFIG}" OR IS_DIRECTORY "${VITTE_LLVM_CONFIG}")
	find_program(_vitte_resolved_llvm_config NAMES "${VITTE_LLVM_CONFIG}")
	if(_vitte_resolved_llvm_config)
		set(VITTE_LLVM_CONFIG "${_vitte_resolved_llvm_config}")
	else()
		message(FATAL_ERROR "VITTE_LLVM_CONFIG is not an executable: ${VITTE_LLVM_CONFIG}")
	endif()
endif()
execute_process(
	COMMAND "${VITTE_LLVM_CONFIG}" --cmakedir
	RESULT_VARIABLE _vitte_cmakedir_result
	OUTPUT_VARIABLE _vitte_llvm_cmakedir
	ERROR_VARIABLE _vitte_cmakedir_error
	OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _vitte_cmakedir_result EQUAL 0 OR NOT EXISTS "${_vitte_llvm_cmakedir}/LLVMConfig.cmake")
	message(FATAL_ERROR
		"${VITTE_LLVM_CONFIG} did not return a usable --cmakedir: ${_vitte_cmakedir_error}")
endif()
if(LLVM_DIR)
	file(REAL_PATH "${LLVM_DIR}" _vitte_requested_llvm_dir)
	file(REAL_PATH "${_vitte_llvm_cmakedir}" _vitte_selected_llvm_dir)
	if(NOT _vitte_requested_llvm_dir STREQUAL _vitte_selected_llvm_dir)
		message(FATAL_ERROR
			"LLVM_DIR (${_vitte_requested_llvm_dir}) and VITTE_LLVM_CONFIG "
			"(${VITTE_LLVM_CONFIG} -> ${_vitte_selected_llvm_dir}) select different LLVM installations")
	endif()
else()
	set(LLVM_DIR "${_vitte_llvm_cmakedir}" CACHE PATH "LLVM package directory selected by llvm-config" FORCE)
endif()

set(_vitte_probe_cc "${CMAKE_C_COMPILER}")
if(CMAKE_C_COMPILER_ARG1)
	string(APPEND _vitte_probe_cc " ${CMAKE_C_COMPILER_ARG1}")
endif()
string(TOLOWER "${VITTE_LLVM_JIT}" _vitte_jit_mode)
set(_vitte_validation_command
	"${CMAKE_COMMAND}" -E env "CC=${_vitte_probe_cc}"
	"${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/llvm_toolchain.py"
	--llvm-config "${VITTE_LLVM_CONFIG}"
	--minimum "${VITTE_LLVM_MIN_VERSION}"
	--link-mode "${VITTE_LLVM_LINK_MODE}"
	--jit "${_vitte_jit_mode}")
if(VITTE_LLVM_VERSION)
	list(APPEND _vitte_validation_command --llvm-version "${VITTE_LLVM_VERSION}")
endif()
execute_process(
	COMMAND ${_vitte_validation_command}
	RESULT_VARIABLE _vitte_toolchain_result
	OUTPUT_VARIABLE _vitte_toolchain_report
	ERROR_VARIABLE _vitte_toolchain_error
	OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _vitte_toolchain_result EQUAL 0)
	message(FATAL_ERROR "LLVM toolchain validation failed:\n${_vitte_toolchain_error}")
endif()

if(VITTE_LLVM_VERSION)
	find_package(LLVM ${VITTE_LLVM_VERSION} EXACT CONFIG REQUIRED)
else()
	find_package(LLVM ${VITTE_LLVM_MIN_VERSION} CONFIG REQUIRED)
endif()
if(LLVM_PACKAGE_VERSION VERSION_LESS VITTE_LLVM_MIN_VERSION)
	message(FATAL_ERROR
		"LLVM ${LLVM_PACKAGE_VERSION} is older than required ${VITTE_LLVM_MIN_VERSION}")
endif()
execute_process(
	COMMAND "${VITTE_LLVM_CONFIG}" --version
	OUTPUT_VARIABLE _vitte_llvm_config_version
	OUTPUT_STRIP_TRAILING_WHITESPACE
	RESULT_VARIABLE _vitte_llvm_version_result)
if(NOT _vitte_llvm_version_result EQUAL 0
		OR NOT LLVM_PACKAGE_VERSION VERSION_EQUAL _vitte_llvm_config_version)
	message(FATAL_ERROR
		"CMake found LLVM ${LLVM_PACKAGE_VERSION}, but ${VITTE_LLVM_CONFIG} reports "
		"${_vitte_llvm_config_version}; use a matching LLVM_DIR and llvm-config")
endif()

include(CheckIncludeFile)
set(CMAKE_REQUIRED_INCLUDES ${LLVM_INCLUDE_DIRS})
set(_vitte_llvm_c_headers
	llvm-c/Core.h
	llvm-c/Analysis.h
	llvm-c/Target.h
	llvm-c/TargetMachine.h
	llvm-c/BitWriter.h
	llvm-c/DebugInfo.h
	llvm-c/Transforms/PassBuilder.h
	llvm-c/Error.h)
foreach(_vitte_optional_api_component IN ITEMS LLVMBitReader LLVMLinker LLVMObject)
	if(_vitte_optional_api_component IN_LIST LLVM_AVAILABLE_LIBS)
		if(_vitte_optional_api_component STREQUAL "LLVMBitReader")
			list(APPEND _vitte_llvm_c_headers llvm-c/BitReader.h)
		elseif(_vitte_optional_api_component STREQUAL "LLVMLinker")
			list(APPEND _vitte_llvm_c_headers llvm-c/Linker.h)
		elseif(_vitte_optional_api_component STREQUAL "LLVMObject")
			list(APPEND _vitte_llvm_c_headers llvm-c/Object.h)
		endif()
	endif()
endforeach()
set(_vitte_jit_component_available OFF)
if("LLVMOrcJIT" IN_LIST LLVM_AVAILABLE_LIBS)
	set(_vitte_jit_component_available ON)
endif()
if(VITTE_LLVM_JIT STREQUAL "ON" AND NOT _vitte_jit_component_available)
	message(FATAL_ERROR "VITTE_LLVM_JIT=ON requires LLVMOrcJIT")
endif()
set(_vitte_enable_jit OFF)
if(NOT VITTE_LLVM_JIT STREQUAL "OFF" AND _vitte_jit_component_available)
	set(_vitte_enable_jit ON)
	list(APPEND _vitte_llvm_c_headers llvm-c/Orc.h llvm-c/LLJIT.h)
endif()
foreach(_vitte_header IN LISTS _vitte_llvm_c_headers)
	string(MAKE_C_IDENTIFIER "VITTE_HAS_${_vitte_header}" _vitte_header_check)
	check_include_file("${_vitte_header}" ${_vitte_header_check})
	if(NOT ${_vitte_header_check})
		message(FATAL_ERROR
			"LLVM ${LLVM_PACKAGE_VERSION} is missing required C API header ${_vitte_header}")
	endif()
endforeach()
unset(CMAKE_REQUIRED_INCLUDES)

set(_vitte_host_arch "${CMAKE_SYSTEM_PROCESSOR}")
string(TOLOWER "${_vitte_host_arch}" _vitte_host_arch_lower)
if(_vitte_host_arch_lower MATCHES "^(aarch64|arm64)$")
	set(_vitte_llvm_host_target "AArch64")
elseif(_vitte_host_arch_lower MATCHES "^(x86_64|amd64|i[3-6]86)$")
	set(_vitte_llvm_host_target "X86")
elseif(_vitte_host_arch_lower MATCHES "^arm")
	set(_vitte_llvm_host_target "ARM")
elseif(_vitte_host_arch_lower MATCHES "^riscv(32|64)$")
	set(_vitte_llvm_host_target "RISCV")
elseif(_vitte_host_arch_lower MATCHES "^(ppc|powerpc)")
	set(_vitte_llvm_host_target "PowerPC")
else()
	set(_vitte_llvm_host_target "")
endif()
if(_vitte_llvm_host_target AND NOT _vitte_llvm_host_target IN_LIST LLVM_TARGETS_TO_BUILD)
	message(FATAL_ERROR
		"LLVM ${LLVM_PACKAGE_VERSION} does not include host target ${_vitte_llvm_host_target}; "
		"built targets: ${LLVM_TARGETS_TO_BUILD}")
endif()

set(_vitte_required_llvm_libraries
	LLVMCore LLVMAnalysis LLVMTarget LLVMTargetParser LLVMMC LLVMPasses LLVMBitWriter)
if(_vitte_enable_jit)
	list(APPEND _vitte_required_llvm_libraries LLVMOrcJIT)
endif()
foreach(_vitte_library IN LISTS _vitte_required_llvm_libraries)
	if(NOT _vitte_library IN_LIST LLVM_AVAILABLE_LIBS)
		message(FATAL_ERROR "LLVM ${LLVM_PACKAGE_VERSION} lacks required component ${_vitte_library}")
	endif()
endforeach()

set(VITTE_VERSION "" CACHE STRING "Vitte version embedded in vittec")
if(NOT VITTE_VERSION)
	file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VITTE_VERSION)
	string(STRIP "${VITTE_VERSION}" VITTE_VERSION)
endif()

set(VITTE_LLVM_SOURCES
	src/ast.c
	src/check.c
	src/diagnostic.c
	src/editor.c
	src/eval.c
	src/expr.c
	src/identifier.c
	src/hir.c
	src/hardware_profile.c
	src/incremental.c
	src/lex.c
	src/main.c
	src/mod.c
	src/parse.c
	src/profile_metrics.c
	src/scope.c
	src/semantic_ids.c
	src/semantic_index.c
	src/semantic_index_hir.c
	src/type_store.c
	src/types.c
	src/vfs.c
	src/utf8.c
	src/util.c
	src/llvm_backend.c
	src/llvm_driver.c
	src/llvm_target.cpp
	src/mir.c)

add_executable(vittec ${VITTE_LLVM_SOURCES})
set_property(TARGET vittec PROPERTY LINKER_LANGUAGE CXX)
target_compile_features(vittec PRIVATE c_std_11 cxx_std_17)
target_include_directories(vittec PRIVATE include)
target_include_directories(vittec SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
target_link_libraries(vittec PRIVATE Threads::Threads)
target_compile_definitions(vittec PRIVATE
	VITTE_HAS_LLVM
	_XOPEN_SOURCE=700
	VERSION="${VITTE_VERSION}"
	DEFAULT_TARGET="${VITTE_DEFAULT_TARGET}")
if(LLVM_DEFINITIONS)
	separate_arguments(_vitte_llvm_definitions NATIVE_COMMAND "${LLVM_DEFINITIONS}")
	target_compile_options(vittec PRIVATE ${_vitte_llvm_definitions})
endif()
if(_vitte_enable_jit)
	target_compile_definitions(vittec PRIVATE VITTE_HAS_LLVM_ORC)
endif()
if(MSVC)
	target_compile_options(vittec PRIVATE /W4 /WX)
else()
	target_compile_options(vittec PRIVATE
		-Wall -Wextra -Werror -pedantic)
endif()
if(NOT VITTE_COMPILER_SANITIZER STREQUAL "none")
	if(MSVC OR NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
			OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
		message(FATAL_ERROR
			"VITTE_COMPILER_SANITIZER=${VITTE_COMPILER_SANITIZER} requires GCC or Clang for C and C++")
	endif()
	if(CMAKE_CROSSCOMPILING)
		message(FATAL_ERROR
			"Sanitizer runtime startup cannot be verified for a cross build; "
			"configure a native compiler build or use the Makefile runtime check on the target")
	endif()
	set(_vitte_probe_cxx "${CMAKE_CXX_COMPILER}")
	if(CMAKE_CXX_COMPILER_ARG1)
		string(APPEND _vitte_probe_cxx " ${CMAKE_CXX_COMPILER_ARG1}")
	endif()
	execute_process(
		COMMAND "${CMAKE_COMMAND}" -E env
			"CC=${_vitte_probe_cc}" "CXX=${_vitte_probe_cxx}"
			"${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_sanitizer_runtime.py"
			--cc "${_vitte_probe_cc}" --cxx "${_vitte_probe_cxx}"
			--sanitizer "${VITTE_COMPILER_SANITIZER}"
		RESULT_VARIABLE _vitte_sanitizer_result
		OUTPUT_VARIABLE _vitte_sanitizer_output
		ERROR_VARIABLE _vitte_sanitizer_error
		OUTPUT_STRIP_TRAILING_WHITESPACE)
	if(NOT _vitte_sanitizer_result EQUAL 0)
		message(FATAL_ERROR
			"Compiler sanitizer runtime check failed:\n${_vitte_sanitizer_output}\n${_vitte_sanitizer_error}")
	endif()
	target_compile_options(vittec PRIVATE "-fsanitize=${VITTE_COMPILER_SANITIZER}")
	target_link_options(vittec PRIVATE "-fsanitize=${VITTE_COMPILER_SANITIZER}")
	message(STATUS "Vitte compiler sanitizer: ${VITTE_COMPILER_SANITIZER} (runtime linked and started)")
else()
	message(STATUS "Vitte compiler sanitizer: none")
endif()

if(VITTE_LLVM_LINK_MODE STREQUAL "shared")
	target_compile_definitions(vittec PRIVATE VITTE_LLVM_SHARED_TARGETS)
	if(LLVM_LINK_LLVM_DYLIB AND TARGET LLVM)
		target_link_libraries(vittec PRIVATE LLVM)
	else()
		find_library(VITTE_LLVM_DYLIB
			NAMES "LLVM-${LLVM_VERSION_MAJOR}" LLVM
			HINTS ${LLVM_LIBRARY_DIRS}
			REQUIRED)
		target_link_libraries(vittec PRIVATE "${VITTE_LLVM_DYLIB}")
	endif()
else()
	set(_vitte_static_components core analysis bitwriter mc passes native target targetparser nativecodegen)
	if(_vitte_enable_jit)
		list(APPEND _vitte_static_components orcjit)
	endif()
	llvm_map_components_to_libnames(VITTE_LLVM_STATIC_LIBRARIES
		${_vitte_static_components})
	list(REMOVE_DUPLICATES VITTE_LLVM_STATIC_LIBRARIES)
	if(NOT VITTE_LLVM_STATIC_LIBRARIES)
		message(FATAL_ERROR "LLVM did not map the requested static components to libraries")
	endif()
	target_link_libraries(vittec PRIVATE
		${VITTE_LLVM_STATIC_LIBRARIES} ${LLVM_SYSTEM_LIBS})
endif()

set_target_properties(vittec PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

message(STATUS "Vitte native backend: LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "LLVM minimum version: ${VITTE_LLVM_MIN_VERSION}")
if(VITTE_LLVM_VERSION)
	message(STATUS "LLVM exact version pin: ${VITTE_LLVM_VERSION}")
endif()
message(STATUS "LLVM package directory: ${LLVM_DIR}")
message(STATUS "LLVM host targets: ${LLVM_TARGETS_TO_BUILD}")
message(STATUS "LLVM link mode: ${VITTE_LLVM_LINK_MODE}")
if(_vitte_enable_jit)
	message(STATUS "LLVM ORC LLJIT support: enabled")
else()
	message(STATUS "LLVM ORC LLJIT support: disabled; AOT remains available")
endif()
foreach(_vitte_optional_component IN ITEMS LLVMBitReader LLVMLinker LLVMObject)
	if(_vitte_optional_component IN_LIST LLVM_AVAILABLE_LIBS)
		message(STATUS "LLVM optional API component ${_vitte_optional_component}: available")
	else()
		message(STATUS "LLVM optional API component ${_vitte_optional_component}: unavailable")
	endif()
endforeach()
