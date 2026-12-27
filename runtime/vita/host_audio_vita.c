/* Sortie audio de la Vita pour le mixeur commun (host_audio_mix, runtime/common/host_dsound.c) :
 * un port « BGM » de sceAudioOut, 44 100 Hz stéréo 16 bits, par blocs de 1 024 trames.
 *
 * sceAudioOutOutput bloque jusqu'à ce que le bloc précédent soit parti : le thread de
 * sortie mixe donc un bloc d'avance, au rythme du matériel. Il a une priorité plus haute
 * que les threads du jeu, pour ne pas laisser de trou dans le son quand le jeu calcule.
 * Un fichier son_coupe.txt à côté du journal coupe la sortie (le mixeur tourne quand
 * même, au rythme réel). */
#include "host.h"
#include "host_os.h"

#include "cpu_placement.h"
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

void host_audio_mix(int16_t *out, int frames, int out_rate);
static void host_dmsynth_report(void) {}   /* PES5 only (DirectMusic synth) */
void host_dsound_report(void);

#define RATE  44100
#define BLOCK 1024

static int s_port = -1;
static int16_t s_pcm[2][BLOCK * 2];

static int peak_abs_s16(const int16_t *buf, int n) {
#if defined(__ARM_NEON)
    int16x8_t vmax = vdupq_n_s16(0);
    int i = 0;
    for (; i + 8 <= n; i += 8) {
        int16x8_t v = vld1q_s16(buf + i);
        vmax = vmaxq_s16(vmax, vqabsq_s16(v));
    }
    int16x4_t m4 = vmax_s16(vget_low_s16(vmax), vget_high_s16(vmax));
    m4 = vpmax_s16(m4, m4);
    m4 = vpmax_s16(m4, m4);
    int pk = (int)vget_lane_s16(m4, 0);
    for (; i < n; i++) {
        int s = buf[i];
        int a = (s == -32768) ? 32767 : (s < 0 ? -s : s);
        if (a > pk) pk = a;
    }
    return pk;
#else
    int pk = 0;
    for (int i = 0; i < n; i++) {
        int s = buf[i];
        int a = (s == -32768) ? 32767 : (s < 0 ? -s : s);
        if (a > pk) pk = a;
    }
    return pk;
#endif
}

static void audio_thread(void *arg) {
    (void)arg;
    pmw2_cpu_register_current("audio_mix", PMW2_ROLE_AUDIO, PMW2_CORE_SYS3);
    sceKernelChangeThreadPriority(0, 96);
    uint32_t blocks = 0;
    int peak = 0;
    uint64_t mix_us_sum = 0;
    uint64_t mix_us_max = 0;
    for (int cur = 0;; cur ^= 1) {
        uint64_t t0 = sceKernelGetProcessTimeWide();
        host_audio_mix(s_pcm[cur], BLOCK, RATE);
        int bpk = peak_abs_s16(s_pcm[cur], BLOCK * 2);
        uint64_t dt = sceKernelGetProcessTimeWide() - t0;
        if (bpk > peak) peak = bpk;
        mix_us_sum += dt;
        if (dt > mix_us_max) mix_us_max = dt;
        if (s_port >= 0) sceAudioOutOutput(s_port, s_pcm[cur]);
        else sceKernelDelayThread(BLOCK * 1000000u / RATE);
        if (++blocks % 430 == 0) {
            double avg_frame_ms = ((double)mix_us_sum / 430.0) * (16.6667 / 23.22) / 1000.0;
            double max_frame_ms = (double)mix_us_max * (16.6667 / 23.22) / 1000.0;
            if (avg_frame_ms > 1.0) {
                host_log("[CPU-bound: audio mixer over 1.0 ms/frame] avg=%.2f ms/frame max=%.2f ms/frame peak=%d",
                         avg_frame_ms, max_frame_ms, peak);
            } else {
                host_log("[audio-ok] blocks=%u avg=%.2f ms/frame max=%.2f ms/frame peak=%d/32767",
                         blocks, avg_frame_ms, max_frame_ms, peak);
            }
            mix_us_sum = 0;
            mix_us_max = 0;
            host_dsound_report();
            if (blocks % 2150 == 0) host_dmsynth_report();
        }
    }
}

void host_audio_start(void) {
    char path[512];
    host_os_data_path("son_coupe.txt", path, sizeof path);
    if (host_os_stat(path, NULL, NULL) != 0) {
        s_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, BLOCK, RATE, SCE_AUDIO_OUT_MODE_STEREO);
        if (s_port < 0) host_log("  son : sceAudioOutOpenPort a échoué (0x%08X), son coupé", (unsigned)s_port);
        else {
            int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
            sceAudioOutSetVolume(s_port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vol);
        }
    }
    host_log("  son : sortie %s, %d Hz stéréo, blocs de %d trames", s_port >= 0 ? "sceAudioOut" : "muette", RATE, BLOCK);
    if (!host_os_thread_create(audio_thread, NULL, 256u << 10)) host_log("  son : thread de sortie impossible à créer");
}
