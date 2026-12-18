#include <stdint.h>

struct core_box_i32 {
	int32_t value;
};

struct core_box_core_box_i32 {
	struct core_box_i32 value;
};

const struct core_box_i32 *
vitte_test_core_box(void)
{
	static const struct core_box_i32 box = {42};
	return &box;
}

const struct core_box_core_box_i32 *
vitte_test_nested_core_box(void)
{
	static const struct core_box_core_box_i32 box = {{42}};
	return &box;
}
