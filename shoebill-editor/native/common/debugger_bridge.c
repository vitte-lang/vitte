/* Shoebill IDE - Debugger Integration Bridge */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>

#ifdef __APPLE__
#include <sys/ptrace.h>
#elif defined(__linux__)
#include <sys/ptrace.h>
#include <sys/user.h>
#endif

#include "vitte.h"

/*
 * Note: This is a stub implementation.
 * Full debugger integration would require:
 * - DWARF debug information from the Vitte compiler
 * - ptrace() on Linux/macOS for process control
 * - Or integration with LLDB/GDB via MI protocol
 * - Or Debug Adapter Protocol (DAP) implementation
 *
 * For now, this provides a minimal interface for breakpoint management.
 */

typedef struct {
	int32_t line;
	int32_t enabled;
	int32_t hit_count;
} breakpoint_t;

static breakpoint_t breakpoints[128];
static int32_t breakpoint_count = 0;
static pid_t debuggee_pid = -1;
static int32_t current_line = -1;
static int32_t debug_state = 0; /* 0=none, 1=running, 2=paused, 3=stopped */

/*
 * Start a debug session with an executable.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_start(const uint8_t *executable, int32_t exec_length)
{
	if (!executable || exec_length <= 0) {
		return -1;
	}

	/* Create null-terminated string */
	char *exec_path = malloc(exec_length + 1);
	if (!exec_path) {
		return -1;
	}
	memcpy(exec_path, executable, exec_length);
	exec_path[exec_length] = '\0';

	/* Fork and prepare for debugging */
	pid_t pid = fork();
	if (pid == -1) {
		free(exec_path);
		return -1;
	}

	if (pid == 0) {
		/* Child process - to be debugged */
		/* Request to be traced */
#ifdef __APPLE__
		ptrace(PT_TRACE_ME, 0, NULL, 0);
#else
		ptrace(PTRACE_TRACEME, 0, NULL, NULL);
#endif

		/* Execute the program */
		execl(exec_path, exec_path, (char *)NULL);

		/* If exec fails */
		perror("execl");
		_exit(127);
	}

	/* Parent process - debugger */
	free(exec_path);
	debuggee_pid = pid;

	/* Wait for child to stop */
	int status;
	waitpid(pid, &status, 0);

	if (WIFSTOPPED(status)) {
		debug_state = 2; /* Paused at start */
		current_line = 1; /* Assume starting at line 1 */
		return 0;
	}

	debug_state = 0;
	debuggee_pid = -1;
	return -1;
}

/*
 * Stop the debug session.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_stop(void)
{
	if (debuggee_pid > 0) {
		kill(debuggee_pid, SIGKILL);
		waitpid(debuggee_pid, NULL, 0);
		debuggee_pid = -1;
	}

	debug_state = 0;
	current_line = -1;
	return 0;
}

/*
 * Set a breakpoint at the given line.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_set_breakpoint(int32_t line)
{
	if (breakpoint_count >= 128) {
		return -1;
	}

	/* Check if breakpoint already exists */
	for (int i = 0; i < breakpoint_count; i++) {
		if (breakpoints[i].line == line) {
			breakpoints[i].enabled = 1;
			return 0;
		}
	}

	/* Add new breakpoint */
	breakpoints[breakpoint_count].line = line;
	breakpoints[breakpoint_count].enabled = 1;
	breakpoints[breakpoint_count].hit_count = 0;
	breakpoint_count++;

	return 0;
}

/*
 * Remove a breakpoint at the given line.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_remove_breakpoint(int32_t line)
{
	for (int i = 0; i < breakpoint_count; i++) {
		if (breakpoints[i].line == line) {
			/* Shift remaining breakpoints */
			for (int j = i; j < breakpoint_count - 1; j++) {
				breakpoints[j] = breakpoints[j + 1];
			}
			breakpoint_count--;
			return 0;
		}
	}

	return -1;
}

/*
 * Continue execution until next breakpoint or program exit.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_continue(void)
{
	if (debuggee_pid <= 0 || debug_state != 2) {
		return -1;
	}

#ifdef __APPLE__
	ptrace(PT_CONTINUE, debuggee_pid, (caddr_t)1, 0);
#else
	ptrace(PTRACE_CONT, debuggee_pid, NULL, NULL);
#endif

	debug_state = 1; /* Running */
	current_line = -1;

	/* In a real implementation, we would wait for SIGTRAP
	 * when a breakpoint is hit */

	return 0;
}

/*
 * Step over (execute current line and stop at next).
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_step_over(void)
{
	if (debuggee_pid <= 0 || debug_state != 2) {
		return -1;
	}

	/* Stub: In a real debugger, this would use PTRACE_SINGLESTEP
	 * and potentially skip over function calls */
#ifdef __APPLE__
	ptrace(PT_STEP, debuggee_pid, (caddr_t)1, 0);
#else
	ptrace(PTRACE_SINGLESTEP, debuggee_pid, NULL, NULL);
#endif

	current_line++; /* Simplified */

	return 0;
}

/*
 * Step into (execute current line, entering functions).
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_step_into(void)
{
	if (debuggee_pid <= 0 || debug_state != 2) {
		return -1;
	}

#ifdef __APPLE__
	ptrace(PT_STEP, debuggee_pid, (caddr_t)1, 0);
#else
	ptrace(PTRACE_SINGLESTEP, debuggee_pid, NULL, NULL);
#endif

	current_line++; /* Simplified */

	return 0;
}

/*
 * Step out (continue until current function returns).
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_step_out(void)
{
	if (debuggee_pid <= 0 || debug_state != 2) {
		return -1;
	}

	/* Stub: In a real debugger, this would continue execution
	 * until the return address of the current function */

	debug_state = 1;
	return 0;
}

/*
 * Get the current set of local variables.
 * Returns the number of variables retrieved.
 */
int32_t
shoebill_debug_get_variables(void *vars, int32_t max_vars)
{
	/* Stub: Would require DWARF parsing and memory inspection */
	(void)vars;
	(void)max_vars;
	return 0;
}

/*
 * Get the current stack trace.
 * Returns the number of stack frames retrieved.
 */
int32_t
shoebill_debug_get_stack(void *frames, int32_t max_frames)
{
	/* Stub: Would require unwinding the stack using DWARF info */
	(void)frames;
	(void)max_frames;
	return 0;
}

/*
 * Get the current line number during debugging.
 * Returns line number, or -1 if not available.
 */
int32_t
shoebill_debug_get_current_line(void)
{
	return current_line;
}

/*
 * Evaluate an expression in the current debug context.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_debug_evaluate(const uint8_t *expression, int32_t expr_length,
                        uint8_t *result, int32_t result_capacity)
{
	/* Stub: Would require expression parser and variable inspection */
	(void)expr_length;
	
	if (!expression || !result || result_capacity < 1) {
		return -1;
	}

	/* Return a placeholder */
	const char *msg = "<evaluation not implemented>";
	int len = strlen(msg);
	if (len >= result_capacity) {
		len = result_capacity - 1;
	}
	memcpy(result, msg, len);
	result[len] = '\0';

	return 0;
}
