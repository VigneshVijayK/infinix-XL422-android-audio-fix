/* hdapoke: issue HDA codec verbs through the controller's Immediate Command
 * registers (mmap of /sys/bus/pci/devices/0000:00:1f.3/resource0), so no
 * /dev/snd/hwC0D0 and no CONFIG_SND_HDA_HWDEP is needed. x86_64 static.
 *
 *   hdapoke probe           read vendor/device id (GET_PARAM 0x00/0x02)
 *   hdapoke dump            hexdump 0x00..0x80 of the controller regs
 *   hdapoke state           read pin 0x1b config/ctl/amp + mixer + DAC
 *   hdapoke apply           route 0x1b to mixer 0x0d (Speaker DAC 0x03), unmute, set OUT
 *   hdapoke watch           apply, then keep re-applying if the codec is reset
 *   hdapoke verb NID VERB PARAM
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <errno.h>

static volatile uint8_t *M;

static inline uint32_t rd(uint32_t off) { return *(volatile uint32_t *)(M + off); }
static inline void wr(uint32_t off, uint32_t v) { *(volatile uint32_t *)(M + off) = v; }

static int ic(uint32_t cad, uint32_t nid, uint32_t verb, uint32_t param, uint32_t *resp)
{
	uint32_t cmd = (cad << 28) | (nid << 20) | (verb << 8) | param;

	/* clear a stale IRV (write 1 to it) and wait for the ICB to go idle */
	if (rd(0x68) & 2)
		wr(0x68, 2);
	for (int i = 0; i < 100000 && (rd(0x68) & 1); i++)
		;

	wr(0x60, cmd);
	wr(0x68, 1);
	for (int i = 0; i < 200000; i++) {
		uint32_t s = rd(0x68);
		if (s & 2) {
			*resp = rd(0x64);
			wr(0x68, 2);
			return 0;
		}
	}
	return -3;
}

#define PIN 0x1b
#define MIXER 0x0d
#define DAC 0x03

/* Amp payload bits (include/sound/hda_verbs.h):
 *   AC_AMP_SET_OUTPUT (1<<15), AC_AMP_SET_INPUT (1<<14),
 *   AC_AMP_SET_LEFT (1<<13), AC_AMP_SET_RIGHT (1<<12),
 *   AC_AMP_SET_INDEX_MASK (0xf<<8), AC_AMP_MUTE (1<<7)
 * A write without the LEFT/RIGHT bits is ignored by the codec. */
#define AMP_OUT_BOTH_UNMUTE (0x8000 | 0x1000 | 0x2000)  /* 0xb000 */
#define AMP_OUT_BOTH_MUTE   ((0x8000 | 0x1000 | 0x2000) | 0x80)  /* 0xb080 */
#define AMP_IN_BOTH_UNMUTE  (0x4000 | 0x1000 | 0x2000)  /* 0x7000 */
#define AMP_GET_OUT_LEFT    (0x8000 | 0x2000)
#define AMP_GET_OUT_RIGHT   (0x8000)

#define HP_PIN 0x21

/* headphone jack presence (pin sense bit 31) */
static int hp_present(void)
{
	uint32_t r = 0;
	if (ic(0, HP_PIN, 0xF09, 0, &r) < 0)
		return 0;
	return (r >> 31) & 1;
}

static void set_out_amp(uint32_t val)
{
	uint32_t r = 0;
	ic(0, PIN, 0x300, val, &r);
}

static int out_amp_muted(void)
{
	uint32_t l = 0, rt = 0;
	if (ic(0, PIN, 0xB00, AMP_GET_OUT_LEFT, &l) < 0)
		return -1;
	if (ic(0, PIN, 0xB00, AMP_GET_OUT_RIGHT, &rt) < 0)
		return -1;
	return (l & 0x80) || (rt & 0x80);
}

/* 0x1b -> connect select 1 (mixer 0x0d), unmute out amp, pin ctl OUT */
static int apply(void)
{
	uint32_t r = 0;
	int rc = 0;

	rc |= ic(0, PIN, 0x707, 0x40, &r);                  /* pin ctl: OUT */
	rc |= ic(0, PIN, 0x701, 1, &r);                     /* connect sel 1 = 0x0d */
	rc |= ic(0, MIXER, 0x300, AMP_IN_BOTH_UNMUTE, &r);  /* mixer in 0 (DAC 0x03) */
	set_out_amp(hp_present() ? AMP_OUT_BOTH_MUTE : AMP_OUT_BOTH_UNMUTE);
	return rc;
}

/* the output amp must be unmuted (headphones out) unless a jack is plugged */
static int healthy(void)
{
	uint32_t ctl = 0;
	int muted;

	if (ic(0, PIN, 0xF07, 0, &ctl) < 0)
		return 0;
	if (!(ctl & 0x40))
		return 0;
	muted = out_amp_muted();
	if (muted < 0)
		return 0;
	return muted == hp_present();
}

static void hexdump(uint32_t from, uint32_t to)
{
	for (uint32_t a = from; a < to; a += 16) {
		printf("%04x:", a);
		for (uint32_t i = 0; i < 16; i += 4)
			printf(" %08x", rd(a + i));
		printf("\n");
	}
}

static int map_regs(void)
{
	const char *path = "/sys/bus/pci/devices/0000:00:1f.3/resource0";
	int fd = open(path, O_RDWR | O_SYNC);
	if (fd < 0) { perror(path); return -1; }
	M = mmap(NULL, 0x4000, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (M == MAP_FAILED) { perror("mmap"); return -1; }
	return 0;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s probe|dump|state|apply|watch|verb NID VERB PARAM\n", argv[0]);
		return 2;
	}
	if (map_regs() < 0)
		return 1;

	if (!strcmp(argv[1], "dump")) {
		hexdump(0x00, 0x80);
		return 0;
	}
	if (!strcmp(argv[1], "probe")) {
		uint32_t r = 0;
		int rc = ic(0, 0, 0xF00, 0x00, &r);
		printf("GET_PARAM nid0 param0 rc=%d val=0x%08x\n", rc, r);
		rc = ic(0, 0, 0xF00, 0x02, &r);
		printf("GET_PARAM nid0 param2 rc=%d val=0x%08x\n", rc, r);
		return 0;
	}
	if (!strcmp(argv[1], "verb")) {
		if (argc < 5) return 2;
		uint32_t nid = strtoul(argv[2], 0, 0), v = strtoul(argv[3], 0, 0);
		uint32_t p = strtoul(argv[4], 0, 0), r = 0;
		int rc = ic(0, nid, v, p, &r);
		printf("nid=0x%x verb=0x%x param=0x%x rc=%d resp=0x%08x\n", nid, v, p, rc, r);
		return 0;
	}
	if (!strcmp(argv[1], "state")) {
		uint32_t r = 0;
		printf("== pin 0x%02x\n", PIN);
		ic(0, PIN, 0xF1C, 0, &r); printf("config default: 0x%08x\n", r);
		ic(0, PIN, 0xF07, 0, &r); printf("pin ctl: 0x%08x\n", r);
		ic(0, PIN, 0xF03, 0, &r); printf("connect sel: 0x%08x\n", r);
		ic(0, PIN, 0xB00, 0, &r); printf("amp out (raw): 0x%08x\n", r);
		printf("== mixer 0x%02x\n", MIXER);
		ic(0, MIXER, 0xB00, 0, &r); printf("amp in0 (raw): 0x%08x\n", r);
		printf("== DAC 0x%02x\n", DAC);
		ic(0, DAC, 0xB00, 0, &r); printf("amp out (raw): 0x%08x\n", r);
		ic(0, DAC, 0xF06, 0, &r); printf("converter fmt/stream: 0x%08x\n", r);
		return 0;
	}
	if (!strcmp(argv[1], "apply")) {
		int rc = apply();
		printf("apply rc=%d\n", rc);
		return rc ? 1 : 0;
	}
	if (!strcmp(argv[1], "watch")) {
		int n = 0, kmsg = open("/dev/kmsg", O_WRONLY);
		if (!healthy())
			apply();
		for (;;) {
			sleep(2);
			if (!healthy()) {
				apply();
				n++;
				if (kmsg >= 0)
					dprintf(kmsg, "infinix-hda-speaker: pin 0x1b re-applied (%d)\n", n);
				fprintf(stderr, "re-applied (%d)\n", n);
			}
		}
	}
	fprintf(stderr, "unknown command\n");
	return 2;
}
