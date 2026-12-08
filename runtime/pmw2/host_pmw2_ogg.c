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
 * tools/pmw2/apply_overrides.py renames the translated versions of these functions to sub_X_guest. */
#include "host.h"
#include "host_os.h"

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
static uint64_t s_us, s_bytes;
static uint32_t s_files;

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

/* ov_open(FILE *f, OggVorbis_File *vf, char *initial, long ibytes) */
void sub_00569CF0(void) {
    uint32_t f = ARG(0), vf = ARG(1), initial = ARG(2), ibytes = ARG(3);
    Ov *o = find(vf);
    if (o) ov_clear(&o->ov);                      /* reopened without ov_clear: drop the old stream */
    else o = find(0);
    if (!o) { host_log("[CPU-bound: ogg] more than %d Ogg streams open at once", MAX_OV); CDECL_RET(-1); return; }
    memset(&o->ov, 0, sizeof o->ov);
    o->vf = vf;
    o->file = f;
    if (!o->iobuf) o->iobuf = host_alloc(IOBUF, 0);
    if (!o->info) o->info = host_alloc(32, 1);
    uint64_t t0 = host_time_us();
    ov_callbacks cb = {cb_read, cb_seek, NULL, cb_tell};
    GUEST_REGS_SAVE(o);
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
    if (o) GUEST_REGS_SAVE(o);
    CDECL_RET(o ? (uint32_t)ov_pcm_seek(&o->ov, pos) : (uint32_t)OV_EINVAL);
}

/* int ov_clear(vf) */
void sub_00569050(void) {
    Ov *o = find(ARG(0));
    if (o) {
        ov_clear(&o->ov);
        if (o->file) { uint32_t a[1] = {o->file}; host_call_guest_cdecl(G_FCLOSE, 1, a); }
        o->vf = 0;
        o->file = 0;
        if (s_files % 64 == 0 && s_files)
            host_log("ogg (native): %u files, %.1f MB of sound decoded in %.2f s", s_files, s_bytes / 1048576.0, s_us / 1e6);
    }
    CDECL_RET(0);
}
