/* POSIX application entrypoint using the shared Vitte argument bridge. */
#include <stdint.h>

extern void vfd_arguments_initialize(int argc, char **argv);
extern int32_t vfd_arguments_exit_status(void);
extern void shoebill_entry(void);

int
main(int argc, char **argv)
{
	vfd_arguments_initialize(argc, argv);
	shoebill_entry();
	return vfd_arguments_exit_status();
}
