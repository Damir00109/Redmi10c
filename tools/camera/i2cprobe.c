// SPDX-License-Identifier: GPL-2.0-only
/* i2cprobe: single-address probe (no bus scan).
 * usage: i2cprobe <dev> <addr> [reg]
 */
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>

static int probe0(int fd, int addr)
{
	struct i2c_msg m;
	struct i2c_rdwr_ioctl_data d;
	m.addr = addr; m.flags = 0; m.len = 0; m.buf = NULL;
	d.msgs = &m; d.nmsgs = 1;
	return ioctl(fd, I2C_RDWR, &d) == 1 ? 0 : -errno;
}

static int readb(int fd, int addr, unsigned char reg)
{
	unsigned char v = 0;
	struct i2c_msg m[2];
	struct i2c_rdwr_ioctl_data d;
	m[0].addr = addr; m[0].flags = 0; m[0].len = 1; m[0].buf = &reg;
	m[1].addr = addr; m[1].flags = I2C_M_RD; m[1].len = 1; m[1].buf = &v;
	d.msgs = m; d.nmsgs = 2;
	return ioctl(fd, I2C_RDWR, &d) == 2 ? v : -errno;
}

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/i2c-0";
	int addr = argc > 2 ? strtol(argv[2], NULL, 0) : 0x0c;
	int reg = argc > 3 ? strtol(argv[3], NULL, 0) : 0x00;
	int fd = open(dev, O_RDWR);
	int r0, r1;

	if (fd < 0) { perror(dev); return 1; }
	r0 = probe0(fd, addr);
	r1 = readb(fd, addr, (unsigned char)reg);
	printf("%s 0x%02x: probe=%s read[0x%02x]=%s",
	       dev, addr, r0 == 0 ? "ACK" : strerror(-r0), reg,
	       r1 >= 0 ? "ok" : strerror(-r1));
	if (r1 >= 0)
		printf(" val=0x%02x", r1);
	printf("\n");
	return r0 == 0 ? 0 : 1;
}
