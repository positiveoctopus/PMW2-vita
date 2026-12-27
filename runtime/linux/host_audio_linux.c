/* Linux test build: the DirectSound mixer (host_audio_mix) runs in real time, 44.1 kHz stereo, and its first
 * 120 s are written to <data>/audio.wav, to check sound without a sound card. */
#include "host.h"
#include "host_os.h"

void host_audio_mix(int16_t *out, int frames, int out_rate);

#define RATE 44100
#define BLOCK 1024
#define MAX_SECONDS 120

static void put32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void put16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }

static void audio_thread(void *arg) {
    (void)arg;
    char p[1024];
    host_os_data_path("audio.wav", p, sizeof p);
    FILE *f = fopen(p, "wb");
    uint32_t bytes = 0;
    static int16_t pcm[BLOCK * 2];
    uint64_t t0 = host_os_perf_counter(), blocks = 0;
    for (;;) {
        host_audio_mix(pcm, BLOCK, RATE);
        if (f && bytes < MAX_SECONDS * RATE * 4u) {
            if (!bytes) {
                fwrite("RIFF", 1, 4, f); put32(f, 0); fwrite("WAVEfmt ", 1, 8, f);
                put32(f, 16); put16(f, 1); put16(f, 2); put32(f, RATE); put32(f, RATE * 4); put16(f, 4); put16(f, 16);
                fwrite("data", 1, 4, f); put32(f, 0);
            }
            fwrite(pcm, 4, BLOCK, f);
            bytes += BLOCK * 4;
            fseek(f, 4, SEEK_SET); put32(f, 36 + bytes); fseek(f, 40, SEEK_SET); put32(f, bytes); fseek(f, 0, SEEK_END);
            fflush(f);
        }
        blocks++;
        uint64_t due = t0 + blocks * BLOCK * 1000000ull / RATE, now = host_os_perf_counter();
        if (due > now) host_os_sleep_ms((uint32_t)((due - now) / 1000u));
    }
}

void host_audio_start(void) {
    static int started;
    if (started) return;
    started = 1;
    host_os_thread_create(audio_thread, NULL, 256u << 10);
    host_log("Audio: mixer running (Linux: written to audio.wav)");
}
