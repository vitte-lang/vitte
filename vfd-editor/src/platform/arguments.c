// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/* Shared process-argument bridge for VFD Editor and Shoebill Editor. */
#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "vitte.h"

static int32_t vfd_argc;
static char **vfd_argv;
static int32_t vfd_exit_status;

void
vfd_arguments_initialize(int argc, char **argv)
{
	vfd_argc = argc;
	vfd_argv = argv;
	vfd_exit_status = 0;
}

int32_t
vfd_arguments_exit_status(void)
{
	return vfd_exit_status;
}

int32_t
vfd_arguments_count(void)
{
	return vfd_argc;
}

void
vfd_set_exit_status(int32_t status)
{
	vfd_exit_status = status;
}

int32_t
vfd_argument_copy(int32_t index, uint8_t *destination, int32_t capacity)
{
	if (index < 0 || index >= vfd_argc || !destination || capacity < 0) {
		return -1;
	}
	size_t length = strlen(vfd_argv[index]);
	if (length > (size_t)capacity || length > INT32_MAX) {
		return -1;
	}
	memcpy(destination, vfd_argv[index], length);
	return (int32_t)length;
}

bool
vfd_argument_matches(int32_t index, const struct vitte_string *expected)
{
	if (index < 0 || index >= vfd_argc || !expected
			|| (!expected->data && expected->length != 0)) {
		return false;
	}
	size_t length = strlen(vfd_argv[index]);
	return length == expected->length
		&& (length == 0 || memcmp(vfd_argv[index], expected->data, length) == 0);
}

bool
vfd_argument_starts_with_dash(int32_t index)
{
	return index >= 0 && index < vfd_argc && vfd_argv[index][0] == '-';
}

bool
vfd_argument_parse_line(int32_t index, int32_t *output)
{
	if (index < 0 || index >= vfd_argc || !output) return false;
	const unsigned char *text = (const unsigned char *)vfd_argv[index];
	if (*text == '\0') return false;
	int32_t value = 0;
	for (; *text; ++text) {
		if (*text < '0' || *text > '9') return false;
		int32_t digit = *text - '0';
		if (value > (INT32_MAX - digit) / 10) return false;
		value = value * 10 + digit;
	}
	if (value < 1 || value > 1000000) return false;
	*output = value;
	return true;
}
