// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal i2c-dev register tool for the Redmi 10C bring-up.
 *
 *   i2ctool <bus> <addr> r <reg> [count]
 *   i2ctool <bus> <addr> w <reg> <val>
 *
 * Used for the WUSB3801 (0x60) / SMB1351 (0x55) manual checks.  The WUSB3801
 * returns garbage on multi-byte reads, so read one register at a time.
 *
 * Build: aarch64-linux-gnu-gcc -static -O2 tools/i2ctool.c -o i2ctool
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>

int main(int argc, char **argv)
{
	char path[64];
	int fd, bus, addr, reg, cnt = 1;
	unsigned char buf[64];
	unsigned char addr_byte;

	if (argc < 5) {
		fprintf(stderr, "usage: %s <bus> <addr> r <reg> [count] | w <reg> <val>\n",
			argv[0]);
		return 2;
	}
	bus = strtol(argv[1], NULL, 0);
	addr = strtol(argv[2], NULL, 0);
	reg = strtol(argv[4], NULL, 0);
	snprintf(path, sizeof(path), "/dev/i2c-%d", bus);
	fd = open(path, O_RDWR);
	if (fd < 0) {
		perror(path);
		return 1;
	}
	if (ioctl(fd, I2C_SLAVE, addr) < 0 &&
	    ioctl(fd, I2C_SLAVE_FORCE, addr) < 0) {
		perror("I2C_SLAVE");
		return 1;
	}

	if (!strcmp(argv[3], "r")) {
		if (argc > 5)
			cnt = strtol(argv[5], NULL, 0);
		if (cnt > (int)sizeof(buf))
			cnt = sizeof(buf);
		addr_byte = reg;
		if (write(fd, &addr_byte, 1) != 1) {
			perror("write reg");
			return 1;
		}
		if (read(fd, buf, cnt) != cnt) {
			perror("read");
			return 1;
		}
		for (int i = 0; i < cnt; i++)
			printf("0x%02x: 0x%02x\n", reg + i, buf[i]);
	} else if (!strcmp(argv[3], "w")) {
		unsigned char b[2];

		if (argc < 6) {
			fprintf(stderr, "need value\n");
			return 2;
		}
		b[0] = reg;
		b[1] = (unsigned char)strtol(argv[5], NULL, 0);
		if (write(fd, b, 2) != 2) {
			perror("write");
			return 1;
		}
		printf("wrote 0x%02x=0x%02x\n", b[0], b[1]);
	} else {
		fprintf(stderr, "bad mode\n");
		return 2;
	}
	close(fd);
	return 0;
}
