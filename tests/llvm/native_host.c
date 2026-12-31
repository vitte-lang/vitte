// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>

extern int32_t vitte_answer(void);
extern int64_t vitte_wide(void);
extern double vitte_float(void);
extern double vitte_negative_float(void);
extern int32_t vitte_negative(void);
extern int32_t vitte_arithmetic(void);
extern int32_t vitte_divide(int32_t left, int32_t right);
extern int32_t vitte_remainder(int32_t left, int32_t right);
extern int32_t vitte_multiply(void);
extern bool vitte_signed_compare(void);
extern bool vitte_float_compare(void);
extern bool vitte_float_not_equal(double left, double right);
extern bool vitte_not(void);
extern int32_t vitte_local_branch(int32_t value);
extern int32_t vitte_if_without_else(int32_t value);
extern int32_t vitte_early_return(int32_t value);
extern int32_t vitte_cast_narrow(int32_t value);
extern int64_t vitte_cast_wide(int32_t value);
extern double vitte_cast_float(int32_t value);
extern float vitte_cast_float_narrow(double value);
extern int32_t vitte_cast_float_to_i32(double value);
extern uint8_t vitte_cast_float_to_u8(double value);
extern int32_t vitte_struct_temporary_field(int32_t value);
extern bool vitte_and_skips_rhs(void);
extern bool vitte_or_skips_rhs(void);
extern bool vitte_and_calls_rhs(void);
extern bool vitte_or_calls_rhs(void);

static int mark_count;

bool
vitte_mark(void)
{
	++mark_count;
	return true;
}

int
main(void)
{
	if (vitte_and_skips_rhs() || mark_count != 0) return 1;
	if (!vitte_or_skips_rhs() || mark_count != 0) return 1;
	if (!vitte_and_calls_rhs() || mark_count != 1) return 1;
	mark_count = 0;
	if (!vitte_or_calls_rhs() || mark_count != 1) return 1;
	bool passed = vitte_answer() == 0
		&& vitte_wide() == INT64_C(2147483652)
		&& vitte_float() == 3.75
		&& vitte_negative_float() == -1.25
		&& vitte_negative() == -42
		&& vitte_arithmetic() == -21
		&& vitte_divide(-21, 3) == -7
		&& vitte_remainder(-7, 3) == -1
		&& vitte_multiply() == 42
		&& vitte_local_branch(-9) == 9
		&& vitte_local_branch(41) == 42
		&& vitte_if_without_else(-1) == 7
		&& vitte_if_without_else(1) == 42
		&& vitte_early_return(-1) == 42
		&& vitte_early_return(1) == 41
		&& vitte_cast_narrow(258) == 2
		&& vitte_cast_wide(-9) == -9
		&& vitte_cast_float(7) == 7.0
		&& vitte_cast_float_narrow(3.75) == 3.75f
		&& vitte_cast_float_to_i32(7.75) == 7
		&& vitte_cast_float_to_i32(-7.75) == -7
		&& vitte_cast_float_to_u8(-7.75) == UINT8_C(249)
		&& vitte_struct_temporary_field(42) == 42
		&& vitte_signed_compare()
		&& vitte_float_compare()
		&& vitte_float_not_equal(NAN, 1.0)
		&& !vitte_float_not_equal(1.0, 1.0)
		&& vitte_not();
	if (!passed) return 1;
	printf("%d,%lld,%.17g,%.17g,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
		vitte_answer(), (long long)vitte_wide(), vitte_float(),
		vitte_negative_float(), vitte_negative(), vitte_arithmetic(),
		vitte_multiply(), vitte_local_branch(-9), vitte_local_branch(41),
		vitte_if_without_else(-1), vitte_if_without_else(1),
		vitte_early_return(-1), vitte_early_return(1),
		vitte_cast_narrow(258), (int)vitte_cast_wide(-9),
		(int)vitte_cast_float(7), (int)vitte_cast_float_narrow(3.75),
		vitte_signed_compare(), vitte_float_compare(), vitte_not());
	return 0;
}
