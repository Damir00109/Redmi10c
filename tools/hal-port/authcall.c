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

static void notify_cb(void *p)
{
	const struct silfp_notice *n = p;
	unsigned int i;

	printf("NOTIFY type=%u(%s) param=%u result=%u data=",
	       n->type, type_name(n->type), n->param, n->result);
	for (i = 0; i < 32; i++)
		printf("%02x", n->data[i]);
	printf("\n");
	fflush(stdout);
}

int main(int argc, char **argv)
{
	void *h;
	int (*init)(void);
	void (*set_cb)(void *);
	int (*auth)(void *, uint32_t);
	int (*set_grp)(uint32_t, const char *);
	static uint8_t buf[1024];
	int r, secs = 300;

	if (argc > 1) {
		const char *p = argv[1];

		secs = 0;
		while (*p >= '0' && *p <= '9')
			secs = secs * 10 + (*p++ - '0');
	}

	h = dlopen("libsl_fp_impl.so", RTLD_NOW);
	if (!h) {
		printf("dlopen: %s\n", dlerror());
		return 1;
	}
	init = (void *)dlsym(h, "silfp_finger_init");
	set_cb = (void *)dlsym(h, "silfp_finger_set_notify_callback");
	auth = (void *)dlsym(h, "silfp_finger_authenticate");
	set_grp = (void *)dlsym(h, "silfp_finger_set_active_group");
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
	if (argc > 2) {
		r = set_grp(0, argv[2]);
		printf("set_active_group(%s) = %d\n", argv[2], r);
		fflush(stdout);
	}
	memset(buf, 0, sizeof(buf));
	r = auth(buf, sizeof(buf));
	printf("auth=%d (waiting %d s for one finger)\n", r, secs);
	fflush(stdout);

	sleep(secs);
	printf("done\n");
	return 0;
}
