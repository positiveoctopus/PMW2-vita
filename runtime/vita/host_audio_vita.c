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

#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>

void host_audio_mix(int16_t *out, int frames, int out_rate);
static void host_dmsynth_report(void) {}   /* PES5 only (DirectMusic synth) */
void host_dsound_report(void);

#define RATE  44100
#define BLOCK 1024

static int s_port = -1;
static int16_t s_pcm[2][BLOCK * 2];

static void audio_thread(void *arg) {
    (void)arg;
    sceKernelChangeThreadPriority(0, 96);          /* plus prioritaire que le jeu (159) */
    uint32_t blocks = 0;
    double peak = 0;
    for (int cur = 0;; cur ^= 1) {
        host_audio_mix(s_pcm[cur], BLOCK, RATE);
        for (int i = 0; i < BLOCK * 2; i++) {
            double a = s_pcm[cur][i] < 0 ? -(double)s_pcm[cur][i] : (double)s_pcm[cur][i];
            if (a > peak) peak = a;
        }
        if (s_port >= 0) sceAudioOutOutput(s_port, s_pcm[cur]);
        else sceKernelDelayThread(BLOCK * 1000000u / RATE);
        if (++blocks % 2000 == 0) {                /* ~46 s */
            host_log("  son : %u blocs mixés, crête %.0f / 32767", blocks, peak);
            host_dmsynth_report();
        }
        if (blocks % 430 == 0) host_dsound_report();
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
