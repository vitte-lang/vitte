#include <stdint.h>

#ifdef VITTE_NATIVE_FRONTEND
#define SYMBOL_LINK_A vitte_export_tests_x3A_x3Asymbol_ulinking_x3A_x3Amodule_ua_x3A_x3Asymbol_ulink_ua
#define SYMBOL_LINK_B vitte_export_tests_x3A_x3Asymbol_ulinking_x3A_x3Amodule_ub_x3A_x3Asymbol_ulink_ub
#else
#define SYMBOL_LINK_A symbol_link_a
#define SYMBOL_LINK_B symbol_link_b
#endif

int64_t SYMBOL_LINK_A(void);
int64_t SYMBOL_LINK_B(void);

int main(void) {
    return SYMBOL_LINK_A() + SYMBOL_LINK_B() == INT64_C(42) ? 0 : 1;
}
