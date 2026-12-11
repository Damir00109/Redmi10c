#include <stdbool.h>
/*
 * Minimal bionic libQSEEComAPI replacement for the vendor Silead HAL.
 *
 * The HAL dlopen()s this library from qsee_open_handle
 * (libsl_fp_impl.so @0x457f0) and uses the public QSEECom API.  We
 * implement it on top of the mainline /dev/qseecom-fp chardev:
 *  - start_app:   build the .mdt/.b* image and QSEECOM_FP_IOCTL_LOAD
 *  - send_cmd:    QSEECOM_FP_IOCTL_SEND
 *  - send_modified_cmd(_64): map the ION/memfd buffer, SEND_MOD
 *
 * struct QSEECom_handle layout (40 bytes, from vendor libQSEEComAPI):
 *   +0 sb_vaddr, +8 sb_size, +16 fd, +28 version
 */
#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- /dev/qseecom-fp UAPI (copied from drivers/misc/qseecom_fp.c) ---- */
struct fp_load_req {
	uint32_t name_len;
	uint32_t img_len;
	uint64_t name_ptr;
	uint64_t img_ptr;
	uint32_t app_id;
	uint32_t reserved;
};

struct fp_send_req {
	uint32_t app_id;
	uint32_t req_len;
	uint32_t rsp_len;
	uint32_t reserved;
	uint64_t req_ptr;
	uint64_t rsp_ptr;
};

struct fp_send_mod_req {
	uint32_t app_id;
	uint32_t req_len;
	uint32_t rsp_len;
	uint32_t data_len;
	uint32_t phys_offset;
	uint32_t rsp_offset;
	uint64_t req_ptr;
	uint64_t rsp_ptr;
	uint64_t data_ptr;
};

struct fp_query_req {
	uint32_t name_len;
	uint32_t app_id;
	uint64_t name_ptr;
};

#define FP_LOAD		_IOWR(0xf5, 1, struct fp_load_req)
#define FP_QUERY	_IOWR(0xf5, 6, struct fp_query_req)
#define FP_SEND		_IOWR(0xf5, 2, struct fp_send_req)
#define FP_SEND_MOD	_IOWR(0xf5, 3, struct fp_send_mod_req)
#define FP_UNLOAD	_IOW(0xf5, 4, struct fp_load_req)

struct QSEECom_handle {
	void *sb_vaddr;		/* +0 */
	uint32_t sb_size;	/* +8 */
	uint32_t pad0;
	int fd;			/* +16 */
	uint32_t pad1;
	uint32_t pad2;
	uint32_t version;	/* +28 */
	void *extra;		/* +32 */
	/* Our own extension: each handle owns its TA instance. */
	uint32_t app_id;
};

static int g_fp_fd = -1;
static uint32_t g_app_id;
static char g_app_name[64];

static uint32_t read_last_id(void)
{
	FILE *f = fopen("/tmp/qseecom-shim.app_id", "r");
	char buf[32];
	unsigned int id = 0;

	if (f) {
		char *q;

		if (fgets(buf, sizeof(buf), f)) {
			for (q = buf; *q >= '0' && *q <= '9'; q++)
				id = id * 10 + (unsigned int)(*q - '0');
		}
		fclose(f);
	}
	return id;
}

static void write_last_id(uint32_t id)
{
	FILE *f = fopen("/tmp/qseecom-shim.app_id", "w");

	if (f) {
		fprintf(f, "%u\n", id);
		fclose(f);
	}
}

static void *read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	long sz;
	void *buf;

	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) || (sz = ftell(f)) < 0 ||
	    fseek(f, 0, SEEK_SET)) {
		fclose(f);
		return NULL;
	}
	buf = malloc(sz);
	if (!buf || fread(buf, 1, sz, f) != (size_t)sz) {
		free(buf);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*len = sz;
	return buf;
}

/*
 * Build the TA image the way this TZ accepts it: the full .mdt at
 * offset 0 (manifest + ELF header), then every .bNN blob at its
 * program-header p_offset.  The vendor qseecom APP_START "mdt_len +
 * appended blobs" layout is rejected here with -EINVAL; qcom_scm
 * passes mdt_len = 0 for the flat layout.
 */
static int build_ta(const char *dir, const char *name, void **imgp,
		    size_t *lenp)
{
	char path[512];
	uint8_t *mdt, *img;
	size_t mdt_len = 0, img_len = 0, seg_len;
	int i, phnum, phentsize, elfclass;
	uint64_t phoff;

	snprintf(path, sizeof(path), "%s/%s.mdt", dir, name);
	mdt = read_file(path, &mdt_len);
	if (!mdt)
		return -1;
	elfclass = mdt[EI_CLASS];
	if (elfclass != ELFCLASS32 && elfclass != ELFCLASS64) {
		free(mdt);
		return -1;
	}
	if (elfclass == ELFCLASS64) {
		Elf64_Ehdr *eh = (Elf64_Ehdr *)mdt;

		phoff = eh->e_phoff;
		phentsize = eh->e_phentsize;
		phnum = eh->e_phnum;
	} else {
		Elf32_Ehdr *eh = (Elf32_Ehdr *)mdt;

		phoff = eh->e_phoff;
		phentsize = eh->e_phentsize;
		phnum = eh->e_phnum;
	}

	img_len = mdt_len;
	for (i = 0; i < phnum; i++) {
		uint64_t off, fsz;

		if (elfclass == ELFCLASS64) {
			Elf64_Phdr *ph = (Elf64_Phdr *)(mdt + phoff + i * phentsize);

			off = ph->p_offset;
			fsz = ph->p_filesz;
		} else {
			Elf32_Phdr *ph = (Elf32_Phdr *)(mdt + phoff + i * phentsize);

			off = ph->p_offset;
			fsz = ph->p_filesz;
		}
		if (off + fsz > img_len)
			img_len = off + fsz;
	}
	img = calloc(1, img_len);
	if (!img) {
		free(mdt);
		return -1;
	}
	/* Full .mdt at offset 0 (manifest lives there), then segments at p_offset. */
	memcpy(img, mdt, mdt_len);
	for (i = 0; i < phnum; i++) {
		uint64_t off, fsz;
		void *seg;
		size_t n;

		if (elfclass == ELFCLASS64) {
			Elf64_Phdr *ph = (Elf64_Phdr *)(mdt + phoff + i * phentsize);

			off = ph->p_offset;
			fsz = ph->p_filesz;
		} else {
			Elf32_Phdr *ph = (Elf32_Phdr *)(mdt + phoff + i * phentsize);

			off = ph->p_offset;
			fsz = ph->p_filesz;
		}
		snprintf(path, sizeof(path), "%s/%s.b%02d", dir, name, i);
		seg = read_file(path, &seg_len);
		if (!seg) {
			fprintf(stderr, "qseecom-shim: missing %s\n", path);
			free(img);
			free(mdt);
			return -1;
		}
		n = seg_len < fsz ? seg_len : fsz;
		memcpy(img + off, seg, n);
		free(seg);
	}
	free(mdt);
	*imgp = img;
	*lenp = img_len;
	return 0;
}

static int open_fp(void)
{
	struct fp_load_req req;

	if (g_fp_fd >= 0)
		return 0;
	g_fp_fd = open("/dev/qseecom-fp", O_RDWR);
	if (g_fp_fd < 0) {
		fprintf(stderr, "qseecom-shim: /dev/qseecom-fp open failed\n");
		return -1;
	}
	/* Drop a stale instance from a previous run. */
	memset(&req, 0, sizeof(req));
	ioctl(g_fp_fd, FP_UNLOAD, &req);
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_start_app(struct QSEECom_handle **handle, const char *path,
		      const char *app_name, uint32_t sb_size)
{
	struct fp_load_req req;
	struct QSEECom_handle *h;
	void *img = NULL;
	size_t img_len = 0;
	int ret;

	fprintf(stderr, "qseecom-shim: start_app path=%s name=%s sb=%u\n",
		path ? path : "(null)", app_name ? app_name : "(null)",
		sb_size);
	if (!handle || !path || !app_name)
		return -1;
	if (open_fp())
		return -1;

	if (build_ta(path, app_name, &img, &img_len)) {
		/*
		 * No .mdt on the AP: try an already-loaded (built-in) TEE
		 * app, e.g. keymaster64/keymaster.  APP_LOOKUP returns the
		 * TZ app id; SEND commands can then target it directly.
		 */
		struct fp_query_req q = {};

		q.name_len = strlen(app_name);
		q.name_ptr = (uint64_t)(uintptr_t)app_name;
		if (ioctl(g_fp_fd, FP_QUERY, &q)) {
			fprintf(stderr,
				"qseecom-shim: no mdt and APP_LOOKUP failed\n");
			return -1;
		}
		g_app_id = q.app_id;
		fprintf(stderr, "qseecom-shim: built-in app %s id=%u\n",
			app_name, g_app_id);
	} else {
		memset(&req, 0, sizeof(req));
		req.name_len = strlen(app_name);
		req.img_len = (uint32_t)img_len;
		req.reserved = 0;
		req.name_ptr = (uint64_t)(uintptr_t)app_name;
		req.img_ptr = (uint64_t)(uintptr_t)img;
		/* Shut down our own previous instance first (app_id file). */
		{
			uint32_t last = read_last_id();

			if (last) {
				struct fp_load_req u;

				memset(&u, 0, sizeof(u));
				u.name_len = strlen(app_name);
				u.name_ptr = (uint64_t)(uintptr_t)app_name;
				u.app_id = last;
				ioctl(g_fp_fd, FP_UNLOAD, &u);
			}
		}
		ret = ioctl(g_fp_fd, FP_LOAD, &req);
		if (ret) {
			/* A previous run may have left the TA loaded under
			 * another app_id; APP_START then returns -22. */
			uint32_t id;

			for (id = 2; id < 1024 && ret; id++) {
				struct fp_load_req u;

				memset(&u, 0, sizeof(u));
				u.name_len = strlen(app_name);
				u.name_ptr = (uint64_t)(uintptr_t)app_name;
				u.app_id = id;
				if (!ioctl(g_fp_fd, FP_UNLOAD, &u))
					ret = ioctl(g_fp_fd, FP_LOAD, &req);
			}
		}
		free(img);
		if (ret) {
			fprintf(stderr,
				"qseecom-shim: LOAD failed (after stale unload)\n");
			return -1;
		}
		g_app_id = req.app_id;
	}

	write_last_id(g_app_id);
	strncpy(g_app_name, app_name, sizeof(g_app_name) - 1);

	h = calloc(1, sizeof(*h));
	if (!h)
		return -1;
	/*
	 * Vendor libQSEEComAPI: __QSEECom_get_handle() keeps
	 * sb_size = requested + 0x80 for TZ version >= 0x14, while the
	 * kernel maps a page-rounded buffer.  The HAL relies on the
	 * extra room (it keeps its response at sb + 0x500).
	 */
	{
		uint32_t req_sb = sb_size ? sb_size : 0x400;
		uint32_t mapped = (req_sb + 0x80 + 0xfff) & ~0xfffU;

		h->sb_vaddr = calloc(1, mapped);
		h->sb_size = req_sb + 0x80;
	}
	if (!h->sb_vaddr) {
		free(h);
		return -1;
	}
	h->fd = g_fp_fd;
	h->version = 0x14;
	h->app_id = g_app_id;
	*handle = h;
	fprintf(stderr, "qseecom-shim: app_id=%u sb=%p size=%u\n",
		g_app_id, h->sb_vaddr, h->sb_size);
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_start_app_V2(struct QSEECom_handle **handle, const char *path,
			 const char *app_name, uint32_t sb_size,
			 uint32_t app_arch)
{
	(void)app_arch;
	return QSEECom_start_app(handle, path, app_name, sb_size);
}

/*
 * Vendor libQSEEComAPI zeroes the shared buffer after a command, but
 * skips it when the response buffer lies inside sb: the caller reads
 * the TA response from there (keymaster_get uses sb + 0x40).
 */
static void zero_sb_unless_rcv(struct QSEECom_handle *handle, void *rcv)
{
	uintptr_t a, b, r;

	if (!handle || !handle->sb_vaddr || !handle->sb_size)
		return;
	a = (uintptr_t)handle->sb_vaddr;
	b = a + handle->sb_size;
	r = (uintptr_t)rcv;
	if (rcv && r >= a && r < b)
		return;
	memset(handle->sb_vaddr, 0, handle->sb_size);
}

__attribute__((visibility("default")))
int QSEECom_shutdown_app(struct QSEECom_handle **handle)
{
	if (handle && *handle) {
		free((*handle)->sb_vaddr);
		free(*handle);
		*handle = NULL;
	}
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_send_cmd(struct QSEECom_handle *handle, void *send_buf,
		     uint32_t send_len, void *rcv_buf, uint32_t rcv_len)
{
	struct fp_send_req req;

	fprintf(stderr, "qseecom-shim: SEND cmd=0x%x slen=%u rlen=%u app=%u\n",
		send_buf ? ((uint32_t *)send_buf)[0] : 0, send_len, rcv_len,
		handle ? handle->app_id : g_app_id);
	if (send_buf) {
		uint32_t *q = send_buf;

		fprintf(stderr,
			"  req=%08x %08x %08x %08x %08x %08x %08x %08x\n",
			q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7]);
	}
	memset(&req, 0, sizeof(req));
	req.app_id = handle ? handle->app_id : g_app_id;
	req.req_len = send_len;
	req.rsp_len = rcv_len;
	req.req_ptr = (uint64_t)(uintptr_t)send_buf;
	req.rsp_ptr = (uint64_t)(uintptr_t)rcv_buf;
	if (ioctl(g_fp_fd, FP_SEND, &req)) {
		fprintf(stderr, "qseecom-shim: SEND failed\n");
		return -1;
	}
	fprintf(stderr, "  rsp=%08x %08x %08x %08x %08x %08x %08x %08x\n",
		rcv_buf ? ((uint32_t *)rcv_buf)[0] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[1] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[2] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[3] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[4] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[5] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[6] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[7] : 0);
	zero_sb_unless_rcv(handle, rcv_buf);
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_send_modified_cmd(struct QSEECom_handle *handle, void *send_buf,
			      uint32_t send_len, void *rcv_buf,
			      uint32_t rcv_len, void *ihandle)
{
	struct fp_send_mod_req req;
	uint32_t dlen = 0;
	void *data = NULL;
	int fd = -1;

	if (send_buf)
		dlen = ((uint32_t *)send_buf)[3];	/* fallback only */
	if (ihandle) {
		/* The HAL passes an ion handle/struct; try fd at +0. */
		fd = *(int *)ihandle;
	}
	if (fd >= 0) {
		/*
		 * Vendor QSEECom_send_modified_cmd has no data-length
		 * argument: the kernel maps the ION/dma-buf and uses its
		 * size.  Take the length from the fd, not from the request
		 * (send_buf[3] is a command field, e.g. the template id for
		 * 0x1c, and used to truncate 93 KB templates to 2 bytes).
		 */
		struct stat st;

		if (!fstat(fd, &st) && st.st_size > 0)
			dlen = (uint32_t)st.st_size;
	}
	fprintf(stderr,
		"qseecom-shim: SEND_MOD cmd=0x%x slen=%u rlen=%u dlen=%u "
		"ih=%p fd=%d\n",
		send_buf ? ((uint32_t *)send_buf)[0] : 0, send_len, rcv_len,
		dlen, ihandle, fd);
	if (send_buf) {
		uint32_t *q = send_buf;

		fprintf(stderr,
			"  req=%08x %08x %08x %08x %08x %08x %08x %08x\n",
			q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7]);
	}
	if (dlen && fd >= 0) {
		data = mmap(NULL, dlen, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (data == MAP_FAILED) {
			fprintf(stderr, "qseecom-shim: mmap data failed\n");
			data = NULL;
		}
	}
	if (data && dlen >= 4) {
		uint32_t *dd = data;

		fprintf(stderr, "  data=%08x %08x %08x %08x %08x %08x %08x %08x\n",
			dd[0], dd[1], dd[2], dd[3], dd[4], dd[5], dd[6], dd[7]);
	}
	memset(&req, 0, sizeof(req));
	req.app_id = handle ? handle->app_id : g_app_id;
	req.req_len = send_len;
	req.rsp_len = rcv_len;
	req.data_len = dlen;
	req.phys_offset = 4;
	req.rsp_offset = 0;
	req.req_ptr = (uint64_t)(uintptr_t)send_buf;
	req.rsp_ptr = (uint64_t)(uintptr_t)rcv_buf;
	req.data_ptr = (uint64_t)(uintptr_t)data;
	if (ioctl(g_fp_fd, FP_SEND_MOD, &req)) {
		fprintf(stderr, "qseecom-shim: SEND_MOD failed\n");
		if (data)
			munmap(data, dlen);
		return -1;
	}
	fprintf(stderr, "  rsp=%08x %08x %08x %08x %08x %08x %08x %08x\n",
		rcv_buf ? ((uint32_t *)rcv_buf)[0] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[1] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[2] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[3] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[4] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[5] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[6] : 0,
		rcv_buf ? ((uint32_t *)rcv_buf)[7] : 0);
	fprintf(stderr, "  sb=%08x %08x %08x %08x %08x %08x %08x %08x\n",
		send_buf ? ((uint32_t *)send_buf)[0] : 0,
		send_buf ? ((uint32_t *)send_buf)[1] : 0,
		send_buf ? ((uint32_t *)send_buf)[2] : 0,
		send_buf ? ((uint32_t *)send_buf)[3] : 0,
		send_buf ? ((uint32_t *)send_buf)[4] : 0,
		send_buf ? ((uint32_t *)send_buf)[5] : 0,
		send_buf ? ((uint32_t *)send_buf)[6] : 0,
		send_buf ? ((uint32_t *)send_buf)[7] : 0);
	if (data)
		munmap(data, dlen);
	zero_sb_unless_rcv(handle, rcv_buf);
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_send_modified_cmd_64(struct QSEECom_handle *handle, void *send_buf,
				 uint32_t send_len, void *rcv_buf,
				 uint32_t rcv_len, void *ihandle)
{
	return QSEECom_send_modified_cmd(handle, send_buf, send_len, rcv_buf,
					 rcv_len, ihandle);
}

__attribute__((visibility("default")))
int QSEECom_register_listener(struct QSEECom_handle *handle,
			      uint32_t listener_id, void *sb, uint32_t sb_size)
{
	(void)handle;
	(void)listener_id;
	(void)sb;
	(void)sb_size;
	fprintf(stderr, "qseecom-shim: register_listener id=%u (stub)\n",
		listener_id);
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_unregister_listener(struct QSEECom_handle *handle,
				uint32_t listener_id)
{
	(void)handle;
	(void)listener_id;
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_receive_req(struct QSEECom_handle *handle, void *req_buf,
			uint32_t req_len, uint32_t *resp_len)
{
	(void)handle;
	(void)req_buf;
	(void)req_len;
	if (resp_len)
		*resp_len = 0;
	return -1;
}

__attribute__((visibility("default")))
int QSEECom_send_resp(struct QSEECom_handle *handle, void *resp_buf,
		      uint32_t resp_len)
{
	(void)handle;
	(void)resp_buf;
	(void)resp_len;
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_set_bandwidth(struct QSEECom_handle *handle, bool high)
{
	(void)handle;
	(void)high;
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_load_external_elf(struct QSEECom_handle *handle, char *path,
			      uint32_t len)
{
	(void)handle;
	(void)path;
	(void)len;
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_unload_external_elf(struct QSEECom_handle *handle,
				uint32_t app_id)
{
	(void)handle;
	(void)app_id;
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_app_load_query(struct QSEECom_handle *handle, char *app_name,
			   uint32_t *app_id)
{
	(void)handle;
	(void)app_name;
	if (app_id)
		*app_id = handle ? handle->app_id : g_app_id;
	return 0;
}

__attribute__((visibility("default")))
int QSEECom_get_app_info(struct QSEECom_handle *handle, void *info)
{
	(void)handle;
	(void)info;
	return 0;
}
