/* The game's own .bik movies, decoded in software: nothing to convert or copy besides the game's Bink folder.
 *
 * FFmpeg (only its Bink demuxer and decoders, tools/pmw2/build_ffmpeg_bink.sh) runs on one worker thread, which
 * keeps a few decoded frames and up to 2.7 s of sound ahead. The sound goes through the common mixer
 * (host_audio_mix), and the sound actually mixed is the movie's clock: the picture follows the sound. When the
 * game is late, frames that are already past are dropped. FFmpeg is only ever used by one thread at a time (it is
 * built without thread support): open runs before the worker starts, close after it has ended. */
#include "host_pmw2_bik.h"
#include "host.h"
#include "host_os.h"

#include <stdlib.h>
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

extern void (*g_host_audio_extra)(float *acc, int frames, int out_rate);

#define RING 6
#define PCM_FRAMES (1u << 17)
#define AVIO_BYTES (256 << 10)

static struct {
    AVFormatContext *fmt;
    AVIOContext *io;
    AVCodecContext *vdec, *adec;
    intptr_t fd;
    int vstream, astream;
    BikInfo info;

    /* shared between the game, worker and mixer threads: under s_lock */
    AVFrame *ring[RING];
    uint32_t ring_no[RING];
    unsigned head, count;
    AVFrame *cur;                 /* shown by the game thread only */
    int16_t *pcm;
    uint32_t pcm_r, pcm_w;        /* free-running frame counters */
    uint32_t rate;
    double frac;
    uint64_t played;              /* source frames mixed since the start */
    uint64_t last_mix;            /* when the mixer last ran */
    int started, eof, restart, stop, running;
    int volume;
    uint64_t clock_us, clock_at;
    /* journal */
    uint64_t decode_us, decode_max;
    uint32_t decoded, shown, dropped, audio_lost, lost_at;
} b;
static int s_active;
static HostLock *s_lock;
static HostEvent *s_work, *s_done;

static uint64_t now_us(void) { return host_os_perf_counter() * 1000000ull / host_os_perf_frequency(); }

/* ---- FFmpeg input: the runtime's file functions ---- */
static int io_read(void *o, uint8_t *buf, int n) {
    (void)o;
    int32_t r = host_os_read(b.fd, buf, (uint32_t)n);
    return r > 0 ? r : r == 0 ? AVERROR_EOF : AVERROR(EIO);
}
static int64_t io_seek(void *o, int64_t off, int whence) {
    (void)o;
    if (whence == AVSEEK_SIZE) {
        int64_t at = host_os_seek(b.fd, 0, SEEK_CUR), end = host_os_seek(b.fd, 0, SEEK_END);
        host_os_seek(b.fd, at, SEEK_SET);
        return end;
    }
    return host_os_seek(b.fd, off, whence & 3);
}

/* ---- Sound ---- */
static int16_t to_s16(float v) {
    v *= 32767.0f;
    return (int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int)v);
}
static void push_audio(const AVFrame *f) {
    int ch = f->ch_layout.nb_channels, planar = f->format == AV_SAMPLE_FMT_FLTP;
    if ((!planar && f->format != AV_SAMPLE_FMT_FLT) || ch < 1) return;
    const float *l = (const float *)f->extended_data[0];
    const float *r = ch < 2 ? l : planar ? (const float *)f->extended_data[1] : l + 1;
    int step = planar ? 1 : ch, done = 0, waited = 0;
    while (done < f->nb_samples && !b.stop && !b.restart) {
        uint32_t w = b.pcm_w, room = PCM_FRAMES - (w - __atomic_load_n(&b.pcm_r, __ATOMIC_ACQUIRE));
        if (!room) {
            /* the mixer empties the buffer in real time; without a mixer the sound is lost, not the movie */
            if (waited >= 1000 || (b.audio_lost && b.lost_at == b.pcm_r)) {
                b.audio_lost += (uint32_t)(f->nb_samples - done);
                b.lost_at = b.pcm_r;
                return;
            }
            host_os_event_wait(s_work, 20);
            waited += 20;
            continue;
        }
        for (; room && done < f->nb_samples; room--, done++, w++) {
            b.pcm[2 * (w % PCM_FRAMES)] = to_s16(l[done * step]);
            b.pcm[2 * (w % PCM_FRAMES) + 1] = to_s16(r[done * step]);
        }
        __atomic_store_n(&b.pcm_w, w, __ATOMIC_RELEASE);
    }
}
/* Mixer thread: adds the movie's sound, resampled, to the block being mixed. */
static void mix(float *acc, int frames, int out_rate) {
    host_lock_enter(s_lock);
    if (s_active && b.started && !b.restart && b.rate) {
        double step = (double)b.rate / out_rate;
        float g = (float)b.volume / 32768.0f;
        uint32_t r = b.pcm_r, avail = __atomic_load_n(&b.pcm_w, __ATOMIC_ACQUIRE) - r;
        uint32_t used = 0;
        for (int k = 0; k < frames && used + 1 < avail; k++) {
            const int16_t *p = b.pcm + 2 * ((r + used) % PCM_FRAMES), *q = b.pcm + 2 * ((r + used + 1) % PCM_FRAMES);
            float t = (float)b.frac;
            acc[2 * k] += ((float)p[0] + (float)(q[0] - p[0]) * t) * g;
            acc[2 * k + 1] += ((float)p[1] + (float)(q[1] - p[1]) * t) * g;
            b.frac += step;
            uint32_t whole = (uint32_t)b.frac;
            b.frac -= whole;
            used += whole;
        }
        if (used > avail) used = avail;
        if (b.eof && avail < 2) used = avail;
        b.played += used;
        b.last_mix = now_us();
        __atomic_store_n(&b.pcm_r, r + used, __ATOMIC_RELEASE);
        if (used) host_os_event_signal(s_work);
    }
    host_lock_leave(s_lock);
}

/* Movie time, under s_lock. It follows the sound; without sound left it follows real time, and it stops while
 * both sound and picture are missing (decoding is late), so that they stay together. */
static uint64_t movie_time(void) {
    uint64_t now = now_us(), t = b.clock_us;
    uint32_t left = b.pcm_w - b.pcm_r;
    if (b.rate && left > 1 && now - b.last_mix < 500000u) {
        uint64_t since = now - b.last_mix;
        uint64_t a = b.played * 1000000u / b.rate + (since < 24000u ? since : 24000u);
        a = a > 46000u ? a - 46000u : 0;      /* two mixed blocks still on their way to the speaker */
        if (a > t) t = a;
    } else if (b.count) {
        t += now - b.clock_at;
    }
    b.clock_us = t;
    b.clock_at = now;
    return t;
}
static uint64_t due_us(uint32_t no) { return (uint64_t)(no - 1) * 1000000u * b.info.rate_den / b.info.rate_num; }

/* ---- Worker ---- */
static void push_video(AVFrame *f, uint32_t no) {
    for (;;) {
        host_lock_enter(s_lock);
        int quit = b.stop || b.restart, room = b.count < RING;
        if (!quit && room) {
            unsigned i = (b.head + b.count) % RING;
            av_frame_move_ref(b.ring[i], f);
            b.ring_no[i] = no;
            b.count++;
        }
        host_lock_leave(s_lock);
        if (quit) { av_frame_unref(f); return; }
        if (room) return;
        host_os_event_wait(s_work, 20);
    }
}
static void clear_queues(void) {            /* under s_lock */
    for (int i = 0; i < RING; i++) av_frame_unref(b.ring[i]);
    b.head = b.count = 0;
    b.pcm_r = b.pcm_w = 0;
    b.frac = 0;
    b.played = b.clock_us = 0;
    b.started = b.eof = 0;
}
static void worker(void *arg) {
    (void)arg;
    AVPacket *pkt = av_packet_alloc();
    AVFrame *f = av_frame_alloc();
    uint32_t no = 0;
    while (pkt && f && !b.stop) {
        if (b.restart) {
            int r = av_seek_frame(b.fmt, b.vstream, 0, AVSEEK_FLAG_BACKWARD);
            avcodec_flush_buffers(b.vdec);
            if (b.adec) avcodec_flush_buffers(b.adec);
            no = 0;
            host_lock_enter(s_lock);
            clear_queues();
            b.restart = 0;
            b.eof = r < 0;
            host_lock_leave(s_lock);
            continue;
        }
        if (b.eof) { host_os_event_wait(s_work, 100); continue; }
        if (av_read_frame(b.fmt, pkt) < 0) {
            host_lock_enter(s_lock);
            b.eof = 1;
            host_lock_leave(s_lock);
            continue;
        }
        uint64_t t0 = now_us();
        AVCodecContext *dec = pkt->stream_index == b.vstream ? b.vdec : pkt->stream_index == b.astream ? b.adec : NULL;
        if (dec && avcodec_send_packet(dec, pkt) >= 0) {
            while (avcodec_receive_frame(dec, f) >= 0) {
                if (dec == b.vdec) {
                    uint64_t us = now_us() - t0;
                    b.decode_us += us;
                    if (us > b.decode_max) b.decode_max = us;
                    b.decoded++;
                    push_video(f, ++no);
                } else {
                    push_audio(f);
                }
                av_frame_unref(f);
            }
        } else if (dec == b.vdec) {
            no++;                            /* a damaged frame keeps its place in time */
        }
        av_packet_unref(pkt);
    }
    av_frame_free(&f);
    av_packet_free(&pkt);
    host_lock_enter(s_lock);
    b.running = 0;
    b.eof = 1;
    host_lock_leave(s_lock);
    host_os_event_signal(s_done);
}

/* ---- Open / close ---- */
static AVCodecContext *open_decoder(int stream) {
    const AVCodecParameters *p = b.fmt->streams[stream]->codecpar;
    const AVCodec *c = avcodec_find_decoder(p->codec_id);
    AVCodecContext *d = c ? avcodec_alloc_context3(c) : NULL;
    if (d && (avcodec_parameters_to_context(d, p) < 0 || avcodec_open2(d, c, NULL) < 0)) avcodec_free_context(&d);
    return d;
}
static void release(void) {
    for (int i = 0; i < RING; i++) av_frame_free(&b.ring[i]);
    av_frame_free(&b.cur);
    avcodec_free_context(&b.vdec);
    avcodec_free_context(&b.adec);
    avformat_close_input(&b.fmt);
    if (b.io) { av_freep(&b.io->buffer); avio_context_free(&b.io); }
    if (b.fd >= 0) host_os_close(b.fd);
    free(b.pcm);
    memset(&b, 0, sizeof b);
    b.fd = -1;
}
int pmw2_bik_open(const char *path, BikInfo *info) {
    if (s_active) pmw2_bik_close();
    if (!s_lock) { s_lock = host_lock_create(); s_work = host_os_event_create(); s_done = host_os_event_create(); }
    memset(&b, 0, sizeof b);
    b.vstream = b.astream = -1;
    b.volume = 32768;
    b.fd = host_os_open(path, HOST_OPEN_READ);
    if (b.fd < 0) { b.fd = -1; return 0; }
    const char *why = "not a Bink file";
    uint8_t *buf = av_malloc(AVIO_BYTES);
    b.io = buf ? avio_alloc_context(buf, AVIO_BYTES, 0, NULL, io_read, NULL, io_seek) : NULL;
    if (!b.io) { av_free(buf); why = "out of memory"; goto fail; }
    b.fmt = avformat_alloc_context();
    if (!b.fmt) { why = "out of memory"; goto fail; }
    b.fmt->pb = b.io;
    if (avformat_open_input(&b.fmt, NULL, av_find_input_format("bink"), NULL) < 0) goto fail;
    for (unsigned i = 0; i < b.fmt->nb_streams; i++) {
        int type = b.fmt->streams[i]->codecpar->codec_type;
        if (type == AVMEDIA_TYPE_VIDEO && b.vstream < 0) b.vstream = (int)i;
        if (type == AVMEDIA_TYPE_AUDIO && b.astream < 0) b.astream = (int)i;
    }
    why = "no usable video";
    if (b.vstream < 0 || !(b.vdec = open_decoder(b.vstream))) goto fail;
    AVStream *vs = b.fmt->streams[b.vstream];
    b.info = (BikInfo){ (uint32_t)b.vdec->width, (uint32_t)b.vdec->height, (uint32_t)vs->duration,
                        (uint32_t)vs->avg_frame_rate.num, (uint32_t)vs->avg_frame_rate.den };
    if (!b.info.rate_num || !b.info.rate_den) {       /* Bink time base: one frame */
        b.info.rate_num = (uint32_t)vs->time_base.den;
        b.info.rate_den = (uint32_t)vs->time_base.num;
    }
    if (!b.info.width || !b.info.height || !b.info.rate_num || !b.info.rate_den || vs->duration < 1) goto fail;
    if (b.astream >= 0 && (b.adec = open_decoder(b.astream))) {
        b.pcm = malloc(PCM_FRAMES * 4u);
        if (b.pcm) b.rate = (uint32_t)b.adec->sample_rate;
        else { avcodec_free_context(&b.adec); b.adec = NULL; }
    }
    why = "out of memory";
    if (!(b.cur = av_frame_alloc())) goto fail;
    for (int i = 0; i < RING; i++) if (!(b.ring[i] = av_frame_alloc())) goto fail;
    b.running = 1;
    b.clock_at = now_us();
    s_active = 1;
    g_host_audio_extra = mix;
    if (!host_os_thread_create(worker, NULL, 256u << 10)) { why = "no worker thread"; b.running = 0; s_active = 0; goto fail; }
    *info = b.info;
    return 1;
fail:
    host_log("  bik: %s: %s", path, why);
    release();
    return 0;
}
void pmw2_bik_close(void) {
    if (!s_active) return;
    b.stop = 1;
    host_os_event_signal(s_work);
    while (__atomic_load_n(&b.running, __ATOMIC_ACQUIRE)) host_os_event_wait(s_done, 20);
    host_lock_enter(s_lock);                 /* the mixer is not inside mix() any more after this */
    s_active = 0;
    host_log("  bik: %u frames decoded (%.1f ms each, longest %.1f), %u shown, %u dropped%s", b.decoded,
             b.decoded ? b.decode_us / 1000.0 / b.decoded : 0.0, b.decode_max / 1000.0, b.shown, b.dropped,
             b.audio_lost ? ", some sound lost (no mixer)" : "");
    release();
    host_lock_leave(s_lock);
}

/* ---- Game thread ---- */
void pmw2_bik_volume(int v) { b.volume = v < 0 ? 0 : v > 32768 ? 32768 : v; }

uint32_t pmw2_bik_poll(void) {
    uint32_t no = 0;
    if (!s_active) return 0;
    host_lock_enter(s_lock);
    if (!b.restart) {
        if (!b.started && (b.count >= RING / 2 || (b.eof && b.count))) {
            b.started = 1;
            b.clock_at = b.last_mix = now_us();
        }
        if (b.started) {
            uint64_t t = movie_time();
            while (b.count > 1 && due_us(b.ring_no[(b.head + 1) % RING]) <= t) {
                av_frame_unref(b.ring[b.head]);
                b.head = (b.head + 1) % RING;
                b.count--;
                b.dropped++;
            }
            if (b.count && due_us(b.ring_no[b.head]) <= t) {
                av_frame_unref(b.cur);
                av_frame_move_ref(b.cur, b.ring[b.head]);
                no = b.ring_no[b.head];
                b.head = (b.head + 1) % RING;
                b.count--;
                b.shown++;
            }
        }
        if (!no && b.eof && !b.count) no = b.info.frames;
        /* the decoder may deliver fewer frames than the header says: the last one ends the movie */
        if (no && b.eof && !b.count) no = b.info.frames;
        if (no > b.info.frames) no = b.info.frames;
    }
    host_lock_leave(s_lock);
    if (no) host_os_event_signal(s_work);
    return no;
}
void pmw2_bik_rewind(void) {
    if (!s_active) return;
    host_lock_enter(s_lock);
    b.restart = 1;
    host_lock_leave(s_lock);
    host_os_event_signal(s_work);
}

/* ---- YUV 4:2:0 (BT.601, limited range) to the game's pixel format ---- */
static inline uint32_t sat8(int v) { v = (v + 32) >> 6; return v < 0 ? 0u : v > 255 ? 255u : (uint32_t)v; }

void pmw2_bik_yuv_row(uint8_t *out, const uint8_t *ys, const uint8_t *us, const uint8_t *vs,
                      uint32_t x, uint32_t n, uint32_t fmt) {
    uint32_t k = 0;
#if defined(__ARM_NEON)
    if ((fmt == 3 || fmt == 5) && !(x & 1u)) {
        const uint8x8_t c16 = vdup_n_u8(16), c128 = vdup_n_u8(128);
        const uint8x8_t alpha = vdup_n_u8(255);
        for (; k + 16 <= n; k += 16) {
            uint8x16_t y = vld1q_u8(ys + x + k);
            int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(vld1_u8(us + (x + k) / 2), c128));
            int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(vld1_u8(vs + (x + k) / 2), c128));
            int16x8x2_t r = vzipq_s16(vmulq_n_s16(v, 102), vmulq_n_s16(v, 102));
            int16x8_t gc = vmlaq_n_s16(vmulq_n_s16(u, -25), v, -52);
            int16x8x2_t g = vzipq_s16(gc, gc);
            int16x8_t bc = vmulq_n_s16(u, 129);
            int16x8x2_t bl = vzipq_s16(bc, bc);
            for (int h = 0; h < 2; h++) {
                int16x8_t l = vmulq_n_s16(vreinterpretq_s16_u16(vsubl_u8(h ? vget_high_u8(y) : vget_low_u8(y), c16)), 74);
                uint8x8x4_t p;               /* saturating sums: a clipped sum is white or black anyway */
                p.val[0] = vqrshrun_n_s16(vqaddq_s16(l, bl.val[h]), 6);
                p.val[1] = vqrshrun_n_s16(vqaddq_s16(l, g.val[h]), 6);
                p.val[2] = vqrshrun_n_s16(vqaddq_s16(l, r.val[h]), 6);
                p.val[3] = alpha;
                vst4_u8(out + (k + 8u * (uint32_t)h) * 4u, p);
            }
        }
    }
#endif
    for (; k < n; k++) {
        int y = 74 * ((int)ys[x + k] - 16), u = (int)us[(x + k) / 2] - 128, v = (int)vs[(x + k) / 2] - 128;
        uint32_t r = sat8(y + 102 * v), g = sat8(y - 25 * u - 52 * v), bl = sat8(y + 129 * u);
        switch (fmt) {
        case 1: out[3 * k] = (uint8_t)bl; out[3 * k + 1] = (uint8_t)g; out[3 * k + 2] = (uint8_t)r; break;
        case 2: out[3 * k] = (uint8_t)r; out[3 * k + 1] = (uint8_t)g; out[3 * k + 2] = (uint8_t)bl; break;
        case 3: case 5: ((uint32_t *)out)[k] = 0xFF000000u | r << 16 | g << 8 | bl; break;
        case 4: case 6: ((uint32_t *)out)[k] = 0xFF000000u | bl << 16 | g << 8 | r; break;
        case 7: ((uint16_t *)out)[k] = (uint16_t)(0xF000u | (r >> 4) << 8 | (g >> 4) << 4 | bl >> 4); break;
        case 8: ((uint16_t *)out)[k] = (uint16_t)(0x8000u | (r >> 3) << 10 | (g >> 3) << 5 | bl >> 3); break;
        case 9: ((uint16_t *)out)[k] = (uint16_t)((r >> 3) << 10 | (g >> 3) << 5 | bl >> 3); break;
        case 10: ((uint16_t *)out)[k] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | bl >> 3); break;
        }
    }
}
void pmw2_bik_copy(uint8_t *dst, int32_t pitch, uint32_t dst_h, uint32_t dx, uint32_t dy,
                   uint32_t sx, uint32_t sy, uint32_t w, uint32_t h, uint32_t fmt) {
    static const uint8_t bytes[16] = { 0, 3, 3, 4, 4, 4, 4, 2, 2, 2, 2 };
    fmt &= 15u;
    const AVFrame *f = b.cur;
    if (!s_active || !f || !f->data[0] || f->format != AV_PIX_FMT_YUV420P || !bytes[fmt]) return;
    uint32_t fw = (uint32_t)f->width, fh = (uint32_t)f->height;
    if (sx >= fw || sy >= fh || dy >= dst_h) return;
    if (w > fw - sx) w = fw - sx;
    if (h > fh - sy) h = fh - sy;
    if (h > dst_h - dy) h = dst_h - dy;
    for (uint32_t j = 0; j < h; j++) {
        uint32_t y = sy + j;
        pmw2_bik_yuv_row(dst + (intptr_t)(dy + j) * pitch + dx * bytes[fmt], f->data[0] + (intptr_t)y * f->linesize[0],
                         f->data[1] + (intptr_t)(y / 2) * f->linesize[1], f->data[2] + (intptr_t)(y / 2) * f->linesize[2],
                         sx, w, fmt);
    }
}
