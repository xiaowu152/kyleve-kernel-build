/* freestanding ARM init: dump kernel log to userdata file + show it on screen.
 * no libc, raw syscalls. */

typedef unsigned long u32;

#define SYS_read      3
#define SYS_write     4
#define SYS_open      5
#define SYS_close     6
#define SYS_mknod     14
#define SYS_lseek     19
#define SYS_mount     21
#define SYS_mkdir     39
#define SYS_umount2   52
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
#define MS_RDONLY 1

#define SCR_W 480
#define SCR_H 800

static inline long sc(long n, long a, long b, long c)
{
	register long r0 asm("r0") = a;
	register long r1 asm("r1") = b;
	register long r2 asm("r2") = c;
	register long r7 asm("r7") = n;
	asm volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
	return r0;
}

static inline long sc5(long n, long a, long b, long c, long d, long e)
{
	register long r0 asm("r0") = a;
	register long r1 asm("r1") = b;
	register long r2 asm("r2") = c;
	register long r3 asm("r3") = d;
	register long r4 asm("r4") = e;
	register long r7 asm("r7") = n;
	asm volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r7) : "memory");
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

/* 5x7 font, bit4 = leftmost column */
static const unsigned char F[123][7] = {
	[' '] = {0, 0, 0, 0, 0, 0, 0},
	['!'] = {4, 4, 4, 4, 4, 0, 4},
	['#'] = {10, 10, 31, 10, 31, 10, 10},
	['%'] = {17, 2, 4, 8, 16, 17, 0},
	['('] = {2, 4, 8, 8, 8, 4, 2},
	[')'] = {8, 4, 2, 2, 2, 4, 8},
	['*'] = {0, 21, 14, 31, 14, 21, 0},
	['+'] = {0, 4, 4, 31, 4, 4, 0},
	[','] = {0, 0, 0, 0, 6, 4, 8},
	['-'] = {0, 0, 0, 31, 0, 0, 0},
	['.'] = {0, 0, 0, 0, 0, 12, 12},
	['/'] = {1, 2, 2, 4, 8, 8, 16},
	['0'] = {14, 17, 19, 21, 25, 17, 14},
	['1'] = {4, 12, 4, 4, 4, 4, 14},
	['2'] = {14, 17, 1, 6, 8, 16, 31},
	['3'] = {31, 2, 4, 2, 1, 17, 14},
	['4'] = {2, 6, 10, 18, 31, 2, 2},
	['5'] = {31, 16, 30, 1, 1, 17, 14},
	['6'] = {6, 8, 16, 30, 17, 17, 14},
	['7'] = {31, 1, 2, 4, 8, 8, 8},
	['8'] = {14, 17, 17, 14, 17, 17, 14},
	['9'] = {14, 17, 17, 15, 1, 2, 12},
	[':'] = {0, 12, 12, 0, 12, 12, 0},
	['<'] = {2, 4, 8, 16, 8, 4, 2},
	['='] = {0, 0, 31, 0, 31, 0, 0},
	['>'] = {8, 4, 2, 1, 2, 4, 8},
	['?'] = {14, 17, 1, 6, 4, 0, 4},
	['@'] = {14, 17, 23, 21, 23, 16, 14},
	['A'] = {14, 17, 17, 31, 17, 17, 17},
	['B'] = {30, 17, 17, 30, 17, 17, 30},
	['C'] = {14, 17, 16, 16, 16, 17, 14},
	['D'] = {30, 17, 17, 17, 17, 17, 30},
	['E'] = {31, 16, 16, 30, 16, 16, 31},
	['F'] = {31, 16, 16, 30, 16, 16, 16},
	['G'] = {14, 17, 16, 23, 17, 17, 15},
	['H'] = {17, 17, 17, 31, 17, 17, 17},
	['I'] = {31, 4, 4, 4, 4, 4, 31},
	['J'] = {7, 2, 2, 2, 2, 18, 12},
	['K'] = {17, 18, 20, 24, 20, 18, 17},
	['L'] = {16, 16, 16, 16, 16, 16, 31},
	['M'] = {17, 27, 21, 21, 17, 17, 17},
	['N'] = {17, 25, 21, 19, 17, 17, 17},
	['O'] = {14, 17, 17, 17, 17, 17, 14},
	['P'] = {30, 17, 17, 30, 16, 16, 16},
	['Q'] = {14, 17, 17, 17, 21, 18, 13},
	['R'] = {30, 17, 17, 30, 20, 18, 17},
	['S'] = {15, 16, 16, 14, 1, 1, 30},
	['T'] = {31, 4, 4, 4, 4, 4, 4},
	['U'] = {17, 17, 17, 17, 17, 17, 14},
	['V'] = {17, 17, 17, 17, 17, 10, 4},
	['W'] = {17, 17, 17, 21, 21, 21, 10},
	['X'] = {17, 17, 10, 4, 10, 17, 17},
	['Y'] = {17, 17, 10, 4, 4, 4, 4},
	['Z'] = {31, 1, 2, 4, 8, 16, 31},
	['['] = {14, 8, 8, 8, 8, 8, 14},
	[']'] = {14, 2, 2, 2, 2, 2, 14},
	['_'] = {0, 0, 0, 0, 0, 0, 31},
	['a'] = {0, 0, 14, 1, 15, 17, 15},
	['b'] = {0, 0, 22, 25, 17, 17, 30},
	['c'] = {0, 0, 14, 16, 16, 17, 14},
	['d'] = {0, 0, 13, 19, 17, 17, 15},
	['e'] = {0, 0, 14, 17, 31, 16, 14},
	['f'] = {6, 9, 8, 28, 8, 8, 8},
	['g'] = {0, 0, 15, 17, 15, 1, 14},
	['h'] = {0, 0, 22, 25, 17, 17, 17},
	['i'] = {4, 0, 12, 4, 4, 4, 14},
	['j'] = {2, 0, 6, 2, 2, 18, 12},
	['k'] = {0, 0, 18, 20, 24, 20, 18},
	['l'] = {12, 4, 4, 4, 4, 4, 14},
	['m'] = {0, 0, 26, 21, 21, 21, 21},
	['n'] = {0, 0, 22, 25, 17, 17, 17},
	['o'] = {0, 0, 14, 17, 17, 17, 14},
	['p'] = {0, 0, 30, 17, 30, 16, 16},
	['q'] = {0, 0, 13, 19, 15, 1, 1},
	['r'] = {0, 0, 22, 25, 16, 16, 16},
	['s'] = {0, 0, 14, 16, 14, 1, 30},
	['t'] = {8, 8, 28, 8, 8, 9, 6},
	['u'] = {0, 0, 17, 17, 17, 19, 13},
	['v'] = {0, 0, 17, 17, 17, 10, 4},
	['w'] = {0, 0, 17, 17, 21, 21, 10},
	['x'] = {0, 0, 17, 10, 4, 10, 17},
	['y'] = {0, 0, 17, 17, 15, 1, 14},
	['z'] = {0, 0, 31, 2, 4, 8, 31},
};

#define TXT_Y 250
#define LINE_H 20
#define CHAR_W 12
#define MAX_LINES 26
#define MAX_COLS 38

static void clear_text_area(void)
{
	int y;
	for (y = TXT_Y; y < SCR_H; y++) {
		clear_linebuf();
		emit_row(y);
	}
}

static int skip_prefix(const unsigned char *p, int n)
{
	int i = 0;
	if (n <= 0)
		return 0;
	if (p[0] == '[') {
		while (i < n && p[i] != ']')
			i++;
		if (i < n)
			i++;
	}
	while (i < n && p[i] == ' ')
		i++;
	if (i < n && p[i] == '<') {
		while (i < n && p[i] != '>')
			i++;
		if (i < n)
			i++;
	}
	while (i < n && p[i] == ' ')
		i++;
	return i;
}

static void draw_line(int line, const unsigned char *p, int n, unsigned int rgb)
{
	int ry, i, gx, sx;
	int y0 = TXT_Y + line * LINE_H;
	int st = skip_prefix(p, n);

	for (ry = 0; ry < LINE_H; ry++) {
		int gy = (ry - 3) >> 1;
		clear_linebuf();
		if (gy >= 0 && gy < 7) {
			for (i = st; i < n; i++) {
				int ch = (int)p[i];
				int x = 2 + (i - st) * CHAR_W;
				const unsigned char *g;
				if (x >= SCR_W - CHAR_W)
					break;
				if (ch < 32 || ch > 122)
					ch = '.';
				g = F[ch];
				for (gx = 0; gx < 5; gx++) {
					if (!((g[gy] >> (4 - gx)) & 1))
						continue;
					for (sx = 0; sx < 2; sx++) {
						pix(x + gx * 2 + sx, rgb);
						pix(x + gx * 2 + sx, rgb);
					}
				}
			}
		}
		if (y0 + ry < SCR_H)
			emit_row(y0 + ry);
	}
}

static void paint_bars(unsigned int b1, unsigned int b2)
{
	fill_rect(0, 0, SCR_W, 55, 0xff0000);
	fill_rect(0, 55, SCR_W, 110, 0x00ff00);
	fill_rect(0, 110, SCR_W, 165, 0x0000ff);
	fill_rect(0, 165, SCR_W, 220, b1);
	fill_rect(0, 220, 120, 250, b2);
	fill_rect(120, 220, 240, 250, b2);
	fill_rect(240, 220, 360, 250, b2);
	fill_rect(360, 220, SCR_W, 250, b2);
}

static int try_save(int n)
{
	int fd, r;

	sc(SYS_mknod, (long)"/dev/kb19", S_IFBLK | 0600, (179 << 8) | 19);
	sc(SYS_mkdir, (long)"/mnt", S_IFDIR | 0755);
	if (!mounted) {
		r = sc(SYS_mount, (long)"/dev/kb19", (long)"/mnt", (long)"ext4", 0, (long)0);
		if (r == 0)
			mounted = 1;
		else
			return -1;
	}
	fd = (int)sc(SYS_open, (long)"/mnt/klog.txt", O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return -2;
	sc(SYS_write, fd, (long)logbuf, n);
	sc(SYS_close, fd, 0, 0);
	return 0;
}

void _start(void)
{
	char tmp[64];
	int n, i, start, lines, round, sv = -99;
	unsigned char lb[MAX_COLS];

	sc(SYS_mknod, (long)"/dev/fb0", S_IFCHR | 0600, (29 << 8) | 0);
	n = readfile("/sys/class/graphics/fb0/bits_per_pixel", tmp, sizeof(tmp));
	if (n > 0) {
		bpp = atoi_s(tmp);
		if (bpp != 2 && bpp != 4)
			bpp = 2;
		stride = SCR_W * bpp;
	}
	fbfd = (int)sc(SYS_open, (long)"/dev/fb0", O_RDWR, 0);

	nap(300);
	paint_bars(0xffffff, 0x808080);

	for (round = 0; round < 60; round++) {
		nap(700);
		n = (int)sc(SYS_syslog, 3, (long)logbuf, (long)sizeof(logbuf));
		if (n <= 0)
			continue;

		if (round == 5 || round == 20 || round == 59)
			sv = try_save(n);

		start = n;
		lines = 0;
		while (start > 0 && lines <= MAX_LINES) {
			if (logbuf[start - 1] == 10)
				lines++;
			start--;
		}
		start++;

		clear_text_area();
		{
			int ln = 0, col = 0;
			for (i = start; i < n && ln < MAX_LINES; i++) {
				unsigned char c = logbuf[i];
				if (c == 10) {
					draw_line(ln++, lb, col, 0x00ff00);
					col = 0;
				} else if (col < MAX_COLS) {
					lb[col++] = c;
				}
			}
			if (col > 0 && ln < MAX_LINES)
				draw_line(ln, lb, col, 0x00ff00);
		}
	}

	/* status line at the very bottom */
	if (sv == 0)
		paint_bars(0x00ff00, 0x00c000);
	else
		paint_bars(0xff0000, 0xc00000);

	for (;;)
		nap(60000);
}
