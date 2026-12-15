// Index (MP4 header) cache for Live TV's Internet Archive files.
//
// An MP4's index (its moov box) lists every picture of the file: for a
// programme of hours it is 5-35 MB, and FFmpeg reads all of it before the
// first picture. Live TV comes back to the same files over and over (a
// channel shows its programme for hours; zapping goes back and forth), so
// the bytes FFmpeg reads while opening a file (its index, the first second
// of the pictures) are kept on the SD card, and the next open of that file
// is served from there with no network at all until the jump to the
// scheduled place. The channels above and below get theirs in the
// background (hc_prefetch) while a channel plays.
//
// The idea is MiSTerPlex's (flynnsbit/misterplex-cast, spelunkr/
// header_cache*.hpp); this is our own code.
//
// A custom AVIOContext: reads covered by kept bytes come from memory; the
// others from FFmpeg's own http(s), opened only at the first read that needs
// it, at that offset (one connection instead of one at 0 and one for the
// jump). Included in mediacenter.c (rd_interrupt, media_opts).

#include <ctype.h>

#define HC_DIR "/media/fat/linux/mmc_livetv/hdr"
#define HC_MAGIC "MMCHC001"
#define HC_MAX_ENTRY (40LL << 20)    // one file's kept bytes
#define HC_MAX_DIR (320LL << 20)     // all of them on the card
#define HC_MIN_FREE (512LL << 20)    // the card's free space left alone
#define HC_PROBE_BYTES (768 << 10)   // the pictures kept after the index (prefetch)

typedef struct
{
	int64_t off, len, cap;
	uint8_t *data;
} hc_range;

struct hc_io
{
	char url[8192], key[1024];
	AVDictionary *opts;
	AVIOInterruptCB icb;
	AVIOContext *pb, *inner;
	int64_t pos, inner_pos, size;
	hc_range *r;               // kept bytes (from the card, and read now)
	int nr, ncap, loaded;      // loaded: ranges that came from the card
	int recording, dirty, bad;
	int64_t kept, net;         // bytes kept; bytes read from the network
};

// Told the address a redirect led to (archive.org/download -> its server):
// Live TV keeps the server of the item (livetv.c).
static void (*hc_location_cb)(const char *loc);

static int hc_disabled(void)
{
	const char *e = getenv("MC_LIVETV_HDRCACHE");
	return e && !strcmp(e, "0");
}

// The key of a file: an Internet Archive item's path is the same on all of
// its servers (archive.org/download/<id>/<file>, <server>/<n>/items/<id>/<file>);
// percent escapes decoded, as the schedules and we write them differently.
static void hc_key(const char *url, char *key, size_t len)
{
	const char *s = url, *p;
	if (strstr(url, "archive.org/"))
	{
		if ((p = strstr(url, "/items/"))) s = p + 7;
		else if ((p = strstr(url, "/download/"))) s = p + 10;
	}
	size_t o = 0;
	if (s != url) { snprintf(key, len, "ia:"); o = 3; }
	for (p = s; *p && *p != '?' && o + 1 < len; p++)
	{
		if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2]))
		{
			char hx[3] = { p[1], p[2], 0 };
			key[o++] = (char)strtol(hx, NULL, 16);
			p += 2;
		}
		else key[o++] = *p;
	}
	key[o] = 0;
}

static void hc_path(const char *key, char *path, size_t len)
{
	uint64_t h = 1469598103934665603ULL; // FNV-1a
	for (const unsigned char *p = (const unsigned char *)key; *p; p++) { h ^= *p; h *= 1099511628211ULL; }
	snprintf(path, len, HC_DIR "/%016llx.hdr", (unsigned long long)h);
}

static int hc_has(const char *url)
{
	char key[1024], path[256];
	hc_key(url, key, sizeof(key));
	hc_path(key, path, sizeof(path));
	return access(path, R_OK) == 0;
}

static void hc_free_ranges(hc_range *r, int n)
{
	for (int i = 0; i < n; i++) free(r[i].data);
	free(r);
}

// --- The card -------------------------------------------------------------------

static int hc_rd64(FILE *f, int64_t *v) { return fread(v, 8, 1, f) == 1; }

// The kept bytes of key: 0 when there are some (ranges, the file's size).
static int hc_load(const char *key, hc_range **out, int *nout, int64_t *size)
{
	char path[256], k[1024];
	hc_path(key, path, sizeof(path));
	FILE *f = fopen(path, "rb");
	if (!f) return -1;
	char magic[8];
	int32_t klen = 0, n = 0;
	hc_range *r = NULL;
	int ok = fread(magic, 8, 1, f) == 1 && !memcmp(magic, HC_MAGIC, 8) &&
		fread(&klen, 4, 1, f) == 1 && klen > 0 && klen < (int)sizeof(k) && fread(k, klen, 1, f) == 1 &&
		hc_rd64(f, size) && fread(&n, 4, 1, f) == 1 && n > 0 && n < 4096;
	if (ok)
	{
		k[klen] = 0;
		ok = !strcmp(k, key); // another file with the same hash: not ours
	}
	int64_t total = 0;
	if (ok) ok = (r = (hc_range *)calloc(n, sizeof(*r))) != NULL;
	for (int i = 0; ok && i < n; i++)
	{
		ok = hc_rd64(f, &r[i].off) && hc_rd64(f, &r[i].len) && r[i].off >= 0 && r[i].len > 0 &&
			(total += r[i].len) <= HC_MAX_ENTRY && (r[i].data = (uint8_t *)malloc(r[i].len)) &&
			fread(r[i].data, r[i].len, 1, f) == 1;
		r[i].cap = r[i].len;
	}
	fclose(f);
	if (!ok)
	{
		if (r) hc_free_ranges(r, n);
		return -1;
	}
	utime(path, NULL); // the last use: the oldest go first when the card is full
	*out = r;
	*nout = n;
	return 0;
}

// The oldest entries go until all fit in HC_MAX_DIR.
static void hc_evict(const char *keep)
{
	DIR *d = opendir(HC_DIR);
	if (!d) return;
	struct { char name[64]; time_t t; off_t size; } e[512];
	int n = 0;
	int64_t total = 0;
	struct dirent *de;
	while ((de = readdir(d)) && n < 512)
	{
		if (!strstr(de->d_name, ".hdr") || strlen(de->d_name) >= sizeof(e[0].name)) continue;
		char p[320];
		struct stat st;
		snprintf(p, sizeof(p), HC_DIR "/%s", de->d_name);
		if (stat(p, &st)) continue;
		snprintf(e[n].name, sizeof(e[n].name), "%s", de->d_name);
		e[n].t = st.st_mtime;
		e[n].size = st.st_size;
		total += st.st_size;
		n++;
	}
	closedir(d);
	while (total > HC_MAX_DIR)
	{
		int old = -1;
		for (int i = 0; i < n; i++)
			if (e[i].size >= 0 && strcmp(e[i].name, keep) && (old < 0 || e[i].t < e[old].t)) old = i;
		if (old < 0) break;
		char p[320];
		snprintf(p, sizeof(p), HC_DIR "/%s", e[old].name);
		unlink(p);
		total -= e[old].size;
		e[old].size = -1;
	}
}

typedef struct
{
	char key[1024];
	int64_t size;
	hc_range *r;
	int n;
} hc_job;

static volatile int hc_writing;

// Writes an entry (in the background: the SD card may be slow) and frees it.
static void *hc_store_thread(void *arg)
{
	hc_job *j = (hc_job *)arg;
	char path[256], tmp[300];
	hc_path(j->key, path, sizeof(path));
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	mkdir("/media/fat/linux/mmc_livetv", 0755);
	mkdir(HC_DIR, 0755);
	struct statvfs vs;
	int64_t total = 0;
	for (int i = 0; i < j->n; i++) total += j->r[i].len;
	int ok = !statvfs(HC_DIR, &vs) && (int64_t)vs.f_bavail * vs.f_frsize > HC_MIN_FREE + total;
	FILE *f = ok ? fopen(tmp, "wb") : NULL;
	if (f)
	{
		int32_t klen = strlen(j->key), n = j->n;
		ok = fwrite(HC_MAGIC, 8, 1, f) == 1 && fwrite(&klen, 4, 1, f) == 1 && fwrite(j->key, klen, 1, f) == 1 &&
			fwrite(&j->size, 8, 1, f) == 1 && fwrite(&n, 4, 1, f) == 1;
		for (int i = 0; ok && i < j->n; i++)
			ok = fwrite(&j->r[i].off, 8, 1, f) == 1 && fwrite(&j->r[i].len, 8, 1, f) == 1 &&
				fwrite(j->r[i].data, j->r[i].len, 1, f) == 1;
		if (fclose(f)) ok = 0;
		if (ok) ok = !rename(tmp, path);
		if (!ok) unlink(tmp);
	}
	else ok = 0;
	if (ok)
	{
		const char *base = strrchr(path, '/');
		hc_evict(base ? base + 1 : path);
		printf("mediacenter: Live TV: index kept on the card (%.1f MB)\n", total / 1048576.0);
	}
	else printf("mediacenter: Live TV: index not kept (card full or not writable)\n");
	hc_free_ranges(j->r, j->n);
	free(j);
	__atomic_sub_fetch(&hc_writing, 1, __ATOMIC_RELEASE);
	return NULL;
}

// Hands the ranges to a writer (they are freed there).
static void hc_store(const char *key, int64_t size, hc_range *r, int n)
{
	hc_job *j = (hc_job *)calloc(1, sizeof(*j));
	pthread_t th;
	// one write at a time is enough; a second waits for the next visit
	if (!j || __atomic_add_fetch(&hc_writing, 1, __ATOMIC_ACQUIRE) > 1)
	{
		if (j) __atomic_sub_fetch(&hc_writing, 1, __ATOMIC_RELEASE);
		free(j);
		hc_free_ranges(r, n);
		return;
	}
	snprintf(j->key, sizeof(j->key), "%s", key);
	j->size = size;
	j->r = r;
	j->n = n;
	if (pthread_create(&th, NULL, hc_store_thread, j))
	{
		__atomic_sub_fetch(&hc_writing, 1, __ATOMIC_RELEASE);
		hc_free_ranges(r, n);
		free(j);
		return;
	}
	pthread_detach(th);
}

// --- The AVIOContext ------------------------------------------------------------

static hc_range *hc_find(struct hc_io *h, int64_t pos)
{
	for (int i = 0; i < h->nr; i++)
		if (pos >= h->r[i].off && pos < h->r[i].off + h->r[i].len) return &h->r[i];
	return NULL;
}

// The first kept byte after pos (a network read stops there).
static int64_t hc_next(struct hc_io *h, int64_t pos)
{
	int64_t n = INT64_MAX;
	for (int i = 0; i < h->nr; i++)
		if (h->r[i].off > pos && h->r[i].off < n) n = h->r[i].off;
	return n;
}

static void hc_record(struct hc_io *h, int64_t pos, const uint8_t *b, int n)
{
	if (!h->recording || n <= 0) return;
	if (h->kept + n > HC_MAX_ENTRY) { h->recording = 0; return; } // too big to keep
	hc_range *r = NULL;
	for (int i = h->loaded; i < h->nr; i++)
		if (h->r[i].off + h->r[i].len == pos) { r = &h->r[i]; break; }
	if (!r)
	{
		if (h->nr == h->ncap)
		{
			int c = h->ncap ? h->ncap * 2 : 8;
			hc_range *nr = (hc_range *)realloc(h->r, c * sizeof(*nr));
			if (!nr) { h->recording = 0; return; }
			h->r = nr;
			h->ncap = c;
		}
		r = &h->r[h->nr++];
		memset(r, 0, sizeof(*r));
		r->off = pos;
	}
	if (r->len + n > r->cap)
	{
		int64_t c = r->cap ? r->cap * 2 : 256 << 10;
		while (c < r->len + n) c *= 2;
		uint8_t *d = (uint8_t *)realloc(r->data, c);
		if (!d) { h->recording = 0; return; }
		r->data = d;
		r->cap = c;
	}
	memcpy(r->data + r->len, b, n);
	r->len += n;
	h->kept += n;
	h->dirty = 1;
}

// The network at pos: opened at the first need, at that offset.
static int hc_net_at(struct hc_io *h, int64_t pos)
{
	if (h->inner && h->inner_pos == pos) return 0;
	if (h->inner)
	{
		int64_t r = avio_seek(h->inner, pos, SEEK_SET);
		if (r >= 0) { h->inner_pos = pos; return 0; }
		avio_closep(&h->inner);
	}
	AVDictionary *o = NULL;
	if (h->opts) av_dict_copy(&o, h->opts, 0);
	if (pos > 0) av_dict_set_int(&o, "offset", pos, 0);
	int err = avio_open2(&h->inner, h->url, AVIO_FLAG_READ, &h->icb, &o);
	av_dict_free(&o);
	if (err < 0) return err;
	h->inner_pos = pos;
	// a redirect followed: the next connections go straight there
	uint8_t *loc = NULL;
	if (av_opt_get(h->inner, "location", AV_OPT_SEARCH_CHILDREN, &loc) >= 0 && loc)
	{
		const char *l = (const char *)loc;
		if (!strncmp(l, "https://", 8) && strcmp(l, h->url) && strlen(l) < sizeof(h->url))
		{
			if (hc_location_cb) hc_location_cb(l);
			snprintf(h->url, sizeof(h->url), "%s", l);
		}
		av_free(loc);
	}
	int64_t sz = avio_size(h->inner);
	if (sz > 0)
	{
		// the kept bytes are of another version of the file: not used again
		if (h->size > 0 && sz != h->size && h->loaded)
		{
			printf("mediacenter: Live TV: the file changed (%lld bytes, kept %lld): its index is read again next time\n", (long long)sz, (long long)h->size);
			h->bad = 1;
			avio_closep(&h->inner);
			return AVERROR(EIO);
		}
		h->size = sz;
	}
	return 0;
}

static int hc_read(void *opaque, uint8_t *buf, int n)
{
	struct hc_io *h = (struct hc_io *)opaque;
	if (h->size > 0 && h->pos >= h->size) return AVERROR_EOF;
	hc_range *r = hc_find(h, h->pos);
	if (r)
	{
		int64_t c = r->off + r->len - h->pos;
		if (c > n) c = n;
		memcpy(buf, r->data + (h->pos - r->off), c);
		h->pos += c;
		return (int)c;
	}
	int64_t nx = hc_next(h, h->pos);
	if (nx - h->pos < n) n = (int)(nx - h->pos);
	int err = hc_net_at(h, h->pos);
	if (err < 0) return err;
	int got = avio_read_partial(h->inner, buf, n);
	if (got <= 0)
	{
		if (got == 0) return AVERROR_EOF;
		// the next read reconnects at its place
		avio_closep(&h->inner);
		return got;
	}
	hc_record(h, h->pos, buf, got);
	h->pos += got;
	h->inner_pos += got;
	h->net += got;
	return got;
}

static int64_t hc_seek(void *opaque, int64_t off, int whence)
{
	struct hc_io *h = (struct hc_io *)opaque;
	whence &= ~AVSEEK_FORCE;
	if (whence == AVSEEK_SIZE)
	{
		if (h->size <= 0 && hc_net_at(h, h->pos) < 0) return -1;
		return h->size > 0 ? h->size : -1;
	}
	int64_t p = off;
	if (whence == SEEK_CUR) p = h->pos + off;
	else if (whence == SEEK_END)
	{
		if (h->size <= 0) return -1;
		p = h->size + off;
	}
	else if (whence != SEEK_SET) return -1;
	if (p < 0) return -1;
	h->pos = p;
	return p;
}

static void hc_close(struct hc_io **hp)
{
	struct hc_io *h = *hp;
	if (!h) return;
	*hp = NULL;
	if (h->inner) avio_closep(&h->inner);
	if (h->pb)
	{
		av_freep(&h->pb->buffer);
		avio_context_free(&h->pb);
	}
	av_dict_free(&h->opts);
	if (h->bad)
	{
		char path[256];
		hc_path(h->key, path, sizeof(path));
		unlink(path);
	}
	hc_free_ranges(h->r, h->nr);
	free(h);
}

// A reader for url (opts: the http options; cb: the interrupt callback).
static struct hc_io *hc_open(const char *url, AVDictionary *opts, int (*cb)(void *), void *cb_arg)
{
	struct hc_io *h = (struct hc_io *)calloc(1, sizeof(*h));
	if (!h) return NULL;
	snprintf(h->url, sizeof(h->url), "%s", url);
	hc_key(url, h->key, sizeof(h->key));
	if (opts) av_dict_copy(&h->opts, opts, 0);
	h->icb.callback = cb;
	h->icb.opaque = cb_arg;
	h->size = -1;
	double t0 = now_seconds();
	if (!hc_load(h->key, &h->r, &h->nr, &h->size))
	{
		h->ncap = h->loaded = h->nr;
		for (int i = 0; i < h->nr; i++) h->kept += h->r[i].len;
		printf("mediacenter: Live TV: index from the card (%.1f MB in %.2f s)\n", h->kept / 1048576.0, now_seconds() - t0);
	}
	h->recording = 1;
	int bs = 64 << 10;
	uint8_t *b = (uint8_t *)av_malloc(bs);
	h->pb = b ? avio_alloc_context(b, bs, 0, h, hc_read, NULL, hc_seek) : NULL;
	if (!h->pb)
	{
		av_free(b);
		hc_close(&h);
		return NULL;
	}
	return h;
}

// The open is done (ok: FFmpeg read the file's header): what was read now
// goes to the card with what was kept before, and is no longer kept in
// memory (playing reads further on).
static void hc_finish(struct hc_io *h, int ok)
{
	if (!h) return;
	int keep = ok && h->dirty && h->recording && !h->bad && h->size > 0;
	h->recording = 0;
	if (keep)
	{
		hc_range *r = h->r;
		int n = h->nr;
		h->r = NULL;
		h->nr = h->ncap = h->loaded = 0;
		h->kept = 0;
		hc_store(h->key, h->size, r, n);
	}
	else
	{
		hc_free_ranges(h->r, h->nr);
		h->r = NULL;
		h->nr = h->ncap = h->loaded = 0;
	}
	h->dirty = 0;
}

// --- Prefetch -------------------------------------------------------------------

static int hc_rd_box(struct hc_io *h, int64_t pos, int64_t *size, char type[5], int *hdr)
{
	uint8_t b[16];
	h->pos = pos;
	int got = 0;
	while (got < 8)
	{
		int r = hc_read(h, b + got, 8 - got);
		if (r <= 0) return -1;
		got += r;
	}
	int64_t s = ((int64_t)b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
	memcpy(type, b + 4, 4);
	type[4] = 0;
	*hdr = 8;
	if (s == 1)
	{
		while (got < 16)
		{
			int r = hc_read(h, b + got, 16 - got);
			if (r <= 0) return -1;
			got += r;
		}
		s = 0;
		for (int i = 8; i < 16; i++) s = (s << 8) | b[i];
		*hdr = 16;
	}
	else if (s == 0) s = h->size > 0 ? h->size - pos : -1;
	*size = s;
	return s >= *hdr ? 0 : -1;
}

static int hc_skip_read(struct hc_io *h, int64_t pos, int64_t len)
{
	enum { BS = 64 << 10 };
	uint8_t *buf = (uint8_t *)malloc(BS);
	if (!buf) return -1;
	h->pos = pos;
	while (len > 0)
	{
		int r = hc_read(h, buf, len > BS ? BS : (int)len);
		if (r <= 0) break;
		len -= r;
	}
	free(buf);
	return len > 0 ? -1 : 0;
}

// Fetches what an open of url reads (its top boxes, the index wherever it is,
// the first pictures) into the card, without FFmpeg: for the look-ahead.
// Returns 0 when it is kept (or was already).
static int hc_prefetch(const char *url, AVDictionary *opts, int (*cb)(void *), void *cb_arg)
{
	if (hc_disabled() || hc_has(url)) return 0;
	double t0 = now_seconds();
	struct hc_io *h = hc_open(url, opts, cb, cb_arg);
	if (!h) return -1;
	int ok = 0, moov = 0, mdat = 0;
	int64_t pos = 0;
	for (int boxes = 0; boxes < 64 && !(moov && mdat); boxes++)
	{
		int64_t size;
		char type[5];
		int hdr;
		if (hc_rd_box(h, pos, &size, type, &hdr)) break;
		// not an MP4 (or a broken one): nothing fetched blindly
		int text = 1;
		for (int i = 0; i < 4; i++) if (type[i] < 32 || type[i] > 126) text = 0;
		if (!text || (boxes == 0 && strcmp(type, "ftyp") && strcmp(type, "moov") && strcmp(type, "mdat") && strcmp(type, "free") && strcmp(type, "wide") && strcmp(type, "skip"))) break;
		if (strcmp(type, "mdat") && size > HC_MAX_ENTRY) break;
		if (!strcmp(type, "mdat"))
		{
			mdat = 1;
			// the first pictures, which the open reads to learn the streams
			int64_t want = size - hdr < HC_PROBE_BYTES ? size - hdr : HC_PROBE_BYTES;
			if (!moov && hc_skip_read(h, pos + hdr, want)) break;
			if (moov) { ok = !hc_skip_read(h, pos + hdr, want); break; }
		}
		else if (hc_skip_read(h, pos + hdr, size - hdr)) break;
		if (!strcmp(type, "moov")) moov = 1;
		if (moov && mdat) { ok = 1; break; }
		pos += size;
		if (h->size > 0 && pos >= h->size) break;
	}
	ok = ok && h->recording;
	int64_t net = h->net;
	hc_finish(h, ok);
	hc_close(&h);
	printf("mediacenter: Live TV: look-ahead: index %s (%.1f MB in %.1f s)\n", ok ? "fetched" : "not fetched", net / 1048576.0, now_seconds() - t0);
	return ok ? 0 : -1;
}

static int64_t hc_net_bytes(const struct hc_io *h)
{
	return h->net;
}
