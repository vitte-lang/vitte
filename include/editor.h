#ifndef VITTEC_EDITOR_H
#define VITTEC_EDITOR_H

#include <stdio.h>
#include "scope.h"

/* Write a versioned, machine-readable view of a completed semantic scope. */
int editor_analysis_json(FILE *out, const struct scope *root);

#endif
