/* tone: play a sine straight to /dev/snd/pcmC0D0p (no ALSA lib needed).
 *   tone [seconds] [freq_hz]                                              */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sound/asound.h>

#define FM(k) ((k) - SNDRV_PCM_HW_PARAM_FIRST_MASK)
#define FI(k) ((k) - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL)

static void mask_fix(struct snd_pcm_hw_params *p, int k, int bit)
{
	memset(&p->masks[FM(k)], 0, sizeof(struct snd_mask));
	p->masks[FM(k)].bits[bit / 32] = 1u << (bit % 32);
}

static void int_fix(struct snd_pcm_hw_params *p, int k, unsigned v)
{
	struct snd_interval *i = &p->intervals[FI(k)];
	i->min = i->max = v;
	i->integer = 1;
	i->empty = i->openmin = i->openmax = 0;
}

static void int_fix2(struct snd_pcm_hw_params *p, int k, unsigned a, unsigned b)
{
	struct snd_interval *i = &p->intervals[FI(k)];
	i->min = a; i->max = b;
	i->integer = 1;
	i->empty = i->openmin = i->openmax = 0;
}

int main(int argc, char **argv)
{
	int secs = argc > 1 ? atoi(argv[1]) : 3;
	int freq = argc > 2 ? atoi(argv[2]) : 1000;
	const unsigned rate = 48000, ch = 2, period = 1024, periods = 4;
	int fd = open("/dev/snd/pcmC0D0p", O_RDWR);
	if (fd < 0) { perror("open"); return 1; }

	struct snd_pcm_hw_params p;
	memset(&p, 0, sizeof p);
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 8; j++)
			p.masks[i].bits[j] = ~0u;
	for (int i = 0; i < 12; i++) { p.intervals[i].min = 0; p.intervals[i].max = ~0u; }
	p.rmask = ~0u;
	if (ioctl(fd, SNDRV_PCM_IOCTL_HW_REFINE, &p) < 0) { perror("REFINE"); return 1; }

	mask_fix(&p, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	mask_fix(&p, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
	mask_fix(&p, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
	int_fix(&p, SNDRV_PCM_HW_PARAM_CHANNELS, ch);
	int_fix(&p, SNDRV_PCM_HW_PARAM_RATE, rate);
	int_fix(&p, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, period);
	int_fix2(&p, SNDRV_PCM_HW_PARAM_PERIODS, periods, periods);
	int_fix2(&p, SNDRV_PCM_HW_PARAM_BUFFER_SIZE, period * periods, period * periods);
	p.rmask = ~0u;
	if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &p) < 0) { perror("HW_PARAMS"); return 1; }

	if (ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) { perror("PREPARE"); return 1; }

	int16_t buf[4096];
	unsigned total = rate * secs, fade = rate / 20;
	double ph = 0, step = 2.0 * M_PI * freq / rate;
	for (unsigned done = 0; done < total; ) {
		unsigned n = total - done > 2048 ? 2048 : total - done;
		for (unsigned i = 0; i < n; i++) {
			double amp = 0.35 * 32767.0;
			if (done + i < fade) amp *= (double)(done + i) / fade;
			if (total - (done + i) < fade) amp *= (double)(total - (done + i)) / fade;
			int16_t v = (int16_t)(amp * sin(ph));
			buf[2 * i] = buf[2 * i + 1] = v;
			ph += step;
		}
		struct snd_xferi x;
		x.buf = buf;
		x.frames = n;
		x.result = 0;
		if (ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) < 0) { perror("WRITEI"); return 1; }
		done += n;
	}
	if (ioctl(fd, SNDRV_PCM_IOCTL_DRAIN) < 0) perror("DRAIN");
	close(fd);
	return 0;
}
