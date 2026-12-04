#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#include <tinyalsa/asoundlib.h>

static struct pcm *pcm;
static void stop(int sig) { (void)sig; if (pcm) pcm_close(pcm); exit(0); }

int main(int argc, char **argv) {
	int card = argc > 1 ? atoi(argv[1]) : 0;
	int dev  = argc > 2 ? atoi(argv[2]) : 0;
	int secs = argc > 3 ? atoi(argv[3]) : 0;
	struct pcm_config cfg = {
		.channels = 1, .rate = 8000, .period_size = 160,
		.period_count = 2, .format = PCM_FORMAT_S16_LE,
	};
	short buf[160];
	long long sum = 0;
	int n = 0, frames = 0;

	signal(SIGINT, stop); signal(SIGTERM, stop);
	pcm = pcm_open(card, dev, PCM_IN, &cfg);
	if (!pcm_is_ready(pcm)) {
		fprintf(stderr, "uplink open failed: %s\n", pcm_get_error(pcm));
		return 1;
	}
	if (pcm_prepare(pcm) < 0) {
		fprintf(stderr, "uplink prepare failed: %s\n", pcm_get_error(pcm));
		return 1;
	}
	printf("uplink hw:%d,%d capture running\n", card, dev);
	fflush(stdout);
	while (secs == 0 || frames < secs * 8000 / 160) {
		if (pcm_read(pcm, buf, sizeof(buf)) < 0) {
			fprintf(stderr, "read failed: %s\n", pcm_get_error(pcm));
			break;
		}
		for (int i = 0; i < 160; i++) sum += buf[i] * buf[i];
		n += 160;
		frames++;
	}
	if (n)
		printf("mean square %.1f\n", (double)sum / n);
	stop(0);
	return 0;
}
