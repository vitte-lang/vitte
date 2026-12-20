#include <stdint.h>

const int32_t *
vitte_test_core_pointer(void)
{
	static const int32_t value = 42;
	return &value;
}
