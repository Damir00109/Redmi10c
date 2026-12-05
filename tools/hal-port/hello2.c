/* Smoke test: dlopen the vendor HAL and resolve its init entry. */
#include <stdio.h>
#include <dlfcn.h>

int main(int argc, char **argv)
{
	void *h, *s;

	(void)argc;
	(void)argv;

	printf("hello bionic argc=%d\n", argc);
	h = dlopen("libsl_fp_impl.so", RTLD_NOW);
	if (!h) {
		printf("dlopen failed: %s\n", dlerror());
		return 1;
	}
	printf("dlopen libsl_fp_impl ok %p\n", h);
	s = dlsym(h, "silfp_finger_init");
	printf("silfp_finger_init %p\n", s);
	return 0;
}
