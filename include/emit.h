#ifndef VITTEC_EMIT_H
#define VITTEC_EMIT_H
#include <stdio.h>

struct qbe_program;
void emit(const struct qbe_program *program, FILE *out);
int emit_source_map_json(const struct qbe_program *program, FILE *out);

#endif
