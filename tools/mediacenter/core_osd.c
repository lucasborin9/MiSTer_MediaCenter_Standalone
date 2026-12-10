// MiSTer MediaCenter Standalone: the settings in MMC_Core's Home menu (the
// official Main's OSD). Included by mediacenter.c after the settings code,
// only in the mediacenter_core build (MC_CORE_LINK).
//
// The Home menu holds the player's settings as options (CONF_STR in
// fpga/menu/mmc_core.sv): the Main keeps their values in the core's status
// bits, the core writes them to the control block (words 22-23) and the
// player applies a change at once: the CRT picture moves while the menu is
// open, also during a video. The values stay in mediacenter.ini, shared with
// the normal MMC, saved 2 s after the last change. The player also sends its
// own values to the menu (words 12-14, the core hands them to the Main), at
// the start and when the film's Start box changes one, so the menu always
// shows what the player uses.
//
// Numbers are lists 0, +1 ... +max, -min ... -1: A and R step forward, L back,
// and L from 0 gives -1. The audio delay steps by 50 ms (the player keeps
// 10 ms: a value that is not a multiple shows rounded and stays until changed).

// one option: its bits in status, and what it sets
enum { CO_CRT, CO_SET, CO_AV };
static const struct { int lo, bits, kind, idx; } co_opts[] = {
	{ 20, 5, CO_CRT, 0 },           // H size        -16..15
	{ 25, 6, CO_CRT, 1 },           // H position    -32..31
	{ 31, 5, CO_CRT, 2 },           // V size        -16..15
	{ 36, 5, CO_CRT, 3 },           // V position    -16..15
	{ 47, 3, CO_CRT, CRT_MODE },    // 15 kHz mode   0..4
	{ 45, 2, CO_CRT, CRT_FILTER },  // flicker filter 0..2
	{ 50, 3, CO_CRT, CRT_ASPECT },  // aspect        0..5
	{ 53, 1, CO_CRT, CRT_PANSCAN }, // pan & scan    0..1
	{ 1, 3, CO_SET, SET_UILANG },   // menu language (lang_codes order)
	{ 4, 3, CO_SET, SET_ALANG },    // audio language (set_lang_codes order)
	{ 7, 4, CO_SET, SET_SLANG },    // subtitles: default, off, languages
	{ 11, 6, CO_AV, SET_AVOFF },    // audio delay, 41 steps of 50 ms
	{ 18, 1, CO_SET, SET_FIELDS },  // interlaced
	{ 19, 1, CO_SET, SET_PAD },     // controller layout
};
#define CO_N ((int)(sizeof(co_opts) / sizeof(co_opts[0])))
#define CO_AV_STEPS 20               // +-20 steps of 50 ms: +-1.00 s

static uint64_t co_field(uint64_t st, int o)
{
	return (st >> co_opts[o].lo) & ((1ull << co_opts[o].bits) - 1);
}

static uint64_t co_mask(int o)
{
	return ((1ull << co_opts[o].bits) - 1) << co_opts[o].lo;
}

// the player's value of option o
static int co_value(int o)
{
	return co_opts[o].kind == CO_CRT ? crt_val[co_opts[o].idx] : set_val[co_opts[o].idx];
}

// value -> list index
static uint64_t co_encode(int o, int v)
{
	int bits = co_opts[o].bits;
	if (co_opts[o].kind == CO_AV)
	{
		int s = (int)lround(v / 5.0); // tens of ms -> steps of 50 ms
		if (s > CO_AV_STEPS) s = CO_AV_STEPS;
		if (s < -CO_AV_STEPS) s = -CO_AV_STEPS;
		return (uint64_t)(s >= 0 ? s : s + 2 * CO_AV_STEPS + 1);
	}
	if (co_opts[o].kind == CO_CRT && co_opts[o].idx < 4)
		return (uint64_t)v & ((1ull << bits) - 1); // signed: two's complement
	return v < 0 ? 0 : (uint64_t)v;
}

// list index -> value
static int co_decode(int o, uint64_t i)
{
	int bits = co_opts[o].bits, idx = co_opts[o].idx;
	if (co_opts[o].kind == CO_AV)
	{
		int s = i <= CO_AV_STEPS ? (int)i : i <= 2 * CO_AV_STEPS ? (int)i - (2 * CO_AV_STEPS + 1) : 0;
		return s * 5;
	}
	if (co_opts[o].kind == CO_CRT)
	{
		if (idx < 4) return (int)i >= (1 << (bits - 1)) ? (int)i - (1 << bits) : (int)i;
		return (int)i > crt_items[idx].max ? crt_items[idx].max : (int)i;
	}
	return (int)i > set_max(idx) ? set_max(idx) : (int)i;
}

static int co_ready;                 // the menu's values have been seen
static uint64_t co_last;             // the menu's values at the last look
static uint64_t co_sent;             // the values last handed to the menu
static uint32_t co_reset_old = ~0u;
static double co_crt_dirty, co_set_dirty, co_next;
static int co_set_before[SET_CRT];

static uint64_t co_status(void)
{
	return (uint64_t)cl_w[22] | ((uint64_t)cl_w[23] << 32);
}

// the menu with the player's values in place of its own
static uint64_t co_wanted(uint64_t st)
{
	for (int o = 0; o < CO_N; o++)
		st = (st & ~co_mask(o)) | (co_encode(o, co_value(o)) << co_opts[o].lo);
	return st & ~1ull; // bit 0 is the Main's reset
}

static void co_push(uint64_t st)
{
	cl_w[12] = (uint32_t)st;
	cl_w[13] = (uint32_t)(st >> 32);
	cl_w[14] = cl_w[14] + 1;
	co_sent = st;
	co_last = st; // its arrival is not a change made in the menu
}

static void co_apply(int o, int v, double now)
{
	int idx = co_opts[o].idx;
	if (co_value(o) == v) return;
	if (co_opts[o].kind == CO_CRT)
	{
		crt_val[idx] = v;
		crt_send();
		co_crt_dirty = now;
		return;
	}
	if (!co_set_dirty) memcpy(co_set_before, set_val, sizeof(co_set_before));
	set_val[idx] = v;
	// at once in the environment: the menu language with the next screen
	// drawn, the delay with the next sound, the languages from the next video
	char buf[16];
	set_text(idx, buf, sizeof(buf));
	if (buf[0]) setenv(set_keys[idx], buf, 1);
	else unsetenv(set_keys[idx]);
	lang_cache = -1;
	av_offset = NAN;
	co_set_dirty = now;
}

static void cl_osd_poll(double now)
{
	if (!cl_w || cl_w[16] != CL_MAGIC_OUT) return;
	// mediacenter.ini written once the changes stop for 2 s
	if (co_crt_dirty && now - co_crt_dirty >= 2.0)
	{
		co_crt_dirty = 0;
		if (crt_save()) fprintf(stderr, "mediacenter: CRT settings not saved\n");
	}
	if (co_set_dirty && now - co_set_dirty >= 2.0)
	{
		co_set_dirty = 0;
		if (set_save(co_set_before)) fprintf(stderr, "mediacenter: settings not saved\n");
	}
	if (now < co_next) return;
	co_next = now + 0.05;

	uint64_t st = co_status();
	if (!co_ready)
	{
		// the first look: the menu gets mediacenter.ini's values, whatever
		// the Main kept from before
		co_ready = 1;
		set_load();
		co_reset_old = cl_w[20] & 16;
		co_push(co_wanted(st));
		fprintf(stderr, "mediacenter: Home menu values sent\n");
		return;
	}
	if (!co_set_dirty) set_load(); // the Start box may have changed some

	// changes made in the menu
	for (int o = 0; o < CO_N; o++)
	{
		uint64_t i = co_field(st, o);
		if (i == co_field(co_last, o)) continue;
		int v = co_decode(o, i);
		fprintf(stderr, "mediacenter: Home menu, option %d: %d\n", o, v);
		co_apply(o, v, now);
	}
	co_last = st;

	// Reset CRT adjust
	uint32_t r = cl_w[20] & 16;
	if (r != co_reset_old)
	{
		co_reset_old = r;
		for (int i = 0; i < 4; i++) crt_val[i] = 0;
		crt_send();
		co_crt_dirty = now;
		fprintf(stderr, "mediacenter: Home menu, CRT adjust reset\n");
	}

	// values changed in the player (Start box, reset): the menu follows
	uint64_t want = co_wanted(st);
	if (want != (st & ~1ull) && want != co_sent) co_push(want);
}
