/*
 * Bionic test client for the vendor Silead fingerprint HAL.
 *
 * Calls silfp_finger_init(), installs a notify callback and starts a
 * single authentication attempt, then prints every notification the
 * HAL sends (authenticated/failed/enroll/acquired/error).
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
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
	static uint8_t buf[1024];
	int r, secs = 300, argi = 1;
	const char *mode = "auth", *path = NULL;

	if (argc > 1 && (!strcmp(argv[1], "enroll") ||
			 !strcmp(argv[1], "enrollauth"))) {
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
	if (!init || !set_cb || !auth) {
		printf("dlsym failed\n");
		return 2;
	}

	r = init();
	printf("init=%d\n", r);
	fflush(stdout);
	if (r)
		return 3;

	set_cb(notify_cb);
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
	if (!strcmp(mode, "enrollauth")) {
		int i;

		r = pre_enroll ? pre_enroll() : -1;
		printf("pre_enroll=%d\n", r);
		r = enroll ? enroll(buf, 0, secs) : -1;
		printf("enroll=%d (quick taps, up to %d s)\n", r, secs);
		fflush(stdout);
		for (i = 0; i < 45 && !enroll_done; i++)
			sleep(1);
		printf("enroll_wait_done=%d after %d s\n", enroll_done, i);
		fflush(stdout);
		if (post_enroll)
			post_enroll();
		memset(buf, 0, sizeof(buf));
		r = auth(buf, sizeof(buf));
		printf("auth=%d (same TA session, tap now)\n", r);
		secs = 150;
	} else if (!strcmp(mode, "enroll")) {
		r = pre_enroll ? pre_enroll() : -1;
		printf("pre_enroll=%d\n", r);
		r = enroll ? enroll(buf, 0, secs) : -1;
		printf("enroll=%d (touch/lift repeatedly, waiting %d s)\n", r, secs);
	} else {
		r = auth(buf, sizeof(buf));
		printf("auth=%d (waiting %d s for one finger)\n", r, secs);
	}
	fflush(stdout);

	sleep(secs);
	printf("done\n");
	return 0;
}
