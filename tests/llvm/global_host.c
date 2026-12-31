// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>

extern int32_t vitte_global_read(void);
extern int32_t vitte_global_add(int32_t value);
extern int32_t vitte_global_reset(void);

int
main(void)
{
	if (vitte_global_read() != 12) return 1;
	if (vitte_global_add(3) != 10) return 1;
	if (vitte_global_read() != 15) return 1;
	if (vitte_global_reset() != 0) return 1;
	return vitte_global_read() == 5 ? 0 : 1;
}
