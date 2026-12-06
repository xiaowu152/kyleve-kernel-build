/* freestanding ARM init: dump kernel log ring buffer into HIDDEN partition.
 * no libc, raw syscalls, built with arm-eabi-gcc -nostdlib. */

typedef unsigned long u32;

#define SYS_exit      1
#define SYS_write     4
#define SYS_open      5
#define SYS_close     6
#define SYS_mknod     14
#define SYS_lseek     19
#define SYS_syslog    103
#define SYS_nanosleep 162

#define O_WRONLY 1
#define S_IFBLK  0060000
#define S_IFCHR  0020000

#define PART_MAJOR 179
#define PART_MINOR 18   /* mmcblk0p18 = HIDDEN */

static inline long sc(long n, long a, long b, long c)
{
	register long r0 asm("r0") = a;
	register long r1 asm("r1") = b;
	register long r2 asm("r2") = c;
	register long r7 asm("r7") = n;
	asm volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
	return r0;
}

static char logbuf[300 * 1024];
static char hdr[64];

static void nap(long ms)
{
	long ts[2];
	ts[0] = ms / 1000;
	ts[1] = (ms % 1000) * 1000000L;
	sc(SYS_nanosleep, (long)ts, 0, 0);
}

static int put(char *dst, const char *src, int at)
{
	while (*src)
		dst[at++] = *src++;
	return at;
}

static void dump(int round)
{
	int fd, i, n;

	sc(SYS_mknod, (long)"/dev/kb", S_IFBLK | 0600, (PART_MAJOR << 8) | PART_MINOR);

	n = (int)sc(SYS_syslog, 3, (long)logbuf, (long)sizeof(logbuf));
	if (n <= 0)
		return;

	i = put(hdr, "KYLEVE KLOG BEGIN round=", 0);
	hdr[i++] = '0' + (round % 10);
	hdr[i++] = 10;

	fd = (int)sc(SYS_open, (long)"/dev/kb", O_WRONLY, 0);
	if (fd < 0)
		fd = (int)sc(SYS_open, (long)"/dev/kb", O_WRONLY | 0100 /*O_CREAT*/, S_IFBLK | 0600);
	if (fd < 0)
		return;

	sc(SYS_lseek, fd, 0, 0);
	sc(SYS_write, fd, (long)hdr, i);
	sc(SYS_write, fd, (long)logbuf, n);
	sc(SYS_close, fd, 0, 0);
}

void _start(void)
{
	int r;

	/* let the kernel finish initcalls / let init-ish work settle */
	nap(1500);

	/* also expose /proc/partitions content by writing it after the log */
	for (r = 0; r < 12; r++) {
		dump(r);
		nap(1000);
	}

	for (;;)
		nap(60000);
}
