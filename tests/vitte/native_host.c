// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>
#include <stdio.h>

int32_t
vitte_test_host_sum(int32_t left, int32_t right)
{
	return left + right;
}

double
vitte_test_host_scale(double value)
{
	return value * 2.0;
}

void
vitte_test_host_unit(void)
{
	(void)fputs("extern-unit\n", stdout);
}
