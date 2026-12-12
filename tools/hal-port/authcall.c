/*
 * Bionic test client for the vendor Silead fingerprint HAL.
 *
 * Calls silfp_finger_init(), installs a notify callback and starts a
 * single authentication attempt, then prints every notification the
 * HAL sends (authenticated/failed/enroll/acquired/error).
 */
#include <dlfcn.h>
#include <link.h>

/* bionic's unistd.h pulls in conflicting host headers; declare what we use */
extern int open(const char *, int, ...);
extern int close(int);
extern long pread(int, void *, unsigned long, long);
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* unistd.h drags host glibc headers into this bionic build */
extern unsigned int sleep(unsigned int seconds);

struct silfp_notice {
	uint32_t type;
	uint32_t param;
	uint32_t result;
	uint32_t reserved;
	uint8_t data[72];
};

static const char *type_name(uint32_t t)
{
	switch (t) {
	case 0: return "error";
	case 1: return "enroll";
	case 2: return "enroll-step";
	case 3: return "enumerate";
	case 4: return "removed";
	case 5: return "authenticated";
	case 6: return "acquired";
	default: return "?";
	}
}

static volatile int enroll_done;
static volatile int auth_done;
static int auth_status;
static void *g_init_fn;
static int g_dumped;
static int g_frames;

/*
 * The HAL keeps the last captured image in its .bss:
 *   +0x64758  void *image data
 *   +0x64760  u8 bits
 *   +0x64768  u32 width
 *   +0x6476c  u32 height
 * (from silfp_ext_skt_capture_dump / silfp_bmp_get_img disassembly).
 */
static uintptr_t g_hal_base;

static int hal_phdr_cb(struct dl_phdr_info *info, size_t size, void *data)
{
	(void)size;
	(void)data;
	if (!info->dlpi_name || !strstr(info->dlpi_name, "libsl_fp_impl.so"))
		return 0;
	for (int i = 0; i < info->dlpi_phnum; i++) {
		const ElfW(Phdr) *ph = &info->dlpi_phdr[i];

		if (ph->p_type != PT_LOAD)
			continue;
		if (0x64758 >= ph->p_vaddr &&
		    0x64758 < ph->p_vaddr + ph->p_memsz) {
			g_hal_base = info->dlpi_addr;
			return 1;
		}
	}
	return 0;
}

static long mem_read(int fd, void *buf, size_t len, uintptr_t addr)
{
	/* bionic tags pointers with a top byte (TBI); /proc/self/mem wants
	 * the canonical address without it. */
	addr &= 0x00ffffffffffffffULL;
	return pread(fd, buf, len, (long)addr);
}

static int dump_hal(void *init_fn, const char *path)
{
	unsigned char *base;
	void *img = NULL;
	uint32_t w = 0, h = 0;
	uint8_t bits = 0;
	int fd;
	FILE *f;

	(void)init_fn;
	g_hal_base = 0;
	dl_iterate_phdr(hal_phdr_cb, NULL);
	if (!g_hal_base) {
		printf("dump: HAL base not found\n");
		return -1;
	}
	base = (unsigned char *)g_hal_base;
	fd = open("/proc/self/mem", 0 /* O_RDONLY */);
	if (fd < 0) {
		printf("dump: cannot open /proc/self/mem\n");
		return -1;
	}
	mem_read(fd, &img, sizeof(img), (uintptr_t)base + 0x64758);
	mem_read(fd, &bits, sizeof(bits), (uintptr_t)base + 0x64760);
	mem_read(fd, &w, sizeof(w), (uintptr_t)base + 0x64768);
	mem_read(fd, &h, sizeof(h), (uintptr_t)base + 0x6476c);
	printf("dump: base=%p img=%p w=%u h=%u bits=%u\n", base, img, w, h, bits);
	if (!img || !w || !h || bits != 8) {
		printf("dump: no 8-bit image\n");
		close(fd);
		return -1;
	}
	f = fopen(path, "wb");
	if (!f) {
		printf("dump: cannot open %s\n", path);
		close(fd);
		return -1;
	}
	{
		unsigned char *buf = malloc((size_t)w * h);
		long n = -1;

		if (buf) {
			n = mem_read(fd, buf, (size_t)w * h, (uintptr_t)img);
			if (n == (long)((size_t)w * h))
				fwrite(buf, 1, (size_t)w * h, f);
			free(buf);
		}
		printf("dump: image read=%ld\n", n);
	}
	fclose(f);
	close(fd);
	return 0;
}

/*
 * silfp_ext_skt_capture_dump() keeps its debug image in two globals:
 *   +0x64720  u32   size
 *   +0x64728  void *buffer  (malloc'd, header + image data)
 * The vendor calls it after every auth step / capture once
 * silfp_impl_set_capture_dump_flag(4) has set the internal dump flag.
 */
static int dump_skt(const char *path)
{
	unsigned char *base;
	unsigned char *data;
	void *buf = NULL;
	uint32_t size = 0;
	long n;
	int fd;
	FILE *f;
	unsigned int i;

	g_hal_base = 0;
	dl_iterate_phdr(hal_phdr_cb, NULL);
	if (!g_hal_base) {
		printf("skt: HAL base not found\n");
		return -1;
	}
	base = (unsigned char *)g_hal_base;
	fd = open("/proc/self/mem", 0 /* O_RDONLY */);
	if (fd < 0) {
		printf("skt: cannot open /proc/self/mem\n");
		return -1;
	}
	mem_read(fd, &size, sizeof(size), (uintptr_t)base + 0x64720);
	mem_read(fd, &buf, sizeof(buf), (uintptr_t)base + 0x64728);
	printf("skt: size=%u buf=%p\n", size, buf);
	if (!buf || size == 0 || size > (16u << 20)) {
		close(fd);
		return -1;
	}
	data = malloc(size);
	if (!data) {
		close(fd);
		return -1;
	}
	n = mem_read(fd, data, size, (uintptr_t)buf);
	printf("skt: read=%ld head=", n);
	for (i = 0; i < 24 && i < size; i++)
		printf("%02x", data[i]);
	printf("\n");
	if (n == (long)size) {
		f = fopen(path, "wb");
		if (f) {
			fwrite(data, 1, size, f);
			fclose(f);
			printf("skt: wrote %s (%u bytes)\n", path, size);
		}
	}
	free(data);
	close(fd);
	return 0;
}

static void notify_cb(void *p)
{
	const struct silfp_notice *n = p;
	unsigned int i;

	printf("NOTIFY type=%u(%s) param=%u result=%u data=",
	       n->type, type_name(n->type), n->param, n->result);
	for (i = 0; i < 32; i++)
		printf("%02x", n->data[i]);
	printf("\n");
	if (n->type == 3 && n->data[0] == 0) {
		enroll_done = 1;
		printf("ENROLL_DONE\n");
	}
	if (n->type == 5) {
		auth_status = (int)n->result;
		auth_done = 1;
	}
	if (n->type == 1 || n->type == 6 || n->type == 5)
		dump_skt("/tmp/skt.raw");
	if (n->type == 1 &&
	    (n->result == 1023 || n->result == 1024 ||
	     n->result == 1028)) {
		char fp[64];

		g_frames++;
		snprintf(fp, sizeof(fp), "/tmp/hal%d.raw", g_frames);
		dump_hal(g_init_fn, fp);
	}
	if (n->type == 1 && !g_dumped &&
	    (n->result == 1028 || n->result == 1023 || n->result == 1024)) {
		g_dumped = 1;
		printf("notify %u: dumping HAL image now\n", n->result);
		dump_hal(g_init_fn, "/tmp/hal.raw");
	}
	fflush(stdout);
}

int main(int argc, char **argv)
{
	void *h;
	int (*init)(void);
	void (*set_cb)(void *);
	int (*auth)(void *, uint32_t);
	int (*set_grp)(uint32_t, const char *);
	int (*pre_enroll)(void);
	int (*enroll)(void *, uint32_t, uint32_t);
	int (*post_enroll)(void);
	int (*set_dump)(const char *);
	int (*ext_cap)(int, uint8_t *, uint8_t *);
	int (*test_init)(uint8_t, uint8_t, uint8_t);
	int (*cap_flag)(uint32_t);
	int (*cap_raw)(uint32_t, uint32_t);
	static uint8_t buf[1024];
	int r, secs = 300, argi = 1;
	const char *mode = "auth", *path = NULL;

	if (argc > 1 && (!strcmp(argv[1], "enroll") ||
			 !strcmp(argv[1], "enrollauth") ||
			 !strcmp(argv[1], "authdump") ||
			 !strcmp(argv[1], "twice") || !strcmp(argv[1], "bg") ||
			 !strcmp(argv[1], "extdump"))) {
		mode = argv[1];
		argi = 2;
	}
	if (argc > argi) {
		const char *p = argv[argi++];

		secs = 0;
		while (*p >= '0' && *p <= '9')
			secs = secs * 10 + (*p++ - '0');
	}
	if (argc > argi)
		path = argv[argi];

	h = dlopen("libsl_fp_impl.so", RTLD_NOW);
	if (!h) {
		printf("dlopen: %s\n", dlerror());
		return 1;
	}
	init = (void *)dlsym(h, "silfp_finger_init");
	set_cb = (void *)dlsym(h, "silfp_finger_set_notify_callback");
	auth = (void *)dlsym(h, "silfp_finger_authenticate");
	set_grp = (void *)dlsym(h, "silfp_finger_set_active_group");
	pre_enroll = (void *)dlsym(h, "silfp_finger_pre_enroll");
	enroll = (void *)dlsym(h, "silfp_finger_enroll");
	post_enroll = (void *)dlsym(h, "silfp_finger_post_enroll");
	set_dump = (void *)dlsym(h, "silfp_finger_set_dump_path");
	ext_cap = (void *)dlsym(h, "silfp_ext_capture_image_test");
	test_init = (void *)dlsym(h, "silfp_ext_test_image_test_init");
	cap_flag = (void *)dlsym(h, "silfp_impl_set_capture_dump_flag");
	cap_raw = (void *)dlsym(h, "silfp_impl_capture_image_raw");
	if (!init || !set_cb || !auth) {
		printf("dlsym failed\n");
		return 2;
	}

	r = init();
	g_init_fn = (void *)init;
	printf("init=%d\n", r);
	fflush(stdout);
	if (r)
		return 3;

	set_cb(notify_cb);
	if (cap_flag) {
		int fr = cap_flag(4);

		printf("capture_dump_flag(4) = %d\n", fr);
	} else {
		printf("capture_dump_flag: symbol not found\n");
	}
	if (set_dump) {
		int dr = set_dump("/tmp/fpdump");

		printf("set_dump(/tmp/fpdump) = %d\n", dr);
	}
	if (path) {
		r = set_grp(0, path);
		printf("set_active_group(%s) = %d\n", path, r);
		fflush(stdout);
	}
	memset(buf, 0, sizeof(buf));
	if (!strcmp(mode, "bg")) {
		int cr = cap_raw ? cap_raw(0, 0) : -1;

		printf("capture_image_raw(0,0)=%d\n", cr);
		dump_hal((void *)init, "/tmp/hal_bg.raw");
		dump_skt("/tmp/skt_bg.raw");
		return 0;
	}
	if (!strcmp(mode, "extdump")) {
		uint8_t q1 = 0, q2 = 0;
		int ir = test_init ? test_init(1, 0, 0) : -1;
		int er = ext_cap ? ext_cap(1, &q1, &q2) : -1;

		printf("test_init=%d\n", ir);

		printf("extcap=%d q=%u/%u\n", er, q1, q2);
		dump_hal((void *)init, "/tmp/hal.raw");
		return 0;
	}
	if (!strcmp(mode, "enrollauth")) {
		int w = 0, iv = 0;

		r = pre_enroll ? pre_enroll() : -1;
		printf("pre_enroll=%d\n", r);
		/* No short timeout: the HAL keeps waiting for the user's touches. */
		r = enroll ? enroll(buf, 0, secs) : -1;
		printf("enroll=%d — touch the sensor repeatedly, waiting (no timeout)\n",
		       r);
		fflush(stdout);
		while (!enroll_done) {
			sleep(1);
			if (++w % 10 == 0) {
				printf("... waiting for enroll (%d s)\n", w);
				fflush(stdout);
			}
		}
		printf("ENROLL COMPLETE after %d s\n", w);
		fflush(stdout);
		if (post_enroll)
			post_enroll();
		memset(buf, 0, sizeof(buf));
		r = auth(buf, sizeof(buf));
		printf("auth=%d — touch the sensor now, waiting (no timeout)\n", r);
		fflush(stdout);
		while (!auth_done) {
			sleep(1);
			if (++iv % 10 == 0) {
				printf("... waiting for auth (%d s)\n", iv);
				fflush(stdout);
			}
		}
		printf("AUTH RESULT status=%d\n", auth_status);
		fflush(stdout);
		return 0;
	} else if (!strcmp(mode, "enroll")) {
		r = pre_enroll ? pre_enroll() : -1;
		printf("pre_enroll=%d\n", r);
		r = enroll ? enroll(buf, 0, secs) : -1;
		printf("enroll=%d (touch/lift repeatedly, waiting %d s)\n", r, secs);
	} else if (!strcmp(mode, "twice")) {
		int i, t;

		for (i = 0; i < 2; i++) {
			int before = g_frames;

			memset(buf, 0, sizeof(buf));
			r = auth(buf, sizeof(buf));
			printf("auth%d=%d (tap with the SAME finger, %d s)\n",
			       i, r, secs);
			fflush(stdout);
			for (t = 0; t < secs && g_frames == before; t++)
				sleep(1);
			printf("frame%d after %d s\n", g_frames, t);
			fflush(stdout);
		}
		return 0;
	} else {
		r = auth(buf, sizeof(buf));
		printf("auth=%d (waiting %d s for one finger)\n", r, secs);
		fflush(stdout);
		if (!strcmp(mode, "authdump")) {
			sleep(secs);
			dump_skt("/tmp/skt.raw");
			dump_hal((void *)init, "/tmp/hal.raw");
			return 0;
		}
	}
	fflush(stdout);

	sleep(secs);
	printf("done\n");
	return 0;
}
