// ---------------------------------------------------------------------------
// Live TV (included by mediacenter.c, after jellyfin.c)
//
// Old television as channels on a clock, like a cable box: tuning in joins
// the programme already under way. The channels come from three free public
// services, read over https:
//
//   Back When (backwhen.stream): channels of old TV with a real schedule
//     (/api/lineup and /api/schedules: start and end of every programme),
//     the videos on the Internet Archive; some of its channels are Pluto TV
//     channels.
//   Spelunkr (spelunkr.tv/broadcast/): channels that loop a list of Internet
//     Archive films on a clock (lineup.json, then one manifest per channel).
//   Pluto TV: live HLS channels (boot.pluto.tv gives a session, its stitcher
//     the stream); the player picks a variant of at most DVD size.
//
// None of them has an official interface for other players: they may change
// without notice. The way they are read comes from the source of MiSTerPlex
// (github.com/flynnsbit/misterplex-cast, GPL-3.0), which has the same mode;
// this is our own code.
//
// The guide is fetched by a thread while Live TV is open and kept on the SD
// card (/media/fat/linux/mmc_livetv/), so it shows at once next time and
// without the network while the schedule is still valid.
//
// mediacenter.ini: MC_LIVETV=0 hides the source; MC_LIVETV_BACKWHEN=0,
// MC_LIVETV_SPELUNKR=0, MC_LIVETV_PLUTO=0 leave one service out;
// MC_LIVETV_ADS=0 skips Back When's vintage commercials; MC_TLS_VERIFY=0
// reads https without checking the certificates.
// ---------------------------------------------------------------------------

#include <ctype.h>
#include <mbedtls/x509_crt.h>

#define LT_DIR "/media/fat/linux/mmc_livetv"
#define LT_CA_TMP "/tmp/mmc_livetv_ca.pem"
#define LT_BW_LINEUP "https://backwhen.stream/api/lineup"
#define LT_BW_SCHED "https://backwhen.stream/api/schedules?pods=1&hours=6"
#define LT_SP_BASE "https://spelunkr.tv/broadcast/"
#define LT_PLUTO_BOOT "https://boot.pluto.tv/v4/start?appName=web&appVersion=1.0.0&clientModelNumber=na" \
	"&deviceMake=Chrome&deviceModel=web&deviceType=web&deviceVersion=Chrome%20120.0.0.0"
#define LT_SPAN (90 * 60) // the guide shows 90 minutes
#define LT_ROWS_MAX 600

enum { LT_BW = 1, LT_SP = 2 };
enum { LT_IA, LT_PLUTO };

typedef struct
{
	char *title;        // ASCII, with the year for Spelunkr
	char *url, *url2;   // Back When: the file and its fallback
	char *id, *file;    // Spelunkr: the Internet Archive item and file
	double start, dur;  // Back When: start (unix seconds); both: length (s)
	int ad;             // a commercial (Back When)
} lt_item;

typedef struct
{
	int src, kind;
	int num;            // Back When: its number; Spelunkr: its dial
	char id[64], name[48], pluto[40];
	lt_item *items;
	int n;
	// Spelunkr: the manifest of the current version and its clock
	char manifest[160];
	double epoch;       // seconds
	int start_index;
	double tried;       // when its manifest was asked for (0: not yet)
} lt_ch;

typedef struct
{
	lt_ch *ch;
	int n;
} lt_table;

static lt_table lt_bw, lt_sp;
static pthread_mutex_t lt_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t lt_thr;
static int lt_thr_on;
static volatile int lt_stop;
static char lt_status[96];   // what the thread is fetching, for the guide
static char lt_want[64];     // the Spelunkr channel selected: its manifest first

static int lt_opt(const char *name, int def)
{
	const char *e = getenv(name);
	return e && *e ? atoi(e) : def;
}

// Always in the list (the network may come up after the player starts):
// without it the guide says so.
static int lt_enabled(void)
{
	return lt_opt("MC_LIVETV", 1);
}

static void lt_set_status(const char *s)
{
	pthread_mutex_lock(&lt_lock);
	snprintf(lt_status, sizeof(lt_status), "%s", s);
	pthread_mutex_unlock(&lt_lock);
}

static void lt_items_free(lt_item *it, int n)
{
	for (int i = 0; it && i < n; i++)
	{
		free(it[i].title);
		free(it[i].url);
		free(it[i].url2);
		free(it[i].id);
		free(it[i].file);
	}
	free(it);
}

static void lt_table_free(lt_table *t)
{
	for (int i = 0; i < t->n; i++) lt_items_free(t->ch[i].items, t->ch[i].n);
	free(t->ch);
	t->ch = NULL;
	t->n = 0;
}

static char *lt_dup_ascii(const char *s)
{
	char buf[256];
	jf_ascii(buf, sizeof(buf), s ? s : "");
	return strdup(buf);
}

// --- https ------------------------------------------------------------------

// The certificates to check the servers with: the first bundle found, each
// certificate tried with Mbed TLS and the ones it reads copied to /tmp (one
// it cannot read would make FFmpeg refuse the whole file). None: https
// without the check.
static char lt_ca[64];
static int lt_ca_state = -1; // -1 not looked for, 0 none, 1 lt_ca

static void lt_ca_find(void)
{
	lt_ca_state = 0;
	if (!lt_opt("MC_TLS_VERIFY", 1))
	{
		printf("mediacenter: Live TV: certificates not checked (MC_TLS_VERIFY=0)\n");
		return;
	}
	static const char *const paths[] = { "/media/fat/MMC_Core/cacert.pem", "/etc/ssl/certs/ca-certificates.crt",
		"/etc/ssl/certs/cacert.pem", "/etc/ssl/cert.pem", "/etc/pki/tls/certs/ca-bundle.crt" };
	static const char begin[] = "-----BEGIN CERTIFICATE-----", end[] = "-----END CERTIFICATE-----";
	for (size_t p = 0; p < sizeof(paths) / sizeof(paths[0]); p++)
	{
		FILE *f = fopen(paths[p], "rb");
		if (!f) continue;
		fseek(f, 0, SEEK_END);
		long len = ftell(f);
		fseek(f, 0, SEEK_SET);
		char *buf = len > 0 && len < (8 << 20) ? (char *)malloc(len + 1) : NULL;
		if (buf && fread(buf, 1, len, f) != (size_t)len) { free(buf); buf = NULL; }
		fclose(f);
		if (!buf) continue;
		buf[len] = 0;
		FILE *out = fopen(LT_CA_TMP, "wb");
		int good = 0, bad = 0;
		for (char *b = strstr(buf, begin); out && b; b = strstr(b, begin))
		{
			char *e = strstr(b, end);
			if (!e) break;
			e += sizeof(end) - 1;
			char keep = *e;
			*e = 0;
			mbedtls_x509_crt c;
			mbedtls_x509_crt_init(&c);
			if (!mbedtls_x509_crt_parse(&c, (const unsigned char *)b, (size_t)(e - b) + 1))
			{
				fprintf(out, "%s\n", b);
				good++;
			}
			else bad++;
			mbedtls_x509_crt_free(&c);
			*e = keep;
			b = e;
		}
		if (out) fclose(out);
		free(buf);
		if (good)
		{
			snprintf(lt_ca, sizeof(lt_ca), "%s", LT_CA_TMP);
			lt_ca_state = 1;
			printf("mediacenter: Live TV: %d certificates from %s (%d not readable, left out)\n", good, paths[p], bad);
			return;
		}
	}
	printf("mediacenter: Live TV: no certificate bundle found: https without checking the servers\n");
}

// FFmpeg's options for a Live TV request (json: the guide's, with our name).
static void lt_set_opts(AVDictionary **o, int json)
{
	if (lt_ca_state > 0)
	{
		av_dict_set(o, "ca_file", lt_ca, 0);
		av_dict_set(o, "tls_verify", "1", 0);
	}
	av_dict_set(o, "rw_timeout", "15000000", 0);
	av_dict_set(o, "icy", "0", 0);
	if (json) av_dict_set(o, "user_agent", "MiSTer-MediaCenter-LiveTV/1.0", 0);
}

static int lt_interrupt(void *opaque)
{
	(void)opaque;
	return lt_stop;
}

// The address without its query (it may carry a key), for the log.
static void lt_log_url(char *dst, size_t len, const char *url)
{
	snprintf(dst, len, "%s", url);
	char *q = strchr(dst, '?');
	if (q) *q = 0;
}

// GETs url; returns the body (to free, NUL ended) or NULL.
static char *lt_get(const char *url, int json, size_t max, size_t *out_len)
{
	AVDictionary *o = NULL;
	lt_set_opts(&o, json);
	AVIOInterruptCB cb = { lt_interrupt, NULL };
	AVIOContext *pb = NULL;
	int r = avio_open2(&pb, url, AVIO_FLAG_READ, &cb, &o);
	av_dict_free(&o);
	char shown[160];
	lt_log_url(shown, sizeof(shown), url);
	if (r < 0)
	{
		char e[80];
		av_strerror(r, e, sizeof(e));
		printf("mediacenter: Live TV: %s: %s\n", shown, e);
		return NULL;
	}
	size_t cap = 65536, len = 0;
	char *buf = (char *)malloc(cap);
	int log_level = av_log_get_level();
	av_log_set_level(AV_LOG_FATAL);
	while (buf)
	{
		if (cap - len < 16384)
		{
			char *nb = cap * 2 <= max ? (char *)realloc(buf, cap * 2) : NULL;
			if (!nb)
			{
				printf("mediacenter: Live TV: %s: answer too long\n", shown);
				free(buf);
				buf = NULL;
				break;
			}
			buf = nb;
			cap *= 2;
		}
		int n = avio_read(pb, (unsigned char *)buf + len, (int)(cap - len - 1));
		if (n <= 0) break;
		len += n;
	}
	avio_closep(&pb);
	av_log_set_level(log_level);
	if (buf && lt_stop) { free(buf); buf = NULL; }
	if (buf) buf[len] = 0;
	if (out_len) *out_len = buf ? len : 0;
	return buf;
}

// Percent-encodes s for a URL (keep_slash: '/' stays, for a file path).
static void lt_pct(char *dst, size_t len, const char *s, int keep_slash)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t n = 0;
	for (; *s && n + 4 < len; s++)
	{
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || (keep_slash && c == '/')) dst[n++] = (char)c;
		else { dst[n++] = '%'; dst[n++] = hex[c >> 4]; dst[n++] = hex[c & 15]; }
	}
	dst[n] = 0;
}

// --- The copies on the SD card ----------------------------------------------

static char *lt_read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = len > 0 && len < (32 << 20) ? (char *)malloc(len + 1) : NULL;
	if (buf && fread(buf, 1, len, f) != (size_t)len) { free(buf); buf = NULL; }
	fclose(f);
	if (buf) buf[len] = 0;
	return buf;
}

static void lt_write_file(const char *path, const char *data, size_t len)
{
	mkdir(LT_DIR, 0755);
	char tmp[300];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	FILE *f = fopen(tmp, "wb");
	if (!f) return;
	int ok = fwrite(data, 1, len, f) == len;
	ok = !fclose(f) && ok;
	if (ok) rename(tmp, path);
	else unlink(tmp);
}

static void lt_cache_path(char *dst, size_t len, const char *name)
{
	snprintf(dst, len, "%s/%s", LT_DIR, name);
	for (char *p = dst + strlen(LT_DIR) + 1; *p; p++)
		if (*p == '/' || *p == '\\' || *p == ':') *p = '_';
}

// --- Back When ----------------------------------------------------------------

static int lt_item_cmp(const void *a, const void *b)
{
	double x = ((const lt_item *)a)->start, y = ((const lt_item *)b)->start;
	return x < y ? -1 : x > y;
}

// Back When's titles are "Name | Feature Presentation | 1959" (or
// "COMMERCIAL BREAK | VINTAGE COMMERCIAL | Commercial For ... (1950)"):
// shown as "Name (1959)", a commercial by its own name.
static char *lt_bw_title(const char *t)
{
	char buf[512], *part[8];
	int n = 0;
	snprintf(buf, sizeof(buf), "%s", t);
	for (char *p = buf; n < 8; )
	{
		part[n++] = p;
		char *bar = strstr(p, " | ");
		if (!bar) break;
		*bar = 0;
		p = bar + 3;
	}
	if (n < 3) return lt_dup_ascii(t);
	for (int i = 0; i < n; i++)
	{
		while (*part[i] == ' ') part[i]++;
		size_t l = strlen(part[i]);
		while (l && part[i][l - 1] == ' ') part[i][--l] = 0;
	}
	if (!strcasecmp(part[0], "COMMERCIAL BREAK")) return lt_dup_ascii(part[2]);
	const char *y = part[n - 1];
	char out[512];
	if (strlen(y) == 4 && isdigit((unsigned char)y[0]) && isdigit((unsigned char)y[3])) snprintf(out, sizeof(out), "%s (%s)", part[0], y);
	else snprintf(out, sizeof(out), "%s", part[0]);
	return lt_dup_ascii(out);
}

// The lineup and the schedules (texts parsed in place) into t. Returns 0
// with *valid_until when there is a channel.
static int lt_parse_bw(char *lineup, char *sched, lt_table *t, double *valid_until)
{
	memset(t, 0, sizeof(*t));
	jv *L = jv_parse(lineup);
	jv *S = jv_parse(sched);
	jv *chs = jv_get(L, "channels"), *all = jv_get(S, "schedules");
	*valid_until = jv_num(S, "valid_until", 0);
	int count = 0;
	for (jv *c = chs && chs->t == 'a' ? chs->c : NULL; c; c = c->nx) count++;
	t->ch = count ? (lt_ch *)calloc(count, sizeof(lt_ch)) : NULL;
	int pluto_on = lt_opt("MC_LIVETV_PLUTO", 1);
	for (jv *c = t->ch ? chs->c : NULL; c; c = c->nx)
	{
		const char *kind = jv_str(c, "kind");
		int k;
		if (!strcmp(kind, "ia")) k = LT_IA;
		else if (!strcmp(kind, "pluto") && pluto_on && jv_str(c, "pluto")[0]) k = LT_PLUTO;
		else continue; // the community board and the weather are no streams
		lt_ch *ch = &t->ch[t->n];
		memset(ch, 0, sizeof(*ch));
		ch->src = LT_BW;
		ch->kind = k;
		ch->num = (int)jv_num(c, "num", 0);
		snprintf(ch->id, sizeof(ch->id), "%s", jv_str(c, "id"));
		jf_ascii(ch->name, sizeof(ch->name), jv_str(c, "name"));
		snprintf(ch->pluto, sizeof(ch->pluto), "%s", jv_str(c, "pluto"));
		if (!ch->id[0]) continue;
		if (k == LT_IA)
		{
			jv *s = jv_get(all, ch->id);
			jv *its = jv_get(s, "items");
			int ni = 0;
			for (jv *i = its && its->t == 'a' ? its->c : NULL; i; i = i->nx) ni++;
			ch->items = ni ? (lt_item *)calloc(ni, sizeof(lt_item)) : NULL;
			for (jv *i = ch->items ? its->c : NULL; i; i = i->nx)
			{
				double d = jv_num(i, "d", 0), st = jv_num(i, "s", 0), en = jv_num(i, "e", 0);
				const char *u = jv_str(i, "u");
				if (d <= 0 || st <= 0 || !u[0]) continue;
				lt_item *it = &ch->items[ch->n++];
				const char *title = jv_str(i, "t");
				it->title = lt_bw_title(title);
				it->url = strdup(u);
				it->url2 = jv_str(i, "f")[0] ? strdup(jv_str(i, "f")) : NULL;
				it->start = st;
				it->dur = en > st ? en - st : d;
				it->ad = jv_num(i, "a", 0) != 0 || !strncasecmp(title, "COMMERCIAL BREAK", 16);
			}
			if (!ch->n)
			{
				free(ch->items);
				ch->items = NULL;
				continue;
			}
			qsort(ch->items, ch->n, sizeof(lt_item), lt_item_cmp);
		}
		t->n++;
	}
	jv_free(L);
	jv_free(S);
	if (!t->n) lt_table_free(t);
	return t->n ? 0 : -1;
}

// --- Spelunkr -----------------------------------------------------------------

static int lt_parse_sp_lineup(char *text, lt_table *t)
{
	memset(t, 0, sizeof(*t));
	jv *L = jv_parse(text);
	jv *chs = jv_get(L, "channels");
	int count = 0;
	for (jv *c = chs && chs->t == 'a' ? chs->c : NULL; c; c = c->nx) count++;
	t->ch = count ? (lt_ch *)calloc(count, sizeof(lt_ch)) : NULL;
	for (jv *c = t->ch ? chs->c : NULL; c; c = c->nx)
	{
		// the last version is the current one
		jv *vs = jv_get(c, "versions"), *v = NULL;
		for (jv *x = vs && vs->t == 'a' ? vs->c : NULL; x; x = x->nx) v = x;
		const char *man = jv_str(v, "manifest");
		double epoch = jv_num(v, "epochMs", 0) / 1000.0;
		if (!jv_str(c, "id")[0] || !man[0] || epoch <= 0) continue;
		lt_ch *ch = &t->ch[t->n++];
		memset(ch, 0, sizeof(*ch));
		ch->src = LT_SP;
		ch->kind = LT_IA;
		ch->num = (int)jv_num(c, "dial", t->n);
		snprintf(ch->id, sizeof(ch->id), "%s", jv_str(c, "id"));
		jf_ascii(ch->name, sizeof(ch->name), jv_str(c, "name"));
		snprintf(ch->manifest, sizeof(ch->manifest), "%s", man);
		ch->epoch = epoch;
		ch->start_index = (int)jv_num(v, "startIndex", 0);
	}
	jv_free(L);
	if (!t->n) lt_table_free(t);
	return t->n ? 0 : -1;
}

static int lt_parse_sp_manifest(char *text, lt_item **out, int *out_n)
{
	*out = NULL;
	*out_n = 0;
	jv *M = jv_parse(text);
	jv *its = jv_get(M, "items");
	int count = 0;
	for (jv *i = its && its->t == 'a' ? its->c : NULL; i; i = i->nx) count++;
	lt_item *items = count ? (lt_item *)calloc(count, sizeof(lt_item)) : NULL;
	int n = 0;
	for (jv *i = items ? its->c : NULL; i; i = i->nx)
	{
		const char *file = jv_str(i, "file");
		if (!file[0]) file = jv_str(i, "mp4");
		double d = jv_num(i, "duration", 0);
		if (!jv_str(i, "id")[0] || !file[0] || d <= 0) continue;
		lt_item *it = &items[n++];
		char title[256], year[16] = "";
		jv *y = jv_get(i, "year");
		if (y && y->t == 's' && y->s[0]) snprintf(year, sizeof(year), " (%.6s)", y->s);
		else if (y && y->t == 'n' && y->n > 0) snprintf(year, sizeof(year), " (%d)", (int)y->n);
		jf_ascii(title, sizeof(title) - 16, jv_str(i, "title"));
		strcat(title, year);
		it->title = strdup(title);
		it->id = strdup(jv_str(i, "id"));
		it->file = strdup(file);
		it->dur = d;
	}
	jv_free(M);
	if (!n) { free(items); return -1; }
	*out = items;
	*out_n = n;
	return 0;
}

// --- The tables ---------------------------------------------------------------

// Puts nt in place of *dst; Spelunkr channels keep the manifest already read.
static void lt_swap(lt_table *dst, lt_table *nt)
{
	pthread_mutex_lock(&lt_lock);
	if (dst == &lt_sp)
		for (int i = 0; i < nt->n; i++)
			for (int j = 0; j < dst->n; j++)
			{
				lt_ch *a = &nt->ch[i], *b = &dst->ch[j];
				if (!b->items || strcmp(a->id, b->id) || strcmp(a->manifest, b->manifest)) continue;
				a->items = b->items;
				a->n = b->n;
				b->items = NULL;
				b->n = 0;
				break;
			}
	lt_table old = *dst;
	*dst = *nt;
	pthread_mutex_unlock(&lt_lock);
	lt_table_free(&old);
}

static int lt_fetch_bw(double *valid_until, int from_cache)
{
	char lp[300], sp[300];
	lt_cache_path(lp, sizeof(lp), "bw_lineup.json");
	lt_cache_path(sp, sizeof(sp), "bw_schedules.json");
	char *lineup, *sched;
	size_t ll = 0, sl = 0;
	if (from_cache)
	{
		lineup = lt_read_file(lp);
		sched = lt_read_file(sp);
	}
	else
	{
		lt_set_status("Back When...");
		lineup = lt_get(LT_BW_LINEUP, 1, 4 << 20, &ll);
		sched = lineup ? lt_get(LT_BW_SCHED, 1, 32 << 20, &sl) : NULL;
		// saved before parsing, which changes the text
		if (lineup && sched)
		{
			lt_write_file(lp, lineup, ll);
			lt_write_file(sp, sched, sl);
		}
	}
	lt_table t;
	int r = -1;
	if (lineup && sched) r = lt_parse_bw(lineup, sched, &t, valid_until);
	free(lineup);
	free(sched);
	if (r) return -1;
	// an old copy: its schedule has run out
	if (from_cache && *valid_until && *valid_until < time(NULL))
	{
		lt_table_free(&t);
		return -1;
	}
	printf("mediacenter: Live TV: Back When, %d channels%s, schedule valid for %.0f min\n", t.n,
		from_cache ? " (copy on the SD card)" : "", (*valid_until - time(NULL)) / 60);
	lt_swap(&lt_bw, &t);
	return 0;
}

static int lt_fetch_sp(int from_cache)
{
	char lp[300];
	lt_cache_path(lp, sizeof(lp), "sp_lineup.json");
	char *text;
	size_t len = 0;
	if (from_cache) text = lt_read_file(lp);
	else
	{
		lt_set_status("Spelunkr...");
		text = lt_get(LT_SP_BASE "lineup.json", 1, 8 << 20, &len);
		if (text) lt_write_file(lp, text, len);
	}
	lt_table t;
	int r = text ? lt_parse_sp_lineup(text, &t) : -1;
	free(text);
	if (r) return -1;
	printf("mediacenter: Live TV: Spelunkr, %d channels%s\n", t.n, from_cache ? " (copy on the SD card)" : "");
	lt_swap(&lt_sp, &t);
	return 0;
}

// Reads one Spelunkr manifest still missing (the selected channel's first).
// Returns 1 when it tried one.
static int lt_fetch_manifest(void)
{
	char id[64] = "", man[160] = "";
	double now = time(NULL);
	pthread_mutex_lock(&lt_lock);
	lt_ch *pick = NULL;
	for (int i = 0; i < lt_sp.n; i++)
	{
		lt_ch *c = &lt_sp.ch[i];
		if (c->items || (c->tried && now - c->tried < 120)) continue;
		if (!pick || !strcmp(c->id, lt_want)) pick = c;
		if (!strcmp(c->id, lt_want)) break;
	}
	if (pick)
	{
		pick->tried = now;
		snprintf(id, sizeof(id), "%s", pick->id);
		snprintf(man, sizeof(man), "%s", pick->manifest);
		snprintf(lt_status, sizeof(lt_status), "Spelunkr: %.40s", pick->name);
	}
	pthread_mutex_unlock(&lt_lock);
	if (!pick) return 0;

	// a manifest never changes (a new one is a new version): the copy is good
	char path[300], url[400];
	lt_cache_path(path, sizeof(path), man);
	char *text = lt_read_file(path);
	if (!text)
	{
		size_t len = 0;
		snprintf(url, sizeof(url), "%s%s", LT_SP_BASE, man);
		text = lt_get(url, 1, 16 << 20, &len);
		if (text) lt_write_file(path, text, len);
	}
	lt_item *items = NULL;
	int n = 0;
	if (!text || lt_parse_sp_manifest(text, &items, &n))
	{
		free(text);
		return 1;
	}
	free(text);
	pthread_mutex_lock(&lt_lock);
	for (int i = 0; i < lt_sp.n && items; i++)
	{
		lt_ch *c = &lt_sp.ch[i];
		if (c->items || strcmp(c->id, id) || strcmp(c->manifest, man)) continue;
		c->items = items;
		c->n = n;
		items = NULL;
	}
	pthread_mutex_unlock(&lt_lock);
	lt_items_free(items, n);
	return 1;
}

static void *lt_thread(void *arg)
{
	(void)arg;
	int bw_on = lt_opt("MC_LIVETV_BACKWHEN", 1), sp_on = lt_opt("MC_LIVETV_SPELUNKR", 1);
	double valid = 0;
	// the copies first: the guide fills at once
	pthread_mutex_lock(&lt_lock);
	int have_bw = lt_bw.n, have_sp = lt_sp.n;
	pthread_mutex_unlock(&lt_lock);
	if (bw_on && !have_bw) lt_fetch_bw(&valid, 1);
	if (sp_on && !have_sp) lt_fetch_sp(1);

	double bw_next = 0, sp_next = 0, bw_wait = 30, sp_wait = 30;
	while (!lt_stop)
	{
		double now = time(NULL);
		if (bw_on && now >= bw_next)
		{
			if (!lt_fetch_bw(&valid, 0))
			{
				// again 10 minutes before the schedule runs out, hourly without it
				bw_next = valid > 0 ? valid - 600 : now + 3600;
				if (bw_next < now + 300) bw_next = now + 300;
				bw_wait = 30;
			}
			else
			{
				bw_next = now + bw_wait;
				bw_wait = bw_wait * 2 > 600 ? 600 : bw_wait * 2;
			}
		}
		if (lt_stop) break;
		if (sp_on && now >= sp_next)
		{
			if (!lt_fetch_sp(0)) { sp_next = now + 6 * 3600; sp_wait = 30; }
			else
			{
				sp_next = now + sp_wait;
				sp_wait = sp_wait * 2 > 600 ? 600 : sp_wait * 2;
			}
		}
		if (lt_stop) break;
		if (sp_on && lt_fetch_manifest()) continue;
		lt_set_status("");
		for (int i = 0; i < 10 && !lt_stop; i++) usleep(100000);
	}
	return NULL;
}

static void lt_thread_start(void)
{
	if (lt_thr_on) return;
	lt_stop = 0;
	if (!pthread_create(&lt_thr, NULL, lt_thread, NULL)) lt_thr_on = 1;
}

static void lt_thread_end(void)
{
	if (!lt_thr_on) return;
	lt_stop = 1;
	pthread_join(lt_thr, NULL);
	lt_thr_on = 0;
	lt_stop = 0;
}

// --- The clock ----------------------------------------------------------------

// The item ch plays at time t (unix seconds): its index, and its start and
// length in *start, *dur; -1 when there is none. Back When: the schedule.
// Spelunkr: the items in a loop from epoch, the first round from
// start_index, then from the first item (as MiSTerPlex's schedule.hpp).
static int lt_at(const lt_ch *ch, double t, double *start, double *dur)
{
	if (ch->kind == LT_PLUTO || !ch->n) return -1;
	if (ch->src == LT_BW)
	{
		int lo = 0, hi = ch->n - 1, found = -1;
		while (lo <= hi)
		{
			int mid = (lo + hi) / 2;
			if (ch->items[mid].start <= t) { found = mid; lo = mid + 1; }
			else hi = mid - 1;
		}
		if (found < 0 || t >= ch->items[found].start + ch->items[found].dur) return -1;
		*start = ch->items[found].start;
		*dur = ch->items[found].dur;
		return found;
	}
	double full = 0;
	for (int i = 0; i < ch->n; i++) full += ch->items[i].dur;
	double el = t - ch->epoch;
	if (full <= 0 || el < 0) return -1;
	int origin = ch->start_index >= 0 && ch->start_index < ch->n ? ch->start_index : 0;
	double into = el;
	if (el >= full)
	{
		into = fmod(el - full, full);
		origin = 0;
	}
	double acc = 0;
	for (int k = 0; k < ch->n; k++)
	{
		int i = (origin + k) % ch->n;
		double d = ch->items[i].dur;
		if (acc + d > into)
		{
			*start = t - (into - acc);
			*dur = d;
			return i;
		}
		acc += d;
	}
	return -1;
}

// The item after i (-1 none).
static int lt_after(const lt_ch *ch, int i)
{
	if (ch->src == LT_BW) return i + 1 < ch->n ? i + 1 : -1;
	return ch->n ? (i + 1) % ch->n : -1;
}

// --- The channel list as shown ------------------------------------------------

typedef struct
{
	lt_ch *ch;
	int num;
} lt_row;

static int lt_row_cmp(const void *a, const void *b)
{
	return ((const lt_row *)a)->num - ((const lt_row *)b)->num;
}

// Back When with its numbers, then Spelunkr from the next hundred (its dial
// added). Under lt_lock; the rows point into the tables.
static int lt_view(lt_row *rows, int max)
{
	int n = 0, top = 0;
	for (int i = 0; i < lt_bw.n && n < max; i++)
	{
		rows[n].ch = &lt_bw.ch[i];
		rows[n].num = lt_bw.ch[i].num;
		if (rows[n].num > top) top = rows[n].num;
		n++;
	}
	int base = lt_bw.n ? (top / 100 + 1) * 100 : 0;
	for (int i = 0; i < lt_sp.n && n < max; i++)
	{
		rows[n].ch = &lt_sp.ch[i];
		rows[n].num = base + lt_sp.ch[i].num;
		n++;
	}
	qsort(rows, n, sizeof(lt_row), lt_row_cmp);
	return n;
}

static int lt_find(const lt_row *rows, int n, int src, const char *id)
{
	for (int i = 0; i < n; i++)
		if (rows[i].ch->src == src && !strcmp(rows[i].ch->id, id)) return i;
	return -1;
}

// The selected channel (source and id: the tables change under the guide).
static int lt_sel_src;
static char lt_sel_id[64];

// Moves the selection by d rows (wrap: around the ends). Returns the row.
static int lt_move(int d, int wrap)
{
	static lt_row rows[LT_ROWS_MAX];
	pthread_mutex_lock(&lt_lock);
	int n = lt_view(rows, LT_ROWS_MAX);
	int i = lt_find(rows, n, lt_sel_src, lt_sel_id);
	if (i < 0) i = 0;
	if (n)
	{
		i += d;
		if (wrap) i = ((i % n) + n) % n;
		else i = i < 0 ? 0 : i >= n ? n - 1 : i;
		lt_sel_src = rows[i].ch->src;
		snprintf(lt_sel_id, sizeof(lt_sel_id), "%s", rows[i].ch->id);
		snprintf(lt_want, sizeof(lt_want), "%s", rows[i].ch->src == LT_SP ? rows[i].ch->id : "");
	}
	pthread_mutex_unlock(&lt_lock);
	return i;
}

// --- The screens --------------------------------------------------------------

#define LT_BG     fb_rgb(10, 18, 78)
#define LT_BAND   fb_rgb(22, 38, 128)
#define LT_CELL   fb_rgb(34, 60, 165)
#define LT_CELL2  fb_rgb(28, 50, 145)
#define LT_CELLS  fb_rgb(70, 104, 215)
#define LT_CHCELL fb_rgb(18, 30, 105)
#define LT_YELLOW fb_rgb(255, 214, 64)
#define LT_WHITE  fb_rgb(255, 255, 255)
#define LT_GREY   fb_rgb(175, 185, 220)
#define LT_BLACK  fb_rgb(0, 0, 0)

static void lt_clock_text(char *dst, size_t len, double t)
{
	time_t tt = (time_t)t;
	struct tm tm;
	localtime_r(&tt, &tm);
	strftime(dst, len, "%H:%M", &tm);
}

static void lt_date_text(char *dst, size_t len, double t)
{
	time_t tt = (time_t)t;
	struct tm tm;
	localtime_r(&tt, &tm);
	strftime(dst, len, "%d/%m/%y", &tm);
}

// The screens are drawn with the font of the audio screen (Inter: thin and
// proportional, more text in a row than the lists' glyphs), in a picture of
// 640 x 480 or 576 like the audio screen (inside the CRT; two lines into one
// at 240p and 288p) with audio_ui.c's drawing, then copied to the lists'
// frame buffer.
#define LT_CV_W 640
static uint32_t *lt_cv;
static int lt_cv_h;
static uint32_t *lt_cv_save;
static int lt_cv_save_w, lt_cv_save_h;

// Lines of the picture from lines of a 480-line one.
#define GY(v) ((v) * lt_cv_h / 480)

static int lt_cv_begin(void)
{
	if (!lt_cv) lt_cv = (uint32_t *)malloc((size_t)LT_CV_W * 576 * 4);
	if (!lt_cv) return 0;
	menu_begin();
	if (!fb_mem) { menu_end(); return 0; }
	lt_cv_h = (fb_h == 480 || fb_h == 240) ? 480 : 576;
	lt_cv_save = aui_buf;
	lt_cv_save_w = aui_w;
	lt_cv_save_h = aui.h;
	aui_buf = lt_cv;
	aui_w = LT_CV_W;
	aui.h = lt_cv_h;
	return 1;
}

static void lt_cv_end(void)
{
	aui_buf = lt_cv_save;
	aui_w = lt_cv_save_w;
	aui.h = lt_cv_save_h;
	const int W = LT_CV_W, H = lt_cv_h;
	// around the picture: its background
	uint32_t bg = lt_cv[0];
	for (int y = 0; y < fb_h; y++)
	{
		uint32_t *d = (uint32_t *)(fb_mem + (size_t)y * fb_stride);
		for (int x = 0; x < fb_w; x++) d[x] = bg;
	}
	int w = fb_w < W ? fb_w : W, ox = fb_w > W ? (fb_w - W) / 2 : 0;
	if (fb_h * 2 == H)
	{
		for (int y = 0; y < fb_h; y++)
		{
			uint32_t *d = (uint32_t *)(fb_mem + (size_t)y * fb_stride) + ox;
			const uint32_t *a = lt_cv + (size_t)(2 * y) * W, *b = a + W;
			for (int x = 0; x < w; x++) d[x] = ((a[x] >> 1) & 0x7F7F7F7Fu) + ((b[x] >> 1) & 0x7F7F7F7Fu) + (a[x] & b[x] & 0x01010101u);
		}
	}
	else
	{
		int oy = fb_h > H ? (fb_h - H) / 2 : 0, h = fb_h < H ? fb_h : H;
		for (int y = 0; y < h; y++)
			memcpy(fb_mem + (size_t)(y + oy) * fb_stride + (size_t)ox * 4, lt_cv + (size_t)y * W, (size_t)w * 4);
	}
	menu_end();
}

// Text (UTF-8, or Latin-1 from the translations) in the font's codes; the
// lists' arrows (0x10-0x13) on the font's own.
static void lt_lat(char *dst, size_t len, const char *s)
{
	aui_latin1(dst, len, s ? s : "");
	for (unsigned char *p = (unsigned char *)dst; *p; p++)
		if (*p >= 0x10 && *p <= 0x13) *p = (unsigned char)(0x81 + (*p - 0x10));
}

static int lt_txt_w(const afont_t *f, const char *s)
{
	char t[320];
	lt_lat(t, sizeof(t), s);
	return a_text_w(f, t);
}

// Text with its baseline at y, cut to w pixels (with an ellipsis); returns
// the x after it.
static int lt_txt(const afont_t *f, int x, int y, int w, const char *s, uint32_t c)
{
	if (w <= 0) return x;
	char t[320];
	lt_lat(t, sizeof(t), s);
	a_fit(f, t, w);
	return a_text(f, x, y, t, c);
}

static void lt_txt_r(const afont_t *f, int x, int y, const char *s, uint32_t c)
{
	char t[320];
	lt_lat(t, sizeof(t), s);
	a_text(f, x - a_text_w(f, t), y, t, c);
}

static void lt_txt_c(const afont_t *f, int x, int y, int w, const char *s, uint32_t c)
{
	char t[320];
	lt_lat(t, sizeof(t), s);
	a_fit(f, t, w);
	a_text(f, x - a_text_w(f, t) / 2, y, t, c);
}

// The cable guide: a thin header with the time, the selected programme
// below it, then the channels with the next 90 minutes in half hours.
static void lt_draw_guide(void)
{
	static lt_row rows[LT_ROWS_MAX];
	if (!lt_cv_begin()) return;
	const int W = LT_CV_W, H = lt_cv_h, x0 = 16, x1 = W - 16;
	a_rect(0, 0, W, H, LT_BG);

	double now = time(NULL);
	char clk[16], day[16], line[320];
	lt_clock_text(clk, sizeof(clk), now);
	lt_date_text(day, sizeof(day), now);
	a_text(&afont_small, x0, GY(20), "LIVE TV", LT_YELLOW);
	snprintf(line, sizeof(line), "%s   %s", day, clk);
	lt_txt_r(&afont_small, x1, GY(20), line, LT_WHITE);

	pthread_mutex_lock(&lt_lock);
	int n = lt_view(rows, LT_ROWS_MAX);
	int sel = lt_find(rows, n, lt_sel_src, lt_sel_id);
	if (sel < 0 && n)
	{
		sel = 0;
		lt_sel_src = rows[0].ch->src;
		snprintf(lt_sel_id, sizeof(lt_sel_id), "%s", rows[0].ch->id);
	}
	if (sel >= 0) snprintf(lt_want, sizeof(lt_want), "%s", rows[sel].ch->src == LT_SP ? rows[sel].ch->id : "");

	// the selected channel: now and next
	int by = GY(28), bh = GY(68);
	a_round(x0 - 6, by, x1 - x0 + 12, bh, 6, LT_BAND);
	if (sel >= 0)
	{
		lt_ch *ch = rows[sel].ch;
		double st = 0, d = 0;
		int i = lt_at(ch, now, &st, &d);
		char when[48] = "", a[16], b[16];
		if (ch->kind == LT_PLUTO) snprintf(when, sizeof(when), "%s", TR("In diretta"));
		else if (i >= 0)
		{
			lt_clock_text(a, sizeof(a), st);
			lt_clock_text(b, sizeof(b), st + d);
			snprintf(when, sizeof(when), "%s - %s", a, b);
		}
		int ww = lt_txt_w(&afont_text, when);
		snprintf(line, sizeof(line), "%d   %s", rows[sel].num, ch->name);
		lt_txt(&afont_text, x0, by + GY(21), x1 - x0 - ww - 16, line, LT_YELLOW);
		lt_txt_r(&afont_text, x1, by + GY(21), when, LT_WHITE);
		if (ch->kind == LT_PLUTO) snprintf(line, sizeof(line), "Pluto TV");
		else if (i >= 0) snprintf(line, sizeof(line), "%s", ch->items[i].title);
		else snprintf(line, sizeof(line), "%s", ch->n ? "" : TR("In caricamento"));
		lt_txt(&afont_text, x0, by + GY(42), x1 - x0, line, LT_WHITE);
		if (i >= 0)
		{
			char left[48];
			snprintf(left, sizeof(left), TR("%d min rimasti"), (int)((st + d - now) / 60) + 1);
			int lw = lt_txt_w(&afont_small, left);
			lt_txt_r(&afont_small, x1, by + GY(60), left, LT_GREY);
			int j = lt_after(ch, i);
			if (j >= 0)
			{
				lt_clock_text(a, sizeof(a), st + d);
				snprintf(line, sizeof(line), "%s %s  %s", TR("Dopo:"), a, ch->items[j].title);
				lt_txt(&afont_small, x0, by + GY(60), x1 - x0 - lw - 16, line, LT_GREY);
			}
		}
	}

	// the half hours
	int chw = 150, gx = x0 + chw, gwid = x1 - gx;
	double t0 = floor(now / 1800) * 1800, t1 = t0 + LT_SPAN;
	int hy = GY(112);
	for (int k = 0; k < 3; k++)
	{
		int tx = gx + k * gwid / 3;
		lt_clock_text(clk, sizeof(clk), t0 + k * 1800);
		a_rect(tx, hy - GY(11), 1, GY(13), LT_GREY);
		a_text(&afont_small, tx + 4, hy, clk, LT_GREY);
	}

	// the channels
	int top = GY(118), row_h = GY(22);
	int nrows = (H - GY(24) - top) / row_h;
	if (nrows < 1) nrows = 1;
	int first = sel - nrows / 2;
	if (first > n - nrows) first = n - nrows;
	if (first < 0) first = 0;
	int ty = (row_h + 9) / 2; // the baseline: small capitals are 9 pixels tall
	int shown = 0;
	for (int r = first; r < n && r < first + nrows; r++, shown++)
	{
		lt_ch *ch = rows[r].ch;
		int y = top + (r - first) * row_h, is_sel = r == sel;
		a_rect(x0, y + 1, chw - 2, row_h - 2, is_sel ? LT_YELLOW : LT_CHCELL);
		snprintf(line, sizeof(line), "%d   %s", rows[r].num, ch->name);
		lt_txt(&afont_small, x0 + 5, y + ty, chw - 12, line, is_sel ? LT_BLACK : LT_WHITE);
		double t = t0;
		for (int k = 0; k < 16 && t < t1; k++)
		{
			double st, d;
			int i = lt_at(ch, t, &st, &d);
			const char *what;
			double a = t, b = t1;
			if (i >= 0)
			{
				what = ch->items[i].title;
				if (st > a) a = st;
				if (st + d < b) b = st + d;
			}
			else if (ch->kind == LT_PLUTO) what = "Pluto TV";
			else what = ch->n ? "" : TR("In caricamento");
			int px0 = gx + (int)((a - t0) / LT_SPAN * gwid), px1 = gx + (int)((b - t0) / LT_SPAN * gwid);
			if (px1 - px0 > 3)
			{
				a_rect(px0 + 1, y + 1, px1 - px0 - 1, row_h - 2, is_sel ? LT_CELLS : (k & 1) ? LT_CELL2 : LT_CELL);
				char cut[260];
				snprintf(cut, sizeof(cut), "%s%s", i >= 0 && st < t0 ? "< " : "", what);
				lt_txt(&afont_small, px0 + 5, y + ty, px1 - px0 - 9, cut, LT_WHITE);
			}
			if (i < 0) break;
			t = st + d + 0.5;
		}
	}
	// now: a line down the programmes
	if (shown)
	{
		int nx = gx + (int)((now - t0) / LT_SPAN * gwid);
		a_rect_a(nx, hy - GY(4), 2, top - hy + GY(4) + shown * row_h, LT_YELLOW, 150);
	}
	if (!n)
	{
		const char *m = lt_status[0] ? TR("Carico la guida...") : TR("Nessun canale: controlla la rete");
		lt_txt(&afont_text, x0, top + GY(24), x1 - x0, m, LT_WHITE);
	}
	char status[96];
	snprintf(status, sizeof(status), "%s", lt_status);
	pthread_mutex_unlock(&lt_lock);

	if (status[0]) lt_txt_c(&afont_small, W / 2, GY(20), 300, status, LT_GREY);
	const char *help = PADK(TR("A Guarda  B Indietro  \x10\x11 Pagina  X Esci"));
	if (lt_txt_w(&afont_small, help) > x1 - x0) help = PADK(TR("A Guarda  B Indietro  X Esci"));
	lt_txt_c(&afont_small, W / 2, H - GY(8), x1 - x0, help, fb_rgb(230, 230, 230));
	lt_cv_end();
}

// What a channel plays now, copied out of the tables.
typedef struct
{
	int src, kind, num, idx;
	char id[64], name[48], pluto[40];
	char title[256], next[256];
	char url[1024], url2[1024], aid[160], afile[512];
	double offset;
	double start, end; // the programme's times (0: live, Pluto TV)
} lt_tune_t;

// The channel (src, id) now. after: the item that just ended (-1 none):
// when the clock still says it (the file was shorter), the next one from its
// start. Returns 0, -1 no channel or nothing scheduled, -2 its list is still
// being read.
static int lt_tune_info(int src, const char *id, int after, lt_tune_t *tu)
{
	static lt_row rows[LT_ROWS_MAX];
	memset(tu, 0, sizeof(*tu));
	pthread_mutex_lock(&lt_lock);
	int n = lt_view(rows, LT_ROWS_MAX);
	int r = lt_find(rows, n, src, id);
	if (r < 0) { pthread_mutex_unlock(&lt_lock); return -1; }
	lt_ch *ch = rows[r].ch;
	tu->src = ch->src;
	tu->kind = ch->kind;
	tu->num = rows[r].num;
	tu->idx = -1;
	snprintf(tu->id, sizeof(tu->id), "%s", ch->id);
	snprintf(tu->name, sizeof(tu->name), "%s", ch->name);
	snprintf(tu->pluto, sizeof(tu->pluto), "%s", ch->pluto);
	if (ch->kind == LT_PLUTO)
	{
		snprintf(tu->title, sizeof(tu->title), "Pluto TV - %s", TR("In diretta"));
		pthread_mutex_unlock(&lt_lock);
		return 0;
	}
	if (!ch->n) { pthread_mutex_unlock(&lt_lock); return ch->src == LT_SP ? -2 : -1; }
	double now = time(NULL), st = 0, d = 0;
	int i = lt_at(ch, now, &st, &d);
	double off = now - st;
	if (i < 0 && ch->src == LT_BW)
	{
		// between programmes: the next one from its start
		for (int k = 0; k < ch->n && i < 0; k++)
			if (ch->items[k].start > now) i = k;
		off = 0;
	}
	if (i < 0) { pthread_mutex_unlock(&lt_lock); return -1; }
	if (i == after || off > ch->items[i].dur - 3)
	{
		i = lt_after(ch, i);
		off = 0;
	}
	// the commercials left out: the next programme from its start
	for (int k = 0; i >= 0 && k < ch->n && ch->items[i].ad && !lt_opt("MC_LIVETV_ADS", 1); k++)
	{
		i = lt_after(ch, i);
		off = 0;
	}
	if (i < 0) { pthread_mutex_unlock(&lt_lock); return -1; }
	lt_item *it = &ch->items[i];
	tu->idx = i;
	tu->offset = off;
	tu->start = ch->src == LT_BW ? it->start : now - off;
	tu->end = tu->start + it->dur;
	snprintf(tu->title, sizeof(tu->title), "%s", it->title);
	int j = lt_after(ch, i);
	if (j >= 0) snprintf(tu->next, sizeof(tu->next), "%s", ch->items[j].title);
	if (it->url) snprintf(tu->url, sizeof(tu->url), "%s", it->url);
	if (it->url2) snprintf(tu->url2, sizeof(tu->url2), "%s", it->url2);
	if (it->id) snprintf(tu->aid, sizeof(tu->aid), "%s", it->id);
	if (it->file) snprintf(tu->afile, sizeof(tu->afile), "%s", it->file);
	pthread_mutex_unlock(&lt_lock);
	return 0;
}

// --- The channel's banner -----------------------------------------------------
//
// Like a pay TV box: a dark panel at the bottom with the channel's number
// and name in a black box, the programme with its times and the next one,
// the clock and the date. Grey only, so the same drawing goes in the layer
// of the controls over the picture (while it plays) and in the black screen
// (while the channel tunes).

static int lt_b_ovl; // drawing in: 1 the layer of the controls (frame buffer lines), 0 the picture of the screens

static void lt_plot(int x, int y, int v, int a)
{
	if (a <= 0) return;
	if (a > 255) a = 255;
	if (lt_b_ovl) ovl_px(x, y - ovl_y, (uint8_t)v, (uint8_t)a);
	else px_put(x, y, fb_rgb(v, v, v), a);
}

static void lt_brect(int x, int y, int w, int h, int v, int a)
{
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) lt_plot(x + i, y + j, v, a);
}

// Text in the font f, k pixels per font pixel, baseline y, cut to w pixels.
static int lt_btext(const afont_t *f, int k, int x, int y, int w, const char *s, int v)
{
	if (w <= 0) return x;
	char t[320];
	lt_lat(t, sizeof(t), s);
	a_fit(f, t, w / k);
	for (const unsigned char *c = (const unsigned char *)t; *c; c++)
	{
		const afont_glyph_t *g = &f->g[*c];
		const unsigned char *a = f->a + g->off;
		for (int j = 0; j < g->h * k; j++)
			for (int i = 0; i < g->w * k; i++)
			{
				int al = a[(j / k) * g->w + i / k];
				if (al) lt_plot(x + g->x * k + i, y + g->y * k + j, v, al);
			}
		x += g->adv * k;
	}
	return x;
}

static int lt_btext_w(const afont_t *f, int k, const char *s) { return lt_txt_w(f, s) * k; }

typedef struct { const afont_t *big, *mid, *sm; int k, pad, h; } lt_bfont_t;

// Fonts and height of the banner on a screen H lines tall.
static lt_bfont_t lt_bfonts(int H)
{
	lt_bfont_t b;
	b.big = H >= 400 ? &afont_title : &afont_text;
	b.mid = H >= 400 ? &afont_text : &afont_small;
	b.sm = &afont_small;
	b.k = H >= 900 ? 2 : 1;
	b.pad = H * 8 / 480;
	if (b.pad < 3) b.pad = 3;
	b.h = 2 * b.pad + b.k * (b.big->size * 82 + b.mid->size * 145 + b.sm->size * 340) / 100;
	return b;
}

// The banner of tu in a screen W x H, its panel from x mx to W - mx and from
// line top. state: a line in place of the programme's times (tuning, no
// signal); keys: the keys' line (NULL: none).
static void lt_banner(const lt_tune_t *tu, const char *state, const char *keys, int W, int H, int mx, int top)
{
	lt_bfont_t f = lt_bfonts(H);
	int k = f.k, pad = f.pad;
	int b1 = top + pad + k * f.big->size * 82 / 100;
	int b2 = b1 + k * f.mid->size * 145 / 100;
	int b3 = b2 + k * f.sm->size * 155 / 100;
	int b4 = b3 + k * f.sm->size * 155 / 100;
	int x1 = W - mx - pad;
	// the panel, a light line on its top
	lt_brect(mx, top, W - 2 * mx, f.h, 40, 205);
	lt_brect(mx, top, W - 2 * mx, H >= 400 ? 2 : 1, 200, 150);
	// the channel: its number large and its name in a black box
	int bx = mx + pad, bw = W * 96 / 640, bh = f.h - 2 * pad;
	lt_brect(bx, top + pad, bw, bh, 0, 235);
	char line[320], a[16], b[16];
	snprintf(line, sizeof(line), "%d", tu->num);
	int nw = lt_btext_w(f.big, k, line);
	lt_btext(f.big, k, bx + (bw - nw) / 2, b2, bw, line, 255);
	int namew = lt_btext_w(f.sm, k, tu->name);
	if (namew > bw - 8) namew = bw - 8;
	lt_btext(f.sm, k, bx + (bw - namew) / 2, b3 + (b4 - b3) / 2, bw - 8, tu->name, 210);
	// the clock, the date and the service on the right
	double now = time(NULL);
	lt_clock_text(a, sizeof(a), now);
	lt_date_text(b, sizeof(b), now);
	const char *svc = tu->kind == LT_PLUTO ? "Pluto TV" : tu->src == LT_SP ? "Spelunkr" : "Back When";
	int rw = lt_btext_w(f.big, k, a);
	if (lt_btext_w(f.mid, k, b) > rw) rw = lt_btext_w(f.mid, k, b);
	if (lt_btext_w(f.sm, k, svc) > rw) rw = lt_btext_w(f.sm, k, svc);
	lt_btext(f.big, k, x1 - lt_btext_w(f.big, k, a), b1, rw, a, 255);
	lt_btext(f.mid, k, x1 - lt_btext_w(f.mid, k, b), b2, rw, b, 220);
	lt_btext(f.sm, k, x1 - lt_btext_w(f.sm, k, svc), b3, rw, svc, 180);
	// the programme
	int tx = bx + bw + 3 * pad / 2, tw = x1 - rw - 2 * pad - tx;
	lt_btext(f.big, k, tx, b1, tw, tu->title[0] ? tu->title : tu->name, 255);
	if (state) lt_btext(f.mid, k, tx, b2, tw, state, 255);
	else if (tu->kind == LT_PLUTO || !(tu->end > tu->start)) lt_btext(f.mid, k, tx, b2, tw, TR("In diretta"), 220);
	else
	{
		lt_clock_text(a, sizeof(a), tu->start);
		lt_clock_text(b, sizeof(b), tu->end);
		snprintf(line, sizeof(line), "%s - %s", a, b);
		lt_btext(f.mid, k, tx, b2, tw, line, 220);
	}
	if (tu->next[0])
	{
		lt_clock_text(a, sizeof(a), tu->end);
		if (tu->end > tu->start) snprintf(line, sizeof(line), "%s %s  %s", TR("Dopo:"), a, tu->next);
		else snprintf(line, sizeof(line), "%s %s", TR("Dopo:"), tu->next);
		lt_btext(f.sm, k, tx, b3, tw, line, 190);
	}
	if (keys) lt_btext(f.sm, k, tx, b4, x1 - tx, keys, 160);
}

// The black screen with the banner (tuning, no signal).
static void lt_draw_black(const lt_tune_t *tu, const char *state, const char *keys)
{
	if (!lt_cv_begin()) return;
	a_rect(0, 0, LT_CV_W, lt_cv_h, LT_BLACK);
	lt_b_ovl = 0;
	lt_bfont_t f = lt_bfonts(lt_cv_h);
	lt_banner(tu, state, keys, LT_CV_W, lt_cv_h, 8, lt_cv_h - GY(20) - f.h);
	lt_cv_end();
}

// No picture on this channel: waits for a key, or secs and then tries again.
// Returns 1 / -1 channel up / down, 2 the guide, 3 quit, 0 try again.
static int lt_no_signal(const lt_tune_t *tu, const char *state, double secs)
{
	lt_draw_black(tu, state, PADK(TR("\x12\x13 Canale  B Guida  X Esci")));
	double until = now_seconds() + secs;
	while (!quit_requested && now_seconds() < until)
	{
		int code = wait_key_for(0.5);
		switch (code)
		{
		case KEY_UP: case KEY_NEXTSONG: return 1;
		case KEY_DOWN: case KEY_PREVIOUSSONG: return -1;
		case KEY_ESC: case KEY_BACKSPACE: return 2;
		case KEY_TAB:
			if (menu_confirm(TR(MMC_EXIT_QUESTION))) return 3;
			lt_draw_black(tu, state, PADK(TR("\x12\x13 Canale  B Guida  X Esci")));
			break;
		}
	}
	return quit_requested ? 3 : 0;
}

// --- Internet Archive and Pluto TV --------------------------------------------

// The file of an Internet Archive item on its server (that address answers
// ranges; archive.org/download/ goes there through a redirect): asked with
// the metadata API, kept for the next time.
static void lt_archive_url(const char *id, const char *file, char *url, size_t len)
{
	static struct { char id[160], host[96], dir[256]; } known[32];
	static int next;
	char pid[480], pfile[1536];
	lt_pct(pid, sizeof(pid), id, 0);
	lt_pct(pfile, sizeof(pfile), file, 1);
	int k = -1;
	for (int i = 0; i < 32 && k < 0; i++)
		if (known[i].id[0] && !strcmp(known[i].id, id)) k = i;
	if (k < 0)
	{
		char q[600], host[96] = "", dir[256] = "";
		snprintf(q, sizeof(q), "https://archive.org/metadata/%s/d1", pid);
		char *t = lt_get(q, 0, 1 << 16, NULL);
		jv *v = jv_parse(t);
		jf_ascii(host, sizeof(host), jv_str(v, "result"));
		jv_free(v);
		free(t);
		snprintf(q, sizeof(q), "https://archive.org/metadata/%s/dir", pid);
		t = host[0] ? lt_get(q, 0, 1 << 16, NULL) : NULL;
		v = jv_parse(t);
		snprintf(dir, sizeof(dir), "%s", jv_str(v, "result"));
		jv_free(v);
		free(t);
		if (host[0] && dir[0] == '/' && !strchr(host, '/'))
		{
			k = next;
			next = (next + 1) % 32;
			snprintf(known[k].id, sizeof(known[k].id), "%s", id);
			snprintf(known[k].host, sizeof(known[k].host), "%s", host);
			snprintf(known[k].dir, sizeof(known[k].dir), "%s", dir);
		}
	}
	if (k >= 0) snprintf(url, len, "https://%s%s/%s", known[k].host, known[k].dir, pfile);
	else snprintf(url, len, "https://archive.org/download/%s/%s", pid, pfile);
}

// Pluto TV's session (boot): kept for as long as it says.
static char lt_pl_stitcher[256], lt_pl_params[2048], lt_pl_token[4096], lt_pl_dev[40];
static double lt_pl_until;

static int lt_pluto_boot(void)
{
	double now = time(NULL);
	if (lt_pl_token[0] && now < lt_pl_until) return 0;
	if (!lt_pl_dev[0])
	{
		// a made-up device, new at every start of the player (UUID v4)
		unsigned char b[16];
		FILE *f = fopen("/dev/urandom", "rb");
		if (!f || fread(b, 1, 16, f) != 16) for (int i = 0; i < 16; i++) b[i] = (unsigned char)rand();
		if (f) fclose(f);
		b[6] = (b[6] & 0x0F) | 0x40;
		b[8] = (b[8] & 0x3F) | 0x80;
		snprintf(lt_pl_dev, sizeof(lt_pl_dev), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
			b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
	}
	char url[600];
	snprintf(url, sizeof(url), "%s&clientID=%s&deviceId=%s", LT_PLUTO_BOOT, lt_pl_dev, lt_pl_dev);
	char *t = lt_get(url, 0, 1 << 20, NULL);
	jv *v = jv_parse(t);
	snprintf(lt_pl_stitcher, sizeof(lt_pl_stitcher), "%s", jv_str(jv_get(v, "servers"), "stitcher"));
	snprintf(lt_pl_params, sizeof(lt_pl_params), "%s", jv_str(v, "stitcherParams"));
	snprintf(lt_pl_token, sizeof(lt_pl_token), "%s", jv_str(v, "sessionToken"));
	double refresh = jv_num(v, "refreshInSec", 3600);
	jv_free(v);
	free(t);
	if (!lt_pl_stitcher[0] || strncmp(lt_pl_stitcher, "http", 4))
	{
		printf("mediacenter: Live TV: Pluto TV gave no session\n");
		lt_pl_token[0] = 0;
		return -1;
	}
	if (refresh < 60) refresh = 60;
	if (refresh > 8 * 3600) refresh = 8 * 3600;
	lt_pl_until = now + refresh;
	printf("mediacenter: Live TV: Pluto TV session for %.0f min\n", refresh / 60);
	return 0;
}

// True when s contains word, whatever the case.
static int lt_has(const char *s, const char *word)
{
	size_t n = strlen(word);
	for (; *s; s++)
		if (!strncasecmp(s, word, n)) return 1;
	return 0;
}

// uri of a playlist line made absolute against base.
static void lt_resolve(char *dst, size_t len, const char *base, const char *uri)
{
	if (!strncmp(uri, "http://", 7) || !strncmp(uri, "https://", 8)) { snprintf(dst, len, "%s", uri); return; }
	char b[2048];
	snprintf(b, sizeof(b), "%s", base);
	char *q = strchr(b, '?');
	if (q) *q = 0;
	if (uri[0] == '/')
	{
		char *host = strstr(b, "://");
		char *slash = host ? strchr(host + 3, '/') : NULL;
		if (slash) *slash = 0;
		snprintf(dst, len, "%s%s", b, uri);
		return;
	}
	char *last = strrchr(b, '/');
	if (last) last[1] = 0;
	snprintf(dst, len, "%s%s", b, uri);
}

// The stream of Pluto TV channel chid: the variant of its master playlist
// with the most lines up to 576 (H.264), or the master itself when the sound
// is a playlist of its own (FFmpeg then picks the variant).
static int lt_pluto_url(const char *chid, char *url, size_t len)
{
	if (lt_pluto_boot()) return -1;
	char tok[6144], master[8192];
	lt_pct(tok, sizeof(tok), lt_pl_token, 0);
	snprintf(master, sizeof(master), "%s/v2/stitch/hls/channel/%s/master.m3u8?%s&jwt=%s&masterJWTPassthrough=true",
		lt_pl_stitcher, chid, lt_pl_params, tok);
	char *text = lt_get(master, 0, 1 << 20, NULL);
	if (!text || strncmp(text, "#EXTM3U", 7))
	{
		free(text);
		// the session may have ended early: a new one next time
		lt_pl_token[0] = 0;
		return -1;
	}
	int best_h = 0, best_bw = 0, best_w = 0, best_fits = 0, sep_audio = 0, drm = 0;
	char best[2048] = "";
	int h = 0, w = 0, bw = 0, ok = 0, pending = 0;
	char *save = NULL;
	for (char *line = strtok_r(text, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save))
	{
		if (!strncmp(line, "#EXT-X-MEDIA:", 13) && strstr(line, "TYPE=AUDIO") && strstr(line, "URI=")) sep_audio = 1;
		if ((!strncmp(line, "#EXT-X-SESSION-KEY:", 19) || !strncmp(line, "#EXT-X-KEY:", 11)) &&
			(lt_has(line, "widevine") || lt_has(line, "fairplay") || lt_has(line, "playready") || lt_has(line, "sample-aes")))
			drm = 1;
		if (!strncmp(line, "#EXT-X-STREAM-INF:", 18))
		{
			char *p;
			h = w = bw = 0;
			if ((p = strstr(line, "RESOLUTION="))) sscanf(p + 11, "%dx%d", &w, &h);
			if ((p = strstr(line, "BANDWIDTH="))) bw = atoi(p + 10);
			p = strstr(line, "CODECS=\"");
			ok = !p || strstr(p, "avc");
			pending = 1;
			continue;
		}
		if (line[0] == '#' || !pending) continue;
		pending = 0;
		if (!ok) continue;
		// Up to DVD size (without a size: up to 2.5 Mbit/s): the most lines,
		// then the most bits. None fits: the fewest lines.
		int fits = h > 0 ? h <= 576 : bw <= 2500000;
		int hh = h > 0 ? h : (fits ? 0 : 9999);
		int better;
		if (!best[0]) better = 1;
		else if (fits != best_fits) better = fits;
		else if (fits) better = hh > best_h || (hh == best_h && bw > best_bw);
		else better = hh < best_h || (hh == best_h && bw < best_bw);
		if (better)
		{
			lt_resolve(best, sizeof(best), master, line);
			best_h = hh;
			best_w = w;
			best_bw = bw;
			best_fits = fits;
		}
	}
	free(text);
	if (drm)
	{
		printf("mediacenter: Live TV: Pluto TV channel %s is protected (DRM)\n", chid);
		return -1;
	}
	if (!best[0]) snprintf(url, len, "%s", master);
	else if (sep_audio)
	{
		printf("mediacenter: Live TV: Pluto TV sound in its own playlist: the whole master playlist is opened\n");
		snprintf(url, len, "%s", master);
	}
	else
	{
		printf("mediacenter: Live TV: Pluto TV variant %dx%d, %.2f Mbit/s\n", best_w, best_h, best_bw / 1e6);
		snprintf(url, len, "%s", best);
	}
	return 0;
}

// --- Watching -----------------------------------------------------------------

static int lt_cmd;          // set by the keys: 1 / -1 channel up / down, 2 the guide
static int lt_live_kind;
static char lt_osd_state[96], lt_osd_info[512];

static legend_t legend_live[] =
{
	{ "\x12 \x13", "Canale" },
	{ "SELECT", "Formato" },
	{ "B", "Guida" },
	{ "X", "Esci" },
};

static int lt_key_hook(int code)
{
	switch (code)
	{
	case KEY_UP: case KEY_NEXTSONG: lt_cmd = 1; return 2;
	case KEY_DOWN: case KEY_PREVIOUSSONG: lt_cmd = -1; return 2;
	case KEY_ESC: case KEY_BACKSPACE: lt_cmd = 2; return 2;
	// Y and A: the channel's banner (every key shows it)
	case KEY_SPACE: return 1;
	// television: no pause and no jumps
	case KEY_ENTER: case KEY_PLAY: case KEY_PLAYCD: case KEY_PAUSE: case KEY_PAUSECD: case KEY_PLAYPAUSE:
	case KEY_LEFT: case KEY_RIGHT: case KEY_PAGEUP: case KEY_PAGEDOWN:
	case KEY_FASTFORWARD: case KEY_REWIND: case KEY_STOP: case KEY_STOPCD:
		return 1;
	}
	return 0;
}

static void lt_osd_hook(osd_info_t *info)
{
	if (info->state == ST_PLAY) info->state_label = lt_osd_state;
	info->audio_label = lt_osd_info;
	info->legend = legend_live;
	info->legend_n = sizeof(legend_live) / sizeof(legend_live[0]);
	if (lt_live_kind == LT_PLUTO) info->time = info->duration = 0;
}

static lt_tune_t lt_playing; // the channel on screen: its banner

// The controls while a channel plays: its banner in the layer, at the bottom
// of the picture. The exit question and the format box keep the usual ones.
static int lt_osd_draw(const osd_info_t *info)
{
	if (info->confirm_exit || info->format_label || !ovl_a || !ovl_cap) return 0;
	lt_bfont_t f = lt_bfonts(fb_h);
	int bm = fb_h * 16 / 480;
	int rows = f.h + bm + 2;
	int most = fb_h / 2;
	if (acc.on && fb_w > 0 && (int)(ACC_OVL_LEN / ((size_t)fb_w * 2)) < most) most = (int)(ACC_OVL_LEN / ((size_t)fb_w * 2));
	if (rows > most) return 0;
	ovl_band(fb_h - rows);
	memset(ovl_a, 0, (size_t)fb_w * ovl_h);
	memset(ovl_v, 0, (size_t)fb_w * ovl_h);
	lt_b_ovl = 1;
	lt_banner(&lt_playing, NULL, PADK(TR("\x12\x13 Canale  B Guida  X Esci")), fb_w, fb_h, safe_x(), fb_h - bm - f.h);
	ovl_smooth();
	ovl_gen++;
	return 1;
}

static void lt_media_opts(int hls)
{
	lt_set_opts(&media_opts, 0);
	av_dict_set(&media_opts, "reconnect", "1", 0);
	av_dict_set(&media_opts, "reconnect_on_network_error", "1", 0);
	av_dict_set(&media_opts, "reconnect_delay_max", "5", 0);
	if (hls)
	{
		av_dict_set(&media_opts, "http_persistent", "1", 0);
		av_dict_set(&media_opts, "http_multiple", "1", 0);
	}
}

// Watches the selected channel; up / down change it. Returns 1 to quit the
// application, 0 back to the guide.
static int lt_watch(void)
{
	int after = -1;
	for (;;)
	{
		if (quit_requested) return 1;
		lt_tune_t tu;
		int r = lt_tune_info(lt_sel_src, lt_sel_id, after, &tu);
		after = -1;
		int cmd = 0;
		if (r == -1 && !tu.name[0]) return 0; // the channel left the list
		if (r)
		{
			cmd = lt_no_signal(&tu, r == -2 ? TR("Carico la guida...") : TR("Nessun segnale"), r == -2 ? 2 : 10);
		}
		else
		{
			lt_draw_black(&tu, TR("Sintonizzo..."), NULL);
			char url[8192];
			int ok = 1;
			if (tu.kind == LT_PLUTO) ok = !lt_pluto_url(tu.pluto, url, sizeof(url));
			else if (tu.aid[0]) lt_archive_url(tu.aid, tu.afile, url, sizeof(url));
			else snprintf(url, sizeof(url), "%s", tu.url);
			int opened = 0;
			if (ok)
			{
				if (boot_wait()) return 0;
				char shown[160];
				lt_log_url(shown, sizeof(shown), url);
				printf("mediacenter: Live TV: CH %d %s: %s at %.0f s (%s)\n", tu.num, tu.name, tu.title, tu.offset, shown);
				lt_media_opts(tu.kind == LT_PLUTO);
				opened = !media_open(url);
				if (!opened && tu.url2[0])
				{
					av_dict_free(&media_opts);
					lt_media_opts(0);
					opened = !media_open(tu.url2);
				}
				if (!opened) av_dict_free(&media_opts);
			}
			if (!opened) cmd = lt_no_signal(&tu, TR("Nessun segnale"), 10);
			else
			{
				if (mc.vstream >= 0 && mc.vdec && mc.vdec->height > 576)
					printf("mediacenter: Live TV: %dx%d, above DVD size: the ARM may not keep up\n", mc.vdec->width, mc.vdec->height);
				snprintf(mc.title, sizeof(mc.title), "%s", tu.title);
				snprintf(lt_osd_state, sizeof(lt_osd_state), "CH %d %s", tu.num, tu.name);
				if (tu.next[0]) snprintf(lt_osd_info, sizeof(lt_osd_info), "%s  -  %s %s", tu.title, TR("Dopo:"), tu.next);
				else snprintf(lt_osd_info, sizeof(lt_osd_info), "%s", tu.title);
				lt_live_kind = tu.kind;
				lt_playing = tu;
				lt_cmd = 0;
				play_key_hook = lt_key_hook;
				play_osd_hook = lt_osd_hook;
				play_osd_draw = lt_osd_draw;
				native_retry();
				native_fb = !mc.audio_only && !getenv("MC_ARMSCALE");
				play_from = tu.offset > 1 ? tu.offset : -1;
				int res = media_play(1);
				play_key_hook = NULL;
				play_osd_hook = NULL;
				play_osd_draw = NULL;
				native_fb = 0;
				if (!(mc.audio_only && fb_menu)) fb_native(0, 0, 0);
				media_close();
				av_dict_free(&media_opts);
				if (res == END_QUIT) return 1;
				if (res == END_BACK) return 0;
				if (res == END_GOTO) cmd = lt_cmd;
				// the programme ended: the next one on this channel
				else if (tu.kind != LT_PLUTO) after = tu.idx;
			}
		}
		if (cmd == 3) return 1;
		if (cmd == 2) return 0;
		if (cmd == 1 || cmd == -1) lt_move(cmd, 1);
	}
}

// The Live TV source: the guide. Returns 1 to quit the application.
static int lt_browse(void)
{
	jf_net_init();
	if (lt_ca_state < 0) lt_ca_find();
	if (time(NULL) < 1700000000)
		printf("mediacenter: Live TV: the clock of the MiSTer is not set (no network time?): the schedules will not match\n");
	lt_thread_start();
	int ret = 0;
	for (;;)
	{
		lt_draw_guide();
		int code = wait_key_for(1.0);
		if (quit_requested) { ret = 1; break; }
		if (!code) continue;
		int sy = menu_sy(), rows = (fb_h - 26 * sy - 80 * sy) / (15 * sy);
		if (rows < 1) rows = 1;
		if (code == KEY_UP) lt_move(-1, 1);
		else if (code == KEY_DOWN) lt_move(1, 1);
		else if (code == KEY_LEFT || code == KEY_PAGEUP) lt_move(-rows, 0);
		else if (code == KEY_RIGHT || code == KEY_PAGEDOWN) lt_move(rows, 0);
		else if (code == KEY_ENTER || code == KEY_PLAY)
		{
			if (!lt_sel_id[0]) continue;
			if (lt_watch()) { ret = 1; break; }
		}
		else if (code == KEY_ESC || code == KEY_BACKSPACE) break;
		else if (code == KEY_TAB)
		{
			if (menu_confirm(TR(MMC_EXIT_QUESTION))) { ret = 1; break; }
		}
	}
	lt_thread_end();
	return ret;
}
