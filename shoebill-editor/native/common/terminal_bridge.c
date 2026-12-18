/* Shoebill IDE - Terminal/PTY Integration Bridge */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>

#if defined(__APPLE__)
#include <util.h>
#elif defined(__linux__)
#include <pty.h>
#else
#include <pty.h>
#endif

#include "vitte.h"

static int pty_master = -1;
static pid_t shell_pid = -1;

/*
 * Initialize a pseudo-terminal with a shell.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_terminal_init(void)
{
	if (pty_master >= 0) {
		return -1; /* Already initialized */
	}

	int master, slave;
	char name[256];
	struct winsize ws = {
		.ws_row = 24,
		.ws_col = 80,
		.ws_xpixel = 0,
		.ws_ypixel = 0
	};

	if (openpty(&master, &slave, name, NULL, &ws) == -1) {
		return -1;
	}

	/* Set non-blocking mode on master */
	int flags = fcntl(master, F_GETFL, 0);
	if (flags != -1) {
		fcntl(master, F_SETFL, flags | O_NONBLOCK);
	}

	pid_t pid = fork();
	if (pid == -1) {
		close(master);
		close(slave);
		return -1;
	}

	if (pid == 0) {
		/* Child process - run a shell */
		close(master);

		/* Create a new session */
		setsid();

		/* Make the slave the controlling terminal */
		ioctl(slave, TIOCSCTTY, 0);

		/* Redirect stdin, stdout, stderr */
		dup2(slave, STDIN_FILENO);
		dup2(slave, STDOUT_FILENO);
		dup2(slave, STDERR_FILENO);

		if (slave > 2) {
			close(slave);
		}

		/* Get the user's shell */
		const char *shell = getenv("SHELL");
		if (!shell) {
			shell = "/bin/sh";
		}

		/* Execute the shell */
		execlp(shell, shell, (char *)NULL);

		/* If exec fails */
		_exit(127);
	}

	/* Parent process */
	close(slave);
	pty_master = master;
	shell_pid = pid;

	return 0;
}

/*
 * Shutdown the terminal and close the PTY.
 */
void
shoebill_terminal_shutdown(void)
{
	if (pty_master >= 0) {
		close(pty_master);
		pty_master = -1;
	}

	if (shell_pid > 0) {
		kill(shell_pid, SIGTERM);
		shell_pid = -1;
	}
}

/*
 * Write data to the terminal (send command to shell).
 * Returns number of bytes written, or -1 on error.
 */
int32_t
shoebill_terminal_write(const uint8_t *data, int32_t length)
{
	if (pty_master < 0 || !data || length <= 0) {
		return -1;
	}

	ssize_t written = write(pty_master, data, length);
	if (written < 0) {
		if (errno == EAGAIN || errno == EWOULDBLOCK) {
			return 0;
		}
		return -1;
	}

	return (int32_t)written;
}

/*
 * Read data from the terminal (receive output from shell).
 * Non-blocking. Returns number of bytes read, 0 if no data, or -1 on error.
 */
int32_t
shoebill_terminal_read(uint8_t *buffer, int32_t capacity)
{
	if (pty_master < 0 || !buffer || capacity <= 0) {
		return -1;
	}

	ssize_t bytes_read = read(pty_master, buffer, capacity);
	if (bytes_read < 0) {
		if (errno == EAGAIN || errno == EWOULDBLOCK) {
			return 0; /* No data available */
		}
		return -1;
	}

	return (int32_t)bytes_read;
}

/*
 * Resize the terminal window.
 * Returns 0 on success, -1 on failure.
 */
int32_t
shoebill_terminal_resize(int32_t rows, int32_t cols)
{
	if (pty_master < 0) {
		return -1;
	}

	struct winsize ws = {
		.ws_row = (unsigned short)rows,
		.ws_col = (unsigned short)cols,
		.ws_xpixel = 0,
		.ws_ypixel = 0
	};

	if (ioctl(pty_master, TIOCSWINSZ, &ws) == -1) {
		return -1;
	}

	return 0;
}

/*
 * Check if the terminal is still running.
 * Returns true if running, false otherwise.
 */
bool
shoebill_terminal_running(void)
{
	return (pty_master >= 0 && shell_pid > 0);
}
