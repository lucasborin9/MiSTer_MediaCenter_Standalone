// MiSTer MediaCenter Standalone: the player's link with MMC_Core, the normal
// core loaded by the official Main (build: make mediacenter_core, which sets
// MC_CORE_LINK). Included by mediacenter.c.
//
// With the menu core the player sends fb_cmd3 commands to the
// MiSTer_MediaCenter Main through /dev/MiSTer_cmd, and the Main sets the
// Linux frame buffer and passes the settings to the core. The official Main
// knows nothing of them, so here the player does the Main's part itself:
// cl_cmd() takes the same commands, sets the Linux frame buffer
// (/sys/module/MiSTer_fb/parameters/mode, as the Main does) and writes the
// settings into the core's control block in DDR (fpga/menu/rtl/mc_ctl.sv has
// the layout). The core answers there with the controller, the keyboard and
// the 15 kHz mode it produces; cl_input() turns the first two into keys,
// cl_poll() writes the third to /tmp/mediacenter_crt as the Main did.

#include <linux/fb.h>
#include <linux/cdrom.h>

#define CL_BASE      0x23D00000UL
#define CL_MAGIC_IN  0x4D4D4331u   // "MMC1", from the player
#define CL_MAGIC_OUT 0x4D4D4343u   // "MMCC", from the core
#define CL_FB_SIZE   (1920 * 1080 * 4 - 4096) // room for the pages (video.cpp)
#define CL_PAGES     3

static volatile uint32_t *cl_w;    // the control block, 32 words
static int cl_devmem = -1;
static uint32_t cl_seq;

// the state the Main kept (video.cpp, fb_cmd3)
static unsigned long cl_phys;      // physical address of the Linux frame buffer
static uint32_t cl_fmt;            // [5:0] scaler format
static int cl_wd, cl_ht, cl_stride, cl_pages = 1, cl_page;
static uint32_t cl_len;            // bytes of a page
static int cl_on, cl_fields, cl_aw, cl_ah, cl_fit;
static int cl_adj[4], cl_mode, cl_flt, cl_pal;
static int cl_def_w = 1280, cl_def_h = 720;

#define CL_FMT_565  0x04
#define CL_FMT_8888 0x06
#define CL_FMT_RxB  0x10
#define CL_FMT_YUV  0x20

// The picture's shape on the 15 kHz output (a 4:3 screen), from its display
// aspect: video.cpp's mc_crt_shape(), the same numbers.
static void cl_shape(uint32_t *ratio, int *pillar, int *crop, int *wide)
{
	int64_t a3 = (int64_t)cl_aw * 3, h4 = (int64_t)cl_ah * 4;
	*ratio = 0;
	*pillar = *crop = *wide = 0;
	if (cl_aw > 0 && cl_ah > 0 && cl_fit != 1)
	{
		if (a3 * 100 > h4 * 101)
		{
			if (cl_fit == 2)
			{
				*ratio = (uint32_t)(a3 * 360 / h4);
				*crop = 1;
			}
			else
			{
				*ratio = (uint32_t)(h4 * 1024 / a3);
				*wide = cl_aw * 2 > cl_ah * 3;
			}
		}
		else if (a3 * 101 < h4 * 100)
		{
			*ratio = (uint32_t)(a3 * 1024 / h4);
			*pillar = 1;
		}
		if (*ratio > 1023) *ratio = 1023;
	}
}

// Writes the whole block: the settings, then the sequence and the magic.
static void cl_send(void)
{
	if (!cl_w) return;
	uint32_t ratio;
	int pillar, crop, wide;
	cl_shape(&ratio, &pillar, &crop, &wide);
	uint32_t flags = (cl_on ? 1u : 0) | (cl_fields ? 2u : 0) | (wide ? 4u : 0) | (pillar ? 8u : 0) |
		(crop ? 16u : 0) | (cl_flt ? 32u : 0) | ((uint32_t)(cl_mode & 7) << 6) | (cl_pal ? 512u : 0) |
		((ratio & 0x3FF) << 16);
	uint32_t base = (uint32_t)(cl_phys + (unsigned long)cl_len * (unsigned long)cl_page);
	// HDMI: the window of the picture's aspect (0: the whole screen)
	uint32_t arx = cl_aw > 0 && cl_aw < 4096 ? (uint32_t)cl_aw : 0;
	uint32_t ary = cl_ah > 0 && cl_ah < 4096 ? (uint32_t)cl_ah : 0;
	cl_w[2] = flags;
	cl_w[3] = cl_fmt;
	cl_w[4] = base;
	cl_w[5] = (uint32_t)(cl_wd & 0xFFF) | ((uint32_t)(cl_ht & 0xFFF) << 16);
	cl_w[6] = (uint32_t)(cl_stride & 0x3FFF);
	cl_w[7] = arx | (ary << 16);
	cl_w[8] = (uint32_t)(cl_adj[0] & 0x1F) | ((uint32_t)(cl_adj[1] & 0x3F) << 8) |
		((uint32_t)(cl_adj[2] & 0x1F) << 16) | ((uint32_t)(cl_adj[3] & 0x1F) << 24);
	cl_w[1] = ++cl_seq;
	cl_w[0] = CL_MAGIC_IN;
}

// Sets the Linux frame buffer as the Main does (fb_write_module_params and
// video_cmd): the pages are one tall frame buffer.
static int cl_fb_mode(int fmt, int rb, int w, int h, int stride)
{
	FILE *f = fopen("/sys/module/MiSTer_fb/parameters/mode", "w");
	if (!f) return -1;
	fprintf(f, "%d %d %d %d %d\n", fmt, rb, w, h, stride);
	return fclose(f);
}

static void cl_default(void)
{
	cl_fmt = CL_FMT_8888 | CL_FMT_RxB;
	cl_wd = cl_def_w;
	cl_ht = cl_def_h;
	cl_stride = cl_def_w * 4;
	cl_len = (uint32_t)cl_stride * (uint32_t)cl_ht;
	cl_pages = 1;
	cl_page = 0;
	cl_fields = 0;
	cl_aw = cl_ah = 0;
	cl_on = 1;
	cl_fb_mode(8888, 1, cl_wd, cl_ht, cl_stride);
	cl_send();
}

// The fb_cmd3 commands of the MiSTer_MediaCenter Main (video.cpp video_cmd),
// one or more lines. 0 when taken.
static int cl_cmd(const char *cmd)
{
	if (!cl_w) return -1;
	int ok = -1;
	for (const char *l = cmd; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL)
	{
		int a, b, c, d, e, g;
		if (!strncmp(l, "fb_cmd3 idle ", 13)) ok = 0;          // the official Main does not rest
		else if (sscanf(l, "fb_cmd3 page %d %d", &a, &b) >= 1)
		{
			if (sscanf(l, "fb_cmd3 page %d %d", &a, &b) < 2) b = cl_fields;
			if (a >= 0 && a < cl_pages)
			{
				cl_page = a;
				cl_fields = b == 1;
				cl_send();
				ok = 0;
			}
		}
		else if (sscanf(l, "fb_cmd3 crtfit %d", &a) == 1)
		{
			if (a >= 0 && a <= 2) cl_fit = a;
			cl_send();
			ok = 0;
		}
		else if (sscanf(l, "fb_cmd3 crtmode %d %d", &a, &b) == 2)
		{
			cl_mode = a >= 0 && a <= 4 ? a : 0;
			cl_flt = b != 0;
			cl_send();
			ok = 0;
		}
		else if (sscanf(l, "fb_cmd3 crt %d %d %d %d", &a, &b, &c, &d) == 4)
		{
			cl_adj[0] = a; cl_adj[1] = b; cl_adj[2] = c; cl_adj[3] = d;
			cl_send();
			ok = 0;
		}
		else if (!strncmp(l, "fb_cmd3 default", 15))
		{
			cl_default();
			ok = 0;
		}
		else if (sscanf(l, "fb_cmd3 %d %d %d %d %d %d", &a, &b, &c, &d, &e, &g) == 6)
		{
			// <fmt> <rb> <width> <height> <aspect w> <aspect h>
			int bpp = a == 8888 ? 4 : (a == 422 || a == 565) ? 2 : 0;
			if (!bpp || c < 120 || d < 120 || c > 1920 || d > 1080 || e <= 0 || g <= 0) continue;
			cl_fmt = a == 8888 ? CL_FMT_8888 : CL_FMT_565;
			if (a == 422) { cl_fmt |= CL_FMT_YUV; b = 0; }
			if (b) cl_fmt |= CL_FMT_RxB;
			cl_wd = c;
			cl_ht = d;
			cl_stride = ((c * bpp) + 15) & ~15;
			cl_len = (uint32_t)cl_stride * (uint32_t)d;
			cl_pages = cl_len * CL_PAGES <= CL_FB_SIZE ? CL_PAGES : 1;
			cl_page = 0;
			cl_fields = 0;
			cl_aw = e;
			cl_ah = g;
			cl_on = 1;
			cl_fb_mode(a == 422 ? 565 : a, b, c, d * cl_pages, cl_stride);
			cl_send();
			ok = 0;
		}
	}
	return ok;
}

// The core's answer: the 15 kHz mode it produces, written for the player's
// CRT screens as the Main measured it ("w h interlaced kHz Hz").
static uint32_t cl_last_mode = ~0u;

static void cl_poll(void)
{
	if (!cl_w || cl_w[16] != CL_MAGIC_OUT) return;
	uint32_t m = cl_w[20] & 15;
	if (m == cl_last_mode) return;
	cl_last_mode = m;
	int pal = m & 1, il = (m >> 1) & 1, sd = (m >> 3) & 1;
	unsigned h = sd ? (pal ? 576 : 480) : il ? (pal ? 576 : 480) : (pal ? 288 : 240);
	double khz = (pal ? 15.625 : 15.734) * (sd ? 2 : 1);
	double hz = pal ? 50.0 : 59.94;
	FILE *f = fopen("/tmp/mediacenter_crt.tmp", "w");
	if (!f) return;
	fprintf(f, "%u %u %d %.3f %.2f\n", 720u, h, il && !sd, khz, hz);
	fclose(f);
	rename("/tmp/mediacenter_crt.tmp", "/tmp/mediacenter_crt");
}

// Keys from the core: the controller (hps_io joystick_0, with the buttons
// named in the core's CONF_STR: A, B, X, Y, L, R, Select, Start, ZL, ZR) as
// the MiSTer_MediaCenter Main sends them (input.cpp), and a few PS/2 keys.
static uint32_t cl_joy_old;
static uint32_t cl_ps2_old = ~0u;
static uint32_t cl_joy_new;        // presses not given out yet
static volatile unsigned cl_x_given; // X / Tab handed to the player (cl_input; cl_guard_thread)

static int cl_ps2_code(uint32_t k)
{
	int ext = (k >> 8) & 1;
	switch (k & 0xFF)
	{
	case 0x75: return ext ? KEY_UP : 0;
	case 0x72: return ext ? KEY_DOWN : 0;
	case 0x6B: return ext ? KEY_LEFT : 0;
	case 0x74: return ext ? KEY_RIGHT : 0;
	case 0x7D: return ext ? KEY_PAGEUP : 0;
	case 0x7A: return ext ? KEY_PAGEDOWN : 0;
	case 0x5A: return KEY_ENTER;
	case 0x76: return KEY_ESC;
	case 0x29: return KEY_SPACE;
	case 0x0D: return KEY_TAB;
	case 0x66: return KEY_BACKSPACE;
	case 0x24: return KEY_E;
	default:   return 0;
	}
}

// The settings in the Home menu: core_osd.c, included after the settings code.
static void cl_osd_poll(double now);

// A video disc put in the drive plays by itself, as with Auto Disc Detection
// of the MiSTer_MediaCenter Main; a disc already in the drive when the core
// starts too. MC_CORE_DISC=0 in mediacenter.ini turns it off.
#define CL_KEY_DISC 0x2FF          // not a real key: "a disc went in"
static int cl_disc_was;            // a readable disc at the last look

static int cl_disc_now(void)
{
	for (int i = 0; i < 8; i++)
	{
		char path[16];
		snprintf(path, sizeof(path), "/dev/sr%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		int st = ioctl(fd, CDROM_DRIVE_STATUS, CDSL_CURRENT);
		close(fd);
		if (st == CDS_DISC_OK) return 1;
	}
	return 0;
}

// 1 once when a disc is found that was not there at the last look.
static int cl_disc_new(void)
{
	const char *e = getenv("MC_CORE_DISC");
	if (e && !atoi(e)) return 0;
	int now = cl_disc_now();
	int put_in = now && !cl_disc_was;
	cl_disc_was = now;
	if (put_in) fprintf(stderr, "mediacenter: disc in the drive, playing it\n");
	return put_in;
}

// Notes the buttons pressed since the last look. Also called while the main
// loop waits for the network (a seek, fast forward): a press and release
// during the wait would otherwise never be seen.
static void cl_joy_sample(void)
{
	if (!cl_w || cl_w[16] != CL_MAGIC_OUT) return;
	uint32_t joy = cl_w[18];
	cl_joy_new |= joy & ~cl_joy_old;
	cl_joy_old = joy;
}

static int cl_input(double now)
{
	if (!cl_w) return -1;
	cl_poll();
	if (cl_w[16] != CL_MAGIC_OUT) return 0;
	cl_osd_poll(now);

	cl_joy_sample();
	static const int keys[14] = {
		KEY_RIGHT, KEY_LEFT, KEY_DOWN, KEY_UP,
		KEY_ENTER, KEY_ESC, KEY_TAB, KEY_SPACE,   // A, B, X, Y
		KEY_PAGEUP, KEY_PAGEDOWN,                 // L, R
		KEY_PAUSE, KEY_PLAY,                      // Select, Start
		KEY_PREVIOUSSONG, KEY_NEXTSONG            // ZL, ZR: the file before, after
	};
	for (int i = 0; i < 14; i++)
	{
		if (cl_joy_new & (1u << i))
		{
			cl_joy_new &= ~(1u << i);
			if (i == 6) cl_x_given++;
			fprintf(stderr, "mediacenter: joy %d -> key %d\n", i, keys[i]);
			return keys[i];
		}
	}

	uint32_t k = cl_w[19] & 0x7FF;
	if (cl_ps2_old == ~0u) cl_ps2_old = k;   // not the key pressed before the start
	if (k != cl_ps2_old)
	{
		cl_ps2_old = k;
		int code = (k >> 9) & 1 ? cl_ps2_code(k) : 0;
		if (code)
		{
			fprintf(stderr, "mediacenter: ps2 %03x -> key %d\n", k & 0x1FF, code);
			if (code == KEY_TAB) cl_x_given++;
			return code;
		}
	}
	return 0;
}

// menu_pal=1 in MiSTer.ini: PAL lists on the 15 kHz output, as the menu core.
static int cl_ini_menu_pal(void)
{
	FILE *f = fopen("/media/fat/MiSTer.ini", "r");
	if (!f) return 0;
	char line[256];
	int pal = 0, section_ok = 1;
	while (fgets(line, sizeof(line), f))
	{
		char *p = line;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == '[') { section_ok = !strncasecmp(p, "[MiSTer]", 8) || !strncasecmp(p, "[MMCCORE]", 9); continue; }
		int v;
		if (section_ok && sscanf(p, "menu_pal = %d", &v) == 1) pal = v;
		else if (section_ok && sscanf(p, "menu_pal=%d", &v) == 1) pal = v;
	}
	fclose(f);
	return pal;
}

// At the start: the block mapped, the Linux frame buffer found and set to the
// normal size, the picture on. MC_CORE_FB=<w>x<h> sets that size (1280x720).
static int cl_init(void)
{
	const char *s = getenv("MC_CORE_FB");
	int w, h;
	if (s && sscanf(s, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 240 && w <= 1920 && h <= 1080)
	{
		cl_def_w = w;
		cl_def_h = h;
	}
	cl_devmem = open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
	if (cl_devmem < 0)
	{
		fprintf(stderr, "mediacenter: /dev/mem: %s\n", strerror(errno));
		return -1;
	}
	void *m = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, cl_devmem, CL_BASE);
	if (m == MAP_FAILED)
	{
		fprintf(stderr, "mediacenter: control block not mapped: %s\n", strerror(errno));
		return -1;
	}
	cl_w = (volatile uint32_t *)m;
	cl_w[0] = 0;
	for (int i = 1; i < 16; i++) cl_w[i] = 0;

	int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
	struct fb_fix_screeninfo fix;
	if (fd < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &fix))
	{
		fprintf(stderr, "mediacenter: /dev/fb0 not available\n");
		if (fd >= 0) close(fd);
		return -1;
	}
	close(fd);
	cl_phys = fix.smem_start;
	cl_pal = cl_ini_menu_pal();
	cl_default();

	// the core answers within a poll (0.6 ms): wait a little for it
	for (int i = 0; i < 50 && cl_w[16] != CL_MAGIC_OUT; i++) usleep(10000);
	fprintf(stderr, "mediacenter: MMC_Core link, frame buffer at %#lx, %dx%d, core %s (word 16 %08x, polls %u)\n",
		cl_phys, cl_wd, cl_ht, cl_w[16] == CL_MAGIC_OUT ? "answers" : "SILENT", cl_w[16], cl_w[21]);
	cl_poll();
	return 0;
}

// At the end: the picture off, and back to the menu unless another core was
// loaded meanwhile (the helper stops the player then).
static void cl_exit(void)
{
	if (cl_w) cl_w[0] = 0;
	char name[32] = "";
	FILE *f = fopen("/tmp/CORENAME", "r");
	if (f)
	{
		if (!fgets(name, sizeof(name), f)) name[0] = 0;
		fclose(f);
	}
	name[strcspn(name, "\r\n")] = 0;
	if (!strcmp(name, "MMCCORE") && !getenv("MC_CORE_STAY"))
	{
		int fd = open("/dev/MiSTer_cmd", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
		const char *cmd = "load_core /media/fat/menu.rbf\n";
		if (fd >= 0)
		{
			if (write(fd, cmd, strlen(cmd)) < 0) fprintf(stderr, "mediacenter: menu not loaded\n");
			close(fd);
		}
	}
}

// X always leaves. Every wait of the player reads the keys, but a wait that
// forgot to (a server that stalls, a drive that hangs) must not leave the
// user without a way out: this thread watches X (and Tab on the keyboard)
// itself. When X is pressed and the player has not taken it within
// CL_GUARD_WAIT seconds, it asks the player to quit (no question: it is
// stuck); if the player still runs CL_GUARD_HARD seconds later, the thread
// loads the menu and ends the program itself.
#define CL_GUARD_WAIT 6.0
#define CL_GUARD_HARD 4.0

static void *cl_guard_thread(void *arg)
{
	(void)arg;
	uint32_t joy_old = 0, ps2_old = ~0u;
	double pressed = 0, asked = 0;
	unsigned given0 = 0;
	for (;;)
	{
		usleep(50000);
		if (!cl_w || cl_w[16] != CL_MAGIC_OUT) continue;
		double t = now_seconds();
		uint32_t joy = cl_w[18];
		int x = (joy & ~joy_old & (1u << 6)) != 0;
		joy_old = joy;
		uint32_t k = cl_w[19] & 0x7FF;
		if (ps2_old != ~0u && k != ps2_old && ((k >> 9) & 1) && (k & 0x1FF) == 0x0D) x = 1;
		ps2_old = k;
		if (x && !pressed)
		{
			pressed = t;
			given0 = cl_x_given;
		}
		if (pressed && cl_x_given != given0) pressed = 0; // the player took it
		if (pressed && !asked && t - pressed > CL_GUARD_WAIT)
		{
			fprintf(stderr, "mediacenter: X not answered for %.0f s: the player is stuck, leaving\n", CL_GUARD_WAIT);
			quit_requested = 1;
			asked = t;
		}
		if (asked && t - asked > CL_GUARD_HARD)
		{
			fprintf(stderr, "mediacenter: still stuck, the menu is loaded and the player ends\n");
			console_release();
			cl_exit();
			_exit(0);
		}
	}
	return NULL;
}

static void cl_guard_start(void)
{
	pthread_t th;
	if (!pthread_create(&th, NULL, cl_guard_thread, NULL)) pthread_detach(th);
}
