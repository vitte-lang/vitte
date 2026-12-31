// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "server.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

static void
usage(FILE *stream)
{
	fputs("Vitte native Language Server\n\n"
		"Usage: vitte-lsp [--stdio | --help | --version]\n\n"
		"The default transport is LSP over stdin/stdout. Logs are written to stderr.\n",
		stream);
}

int
main(int argc, char **argv)
{
	bool stdio = argc == 1;
	for (int i = 1; i < argc; ++i) {
		if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
			usage(stdout);
			return 0;
		}
		if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-V") == 0) {
			printf("vitte-lsp %s\n", VERSION);
			return 0;
		}
		if (strcmp(argv[i], "--stdio") == 0) {
			stdio = true;
			continue;
		}
		fprintf(stderr, "vitte-lsp: unknown option: %s\n", argv[i]);
		usage(stderr);
		return 2;
	}
	if (!stdio) return 2;
	return vitte_lsp_run(argv[0]);
}
