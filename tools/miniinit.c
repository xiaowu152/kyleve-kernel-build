/* freestanding ARM init v6: dump kernel ring buffer to a file inside userdata
 * (the /sdcard area) and show status bars on the framebuffer. no libc. */

#define SYS_read      3
#define SYS_write     4
#define SYS_open      5
#define SYS_close     6
#define SYS_mknod     14
#define SYS_lseek     19
#define SYS_mount     21
#define SYS_mkdir     39
#define SYS_syslog    103
#define SYS_nanosleep 162

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0100
#define O_TRUNC  01000
#define S_IFCHR  0020000
#define S_IFBLK  0060000
#define S_IFDIR  0040000

#define SCR_W 480
#define SCR_H 800

static inline long sc(long n, long a, long b, long c)
{
	register long r0 __asm__("r0") = a;
	register long r1 __asm__("r1") = b;
	register long r2 __asm__("r2") = c;
	register long r7 __asm__("r7") = n;
	__asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
	return r0;
}

static inline long sc5(long n, long a, long b, long c, long d, long e)
{
	register long r0 __asm__("r0") = a;
	register long r1 __asm__("r1") = b;
	register long r2 __asm__("r2") = c;
	register long r3 __asm__("r3") = d;
	register long r4 __asm__("r4") = e;
	register long r7 __asm__("r7") = n;
	__asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r7) : "memory");
	return r0;
}

static unsigned char logbuf[300 * 1024];
static unsigned char linebuf[SCR_W * 4];
static int fbfd = -1;
static int bpp = 2;
static int stride = SCR_W * 2;
static int mounted;

static void nap(long ms)
{
	long ts[2];
	ts[0] = ms / 1000;
	ts[1] = (ms % 1000) * 1000000L;
	sc(SYS_nanosleep, (long)ts, 0, 0);
}

static void pix(int x, unsigned int rgb)
{
	unsigned char *p;
	if (x < 0 || x >= SCR_W)
		return;
	p = linebuf + x * bpp;
	if (bpp == 2) {
		unsigned int r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
		unsigned short c = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
		p[0] = c & 0xff;
		p[1] = c >> 8;
	} else {
		p[0] = rgb & 0xff;
		p[1] = (rgb >> 8) & 0xff;
		p[2] = (rgb >> 16) & 0xff;
		p[3] = 0xff;
	}
}

static void clear_linebuf(void)
{
	int i;
	for (i = 0; i < stride; i++)
		linebuf[i] = 0;
}

static void emit_row(int y)
{
	if (fbfd < 0 || y < 0 || y >= SCR_H)
		return;
	sc(SYS_lseek, fbfd, (long)y * stride, 0);
	sc(SYS_write, fbfd, (long)linebuf, stride);
}

static void fill_rect(int x0, int y0, int x1, int y1, unsigned int rgb)
{
	int y, x;
	for (y = y0; y < y1 && y < SCR_H; y++) {
		for (x = x0; x < x1 && x < SCR_W; x++)
			pix(x, rgb);
		emit_row(y);
	}
}

static int readfile(const char *path, char *buf, int max)
{
	int fd = (int)sc(SYS_open, (long)path, O_RDONLY, 0);
	int n;
	if (fd < 0)
		return 0;
	n = (int)sc(SYS_read, fd, (long)buf, max - 1);
	sc(SYS_close, fd, 0, 0);
	if (n < 0)
		n = 0;
	buf[n] = 0;
	return n;
}

static int atoi_s(const char *s)
{
	int v = 0;
	while (*s >= '0' && *s <= '9')
		v = v * 10 + (*s++ - '0');
	return v;
}

static void bars(unsigned int a, unsigned int b)
{
	fill_rect(0, 0, SCR_W, 200, a);
	fill_rect(0, 200, SCR_W, 400, b);
	fill_rect(0, 400, SCR_W, 600, a);
	fill_rect(0, 600, SCR_W, 800, b);
}

static void status(int ok)
{
	if (ok)
		fill_rect(0, 750, SCR_W, 800, 0x00ff00);
	else
		fill_rect(0, 750, SCR_W, 800, 0xff0000);
}

static int write_at(const char *path, int n)
{
	int fd = (int)sc(SYS_open, (long)path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return -1;
	sc(SYS_write, fd, (long)logbuf, n);
	sc(SYS_close, fd, 0, 0);
	return 0;
}

static int save_log(int n)
{
	int r;

	sc(SYS_mknod, (long)"/dev/kb19", S_IFBLK | 0600, (179 << 8) | 19);
	sc(SYS_mkdir, (long)"/mnt", S_IFDIR | 0755, 0);

	if (!mounted) {
		r = sc5(SYS_mount, (long)"/dev/kb19", (long)"/mnt", (long)"ext4", 0, (long)0);
		if (r != 0)
			return -10;
		mounted = 1;
	}

	if (write_at("/mnt/media/0/klog.txt", n) == 0)
		return 1;
	if (write_at("/mnt/media/klog.txt", n) == 0)
		return 2;
	if (write_at("/mnt/klog.txt", n) == 0)
		return 3;
	return -20;
}

void _start(void)
{
	char tmp[64];
	int n, round, res = -99;

	sc(SYS_mknod, (long)"/dev/fb0", S_IFCHR | 0600, (29 << 8) | 0);
	n = readfile("/sys/class/graphics/fb0/bits_per_pixel", tmp, sizeof(tmp));
	if (n > 0) {
		bpp = atoi_s(tmp);
		if (bpp != 2 && bpp != 4)
			bpp = 2;
		stride = SCR_W * bpp;
	}
	fbfd = (int)sc(SYS_open, (long)"/dev/fb0", O_RDWR, 0);

	/* 4 horizontal bars: program alive, fb0 opened (white/black) */
	bars(0xffffff, 0x101010);

	for (round = 0; round < 45; round++) {
		nap(400);
		n = (int)sc(SYS_syslog, 3, (long)logbuf, (long)sizeof(logbuf));
		if (n <= 0) {
			res = -1;
			continue;
		}
		res = save_log(n);
		if (round & 1)
			bars(0xffffff, 0x101010);
		else
			bars(0xf0f0f0, 0x202020);
		nap(400);
	}

	status(res > 0);

	for (;;)
		nap(60000);
}
