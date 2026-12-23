#ifndef VITTEC_EDITOR_H
#define VITTEC_EDITOR_H

#include <stdio.h>
#include "scope.h"

struct unit;

/* Write a versioned, machine-readable view of a completed semantic scope. */
int editor_analysis_json(FILE *out, const struct scope *root,
	const struct unit *unit);

/* Query the resolved identifier under a zero-based source position. */
int editor_query_json(FILE *out, const struct scope *root,
	const struct unit *unit, int source_file, int line, int character);

#endif
