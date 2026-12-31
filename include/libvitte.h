// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef LIBVITTE_H
#define LIBVITTE_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(VITTE_BUILD_SHARED)
#if defined(VITTE_LIB_BUILD)
#define VITTE_API __declspec(dllexport)
#else
#define VITTE_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define VITTE_API __attribute__((visibility("default")))
#else
#define VITTE_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define VITTE_ABI_VERSION 1u
#define VITTE_LIBRARY_VERSION_MAJOR 1u
#define VITTE_LIBRARY_VERSION_MINOR 0u

typedef struct vitte_context vitte_context;
typedef struct vitte_session vitte_session;
typedef struct vitte_result vitte_result;

typedef enum vitte_status {
	VITTE_STATUS_OK = 0,
	VITTE_STATUS_INVALID_ARGUMENT = 1,
	VITTE_STATUS_OUT_OF_MEMORY = 2,
	VITTE_STATUS_BUSY = 3,
	VITTE_STATUS_IO_ERROR = 4,
	VITTE_STATUS_SPAWN_ERROR = 5,
	VITTE_STATUS_COMPILER_ERROR = 6,
	VITTE_STATUS_CANCELLED = 7,
	VITTE_STATUS_STALE_REVISION = 8,
	VITTE_STATUS_UNSUPPORTED = 9,
	VITTE_STATUS_ABI_MISMATCH = 10,
	VITTE_STATUS_RESOURCE_LIMIT = 11,
} vitte_status;

typedef struct vitte_context_options {
	uint32_t struct_size;
	uint32_t abi_version;
	const char *compiler_path; /* NULL uses vittec from PATH. */
	size_t max_session_source_bytes; /* 64 MiB by default. */
	size_t max_total_source_bytes; /* 256 MiB by default. */
	uint32_t max_sessions; /* 256 by default. */
} vitte_context_options;

typedef enum vitte_artifact_kind {
	VITTE_ARTIFACT_EXECUTABLE = 1,
	VITTE_ARTIFACT_OBJECT = 2,
	VITTE_ARTIFACT_STATIC_LIBRARY = 3,
	VITTE_ARTIFACT_SHARED_LIBRARY = 4,
	VITTE_ARTIFACT_LLVM_IR = 5,
	VITTE_ARTIFACT_LLVM_BITCODE = 6,
	VITTE_ARTIFACT_ASSEMBLY = 7,
} vitte_artifact_kind;

typedef struct vitte_compile_options {
	uint32_t struct_size;
	uint32_t abi_version;
	vitte_artifact_kind artifact;
	const char *output_path; /* NULL creates an output in the session directory. */
	const char *target;
	const char *cpu;
	const char *features;
	const char *optimization; /* O0, O1, O2, O3, Os, or Oz. */
} vitte_compile_options;

/* Versioned ABI and stable status names. */
VITTE_API uint32_t vitte_abi_version(void);
VITTE_API uint32_t vitte_library_version_major(void);
VITTE_API uint32_t vitte_library_version_minor(void);
VITTE_API const char *vitte_status_name(vitte_status status);

/* Contexts own the compiler path and VFS. Sessions retain their context, so a
 * context handle may be released before its sessions are destroyed. */
VITTE_API vitte_status vitte_context_create(const vitte_context_options *options,
	vitte_context **out_context);
VITTE_API void vitte_context_destroy(vitte_context *context);

/* source_path is a file path or file:// URI used for relative imports and
 * diagnostics. The session owns its temporary files and a copied source. */
VITTE_API vitte_status vitte_session_create(vitte_context *context,
	const char *source_path, vitte_session **out_session);
VITTE_API void vitte_session_destroy(vitte_session *session);
VITTE_API vitte_status vitte_session_update(vitte_session *session,
	const char *utf8_source, size_t source_length, uint64_t revision);

/* Analysis and compilation run the configured compiler in a child process.
 * Calls on one session are serialized; distinct sessions can run concurrently.
 * Cancellation is cooperative at process granularity and does not roll back
 * output files already published by the compiler. */
VITTE_API vitte_status vitte_session_analyze(vitte_session *session,
	vitte_result **out_result);
VITTE_API vitte_status vitte_session_compile(vitte_session *session,
	const vitte_compile_options *options, vitte_result **out_result);
VITTE_API vitte_status vitte_session_cancel(vitte_session *session);

/* Result strings are borrowed and stay valid until vitte_result_destroy. */
VITTE_API void vitte_result_destroy(vitte_result *result);
VITTE_API vitte_status vitte_result_status(const vitte_result *result);
VITTE_API int vitte_result_exit_code(const vitte_result *result);
VITTE_API uint64_t vitte_result_revision(const vitte_result *result);
VITTE_API const char *vitte_result_semantic_json(const vitte_result *result);
VITTE_API const char *vitte_result_diagnostics_json(const vitte_result *result);
VITTE_API const char *vitte_result_standard_error(const vitte_result *result);
VITTE_API const char *vitte_result_artifact_path(const vitte_result *result);

#ifdef __cplusplus
}
#endif

#endif
