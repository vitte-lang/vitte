// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>

extern int32_t vitte_range_loop(int32_t limit);
extern int32_t vitte_while_loop(int32_t limit);
extern int32_t vitte_break_loop(void);
extern int32_t vitte_continue_loop(void);

int
main(void)
{
	return vitte_range_loop(10) == 45
		&& vitte_while_loop(10) == 45
		&& vitte_break_loop() == 3
		&& vitte_continue_loop() == 18 ? 0 : 1;
}
