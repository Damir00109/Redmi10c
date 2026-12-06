/*
 * Minimal bionic libion replacement for the vendor Silead HAL.
 *
 * The HAL only needs ion_open/ion_alloc_fd/ion_close: it allocates a
 * normal-world buffer, mmap()s the returned fd and hands the fd to
 * QSEECom.  memfd gives us a real mmap-able fd without /dev/ion.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif

int ion_open(void)
{
	write(2, "ion-shim: open\n", 15);
	return 0;
}

int ion_close(int fd)
{
	(void)fd;
	return 0;
}

int ion_alloc_fd(int fd, size_t len, size_t align, unsigned int heap_mask,
		 unsigned int flags, int *handle_fd)
{
	int f;

	write(2, "ion-shim: alloc\n", 16);
	(void)fd;
	(void)align;
	(void)heap_mask;
	(void)flags;
	if (!handle_fd || !len)
		return -1;
	{
		char b[64];
		int n = 0;
		unsigned long v = (unsigned long)len;
		char t[16];
		int i;

		f = (int)syscall(SYS_memfd_create, "silead-ion", MFD_CLOEXEC);
		if (f < 0) { write(2, "ion-shim: memfd fail\n", 21); return -1; }
		if (ftruncate(f, (off_t)len) < 0) { write(2, "ion-shim: ftrunc fail\n", 22); close(f); return -1; }
		for (i = 0; i < 16 && v; i++) { t[i] = "0123456789abcdef"[v & 0xf]; v >>= 4; }
		(void)n; (void)b; (void)t;
		{
			char line[64] = "ion-shim: ok fd size=0x";
			int k, n2 = 24;
			unsigned long x = (unsigned long)len;
			char hx[16];

			for (k = 15; k >= 0; k--) { hx[k] = "0123456789abcdef"[x & 0xf]; x >>= 4; }
			for (k = 0; k < 16; k++) line[n2++] = hx[k];
			line[n2++] = '\n';
			write(2, line, (size_t)n2);
		}
	}
	*handle_fd = f;
	return 0;
}
