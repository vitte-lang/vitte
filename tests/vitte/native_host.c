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
