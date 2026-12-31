// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>

const int32_t *
vitte_test_core_pointer(void)
{
	static const int32_t value = 42;
	return &value;
}
