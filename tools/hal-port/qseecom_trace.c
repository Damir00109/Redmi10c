/*
 * Trace wrapper for the vendor libQSEEComAPI.so (Android side).
 *
 * Put it as libQSEEComAPI.so in LD_LIBRARY_PATH; the Silead HAL's
 * dlopen("libQSEEComAPI.so") picks this one up.  Every call is logged
 * (command word, lengths, request/response first words) to
 * /data/local/tmp/qsee.log, then forwarded to the real vendor library
 * at /vendor/lib64/libQSEEComAPI.so.
 *
 * Build with the LOS bionic toolchain:
 *   clang --target=aarch64-linux-android36 -fPIC -shared -nostdlib ...
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define REALPATH "/vendor/lib64/libQSEEComAPI.so"
#define LOGPATH  "/data/local/tmp/qsee.log"

static void *g_real;
static int g_log = -1;

static void logf(const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0)
		write(g_log, buf, (size_t)n);
}

static void log_open(void)
{
	if (g_log >= 0)
		return;
	g_log = open(LOGPATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
	if (g_log < 0)
		g_log = 2;
}

static void *real_sym(const char *name)
{
	if (!g_real)
		g_real = dlopen(REALPATH, RTLD_NOW | RTLD_LOCAL);
	if (!g_real)
		return NULL;
	return dlsym(g_real, name);
}

struct qhandle {
	void *sb;
	uint32_t sb_size;
	uint32_t pad;
	int fd;
};

static void dump_req(const char *tag, void *h, void *buf, uint32_t len)
{
	uint32_t *w = buf;
	struct qhandle *qh = h;
	unsigned int i;

	log_open();
	logf("%s h=%p sb=%p/%u req(%u):", tag, h, qh ? qh->sb : NULL,
	     qh ? qh->sb_size : 0, len);
	for (i = 0; w && i < len / 4 && i < 16; i++)
		logf(" %08x", w[i]);
	logf("\n");
}

static void dump_rsp(const char *tag, void *buf, uint32_t len)
{
	uint32_t *w = buf;
	unsigned int i;

	log_open();
	logf("%s rsp(%u):", tag, len);
	for (i = 0; w && i < len / 4 && i < 16; i++)
		logf(" %08x", w[i]);
	logf("\n");
}

static void dump_data(const char *tag, int fd, uint32_t len)
{
	struct stat st;
	unsigned char *p;
	unsigned int i;

	log_open();
	if (fd < 0)
		return;
	if (fstat(fd, &st) || st.st_size <= 0)
		return;
	if (len == 0 || len > (uint32_t)st.st_size)
		len = (uint32_t)st.st_size;
	logf("%s data fd=%d size=%lld len=%u bytes:", tag, fd,
	     (long long)st.st_size, len);
	p = mmap(NULL, len, PROT_READ, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) {
		logf(" mmap failed\n");
		return;
	}
	for (i = 0; i < len && i < 32; i++)
		logf(" %02x", p[i]);
	logf(" ...");
	for (i = len > 32 ? len - 8 : 0; i < len; i++)
		logf(" %02x", p[i]);
	logf("\n");
	munmap(p, len);
}

__attribute__((visibility("default")))
int QSEECom_start_app(void **handle, const char *path, const char *app_name,
		      uint32_t sb_size)
{
	int (*fn)(void **, const char *, const char *, uint32_t);

	log_open();
	logf("start_app path=%s name=%s sb=%u\n", path ? path : "?",
	     app_name ? app_name : "?", sb_size);
	fn = real_sym("QSEECom_start_app");
	if (!fn) {
		logf("start_app: real symbol missing\n");
		return -1;
	}
	{
		int r = fn(handle, path, app_name, sb_size);
		struct qhandle *qh = handle ? *handle : NULL;

		logf("start_app -> %d h=%p sb=%p/%u fd=%d\n", r, handle ? *handle : NULL,
		     qh ? qh->sb : NULL, qh ? qh->sb_size : 0, qh ? qh->fd : -1);
		return r;
	}
}

__attribute__((visibility("default")))
int QSEECom_start_app_V2(void **handle, const char *path, const char *app_name,
			 uint32_t sb_size, uint32_t app_arch)
{
	int (*fn)(void **, const char *, const char *, uint32_t, uint32_t);

	log_open();
	fn = real_sym("QSEECom_start_app_V2");
	if (!fn) {
		fn = real_sym("QSEECom_start_app");
		if (fn)
			return ((int (*)(void **, const char *, const char *, uint32_t))fn)
				(handle, path, app_name, sb_size);
		return -1;
	}
	return fn(handle, path, app_name, sb_size, app_arch);
}

__attribute__((visibility("default")))
int QSEECom_shutdown_app(void **handle)
{
	int (*fn)(void **) = real_sym("QSEECom_shutdown_app");

	log_open();
	logf("shutdown_app\n");
	return fn ? fn(handle) : -1;
}

__attribute__((visibility("default")))
int QSEECom_send_cmd(void *handle, void *send_buf, uint32_t send_len,
		     void *rcv_buf, uint32_t rcv_len)
{
	int (*fn)(void *, void *, uint32_t, void *, uint32_t) =
		real_sym("QSEECom_send_cmd");
	int r;

	dump_req("send_cmd", handle, send_buf, send_len);
	r = fn ? fn(handle, send_buf, send_len, rcv_buf, rcv_len) : -1;
	dump_rsp("send_cmd", rcv_buf, rcv_len);
	logf("send_cmd -> %d\n", r);
	return r;
}

__attribute__((visibility("default")))
int QSEECom_send_modified_cmd(void *handle, void *send_buf, uint32_t send_len,
			      void *rcv_buf, uint32_t rcv_len, void *ihandle)
{
	int (*fn)(void *, void *, uint32_t, void *, uint32_t, void *) =
		real_sym("QSEECom_send_modified_cmd");
	int r;

	dump_req("send_mod", handle, send_buf, send_len);
	if (ihandle) {
		int dfd = *(int *)ihandle;

		log_open();
		logf("send_mod ihandle=%p fd=%d\n", ihandle, dfd);
		dump_data("send_mod", dfd, 0);
	}
	r = fn ? fn(handle, send_buf, send_len, rcv_buf, rcv_len, ihandle) : -1;
	dump_rsp("send_mod", rcv_buf, rcv_len);
	logf("send_mod -> %d\n", r);
	return r;
}

__attribute__((visibility("default")))
int QSEECom_send_modified_cmd_64(void *handle, void *send_buf,
				 uint32_t send_len, void *rcv_buf,
				 uint32_t rcv_len, void *ihandle)
{
	int (*fn)(void *, void *, uint32_t, void *, uint32_t, void *) =
		real_sym("QSEECom_send_modified_cmd_64");
	int r;

	dump_req("send_mod64", handle, send_buf, send_len);
	r = fn ? fn(handle, send_buf, send_len, rcv_buf, rcv_len, ihandle) : -1;
	dump_rsp("send_mod64", rcv_buf, rcv_len);
	logf("send_mod64 -> %d\n", r);
	return r;
}

__attribute__((visibility("default")))
int QSEECom_register_listener(void *handle, uint32_t listener_id, void *sb,
			      uint32_t sb_size)
{
	int (*fn)(void *, uint32_t, void *, uint32_t) =
		real_sym("QSEECom_register_listener");

	log_open();
	logf("register_listener id=%u\n", listener_id);
	return fn ? fn(handle, listener_id, sb, sb_size) : -1;
}

__attribute__((visibility("default")))
int QSEECom_unregister_listener(void *handle, uint32_t listener_id)
{
	int (*fn)(void *, uint32_t) = real_sym("QSEECom_unregister_listener");

	return fn ? fn(handle, listener_id) : -1;
}

__attribute__((visibility("default")))
int QSEECom_receive_req(void *handle, void *req_buf, uint32_t req_len,
			uint32_t *resp_len)
{
	int (*fn)(void *, void *, uint32_t, uint32_t *) =
		real_sym("QSEECom_receive_req");

	return fn ? fn(handle, req_buf, req_len, resp_len) : -1;
}

__attribute__((visibility("default")))
int QSEECom_send_resp(void *handle, void *resp_buf, uint32_t resp_len)
{
	int (*fn)(void *, void *, uint32_t) = real_sym("QSEECom_send_resp");

	return fn ? fn(handle, resp_buf, resp_len) : -1;
}

__attribute__((visibility("default")))
int QSEECom_set_bandwidth(void *handle, int high)
{
	int (*fn)(void *, int) = real_sym("QSEECom_set_bandwidth");

	return fn ? fn(handle, high) : 0;
}

__attribute__((visibility("default")))
int QSEECom_load_external_elf(void *handle, char *path, uint32_t len)
{
	int (*fn)(void *, char *, uint32_t) = real_sym("QSEECom_load_external_elf");

	return fn ? fn(handle, path, len) : 0;
}

__attribute__((visibility("default")))
int QSEECom_unload_external_elf(void *handle, uint32_t app_id)
{
	int (*fn)(void *, uint32_t) = real_sym("QSEECom_unload_external_elf");

	return fn ? fn(handle, app_id) : 0;
}

__attribute__((visibility("default")))
int QSEECom_app_load_query(void *handle, char *app_name, uint32_t *app_id)
{
	int (*fn)(void *, char *, uint32_t *) = real_sym("QSEECom_app_load_query");

	return fn ? fn(handle, app_name, app_id) : -1;
}

__attribute__((visibility("default")))
int QSEECom_get_app_info(void *handle, void *info)
{
	int (*fn)(void *, void *) = real_sym("QSEECom_get_app_info");

	return fn ? fn(handle, info) : -1;
}
