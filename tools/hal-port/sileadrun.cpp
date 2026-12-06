/*
 * Silead fingerprint PoC — QSEE client for sileadta (Redmi 10C, SM6225).
 *
 * Two build flavours from one source:
 *
 *   libsileadpoc.so  — JNI library loaded by the app.  First tries the
 *                      in-process path (only usable on permissive builds —
 *                      a normal app can neither open /dev/qseecom nor
 *                      dlopen() vendor libs from its linker namespace),
 *                      then falls back to running the bundled helper as
 *                      root via `su`.
 *
 *   libsileadrun.so  — standalone executable (-DSL_POC_STANDALONE) that
 *                      the app copies to /data/local/tmp and runs via
 *                      `su -c`.  This is the real client: it dlopen()s
 *                      the vendor /vendor/lib64/libQSEEComAPI.so and
 *                      drives sileadta exactly the way
 *                      fingerprint.silead.default.so does.
 *
 * Protocol reference: Redmi10c/docs/FINGERPRINT.md and the wire dump
 * out/fp-recon/android/qsee-trace.log.  Command layout:
 *   normal cmd:   req[0]=cmd, args at req[16..28]
 *   modified cmd: req[0]=cmd, req[4]=u64 phys of ion/dma-buf data buffer
 *                 (written by the kernel), args at req[12..24]
 *   response:     rx[0..3]=return values, rx[4]=TA status
 *
 * Mainline port (2026-12-06, tools/hal-port):
 *  - built as a bionic PIE and run as
 *      chroot /tmp/bionicroot /system/bin/linker64 /sileadrun ...
 *  - libQSEEComAPI.so resolves to qseecom_shim.c (no /dev/qseecom);
 *    raw_modfd therefore calls QSEECom_send_modified_cmd instead of the
 *    vendor SEND_MODFD ioctl;
 *  - alloc_dma_buf falls back to memfd (mainline has no ION/dma_heap);
 *  - argv is shifted when the linker keeps itself in argv[0];
 *  - the capture waits by polling SIFP_IOC_IRQ_STATUS (the driver's
 *    WAIT_IRQ completion is uninterruptible and stale helpers become
 *    unkillable).
 */

#include <jni.h>
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>

typedef __PTRDIFF_TYPE__ ssize_t;

/*
 * This file is built with -nostdinc: the only headers used are clang's
 * builtins (stdarg/stdint/stddef) and AOSP's jni.h.  Everything libc
 * provides is declared below — enough for bionic on the device.
 */
extern "C" {

/* errno */
int *__errno(void);
#define errno (*__errno())
char *strerror(int);
char *strstr(const char *, const char *);

/* fcntl/unistd */
int open(const char *, int, ...);
int close(int);
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
int ioctl(int, unsigned long, ...);
int chmod(const char *, unsigned int);
int rename(const char *, const char *);
unsigned int getuid(void);
int getpid(void);
int usleep(unsigned int);
int access(const char *, int);
int unlink(const char *);
int ftruncate(int, long);
long syscall(long, ...);
void exit(int) __attribute__((noreturn));
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_CLOEXEC 02000000

/* mmap */
void *mmap(void *, size_t, int, int, int, long);
int munmap(void *, size_t);
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_FAILED ((void *)-1)

/* stdio (subset) */
typedef struct __sFILE FILE;
FILE *fopen(const char *, const char *);
int fprintf(FILE *, const char *, ...);
int fflush(FILE *);
int fclose(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
FILE *popen(const char *, const char *);
int pclose(FILE *);
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);
int system(const char *);

/* stdlib/string */
void *malloc(size_t);
void *calloc(size_t, size_t);
void free(void *);
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
size_t strlen(const char *);
char *strcpy(char *, const char *);
int strcmp(const char *, const char *);

/* dlfcn */
void *dlopen(const char *, int);
void *dlsym(void *, const char *);
int dlclose(void *);
char *dlerror(void);
#define RTLD_NOW 2

/* log */
int __android_log_print(int, const char *, const char *, ...);
#define ANDROID_LOG_INFO 4

/* wait */
#define WIFEXITED(s) (((s) & 0xff) == 0)
#define WEXITSTATUS(s) (((s) >> 8) & 0xff)

} /* extern "C" */

/* asm-generic ioctl encoding (aarch64) */
#define _IOC_NRBITS 8
#define _IOC_TYPEBITS 8
#define _IOC_SIZEBITS 14
#define _IOC_NRSHIFT 0
#define _IOC_TYPESHIFT (_IOC_NRSHIFT + _IOC_NRBITS)
#define _IOC_SIZESHIFT (_IOC_TYPESHIFT + _IOC_TYPEBITS)
#define _IOC_DIRSHIFT (_IOC_SIZESHIFT + _IOC_SIZEBITS)
#define _IOC_WRITE 1u
#define _IOC_READ 2u
#define _IOC(d, t, n, s) \
	(((d) << _IOC_DIRSHIFT) | ((t) << _IOC_TYPESHIFT) | \
	 ((n) << _IOC_NRSHIFT) | ((s) << _IOC_SIZESHIFT))
#define _IO(t, n) _IOC(0, t, n, 0)
#define _IOW(t, n, s) _IOC(_IOC_WRITE, t, n, sizeof(s))
#define _IOWR(t, n, s) _IOC(_IOC_READ | _IOC_WRITE, t, n, sizeof(s))

#define TAG "SileadPoC"
#define FRAME_BYTES 4096 /* 64x64 8-bit */
#define DATA_BUF_SIZE 0x10000

/* ------------------------------------------------------------------ */
/* logging                                                             */
/* ------------------------------------------------------------------ */

static FILE *g_lf;
static char g_jlog[48 * 1024];
static size_t g_jlog_len;

static void slog(const char *fmt, ...)
{
	char buf[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	__android_log_print(ANDROID_LOG_INFO, TAG, "%s", buf);
	if (g_lf) {
		fprintf(g_lf, "%s\n", buf);
		fflush(g_lf);
	}
	if (g_jlog_len + strlen(buf) + 2 < sizeof(g_jlog)) {
		strcpy(g_jlog + g_jlog_len, buf);
		g_jlog_len += strlen(buf);
		g_jlog[g_jlog_len++] = '\n';
		g_jlog[g_jlog_len] = 0;
	}
}

/* ------------------------------------------------------------------ */
/* shared data buffer: dma-buf fd + mmap, ion or dma_heap              */
/* ------------------------------------------------------------------ */

struct ion_handle_data {
	uint32_t handle;
};

struct ion_fd_data {
	uint32_t handle;
	int32_t fd;
};

/* CAF legacy layout (kernel <= ~4.9 vendor trees): 20 bytes */
struct ion_allocation_data_v1 {
	uint64_t len;
	uint32_t heap_id_mask;
	uint32_t flags;
	uint32_t handle;
};

/* new uapi (msm-4.14+/4.19): fd is returned directly: 24 bytes */
struct ion_allocation_data_v2 {
	uint64_t len;
	uint32_t heap_id_mask;
	uint32_t flags;
	uint32_t fd;
	uint32_t unused;
};

struct dma_heap_allocation_data {
	uint64_t len;
	uint32_t fd;
	uint32_t fd_flags;
	uint64_t heap_flags;
};

#define ION_IOC_MAGIC 'I'
#define ION_IOC_ALLOC_V1 _IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data_v1)
#define ION_IOC_ALLOC_V2 _IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data_v2)
#define ION_IOC_FREE     _IOW(ION_IOC_MAGIC, 1, struct ion_handle_data)
#define ION_IOC_SHARE_W  _IOC(_IOC_WRITE, ION_IOC_MAGIC, 4, sizeof(struct ion_fd_data))
#define ION_IOC_SHARE_RW _IOC(_IOC_READ | _IOC_WRITE, ION_IOC_MAGIC, 4, \
			      sizeof(struct ion_fd_data))

#define DMA_HEAP_IOC_MAGIC 'H'
#define DMA_HEAP_IOCTL_ALLOC _IOWR(DMA_HEAP_IOC_MAGIC, 0x0, \
				   struct dma_heap_allocation_data)

static int alloc_dma_buf(size_t len, void **vaddr)
{
	static const char *heaps[] = {
		"/dev/dma_heap/system",
		"/dev/dma_heap/qcom,system",
		"/dev/dma_heap/system-uncached",
		NULL,
	};
	int fd = -1, i;

	for (i = 0; heaps[i] && fd < 0; i++) {
		struct dma_heap_allocation_data d;
		int h = open(heaps[i], O_RDONLY | O_CLOEXEC);

		if (h < 0)
			continue;
		memset(&d, 0, sizeof(d));
		d.len = len;
		d.fd_flags = O_RDWR | O_CLOEXEC;
		if (!ioctl(h, DMA_HEAP_IOCTL_ALLOC, &d))
			fd = (int)d.fd;
		close(h);
		if (fd >= 0)
			slog("dma_heap %s: fd %d", heaps[i], fd);
	}

	if (fd < 0) {
		int ion = open("/dev/ion", O_RDONLY | O_CLOEXEC);

		if (ion >= 0) {
			uint32_t handle = 0;
			struct ion_allocation_data_v1 a1;
			struct ion_allocation_data_v2 a2;

			memset(&a1, 0, sizeof(a1));
			a1.len = len;
			a1.heap_id_mask = 0xffffffff;
			if (!ioctl(ion, ION_IOC_ALLOC_V1, &a1)) {
				handle = a1.handle;
			} else {
				memset(&a2, 0, sizeof(a2));
				a2.len = len;
				a2.heap_id_mask = 0xffffffff;
				if (!ioctl(ion, ION_IOC_ALLOC_V2, &a2)) {
					fd = (int)a2.fd;
					slog("ion: alloc fd %d", fd);
				} else {
					slog("ion alloc failed: %s",
					     strerror(errno));
				}
			}
			if (handle) {
				struct ion_fd_data s;
				int e1 = 0, e2 = 0;

				memset(&s, 0, sizeof(s));
				s.handle = handle;
				if (!ioctl(ion, ION_IOC_SHARE_W, &s))
					fd = s.fd;
				e1 = errno;
				if (fd < 0) {
					s.fd = -1;
					if (!ioctl(ion, ION_IOC_SHARE_RW, &s))
						fd = s.fd;
					e2 = errno;
				}
				slog("ion: share fd %d (w=%d rw=%d, h=%u)",
				     fd, e1, e2, handle);
				if (fd < 0) {
					/* newer qcom ion: ALLOC already
					 * returns a dmabuf fd in handle */
					fd = (int)handle;
					slog("ion: using handle as fd %d", fd);
				} else {
					struct ion_handle_data hd;

					hd.handle = handle;
					ioctl(ion, ION_IOC_FREE, &hd);
				}
			}
			close(ion);
		}
	}

	/*
	 * Mainline/Linux fallback: memfd.  Our /dev/qseecom-fp shim takes
	 * the data length from fstat() and maps the buffer itself, so a
	 * memfd behaves like the ION/dma-buf fd.
	 */
	if (fd < 0) {
		int m = (int)syscall(279 /* memfd_create (aarch64) */, "silead-ion", 0);

		if (m >= 0 && !ftruncate(m, (long)len)) {
			fd = m;
			slog("memfd: fd %d", fd);
		} else if (m >= 0) {
			close(m);
		}
	}

	if (fd < 0)
		return -1;
	*vaddr = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (*vaddr == MAP_FAILED) {
		slog("mmap dmabuf: %s", strerror(errno));
		close(fd);
		return -1;
	}
	return fd;
}

/* ------------------------------------------------------------------ */
/* vendor libQSEEComAPI client                                         */
/* ------------------------------------------------------------------ */

/* kernel uapi: 4 entries of {fd, offset} pairs (see qseecom.h) */
struct qseecom_ion_fd_entry {
	int32_t fd;
	uint32_t cmd_buf_offset;
};
struct qseecom_ion_fd_info {
	struct qseecom_ion_fd_entry e[4];
};

typedef int (*start_app_fn)(void **, const char *, const char *, uint32_t);
typedef int (*shutdown_app_fn)(void **);
typedef int (*send_cmd_fn)(void *, void *, uint32_t, void *, uint32_t);
typedef int (*send_mod_fn)(void *, void *, uint32_t, void *, uint32_t, void *);
typedef int (*app_info_fn)(void *, void *);

struct qc {
	void *lib;
	void *h;
	int data_fd;
	void *data;
	start_app_fn start_app;
	shutdown_app_fn shutdown_app;
	send_cmd_fn send_cmd;
	send_mod_fn send_mod;
	app_info_fn get_app_info;
};

static int qc_open(struct qc *c)
{
	static const char *paths[] = {
		"/vendor/lib64/libQSEEComAPI.so",
		"/system_ext/lib64/libQSEEComAPI.so",
		"/system/lib64/libQSEEComAPI.so",
		"libQSEEComAPI.so",
		NULL,
	};
	int i;

	memset(c, 0, sizeof(*c));
	c->data_fd = -1;
	for (i = 0; paths[i]; i++) {
		c->lib = dlopen(paths[i], RTLD_NOW);
		if (c->lib) {
			slog("dlopen %s ok", paths[i]);
			break;
		}
	}
	if (!c->lib) {
		slog("dlopen libQSEEComAPI failed: %s", dlerror());
		return -1;
	}
	c->start_app = (start_app_fn)dlsym(c->lib, "QSEECom_start_app");
	c->shutdown_app = (shutdown_app_fn)dlsym(c->lib, "QSEECom_shutdown_app");
	c->send_cmd = (send_cmd_fn)dlsym(c->lib, "QSEECom_send_cmd");
	c->send_mod = (send_mod_fn)dlsym(c->lib, "QSEECom_send_modified_cmd");
	c->get_app_info = (app_info_fn)dlsym(c->lib, "QSEECom_get_app_info");
	if (!c->start_app || !c->send_cmd || !c->send_mod) {
		slog("missing symbols in libQSEEComAPI");
		return -1;
	}
	c->data_fd = alloc_dma_buf(DATA_BUF_SIZE, &c->data);
	if (c->data_fd < 0) {
		slog("no shared data buffer (ion/dma_heap)");
		return -1;
	}
	return 0;
}

static void qc_close(struct qc *c)
{
	if (c->h && c->shutdown_app)
		c->shutdown_app(&c->h);
	if (c->data && c->data != MAP_FAILED)
		munmap(c->data, DATA_BUF_SIZE);
	if (c->data_fd >= 0)
		close(c->data_fd);
	if (c->lib)
		dlclose(c->lib);
}

static int qc_start_app(struct qc *c, const char *name)
{
	static const char *paths[] = {
		"/vendor/firmware_mnt/image",
		"/vendor/firmware",
		"/firmware/image",
		"/etc/firmware",
		NULL,
	};
	uint8_t info[128];
	int i;

	for (i = 0; paths[i]; i++) {
		if (!c->start_app(&c->h, paths[i], name, 0x400)) {
			slog("start_app %s via %s ok", name, paths[i]);
			break;
		}
		slog("start_app %s via %s failed", name, paths[i]);
	}
	if (!c->h)
		return -1;
	if (c->get_app_info) {
		memset(info, 0, sizeof(info));
		if (!c->get_app_info(c->h, info))
			slog("app_id=%u", *(uint32_t *)info);
	}
	return 0;
}

/* normal command: args land at req[16..28] */
static int sl_cmd(struct qc *c, uint32_t cmd, uint32_t a0, uint32_t a1,
		  uint32_t a2, uint32_t a3, uint32_t *rx)
{
	uint32_t tx[8] = { cmd, 0, 0, 0, a0, a1, a2, a3 };
	int r;

	memset(rx, 0, 64);
	r = c->send_cmd(c->h, tx, sizeof(tx), rx, 64);
	slog("cmd 0x%02x(%x,%x,%x,%x) ret=%d | %08x %08x %08x %08x %08x %08x",
	     cmd, a0, a1, a2, a3, r, rx[0], rx[1], rx[2], rx[3], rx[4], rx[5]);
	return r ? -1 : 0;
}

/* modified command: u64 phys hole at req[4], args at req[12..24] */
static int sl_mod(struct qc *c, uint32_t cmd, uint32_t a0, uint32_t a1,
		  uint32_t a2, uint32_t a3, uint32_t *rx)
{
	uint8_t req[64];
	struct qseecom_ion_fd_info ifd;
	int r;

	memset(req, 0, sizeof(req));
	memcpy(req, &cmd, 4);
	memcpy(req + 12, &a0, 4);
	memcpy(req + 16, &a1, 4);
	memcpy(req + 20, &a2, 4);
	memcpy(req + 24, &a3, 4);
	memset(&ifd, 0, sizeof(ifd));
	ifd.e[0].fd = c->data_fd;
	ifd.e[0].cmd_buf_offset = 4;
	memset(rx, 0, 64);
	r = c->send_mod(c->h, req, sizeof(req), rx, 64, &ifd);
	slog("mod 0x%02x(%x,%x,%x,%x) ret=%d | %08x %08x %08x %08x %08x %08x",
	     cmd, a0, a1, a2, a3, r, rx[0], rx[1], rx[2], rx[3], rx[4], rx[5]);
	return r ? -1 : 0;
}

/*
 * keymaster64 session blob for SET_KEY_DATA(0x30), as the HAL does in
 * silfp_qsee_keymaster_get(): plain cmd {0x205, 2}, answer is
 * [status][offset][size][blob].  TA is resident; start_app with the
 * /firmware/image path resolves it without loading an image.
 */
static int km_get_blob(struct qc *c, uint8_t *out, uint32_t *out_len)
{
	void *kh = NULL;
	uint32_t tx[8] = { 0x205, 2 };
	uint8_t rx[0x200];
	uint32_t status, off, size;
	int r = -1;

	if (c->start_app(&kh, "/firmware/image", "keymaster64", 0x400) || !kh) {
		slog("keymaster64 start_app failed (continuing without key)");
		return -1;
	}
	memset(rx, 0, sizeof(rx));
	if (!c->send_cmd(kh, tx, sizeof(tx), rx, sizeof(rx))) {
		memcpy(&status, rx, 4);
		memcpy(&off, rx + 4, 4);
		memcpy(&size, rx + 8, 4);
		slog("keymaster rsp: status=%u off=%u size=%u", status, off,
		     size);
		if (!status && size && off + size <= sizeof(rx) &&
		    size <= 256) {
			memcpy(out, rx + off, size);
			*out_len = size;
			r = 0;
		}
	} else {
		slog("keymaster cmd failed");
	}
	if (c->shutdown_app)
		c->shutdown_app(&kh);
	return r;
}

/* ------------------------------------------------------------------ */
/* AP-side silead_fp driver: power/reset dance the vendor HAL does      */
/* via SIFP_IOC_INIT + SIFP_IOC_RESET before talking to the TA          */
/* (kernel: drivers/input/fingerprint/silead/silead_fp.h, magic 's')    */
/* ------------------------------------------------------------------ */

#define SIFP_IOC_RESET    _IOW('s', 10, uint8_t)
#define SIFP_IOC_ENABLE_IRQ _IO('s', 11)
#define SIFP_IOC_CLR_IRQ  _IO('s', 14)
#define SIFP_IOC_INIT     _IOC(_IOC_READ, 's', 16, 48) /* fp_dev_init_t */

struct fp_dev_init_t {
	uint8_t mode;
	uint8_t bits;
	uint16_t delay;
	uint32_t speed;
	char dev[16];
	uint8_t nl_id;
	uint8_t dev_id;
	uint16_t reserve;
	uint32_t reg;
	char ta[16];
};

static int fp_driver_init(void)
{
	struct fp_dev_init_t init;
	uint8_t arg = 0;
	int fd, r;

	fd = open("/dev/silead_fp", O_RDWR);
	if (fd < 0) {
		slog("open /dev/silead_fp: %s", strerror(errno));
		return -1;
	}
	memset(&init, 0, sizeof(init));
	r = ioctl(fd, SIFP_IOC_INIT, &init);
	slog("silead_fp INIT ret=%d: mode=%u bits=%u delay=%u speed=%u "
	     "dev=%s dev_id=%u ta=%s", r, init.mode, init.bits, init.delay,
	     init.speed, init.dev, init.dev_id, init.ta);
	r = ioctl(fd, SIFP_IOC_RESET, &arg);
	slog("silead_fp RESET ret=%d", r);
	ioctl(fd, SIFP_IOC_CLR_IRQ);
	/* IRQ stays enabled for the session: NAV events travel through
	 * the AP-side irq line on this platform */
	r = ioctl(fd, SIFP_IOC_ENABLE_IRQ);
	slog("silead_fp ENABLE_IRQ ret=%d", r);
	return fd;
}

/* ------------------------------------------------------------------ */
/* sileadta init + test capture sequence (vendor trace order)          */
/* ------------------------------------------------------------------ */

/*
 * libQSEEComAPI handle layout (verified by shim + disasm):
 *   [0]=sb vaddr, [8]=sb size, [16]=/dev/qseecom fd, [28]=qsee ver
 * The lib memsets the whole sb after every modified cmd, so for the
 * capture we issue SEND_MODFD_CMD_REQ ourselves on the same fd:
 * req lives at sb+0, rsp at sb+0x40, and we can inspect all of sb
 * afterwards (TA may drop the frame or a descriptor there).
 */
struct qh {
	void *sb;
	uint32_t sb_size;
	uint32_t pad0;
	int32_t qfd;
	uint32_t pad1;
	uint32_t pad2;
	uint32_t ver;
};

static int raw_modfd(struct qc *c, uint32_t cmd, uint32_t a0, uint32_t a1,
		     uint32_t a2, uint32_t a3, int off1, int fd2, int off2,
		     uint32_t *rx)
{
	struct qh *q = (struct qh *)c->h;
	uint8_t io[64];
	uint8_t req[64];
	int r;

	memset(req, 0, sizeof(req));
	memcpy(req, &cmd, 4);
	memcpy(req + 12, &a0, 4);
	memcpy(req + 16, &a1, 4);
	memcpy(req + 20, &a2, 4);
	memcpy(req + 24, &a3, 4);
	/*
	 * Mainline: /dev/qseecom-fp has its own API, so run the modified
	 * command through our libQSEEComAPI shim instead of the vendor
	 * SEND_MODFD ioctl.  off1 is the phys hole in the request (4),
	 * matching the shim/kernel contract.
	 */
	(void)io; (void)fd2; (void)off2;
	memset(q->sb, 0, 0x40);
	memcpy(q->sb, req, 0x40);
	memset((char *)q->sb + 0x40, 0, 64);
	memset(rx, 0, 64);
	{
		int dfd = c->data_fd;

		r = c->send_mod ? c->send_mod(c->h, q->sb, 0x40,
					     (char *)q->sb + 0x40, 0x40, &dfd)
				: -1;
	}
	memcpy(rx, (char *)q->sb + 0x40, 64);
	slog("raw mod 0x%02x(%x,%x,%x,%x) off=%d fd2=%d ret=%d | "
	     "%08x %08x %08x %08x %08x %08x", cmd, a0, a1, a2, a3, off1,
	     fd2, r, rx[0], rx[1], rx[2], rx[3], rx[4], rx[5]);
	return r;
}

/* early TA init chain up to and including INIT; returns TA status */
static int try_init(struct qc *c, uint32_t dev, uint32_t *rx)
{
	sl_mod(c, 0x59, 8, 0x1003, 0, 0, rx);       /* init op */
	sl_cmd(c, 0x1f, 2, 0, 0, 0, rx);           /* SET_LOG_MODE */
	sl_mod(c, 0x20, dev, 0, 0, 0, rx);         /* SET_SPI_DEV */
	sl_cmd(c, 0x0e, 0x80064, 0x493e00, 0x64000, 0, rx); /* INIT */
	slog("INIT(dev %u) chip id: %08x %08x %08x status=%d", dev,
	     rx[0], rx[1], rx[2], (int32_t)rx[4]);
	return (int32_t)rx[4];
}

/* push the dumped register-table cfg into the TA via 0x59 write op */
static void feed_cfg(struct qc *c, const char *path, uint32_t *rx)
{
	FILE *f = fopen(path, "rb");
	size_t n = 0;

	if (!f) {
		slog("no cfg file %s", path);
		return;
	}
	n = fread(c->data, 1, 0xf000, f);
	fclose(f);
	slog("cfg %s: %u bytes -> 0x59 write", path, (unsigned)n);
	sl_mod(c, 0x59, 0xf000, 0x8004, 0, 0, rx);
}

static int g_fpfd = -1;

static int do_init(struct qc *c)
{
	uint32_t rx[16];
	uint8_t kb[256];
	uint32_t kb_len = 0;
	int st;

	g_fpfd = fp_driver_init();
	km_get_blob(c, kb, &kb_len);

	if (qc_start_app(c, "sileadta")) {
		slog("sileadta start_app failed on all paths");
		return -1;
	}

	st = try_init(c, 14, rx);                  /* vendor SPI dev id */
	if (st == -1007) {
		slog("INIT CONFIG_INVALID, retry with dev 6 (SIFP_IOC_INIT)");
		st = try_init(c, 6, rx);
	}
	if (st == -1007) {
		slog("INIT still CONFIG_INVALID, feeding dumped cfg");
		feed_cfg(c, "/data/local/tmp/silead.cfg", rx);
		st = try_init(c, 14, rx);
	}
	sl_mod(c, 0x59, 0xf000, 0x1004, 0, 0, rx);  /* cfg read, 0xf000 buf */
	sl_mod(c, 0x1b, 9, 0, 0, 0, rx);           /* INIT2 */
	if (kb_len)
		memcpy(c->data, kb, kb_len);
	sl_mod(c, 0x30, kb_len ? kb_len : 152, 0, 0, 0, rx); /* SET_KEY_DATA */
	sl_cmd(c, 0x50, 0, 0, 0, 0, rx);           /* GET_VERSIONS */
	sl_mod(c, 0x59, 4, 0x1013, 0, 0, rx);
	sl_cmd(c, 0x39, 0, 0, 0, 0, rx);           /* GET_OTP */
	sl_cmd(c, 0x0d, 0, 0, 0, 0, rx);           /* NAV_SUPPORT */
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);           /* MODE_DOWNLOAD 3 */
	sl_cmd(c, 0x39, 0, 0, 0, 0, rx);
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);
	sl_mod(c, 0x36, 4, 2, 0, 0, rx);           /* calibrate */
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);
	sl_cmd(c, 0x37, 0, 0, 0, 0, rx);
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);
	sl_cmd(c, 0x60, 0, 0, 0, 0, rx);           /* CHECK_BROKEN */
	sl_cmd(c, 0x56, 0, 0, 0, 0, rx);           /* TEST_GET_IMG_INFO */
	slog("img info: %08x %08x %08x", rx[0], rx[1], rx[2]);
	return 0;
}

static int do_frame(struct qc *c, uint8_t *frame)
{
	uint32_t rx[16];
	uint32_t sum;
	int i, ok = -1;

	static const struct {
		uint32_t cmd, a0, a1, a2, a3;
		int off1;
	} cap_tries[] = {
		{ 0x23, 0x1000, 0, 0, 0, 4 }, /* CAPTURE_IMG_RAW (live) */
		{ 0x52, 0x1000, 0, 0, 0, 4 },
		{ 0x52, 0x1000, 0, 0, 3, 4 }, /* TEST_IMAGE_CAPTURE (static) */
	};

	for (i = 0; i < (int)(sizeof(cap_tries) / sizeof(cap_tries[0])); i++) {
		struct qh *q = (struct qh *)c->h;
		uint32_t sbsum = 0, written = 0;
		int j, first = -1, last = -1;

		/* sentinel fill: 0xAB — regions the TA writes become
		 * distinguishable from untouched buffer */
		memset(c->data, 0xab, DATA_BUF_SIZE);
		memset(q->sb, 0xab, q->sb_size);
		raw_modfd(c, cap_tries[i].cmd, cap_tries[i].a0,
			  cap_tries[i].a1, cap_tries[i].a2, cap_tries[i].a3,
			  cap_tries[i].off1, 0, 0, rx);
		sum = 0;
		for (j = 0; j < DATA_BUF_SIZE; j++) {
			uint8_t v = ((uint8_t *)c->data)[j];
			sum += v;
			if (v != 0xab) {
				written++;
				if (first < 0)
					first = j;
				last = j;
			}
		}
		for (j = 0; j < (int)q->sb_size; j++) {
			if (((uint8_t *)q->sb)[j] != 0xab)
				sbsum++;
		}
		slog("try %d: cmd 0x%02x status=%d data: written=%u "
		     "first=%x last=%x | sb touched=%u", i, cap_tries[i].cmd,
		     (int32_t)rx[4], written, first, last, sbsum);
		if (written && first >= 0) {
			memcpy(frame, (uint8_t *)c->data + first, FRAME_BYTES);
			slog("frame data at buf+%x (wrote %u bytes)", first,
			     written);
			ok = 0;
			break;
		}
	}
	return ok;
}

static int do_capture(struct qc *c, uint8_t *frame)
{
	uint32_t rx[16];
	int r;

	r = do_init(c);
	if (r)
		return r;

	/*
	 * Arm NAV and wait for a real finger-down event (NAV_STEP=8)
	 * before grabbing the test frame — otherwise the TA captures a
	 * blank (all-zero) image.  The NAV event queue survives re-arm,
	 * so drain it first, then wait for a fresh edge.
	 */
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);           /* MODE_DOWNLOAD 3 */
	sl_cmd(c, 0x0a, 0, 0, 0, 0, rx);           /* NAV_START */
	sl_cmd(c, 0x01, 3, 0, 0, 0, rx);
	sl_cmd(c, 0x01, 2, 0, 0, 0, rx);           /* MODE 2 (nav) */
	{
		int w, finger = 0;
		/* drain stale events */
		for (w = 0; w < 12; w++) {
			sl_cmd(c, 0x03, 0, 0, 0, 0, rx);
			sl_cmd(c, 0x0b, 0, 0, 0, 0, rx);
			if ((int32_t)rx[0] == 0x3e8 || rx[0] == 0)
				break;
		}
		slog("NAV armed — TOUCH THE SENSOR (waiting up to 60s)");
		for (w = 0; w < 240 && !finger; w++) {
			sl_cmd(c, 0x03, 0, 0, 0, 0, rx);
			usleep(100000); /* ~100-200ms between capture & step */
			sl_cmd(c, 0x0b, 0, 0, 0, 0, rx);
			if ((int32_t)rx[0] == 8 || (int32_t)rx[4] == 8)
				finger = 1;
			else
				usleep(150000);
		}
		slog("nav wait: %s after %d polls", finger ? "finger down" :
		     "timeout", w);
	}
	r = do_frame(c, frame);
	if (g_fpfd >= 0)
		close(g_fpfd);
	return r;
}

/* ------------------------------------------------------------------ */
/* standalone helper (runs as root via `su -c`)                        */
/* ------------------------------------------------------------------ */

#ifdef SL_POC_STANDALONE

extern "C" int main(int argc, char **argv);

/*
 * No crt objects: the dynamic linker maps us, resolves libc and jumps
 * here.  On entry sp -> [argc, argv[0]...].  Bionic's linker has already
 * done its own init (TLS, libc.so ctors), which is enough for
 * malloc/stdio/dlopen.  exit() flushes stdio for the log file.
 */
extern "C" __attribute__((used, noinline)) void _start_c(long *sp)
{
	int argc = (int)sp[0];
	char **argv = (char **)(sp + 1);

	/*
	 * Invoked as `linker64 /sileadrun ...`, bionic keeps the linker
	 * path in argv[0] and the program path in argv[1].  Drop the
	 * linker entry so argv matches a direct exec.
	 */
	if (argc > 1 && strstr(argv[0], "linker")) {
		argc--;
		argv++;
	}
	exit(main(argc, argv));
}

extern "C" __attribute__((naked)) void _start(void)
{
	__asm__ volatile("mov x0, sp\n\tb _start_c");
}

extern "C" int main(int argc, char **argv)
{
	const char *out = argc > 1 ? argv[1] : "/data/local/tmp/silead-poc.raw";
	const char *log = argc > 2 ? argv[2] : "/data/local/tmp/silead-poc.log";
	uint8_t *frame;
	struct qc c;
	int r;

	g_lf = fopen(log, "w");
	slog("sileadrun start (uid=%d)", (int)getuid());

	/* singleton: only one helper may own the TA session */
	{
		char sc[128];
		snprintf(sc, sizeof(sc),
			 "for p in $(pidof sileadrun); do "
			 "[ \"$p\" = %d ] || kill $p; done 2>/dev/null",
			 (int)getpid());
		system(sc);
	}
	/*
	 * The vendor HAL holds its own sileadta session; commands to an
	 * app_id we did not load are rejected by TZ (scm -2).  Kill the
	 * service so its instance unloads and we can start our own.
	 */
	system("kill $(pidof "
	       "android.hardware.biometrics.fingerprint-service.xiaomi) "
	       "2>/dev/null");
	system("kill $(pidof "
	       "vendor.silead.hardware.fingerprintext@1.0-service) "
	       "2>/dev/null");
	usleep(300000);
	memset(&c, 0, sizeof(c));
	frame = (uint8_t *)malloc(FRAME_BYTES);
	if (!frame)
		return 1;
	if (qc_open(&c)) {
		slog("qc_open failed");
		return 2;
	}
	if (argc > 3 && !strcmp(argv[3], "once")) {
		/*
		 * vendor auth-style capture (ta-load authirq): nav arm ->
		 * mode dance -> 0x38 esd -> mode 1 -> 8x {0x02 cap, 0x05
		 * step, 0x52 dump}; keep the frame with most detail.
		 */
		uint32_t rx[16];
		uint8_t tmpf[FRAME_BYTES];
		uint64_t bestv = 0;
		int fd, i, j, got = -1;

		r = do_init(&c);
		if (r) {
			slog("init failed");
			return r;
		}
		{
			uint8_t z = 0;
			if (g_fpfd >= 0)
				ioctl(g_fpfd, SIFP_IOC_RESET, &z);
			/*
			 * HAL auth sequence, no NAV mode dance: ESD check,
			 * wait for the finger-down IRQ, ESD check again,
			 * then 0x02 capture + 0x05 step.  The NAV dance
			 * above leaves the sensor in a mode where 0x02
			 * returns -1026 SPI_TIMEOUT on this firmware.
			 */
			sl_cmd(&c, 0x38, 0, 0, 0, 0, rx);
			if (g_fpfd >= 0) {
				int tries;

				/*
				 * Poll the IRQ line level instead of WAIT_IRQ:
				 * the driver's completion wait is
				 * uninterruptible (a stale helper becomes
				 * unkillable for 120 s).  The sensor asserts
				 * the line while the finger is down.
				 */
				/* phase 1: wait for the finger to be lifted */
				for (tries = 0; tries < 100; tries++) {
					uint8_t lvl = 0;

					ioctl(g_fpfd,
					      _IOC(_IOC_READ, 's', 18, 1), &lvl);
					if (!lvl)
						break;
					if (tries % 20 == 0)
						slog("irq lifted? lvl=%u", lvl);
					usleep(100000);
				}
				/* phase 2: wait for a fresh touch */
				for (tries = 0; tries < 300; tries++) {
					uint8_t lvl = 0;

					ioctl(g_fpfd,
					      _IOC(_IOC_READ, 's', 18, 1), &lvl);
					if (tries % 20 == 0)
						slog("irq lvl=%u", lvl);
					if (lvl)
						break;
					usleep(100000);
				}
			}
			sl_cmd(&c, 0x38, 0, 0, 0, 0, rx);
			sl_cmd(&c, 0x02, 0, 0, 0, 0, rx);
			for (i = 0; i < 8; i++) {
				sl_cmd(&c, 0x02, 0, i ? 1 : 0, 0, 0, rx);
				sl_cmd(&c, 0x05, 0, 0, i ? 1 : 0, 0, rx);
				if (!do_frame(&c, tmpf)) {
					/* pick frame with largest byte variance
					 * (most ridge detail) */
					uint64_t s = 0, s2 = 0, v;
					for (j = 0; j < FRAME_BYTES; j++) {
						s += tmpf[j];
						s2 += (uint64_t)tmpf[j] * tmpf[j];
					}
					v = s2 - s * s / FRAME_BYTES;
					slog("cap %d sum=%llx var=%llx", i,
					     (unsigned long long)s,
					     (unsigned long long)v);
					if (v > bestv) {
						bestv = v;
						memcpy(frame, tmpf, FRAME_BYTES);
						got = 0;
					}
				}
			}
			sl_cmd(&c, 0x06, 0, 0, 0, 0, rx);   /* AUTH_END */
			r = got;
			if (!r) {
				fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0666);
				if (fd >= 0) {
					write(fd, frame, FRAME_BYTES);
					close(fd);
					chmod(out, 0666);
					slog("once: best frame written %s", out);
				}
			}
		}
		qc_close(&c);
		return r;
	}
	if (argc > 3 && !strcmp(argv[3], "loop")) {
		/* streaming mode: one session, frame every ~800ms until killed */
		r = do_init(&c);
		if (r) {
			slog("init failed");
			return r;
		}
		/*
		 * on-demand capture: the session stays open but nothing is
		 * sent to the TA until the app drops the trigger file —
		 * no continuous polling load on TZ/sensor
		 */
		const char *trig = "/data/local/tmp/silead-poc.trig";
		chmod(out, 0666);
		system("touch /data/local/tmp/silead-poc.ready; chmod 666 "
		       "/data/local/tmp/silead-poc.ready");
		for (int it = 0;; it++) {
			uint32_t rx[16];
			char tmp[256];
			int fd;

			if (access(trig, 0) != 0) {
				usleep(150000);
				continue;
			}
			unlink(trig);

			/* vendor service respawns while we idle and reloads
			 * sileadta — that kills our session.  kill it right
			 * before each capture and rebuild the session if the
			 * TA already got swapped out under us. */
			system("kill $(pidof "
			       "android.hardware.biometrics.fingerprint-service.xiaomi) "
			       "2>/dev/null; kill $(pidof "
			       "vendor.silead.hardware.fingerprintext@1.0-service) "
			       "2>/dev/null");
			uint8_t z = 0;
			if (g_fpfd >= 0)
				ioctl(g_fpfd, SIFP_IOC_RESET, &z);
			if (sl_cmd(&c, 0x01, 3, 0, 0, 0, rx)) {
				slog("session dead — reinit");
				qc_close(&c);
				memset(&c, 0, sizeof(c));
				usleep(300000);
				if (qc_open(&c) || do_init(&c))
					continue;
				sl_cmd(&c, 0x01, 3, 0, 0, 0, rx);
			}

			/* 0x52 dumps the last latched frame — real acquisition
			 * needs M3->M0->0x02 (modes 1/2 give SPI timeout;
			 * mode 0 gets a live capture, -1018 if finger moves) */
			sl_cmd(&c, 0x01, 0, 0, 0, 0, rx);
			sl_cmd(&c, 0x02, 0, 0, 0, 0, rx);
			slog("it %d 0x02=%d", ++it, (int32_t)rx[4]);
			if (!do_frame(&c, frame)) {
				snprintf(tmp, sizeof(tmp), "%s.tmp", out);
				fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC,
					  0666);
				if (fd >= 0) {
					write(fd, frame, FRAME_BYTES);
					close(fd);
					chmod(tmp, 0666);
					rename(tmp, out); /* atomic swap */
					slog("loop: frame written");
				}
			}
		}
	}
	r = do_capture(&c, frame);
	if (!r) {
		int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0666);

		if (fd >= 0) {
			ssize_t n = write(fd, frame, FRAME_BYTES);

			close(fd);
			chmod(out, 0666);
			slog("frame written: %s (%d bytes)", out, (int)n);
		} else {
			slog("cannot write %s: %s", out, strerror(errno));
			r = 3;
		}
	} else {
		slog("capture failed (TA returned no frame data)");
	}
	qc_close(&c);
	slog("sileadrun done, rc=%d", r);
	return r;
}

/* ------------------------------------------------------------------ */
/* JNI part                                                            */
/* ------------------------------------------------------------------ */

#else /* !SL_POC_STANDALONE */

static int su_run(const char *cmd)
{
	char sh[1024];
	int rc;

	snprintf(sh, sizeof(sh), "su -c '%s'", cmd);
	slog("exec: %s", sh);
	rc = system(sh);
	slog("exec rc=%d (exit %d)", rc, WIFEXITED(rc) ? WEXITSTATUS(rc) : -1);
	return WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
}

static jbyteArray read_via_su(JNIEnv *env, const char *path, size_t want)
{
	char cmd[512];
	FILE *p;
	uint8_t *buf;
	size_t got;

	snprintf(cmd, sizeof(cmd), "su -c 'cat %s'", path);
	p = popen(cmd, "r");
	if (!p)
		return NULL;
	buf = (uint8_t *)malloc(want);
	got = fread(buf, 1, want, p);
	pclose(p);
	if (got != want) {
		free(buf);
		return NULL;
	}
	jbyteArray arr = env->NewByteArray((jsize)want);
	env->SetByteArrayRegion(arr, 0, (jsize)want, (const jbyte *)buf);
	free(buf);
	return arr;
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_research_sileadpoc_NativeLib_captureFingerprint(JNIEnv *env,
							 jobject /* thiz */,
							 jstring jlibdir,
							 jstring /* jwork */)
{
	static const char *raw = "/data/local/tmp/silead-poc.raw";
	static const char *logp = "/data/local/tmp/silead-poc.log";
	const char *libdir;
	uint8_t *frame;
	struct qc c;
	char cmd[1024];
	int fd;

	g_jlog_len = 0;
	g_jlog[0] = 0;

	/* 1) in-process path — almost always fails (no qseecom/vendor-lib
	 *    access from the app namespace), kept for permissive builds */
	memset(&c, 0, sizeof(c));
	if (!qc_open(&c)) {
		frame = (uint8_t *)malloc(FRAME_BYTES);
		if (frame && !do_capture(&c, frame)) {
			jbyteArray arr = env->NewByteArray(FRAME_BYTES);
			env->SetByteArrayRegion(arr, 0, FRAME_BYTES,
						(const jbyte *)frame);
			free(frame);
			qc_close(&c);
			return arr;
		}
		free(frame);
		qc_close(&c);
	}
	slog("in-process path unavailable; using su helper");

	/* 2) stage and run libsileadrun.so as root */
	libdir = env->GetStringUTFChars(jlibdir, NULL);
	snprintf(cmd, sizeof(cmd),
		 "cp %s/libsileadrun.so /data/local/tmp/sileadrun && "
		 "chmod 755 /data/local/tmp/sileadrun", libdir);
	if (su_run(cmd)) {
		slog("helper staging failed");
		env->ReleaseStringUTFChars(jlibdir, libdir);
		return NULL;
	}
	env->ReleaseStringUTFChars(jlibdir, libdir);

	snprintf(cmd, sizeof(cmd), "/data/local/tmp/sileadrun %s %s", raw,
		 logp);
	su_run(cmd);


	/* 3) collect the frame */
	fd = open(raw, O_RDONLY);
	if (fd >= 0) {
		uint8_t buf[FRAME_BYTES];
		ssize_t n = read(fd, buf, sizeof(buf));

		close(fd);
		if (n == FRAME_BYTES) {
			jbyteArray arr = env->NewByteArray(FRAME_BYTES);
			env->SetByteArrayRegion(arr, 0, FRAME_BYTES,
						(const jbyte *)buf);
			return arr;
		}
	}
	return read_via_su(env, raw, FRAME_BYTES);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_research_sileadpoc_NativeLib_lastLog(JNIEnv *env, jobject /* thiz */)
{
	FILE *p;
	char buf[sizeof(g_jlog)];
	size_t n;

	g_jlog[g_jlog_len] = 0;
	strcpy(buf, g_jlog);
	/* merge the helper-side log (written by the root process) */
	p = popen("su -c 'cat /data/local/tmp/silead-poc.log'", "r");
	if (p) {
		n = fread(buf + strlen(buf), 1,
			  sizeof(buf) - strlen(buf) - 1, p);
		pclose(p);
		buf[strlen(buf) + n] = 0;
	}
	return env->NewStringUTF(buf);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_research_sileadpoc_NativeLib_startLoop(JNIEnv *env,
						jobject /* thiz */,
						jstring jlibdir)
{
	const char *libdir = env->GetStringUTFChars(jlibdir, NULL);
	char cmd[1024];
	int r;

	snprintf(cmd, sizeof(cmd),
		 "kill $(pidof sileadrun) 2>/dev/null; sleep 0.3; "
		 "rm -f /data/local/tmp/sileadrun; "
		 "cp %s/libsileadrun.so /data/local/tmp/sileadrun && "
		 "chmod 755 /data/local/tmp/sileadrun && "
		 "(nohup /data/local/tmp/sileadrun "
		 "/data/local/tmp/silead-poc.raw "
		 "/data/local/tmp/silead-poc.log loop "
		 ">/dev/null 2>&1 &)", libdir);
	env->ReleaseStringUTFChars(jlibdir, libdir);
	r = su_run(cmd);
	slog("startLoop rc=%d", r);
	return r;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_research_sileadpoc_NativeLib_stopLoop(JNIEnv *env,
					       jobject /* thiz */)
{
	(void)env;
	return su_run("pkill -f sileadrun");
}

extern "C" JNIEXPORT jint JNICALL
Java_com_research_sileadpoc_NativeLib_trigger(JNIEnv *env,
					      jobject /* thiz */)
{
	(void)env;
	return su_run("touch /data/local/tmp/silead-poc.trig");
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_research_sileadpoc_NativeLib_readFrame(JNIEnv *env,
						jobject /* thiz */)
{
	static const char *raw = "/data/local/tmp/silead-poc.raw";
	uint8_t buf[FRAME_BYTES];
	int fd = open(raw, O_RDONLY);
	ssize_t n;

	if (fd < 0)
		return read_via_su(env, raw, FRAME_BYTES);
	n = read(fd, buf, sizeof(buf));
	close(fd);
	if (n == FRAME_BYTES) {
		jbyteArray arr = env->NewByteArray(FRAME_BYTES);
		env->SetByteArrayRegion(arr, 0, FRAME_BYTES, (const jbyte *)buf);
		return arr;
	}
	return NULL;
}

#endif /* SL_POC_STANDALONE */
