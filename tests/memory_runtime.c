// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../rt/vitte.h"

#define expect(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "memory runtime test failed at line %d: %s\n", \
			__LINE__, #condition); \
		return EXIT_FAILURE; \
	} \
} while (0)

int
main(void)
{
	expect(!vitte_ensure(NULL, 1));
	expect(errno == EINVAL);
	vitte_unensure(NULL, 1);
	expect(errno == EINVAL);
	struct vitte_slice zero_sized_elements = {
		.data = (void *)(uintptr_t)1, .length = 1, .capacity = 1,
	};
	expect(!vitte_ensure(&zero_sized_elements, 0));
	expect(errno == EINVAL);
	vitte_unensure(&zero_sized_elements, 0);
	expect(errno == EINVAL);
	expect(zero_sized_elements.data == (void *)(uintptr_t)1);
	struct vitte_slice overflow_slice = {
		.data = NULL,
		.length = SIZE_MAX / 2 + 1,
		.capacity = 0,
	};
	expect(!vitte_ensure(&overflow_slice, 2));
	expect(errno == EOVERFLOW);
	expect(overflow_slice.data == NULL && overflow_slice.capacity == 0);
	struct vitte_slice zero_slice = { .data = NULL, .length = 0, .capacity = 0 };
	expect(vitte_ensure(&zero_slice, 1));
	expect(zero_slice.data != NULL && zero_slice.capacity == 0);
	void *zero_slice_storage = zero_slice.data;
	errno = 0;
	vitte_unensure(&zero_slice, 0);
	expect(errno == EINVAL && zero_slice.data == zero_slice_storage
		&& zero_slice.capacity == 0);
	zero_slice.length = 0;
	vitte_unensure(&zero_slice, 1);
	expect(zero_slice.data == NULL && zero_slice.capacity == 0);

	void *owner = (void *)(uintptr_t)1;
	expect(vitte_mem_alloc(0, &owner) == VITTE_MEMORY_INVALID_SIZE);
	expect(owner == NULL);
	expect(vitte_mem_alloc(8, NULL) == VITTE_MEMORY_INVALID_ARGUMENT);
	expect(vitte_mem_alloc_zeroed(SIZE_MAX / 2 + 1, 2, &owner)
		== VITTE_MEMORY_OVERFLOW);
	expect(owner == NULL);
	expect(vitte_mem_alloc_zeroed(0, 4, &owner)
		== VITTE_MEMORY_INVALID_SIZE);

	vitte_mem_test_fail_next_allocation();
	expect(vitte_mem_alloc(8, &owner) == VITTE_MEMORY_OUT_OF_MEMORY);
	expect(owner == NULL);
	expect(vitte_mem_alloc(8, &owner) == VITTE_MEMORY_OK);
	expect(owner != NULL);
	expect(vitte_mem_set(owner, 0x5a, 8) == VITTE_MEMORY_OK);
	vitte_mem_test_fail_next_allocation();
	expect(vitte_mem_realloc(&owner, 64) == VITTE_MEMORY_OUT_OF_MEMORY);
	expect(owner != NULL && ((unsigned char *)owner)[0] == 0x5a);
	expect(vitte_mem_realloc(&owner, 0) == VITTE_MEMORY_INVALID_SIZE);
	expect(((unsigned char *)owner)[0] == 0x5a);
	expect(vitte_mem_realloc(&owner, 64) == VITTE_MEMORY_OK);
	expect(((unsigned char *)owner)[0] == 0x5a);
	expect(vitte_mem_free(&owner) == VITTE_MEMORY_OK);
	expect(owner == NULL);
	expect(vitte_mem_free(&owner) == VITTE_MEMORY_OK);
	expect(vitte_mem_free(NULL) == VITTE_MEMORY_INVALID_ARGUMENT);
	expect(vitte_memcpy(NULL, NULL, 0) == NULL);
	errno = 0;
	expect(vitte_memcpy(NULL, "x", 1) == NULL && errno == EINVAL);
	errno = 0;
	expect(vitte_memmove("x", NULL, 1) == NULL && errno == EINVAL);
	errno = 0;
	expect(vitte_memset(NULL, 0, 1) == NULL && errno == EINVAL);

	void *zeroed = NULL;
	expect(vitte_mem_alloc_zeroed(16, 2, &zeroed) == VITTE_MEMORY_OK);
	for (size_t i = 0; i < 32; ++i) {
		expect(((unsigned char *)zeroed)[i] == 0);
	}
	expect(vitte_mem_free(&zeroed) == VITTE_MEMORY_OK);

	void *aligned = NULL;
	expect(vitte_mem_alloc_aligned(96, 64, &aligned) == VITTE_MEMORY_OK);
	expect(vitte_mem_pointer_is_aligned(aligned, 64));
	expect(!vitte_mem_pointer_is_aligned(aligned, 3));
	expect(vitte_mem_alloc_aligned(16, 3, &zeroed)
		== VITTE_MEMORY_INVALID_ALIGNMENT);
	expect(zeroed == NULL);
	expect(vitte_mem_free_aligned(&aligned) == VITTE_MEMORY_OK);
	expect(aligned == NULL);

	unsigned char left[16] = "abcdefgh";
	unsigned char right[16] = "ABCDEFGH";
	expect(vitte_mem_copy(left, right, 8) == VITTE_MEMORY_OK);
	expect(memcmp(left, "ABCDEFGH", 8) == 0);
	expect(vitte_mem_copy(left, left, 8) == VITTE_MEMORY_OVERLAP);
	expect(vitte_mem_move(left + 2, left, 6) == VITTE_MEMORY_OK);
	expect(memcmp(left, "ABABCDEF", 8) == 0);
	expect(vitte_mem_move(NULL, right, 1) == VITTE_MEMORY_NULL_POINTER);
	expect(vitte_mem_set(left, 0x31, 8) == VITTE_MEMORY_OK);
	expect(memcmp(left, "11111111", 8) == 0);
	expect(vitte_mem_zero(left, 8) == VITTE_MEMORY_OK);
	expect(memcmp(left, "\0\0\0\0\0\0\0\0", 8) == 0);
	expect(vitte_mem_zero(NULL, 0) == VITTE_MEMORY_OK);

	int32_t order = 9;
	expect(vitte_mem_compare("abc", "abd", 3, &order) == VITTE_MEMORY_OK);
	expect(order == -1);
	expect(vitte_mem_compare("abc", "abc", 3, &order) == VITTE_MEMORY_OK);
	expect(order == 0);
	expect(vitte_mem_compare(NULL, "abc", 3, &order)
		== VITTE_MEMORY_NULL_POINTER);
	expect(order == 0);
	expect(vitte_mem_compare(NULL, NULL, 0, &order) == VITTE_MEMORY_OK);
	expect(order == 0);

	uint64_t index = 77;
	expect(vitte_mem_search("abcabc", 6, 'c', &index) == VITTE_MEMORY_OK);
	expect(index == 2);
	expect(vitte_mem_search("abc", 3, 'z', &index) == VITTE_MEMORY_NOT_FOUND);
	expect(index == 2);
	expect(vitte_mem_search(NULL, 1, 0, &index)
		== VITTE_MEMORY_NULL_POINTER);

	unsigned char swap_left[4] = { 1, 2, 3, 4 };
	unsigned char swap_right[4] = { 5, 6, 7, 8 };
	expect(vitte_mem_swap(swap_left, swap_right, 4) == VITTE_MEMORY_OK);
	expect(swap_left[0] == 5 && swap_left[3] == 8);
	expect(swap_right[0] == 1 && swap_right[3] == 4);
	expect(vitte_mem_swap(swap_left, swap_left + 1, 3)
		== VITTE_MEMORY_OVERLAP);
	expect(vitte_mem_swap(swap_left, swap_left, 4) == VITTE_MEMORY_OK);
	vitte_mem_test_fail_next_allocation();
	expect(vitte_mem_swap(swap_left, swap_right, 4)
		== VITTE_MEMORY_OUT_OF_MEMORY);
	expect(swap_left[0] == 5 && swap_right[0] == 1);

	unsigned char storage[80];
	uint64_t padding = UINT64_MAX;
	expect(vitte_mem_alignment_padding(storage, 3, 16, &padding)
		== VITTE_MEMORY_OK);
	expect((((uintptr_t)storage + 3 + padding) & 15) == 0);
	uint64_t invalid_padding = 123;
	expect(vitte_mem_alignment_padding(storage, 0, 3, &invalid_padding)
		== VITTE_MEMORY_INVALID_ALIGNMENT);
	expect(invalid_padding == 123);
	expect(vitte_mem_alignment_padding(NULL, 0, 8, &padding)
		== VITTE_MEMORY_NULL_POINTER);
	errno = 0;
	expect(vitte_mem_alignment_padding(storage, 0, 8, NULL)
		== VITTE_MEMORY_INVALID_ARGUMENT);
	expect(errno == EINVAL);
	expect(vitte_mem_alignment_padding((void *)(UINTPTR_MAX - 1), 8, 8,
		&padding) == VITTE_MEMORY_OVERFLOW);
	expect(vitte_mem_copy((void *)(UINTPTR_MAX - 1), right, 8)
		== VITTE_MEMORY_OVERFLOW);

	return EXIT_SUCCESS;
}
