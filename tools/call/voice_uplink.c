#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#include <tinyalsa/asoundlib.h>

/*
 * Keep the mic's AFE port (TX_CODEC_DMA_TX_3) running for the length of a
 * call.  SM6225/SM7150 keep the far end silent otherwise.  The rate must
 * match q6cvp's endpoint format (sample_rate, 48000 by default), not the
 * 8 kHz of the hostless voice PCM.
 *
 *   voice_uplink <card> <dev> [seconds] [rate]
 */

static struct pcm *pcm;
static void stop(int sig) { (void)sig; if (pcm) pcm_close(pcm); exit(0); }

int main(int argc, char **argv) {
	int card = argc > 1 ? atoi(argv[1]) : 0;
	int dev  = argc > 2 ? atoi(argv[2]) : 0;
	int secs = argc > 3 ? atoi(argv[3]) : 0;
	int rate = argc > 4 ? atoi(argv[4]) : 48000;
	int period = rate / 100;	/* 10 ms */
	struct pcm_config cfg = {
		.channels = 1, .rate = rate, .period_size = period,
		.period_count = 2, .format = PCM_FORMAT_S16_LE,
	};
	short *buf;
	long long sum = 0;
	int n = 0, frames = 0;

	if (rate <= 0 || period <= 0)
		return 2;

	buf = calloc(period, sizeof(*buf));
	if (!buf)
		return 2;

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
	printf("uplink hw:%d,%d capture running @ %d Hz\n", card, dev, rate);
	fflush(stdout);
	while (secs == 0 || frames < secs * rate / period) {
		if (pcm_read(pcm, buf, period * sizeof(*buf)) < 0) {
			fprintf(stderr, "read failed: %s\n", pcm_get_error(pcm));
			break;
		}
		for (int i = 0; i < period; i++) sum += buf[i] * buf[i];
		n += period;
		frames++;
	}
	if (n)
		printf("mean square %.1f\n", (double)sum / n);
	stop(0);
	return 0;
}
