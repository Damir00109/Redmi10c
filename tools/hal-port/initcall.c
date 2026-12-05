/* Minimal bionic client: dlopen the vendor HAL and call its init entry. */
#include <stdio.h>
#include <dlfcn.h>

int main(int argc, char **argv)
{
	void *h;
	int (*init)(void);
	int r;

	(void)argc;
	(void)argv;

	h = dlopen("libsl_fp_impl.so", RTLD_NOW);
	if (!h) {
		printf("dlopen failed: %s\n", dlerror());
		return 1;
	}
	init = (int (*)(void))dlsym(h, "silfp_finger_init");
	printf("init fn %p\n", init);
	if (!init)
		return 2;
	r = init();
	printf("silfp_finger_init() = %d\n", r);
	return 0;
}
