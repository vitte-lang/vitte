#include <stdint.h>

extern void vfd_arguments_initialize(int argc, char **argv);
extern int32_t vfd_arguments_exit_status(void);
extern void shoebill_document_test_entry(void);

int
main(int argc, char **argv)
{
	vfd_arguments_initialize(argc, argv);
	shoebill_document_test_entry();
	return vfd_arguments_exit_status();
}
