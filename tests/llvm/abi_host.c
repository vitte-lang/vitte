// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rt/vitte.h"

_Static_assert(sizeof(size_t) == sizeof(void *),
	"size_t must follow the target pointer width");
_Static_assert(sizeof(uintptr_t) == sizeof(void *),
	"uintptr_t must follow the target pointer width");
_Static_assert(offsetof(struct vitte_string, data) == 0,
	"Vitte String data must be the first field");
_Static_assert(offsetof(struct vitte_string, length) == sizeof(void *),
	"Vitte String length must follow its pointer");
_Static_assert(offsetof(struct vitte_string, capacity) == 2 * sizeof(void *),
	"Vitte String capacity must follow length");
_Static_assert(sizeof(struct vitte_string) == 3 * sizeof(void *),
	"Vitte String must have pointer-sized fields with no trailing padding");
_Static_assert(_Alignof(struct vitte_string) == _Alignof(void *),
	"Vitte String alignment must match its pointer field");

extern bool vitte_abi_echo_bool(bool value);
extern int8_t vitte_abi_echo_i8(int8_t value);
extern uint8_t vitte_abi_echo_u8(uint8_t value);
extern int16_t vitte_abi_echo_i16(int16_t value);
extern uint16_t vitte_abi_echo_u16(uint16_t value);
extern int32_t vitte_abi_echo_i32(int32_t value);
extern uint32_t vitte_abi_echo_u32(uint32_t value);
extern int64_t vitte_abi_echo_i64(int64_t value);
extern uint64_t vitte_abi_echo_u64(uint64_t value);
extern float vitte_abi_echo_f32(float value);
extern double vitte_abi_echo_f64(double value);
extern struct vitte_string vitte_abi_echo_string(struct vitte_string value);

#ifndef VITTE_ABI_EXPORTS_ONLY
extern bool vitte_abi_from_c_bool(void);
extern int8_t vitte_abi_from_c_i8(void);
extern uint8_t vitte_abi_from_c_u8(void);
extern int16_t vitte_abi_from_c_i16(void);
extern uint16_t vitte_abi_from_c_u16(void);
extern int32_t vitte_abi_from_c_i32(void);
extern uint32_t vitte_abi_from_c_u32(void);
extern int64_t vitte_abi_from_c_i64(void);
extern uint64_t vitte_abi_from_c_u64(void);
extern float vitte_abi_from_c_f32(void);
extern double vitte_abi_from_c_f64(void);
extern struct vitte_string vitte_abi_from_c_string(void);

bool c_abi_echo_bool(bool value) { return value; }
int8_t c_abi_echo_i8(int8_t value) { return value; }
uint8_t c_abi_echo_u8(uint8_t value) { return value; }
int16_t c_abi_echo_i16(int16_t value) { return value; }
uint16_t c_abi_echo_u16(uint16_t value) { return value; }
int32_t c_abi_echo_i32(int32_t value) { return value; }
uint32_t c_abi_echo_u32(uint32_t value) { return value; }
int64_t c_abi_echo_i64(int64_t value) { return value; }
uint64_t c_abi_echo_u64(uint64_t value) { return value; }
float c_abi_echo_f32(float value) { return value; }
double c_abi_echo_f64(double value) { return value; }
struct vitte_string c_abi_echo_string(struct vitte_string value) { return value; }
#endif

int
main(void)
{
	printf("vitte-string: size=%zu align=%zu offsets=%zu,%zu,%zu\n",
		sizeof(struct vitte_string), _Alignof(struct vitte_string),
		offsetof(struct vitte_string, data),
		offsetof(struct vitte_string, length),
		offsetof(struct vitte_string, capacity));
	if (vitte_abi_echo_bool(true) != true) return 1;
	if (vitte_abi_echo_i8(INT8_C(-117)) != INT8_C(-117)) return 2;
	if (vitte_abi_echo_u8(UINT8_C(231)) != UINT8_C(231)) return 3;
	if (vitte_abi_echo_i16(INT16_C(-30001)) != INT16_C(-30001)) return 4;
	if (vitte_abi_echo_u16(UINT16_C(60001)) != UINT16_C(60001)) return 5;
	if (vitte_abi_echo_i32(INT32_C(-2000000001)) != INT32_C(-2000000001)) return 6;
	if (vitte_abi_echo_u32(UINT32_C(4000000001)) != UINT32_C(4000000001)) return 7;
	if (vitte_abi_echo_i64(INT64_C(-8000000000000000001))
			!= INT64_C(-8000000000000000001)) return 8;
	if (vitte_abi_echo_u64(UINT64_C(1600000000000))
			!= UINT64_C(1600000000000)) return 9;
	if (vitte_abi_echo_f32(3.25f) != 3.25f) return 10;
	if (vitte_abi_echo_f64(-123.5) != -123.5) return 11;
	static const char echo_text[] = "C-to-Vitte-String";
	struct vitte_string echo_input = {
		(char *)echo_text, sizeof(echo_text) - 1, sizeof(echo_text) - 1,
	};
	struct vitte_string echo_output = vitte_abi_echo_string(echo_input);
	if (echo_output.length != sizeof(echo_text) - 1
			|| memcmp(echo_output.data, echo_text, sizeof(echo_text) - 1) != 0) {
		fprintf(stderr, "String ABI echo mismatch: length=%zu expected=%zu data=%p\n",
			echo_output.length, sizeof(echo_text) - 1, (void *)echo_output.data);
		return 23;
	}

#ifndef VITTE_ABI_EXPORTS_ONLY
	if (!vitte_abi_from_c_bool()) return 12;
	if (vitte_abi_from_c_i8() != INT8_C(-101)) return 13;
	if (vitte_abi_from_c_u8() != UINT8_C(231)) return 14;
	if (vitte_abi_from_c_i16() != INT16_C(-30001)) return 15;
	if (vitte_abi_from_c_u16() != UINT16_C(60001)) return 16;
	if (vitte_abi_from_c_i32() != INT32_C(-2000000001)) return 17;
	if (vitte_abi_from_c_u32() != UINT32_C(4000000001)) return 18;
	if (vitte_abi_from_c_i64() != INT64_C(-8000000000000000001)) return 19;
	if (vitte_abi_from_c_u64() != UINT64_C(1600000000000)) return 20;
	if (vitte_abi_from_c_f32() != 3.25f) return 21;
	if (vitte_abi_from_c_f64() != -123.5) return 22;
	struct vitte_string from_c = vitte_abi_from_c_string();
	static const char from_c_expected[] = "Vitte-to-C-String";
	if (from_c.length != sizeof(from_c_expected) - 1
			|| memcmp(from_c.data, from_c_expected,
				sizeof(from_c_expected) - 1) != 0) return 24;
#endif
	return 0;
}
