/* Native Ogg Vorbis decoding for PMW2.
 *
 * The game decodes every sound effect (.ogg) when a scene loads, using the libvorbisfile it carries in
 * PMW2.exe. In translated code (x87 floating point emulated with doubles) that costs about two minutes of
 * loading on the Vita. The game only calls five vorbisfile functions; they are replaced here by the real
 * libvorbisfile compiled for the host (ARM on the Vita, from VitaSDK).
 *
 *   0x00569CF0 ov_open(FILE *f, OggVorbis_File *vf, char *initial, long ibytes)
 *   0x0056B3A0 ov_info(vf, int link)            -> vorbis_info* (the game reads channels at +4, rate at +8)
 *   0x0056B420 ov_read(vf, char *buf, int len, int bigendian, int word, int sgned, int *bitstream)
 *   0x0056AA80 ov_pcm_seek(vf, ogg_int64_t pos)
 *   0x00569050 ov_clear(vf)                      (closes the FILE, like ov_open's callbacks do)
 *
 * The OggVorbis_File the game passes lives in game memory and is only used here as a key; the game never
 * reads inside it. The file is still read through the game's own C runtime (fread/fseek/ftell/fclose), so
 * the game's file layer (packed archives, sandbox paths) stays in charge.
 *
 * Decoded sound cache: decoding is still slow on the Vita (~36 s for the 72 MB of sound of the first scenes),
 * and the game opens the same few MB of sound effects again and again (1024 opens, ~6 MB of distinct sound).
 * An Ogg file of up to 256 KB (sound effects) is read whole and served as 16-bit PCM, found by a 64-bit hash
 * of its data: in memory (up to 8 MB, least recently used dropped first), else in
 * <data>/pcm/<hash>.pcm (reading one costs ~20 ms on the Vita), else decoded now and stored in both.
 * Larger files (music, ~40 MB once decoded) are streamed as before.
 *
 * tools/pmw2/apply_overrides.py renames the translated versions of these functions to sub_X_guest. */
#include "host.h"
#include "host_os.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vorbis/vorbisfile.h>

#define G_FREAD  0x00621599u   /* size_t fread(void *, size_t, size_t, FILE *) */
#define G_FSEEK  0x00569D40u   /* vorbisfile's _fseek64_wrap(FILE *, ogg_int64_t, int) */
#define G_FTELL  0x00621D4Au   /* long ftell(FILE *) */
#define G_FCLOSE 0x006202DAu   /* int fclose(FILE *) */

#define MAX_OV 32
#define IOBUF 65536u
typedef struct {
    uint32_t vf;               /* guest address of the game's OggVorbis_File (the key) */
    uint32_t file;             /* guest FILE * */
    uint32_t iobuf;            /* guest buffer the game's fread writes into */
    uint32_t info;             /* guest copy of vorbis_info */
    OggVorbis_File ov;
    int pcm_mode;              /* 1: served from the decoded PCM below, not from ov */
    struct PcmEnt *ent;        /* shared PCM in the memory cache, or NULL: pcm is this stream's own */
    uint8_t *pcm;
    uint32_t pcm_len, pcm_pos, channels, rate;
#ifdef HOST_CPU_IN_REG
    char *cpu, *mem;           /* the game thread's r10/r9, for the read callbacks */
#endif
} Ov;

/* Vita: translated code keeps r10 (x86 registers) and r9 (game memory) reserved, but libvorbis is ordinary
 * code and uses them while it runs. A callback from libvorbis into the game (fread...) must put the game's
 * values back for the call, then hand libvorbis its own values again (they are callee-saved for it). */
#ifdef HOST_CPU_IN_REG
#define GUEST_REGS_SAVE(o) do { (o)->cpu = recomp_cpu_base; (o)->mem = recomp_mem_base; } while (0)
#define GUEST_CALL(o, expr) ({ char *lc_ = recomp_cpu_base, *lm_ = recomp_mem_base; \
        recomp_cpu_base = (o)->cpu; recomp_mem_base = (o)->mem; uint32_t r_ = (expr); \
        recomp_cpu_base = lc_; recomp_mem_base = lm_; r_; })
#else
#define GUEST_REGS_SAVE(o) do { } while (0)
#define GUEST_CALL(o, expr) (expr)
#endif
static Ov s_ov[MAX_OV];
static uint64_t host_time_us(void) { return host_os_perf_counter() * 1000000u / host_os_perf_frequency(); }
static uint64_t s_us, s_bytes, s_cache_us;
static uint32_t s_files, s_hits, s_misses;

static Ov *find(uint32_t vf) {
    for (int i = 0; i < MAX_OV; i++) if (s_ov[i].vf == vf) return &s_ov[i];
    return NULL;
}

static size_t cb_read(void *ptr, size_t size, size_t n, void *ds) {
    Ov *o = ds;
    size_t want = size * n, done = 0;
    if (!size) return 0;
    while (done < want) {
        uint32_t chunk = want - done > IOBUF ? IOBUF : (uint32_t)(want - done);
        uint32_t a[4] = {o->iobuf, 1u, chunk, o->file};
        uint32_t got = GUEST_CALL(o, host_call_guest_cdecl(G_FREAD, 4, a));
        if (got > chunk) got = 0;
        memcpy((uint8_t *)ptr + done, (const uint8_t *)G2H(o->iobuf), got);
        done += got;
        if (got < chunk) break;
    }
    return done / size;
}
static int cb_seek(void *ds, ogg_int64_t off, int whence) {
    Ov *o = ds;
    uint32_t a[4] = {o->file, (uint32_t)(uint64_t)off, (uint32_t)((uint64_t)off >> 32), (uint32_t)whence};
    return (int)GUEST_CALL(o, host_call_guest_cdecl(G_FSEEK, 4, a));
}
static long cb_tell(void *ds) {
    Ov *o = ds;
    uint32_t a[1] = {o->file};
    return (long)(int32_t)GUEST_CALL(o, host_call_guest_cdecl(G_FTELL, 1, a));
}

/* ---- decoded sound cache ---- */
#define PCM_MAX_OGG (256u << 10)
#define MEM_BUDGET (8u << 20)     /* the Vita build's C heap is 24 MB in all */
#define MAX_ENT 1024
typedef struct PcmEnt { uint64_t h; uint8_t *pcm; uint32_t len, channels, rate, refs, last; } PcmEnt;
static PcmEnt s_ent[MAX_ENT];
static uint32_t s_ent_bytes, s_tick, s_mem_hits;
static HostLock *s_lock;               /* the game also streams sound from its own threads */
static void lock(void) { if (!s_lock) s_lock = host_lock_create(); host_lock_enter(s_lock); }
static void unlock(void) { host_lock_leave(s_lock); }
static int ent_use(Ov *o, uint64_t h) {         /* under the lock */
    for (int i = 0; i < MAX_ENT; i++) {
        PcmEnt *e = &s_ent[i];
        if (e->pcm && e->h == h) {
            e->refs++; e->last = ++s_tick;
            o->ent = e; o->pcm = e->pcm; o->pcm_len = e->len; o->channels = e->channels; o->rate = e->rate;
            return 1;
        }
    }
    return 0;
}
/* Puts o's own PCM in the memory cache (the stream then uses the shared copy). Under the lock. */
static void ent_add(Ov *o, uint64_t h) {
    if (o->pcm_len > MEM_BUDGET / 4) return;
    for (;;) {
        PcmEnt *freeslot = NULL, *lru = NULL;
        for (int i = 0; i < MAX_ENT; i++) {
            PcmEnt *e = &s_ent[i];
            if (!e->pcm) { if (!freeslot) freeslot = e; }
            else if (!e->refs && (!lru || e->last < lru->last)) lru = e;
        }
        if (freeslot && s_ent_bytes + o->pcm_len <= MEM_BUDGET) {
            *freeslot = (PcmEnt){h, o->pcm, o->pcm_len, o->channels, o->rate, 1, ++s_tick};
            s_ent_bytes += o->pcm_len;
            o->ent = freeslot;
            return;
        }
        if (!lru) return;                               /* everything in use: keep it private */
        free(lru->pcm); s_ent_bytes -= lru->len; lru->pcm = NULL;
    }
}
static void pcm_release(Ov *o) {
    if (o->ent) { lock(); o->ent->refs--; unlock(); o->ent = NULL; }
    else free(o->pcm);
    o->pcm = NULL;
    o->pcm_mode = 0;
}
#define PCM_MAGIC 0x314D4350u      /* "PCM1" */
typedef struct { uint32_t magic, channels, rate, len; } PcmHdr;
typedef struct { const uint8_t *p; size_t n, pos; } MemSrc;
static size_t mem_read(void *ptr, size_t size, size_t n, void *ds) {
    MemSrc *m = ds;
    if (!size) return 0;
    size_t want = size * n, left = m->n - m->pos;
    if (want > left) want = left - left % size;
    memcpy(ptr, m->p + m->pos, want);
    m->pos += want;
    return want / size;
}
static int mem_seek(void *ds, ogg_int64_t off, int whence) {
    MemSrc *m = ds;
    ogg_int64_t b = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (ogg_int64_t)m->pos : (ogg_int64_t)m->n;
    if (b + off < 0 || b + off > (ogg_int64_t)m->n) return -1;
    m->pos = (size_t)(b + off);
    return 0;
}
static long mem_tell(void *ds) { return (long)((MemSrc *)ds)->pos; }

static void cache_path(uint64_t h, char *out, size_t size) {
    char name[64];
    snprintf(name, sizeof name, "pcm/%08x%08x.pcm", (unsigned)(h >> 32), (unsigned)h);
    host_os_data_path(name, out, size);
}
static int cache_load(Ov *o, uint64_t h) {
    char path[512];
    cache_path(h, path, sizeof path);
    intptr_t f = host_os_open(path, HOST_OPEN_READ);
    if (f < 0) return 0;
    PcmHdr hd;
    int64_t size = host_os_seek(f, 0, SEEK_END);
    host_os_seek(f, 0, SEEK_SET);
    int ok = host_os_read(f, &hd, sizeof hd) == (int32_t)sizeof hd && hd.magic == PCM_MAGIC && hd.channels && hd.channels <= 8 &&
             size == (int64_t)sizeof hd + hd.len;
    if (ok) {
        o->pcm = malloc(hd.len ? hd.len : 1);
        ok = o->pcm && host_os_read(f, o->pcm, hd.len) == (int32_t)hd.len;
        if (ok) { o->pcm_len = hd.len; o->channels = hd.channels; o->rate = hd.rate; }
        else { free(o->pcm); o->pcm = NULL; }
    }
    host_os_close(f);
    return ok;
}
static void cache_store(const Ov *o, uint64_t h) {
    static int dir_made;
    char path[512];
    if (!dir_made) { host_os_data_path("pcm", path, sizeof path); host_os_mkdir(path); dir_made = 1; }
    cache_path(h, path, sizeof path);
    intptr_t f = host_os_open(path, HOST_OPEN_WRITE | HOST_OPEN_CREATE | HOST_OPEN_TRUNC);
    if (f < 0) return;
    PcmHdr hd = {PCM_MAGIC, o->channels, o->rate, o->pcm_len};
    int ok = host_os_write(f, &hd, sizeof hd) == (int32_t)sizeof hd && host_os_write(f, o->pcm, o->pcm_len) == (int32_t)o->pcm_len;
    host_os_close(f);
    if (!ok) host_os_remove(path, 0);           /* the size check in cache_load rejects a partial file anyway */
}
/* Reads the whole Ogg file (from its current position) and serves it as PCM: from the cache, or decoded now
 * and stored. 0: not done (too big, read error), the caller streams it instead (file position restored). */
static int open_cached(Ov *o, const uint8_t *initial, uint32_t ibytes) {
    /* the game passes the start of the file it already read (often all of it) as ov_open's initial bytes */
    long start = 0, end = 0;
    if (o->file) {
        start = cb_tell(o);
        if (start < 0 || cb_seek(o, 0, SEEK_END) != 0) return 0;
        end = cb_tell(o);
        cb_seek(o, start, SEEK_SET);
        if (end < start) return 0;
    }
    size_t rest = (size_t)(end - start), n = ibytes + rest;
    if (!n || n > PCM_MAX_OGG) return 0;
    uint8_t *ogg = malloc(n);
    if (!ogg) return 0;
    if (ibytes) memcpy(ogg, initial, ibytes);
    if (rest && cb_read(ogg + ibytes, 1, rest, o) != rest) { free(ogg); cb_seek(o, start, SEEK_SET); return 0; }
    uint64_t h = 0xCBF29CE484222325ull;          /* FNV-1a 64 over the Ogg file, and its size */
    for (size_t i = 0; i < n; i++) { h ^= ogg[i]; h *= 0x100000001B3ull; }
    h ^= n; h *= 0x100000001B3ull;
    uint64_t t0 = host_time_us();
    o->ent = NULL;
    lock();
    int mem = ent_use(o, h);
    unlock();
    if (mem) {
        free(ogg);
        s_mem_hits++;
        s_cache_us += host_time_us() - t0;
        o->pcm_mode = 1; o->pcm_pos = 0;
        return 1;
    }
    if (cache_load(o, h)) {
        lock(); ent_add(o, h); unlock();
        free(ogg);
        s_hits++;
        s_cache_us += host_time_us() - t0;
        o->pcm_mode = 1; o->pcm_pos = 0;
        return 1;
    }
    MemSrc m = {ogg, n, 0};
    OggVorbis_File ov;
    ov_callbacks cb = {mem_read, mem_seek, NULL, mem_tell};
    if (ov_open_callbacks(&m, &ov, NULL, 0, cb) < 0) { free(ogg); if (o->file) cb_seek(o, start, SEEK_SET); return 0; }
    vorbis_info *vi = ov_info(&ov, -1);
    o->channels = (uint32_t)vi->channels; o->rate = (uint32_t)vi->rate;
    ogg_int64_t total = ov_pcm_total(&ov, -1);
    size_t cap = total > 0 ? (size_t)total * o->channels * 2u : n * 12u, len = 0;
    uint8_t *pcm = malloc(cap + 4096);
    if (!pcm) { ov_clear(&ov); free(ogg); if (o->file) cb_seek(o, start, SEEK_SET); return 0; }
    int bs;
    for (;;) {
        if (len + 4096 > cap) { cap = cap * 2 + 4096; uint8_t *np = realloc(pcm, cap + 4096); if (!np) break; pcm = np; }
        long r = ov_read(&ov, (char *)pcm + len, 4096, 0, 2, 1, &bs);
        if (r == OV_HOLE) continue;
        if (r <= 0) break;
        len += (size_t)r;
    }
    ov_clear(&ov);
    free(ogg);
    s_us += host_time_us() - t0;
    s_misses++;
    s_bytes += len;
    o->pcm = pcm; o->pcm_len = (uint32_t)len; o->pcm_pos = 0; o->pcm_mode = 1;
    cache_store(o, h);
    lock(); ent_add(o, h); unlock();
    return 1;
}

/* ov_open(FILE *f, OggVorbis_File *vf, char *initial, long ibytes) */
void sub_00569CF0(void) {
    uint32_t f = ARG(0), vf = ARG(1), initial = ARG(2), ibytes = ARG(3);
    Ov *o = find(vf);
    if (o) {                                      /* reopened without ov_clear: drop the old stream */
        if (o->pcm_mode) pcm_release(o); else ov_clear(&o->ov);
    }
    else o = find(0);
    if (!o) { host_log("[CPU-bound: ogg] more than %d Ogg streams open at once", MAX_OV); CDECL_RET(-1); return; }
    memset(&o->ov, 0, sizeof o->ov);
    o->vf = vf;
    o->file = f;
    if (!o->iobuf) o->iobuf = host_alloc(IOBUF, 0);
    if (!o->info) o->info = host_alloc(32, 1);
    GUEST_REGS_SAVE(o);
    o->pcm_mode = 0;
    if (open_cached(o, initial ? (const uint8_t *)G2H(initial) : NULL, initial ? ibytes : 0)) { s_files++; CDECL_RET(0); return; }
    uint64_t t0 = host_time_us();
    ov_callbacks cb = {cb_read, cb_seek, NULL, cb_tell};
    int r = ov_open_callbacks(o, &o->ov, initial ? (const char *)G2H(initial) : NULL, (long)ibytes, cb);
    s_us += host_time_us() - t0;
    if (r < 0) {
        host_log("ogg: ov_open failed (%d)", r);
        o->vf = 0;                                 /* like libvorbisfile: on failure the FILE stays open */
        CDECL_RET((uint32_t)r);
        return;
    }
    s_files++;
    CDECL_RET(0);
}

/* vorbis_info *ov_info(vf, int link) */
void sub_0056B3A0(void) {
    Ov *o = find(ARG(0));
    if (o && o->pcm_mode) {
        uint32_t *g = G2H(o->info);
        memset(g, 0, 32);
        g[1] = o->channels; g[2] = o->rate;
        CDECL_RET(o->info);
        return;
    }
    vorbis_info *vi = o ? ov_info(&o->ov, (int)ARG(1)) : NULL;
    if (!vi) { CDECL_RET(0); return; }
    uint32_t *g = G2H(o->info);
    g[0] = (uint32_t)vi->version; g[1] = (uint32_t)vi->channels; g[2] = (uint32_t)vi->rate;
    g[3] = (uint32_t)vi->bitrate_upper; g[4] = (uint32_t)vi->bitrate_nominal; g[5] = (uint32_t)vi->bitrate_lower;
    g[6] = (uint32_t)vi->bitrate_window; g[7] = 0;
    CDECL_RET(o->info);
}

/* long ov_read(vf, char *buffer, int length, int bigendianp, int word, int sgned, int *bitstream) */
void sub_0056B420(void) {
    Ov *o = find(ARG(0));
    uint32_t buf = ARG(1), len = ARG(2), bsp = ARG(6);
    if (!o) { CDECL_RET((uint32_t)OV_EINVAL); return; }
    if (o->pcm_mode) {
        uint32_t frame = o->channels * 2u, n = o->pcm_len - o->pcm_pos;
        if (n > len) n = len - len % frame;
        uint8_t *dst = G2H(buf);
        memcpy(dst, o->pcm + o->pcm_pos, n);
        if (ARG(3) || ARG(4) != 2 || !ARG(5)) {     /* format other than 16-bit signed little-endian */
            for (uint32_t i = 0; i + 1 < n; i += 2) {
                uint16_t v = (uint16_t)(dst[i] | dst[i + 1] << 8);
                if (!ARG(5)) v ^= 0x8000u;
                if (ARG(4) == 1) dst[i / 2] = (uint8_t)(v >> 8);
                else if (ARG(3)) { dst[i] = (uint8_t)(v >> 8); dst[i + 1] = (uint8_t)v; }
                else { dst[i] = (uint8_t)v; dst[i + 1] = (uint8_t)(v >> 8); }
            }
            if (ARG(4) == 1) { o->pcm_pos += n; n /= 2; if (bsp) MEM32(bsp) = 0; CDECL_RET(n); return; }
        }
        o->pcm_pos += n;
        if (bsp) MEM32(bsp) = 0;
        CDECL_RET(n);
        return;
    }
    uint64_t t0 = host_time_us();
    int bs = 0;
    GUEST_REGS_SAVE(o);
    long r = ov_read(&o->ov, (char *)G2H(buf), (int)len, (int)ARG(3), (int)ARG(4), (int)ARG(5), &bs);
    s_us += host_time_us() - t0;
    if (r > 0) s_bytes += (uint64_t)r;
    if (bsp) MEM32(bsp) = (uint32_t)bs;
    CDECL_RET((uint32_t)r);
}

/* int ov_pcm_seek(vf, ogg_int64_t pos) */
void sub_0056AA80(void) {
    Ov *o = find(ARG(0));
    ogg_int64_t pos = (ogg_int64_t)((uint64_t)ARG(1) | (uint64_t)ARG(2) << 32);
    if (o && o->pcm_mode) {
        uint64_t b = (uint64_t)pos * o->channels * 2u;
        if (pos < 0 || b > o->pcm_len) { CDECL_RET((uint32_t)OV_EINVAL); return; }
        o->pcm_pos = (uint32_t)b;
        CDECL_RET(0);
        return;
    }
    if (o) GUEST_REGS_SAVE(o);
    CDECL_RET(o ? (uint32_t)ov_pcm_seek(&o->ov, pos) : (uint32_t)OV_EINVAL);
}

/* int ov_clear(vf) */
void sub_00569050(void) {
    Ov *o = find(ARG(0));
    if (o) {
        if (o->pcm_mode) pcm_release(o);
        else ov_clear(&o->ov);
        if (o->file) { uint32_t a[1] = {o->file}; host_call_guest_cdecl(G_FCLOSE, 1, a); }
        o->vf = 0;
        o->file = 0;
        if (s_files % 64 == 0 && s_files)
            host_log("ogg (native): %u files (%u from memory, %u from the card, together %.2f s; %u decoded now), %.1f MB decoded in %.2f s",
                     s_files, s_mem_hits, s_hits, s_cache_us / 1e6, s_misses, s_bytes / 1048576.0, s_us / 1e6);
    }
    CDECL_RET(0);
}
