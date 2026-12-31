// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>

struct pair {
	int32_t left;
	int32_t right;
};

struct pair
vitte_test_make_pair(void)
{
	return (struct pair){20, 22};
}

const struct pair *
vitte_test_pair_pointer(void)
{
	static const struct pair pair = {20, 22};
	return &pair;
}

int32_t
vitte_test_sum_pair(struct pair pair)
{
	return pair.left + pair.right;
}
