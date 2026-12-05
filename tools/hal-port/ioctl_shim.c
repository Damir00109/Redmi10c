/* Return success for the vendor ION custom ioctl the Silead HAL issues
 * on the memfd from ion_alloc_fd; forward everything else. */
#include <stdarg.h>
#include <stdint.h>
#include <sys/syscall.h>
#include <unistd.h>

int ioctl(int fd, unsigned long req, ...)
{
	va_list ap;
	void *arg;

	va_start(ap, req);
	arg = va_arg(ap, void *);
	va_end(ap);
	if (req == 0x62004008UL)
		return 0;
	return (int)syscall(SYS_ioctl, fd, req, arg);
}
