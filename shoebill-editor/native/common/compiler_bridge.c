/* Shoebill IDE - Compiler Integration Bridge */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>

#include "vitte.h"

/*
 * Compile a Vitte source file and capture the output.
 * Returns:
 *   0 on success (compilation succeeded)
 *   1 on compiler errors
 *  -1 on system error
 */
int32_t
shoebill_compile_file(const uint8_t *path, int32_t path_length,
                      uint8_t *output_buffer, int32_t output_capacity,
                      int32_t *output_length)
{
	if (!path || path_length <= 0 || !output_buffer || !output_length) {
		return -1;
	}

	*output_length = 0;

	/* Create a null-terminated copy of the path */
	char *path_str = malloc(path_length + 1);
	if (!path_str) {
		return -1;
	}
	memcpy(path_str, path, path_length);
	path_str[path_length] = '\0';

	/* Create a pipe to capture compiler output */
	int pipefd[2];
	if (pipe(pipefd) == -1) {
		free(path_str);
		return -1;
	}

	pid_t pid = fork();
	if (pid == -1) {
		close(pipefd[0]);
		close(pipefd[1]);
		free(path_str);
		return -1;
	}

	if (pid == 0) {
		/* Child process */
		close(pipefd[0]); /* Close read end */

		/* Redirect stdout and stderr to pipe */
		dup2(pipefd[1], STDOUT_FILENO);
		dup2(pipefd[1], STDERR_FILENO);
		close(pipefd[1]);

		/* Execute vitte compiler */
		/* Assuming 'vitte' or '../scripts/vitte' in PATH */
		execlp("vitte", "vitte", path_str, (char *)NULL);

		/* If execlp fails, try with full path */
		execlp("../scripts/vitte", "vitte", path_str, (char *)NULL);

		/* If still fails */
		perror("execlp");
		_exit(127);
	}

	/* Parent process */
	close(pipefd[1]); /* Close write end */
	free(path_str);

	/* Read compiler output */
	ssize_t bytes_read;
	int total_read = 0;

	while (total_read < output_capacity - 1) {
		bytes_read = read(pipefd[0], output_buffer + total_read,
		                  output_capacity - total_read - 1);
		if (bytes_read <= 0) {
			break;
		}
		total_read += bytes_read;
	}

	close(pipefd[0]);

	output_buffer[total_read] = '\0';
	*output_length = total_read;

	/* Wait for child process */
	int status;
	if (waitpid(pid, &status, 0) == -1) {
		return -1;
	}

	if (WIFEXITED(status)) {
		int exit_code = WEXITSTATUS(status);
		if (exit_code == 0) {
			return 0; /* Success */
		} else {
			return 1; /* Compilation errors */
		}
	}

	return -1; /* Abnormal termination */
}
