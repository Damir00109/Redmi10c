#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <tinyalsa/asoundlib.h>

static struct pcm *tx, *rx;

static void stop(int sig) {
	(void)sig;
	if (rx) pcm_close(rx);
	if (tx) pcm_close(tx);
	exit(0);
}

int main(int argc, char **argv) {
	int card = argc > 1 ? atoi(argv[1]) : 0;
	int dev  = argc > 2 ? atoi(argv[2]) : 4;
	int secs = argc > 3 ? atoi(argv[3]) : 0;
	struct pcm_config cfg = {
		.channels = 1,
		.rate = 8000,
		.period_size = 160,
		.period_count = 2,
		.format = PCM_FORMAT_S16_LE,
	};

	signal(SIGINT, stop);
	signal(SIGTERM, stop);

	tx = pcm_open(card, dev, PCM_IN, &cfg);
	rx = pcm_open(card, dev, PCM_OUT, &cfg);
	if (!pcm_is_ready(tx)) {
		fprintf(stderr, "tx open failed: %s\n", pcm_get_error(tx));
		return 1;
	}
	if (!pcm_is_ready(rx)) {
		fprintf(stderr, "rx open failed: %s\n", pcm_get_error(rx));
		return 1;
	}
	if (pcm_prepare(tx) < 0) {
		fprintf(stderr, "tx prepare failed: %s\n", pcm_get_error(tx));
		return 1;
	}
	if (pcm_prepare(rx) < 0) {
		fprintf(stderr, "rx prepare failed: %s\n", pcm_get_error(rx));
		return 1;
	}
	printf("voice PCM hw:%d,%d opened and prepared\n", card, dev);
	fflush(stdout);
	if (secs > 0) sleep(secs); else for (;;) sleep(60);
	stop(0);
	return 0;
}
