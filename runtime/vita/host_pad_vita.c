/* Manette de la Vita (sceCtrl et surfaces tactiles) vue par host_pad.h, avec la disposition
 * d'une manette Xbox : croix = A, rond = B, carré = X, triangle = Y, L/R = LB/RB,
 * Select = Back, Start = Start, croix directionnelle, deux sticks.
 *
 * La Vita n'a ni gâchettes L2/R2 ni clics de sticks L3/R3. settings.dat les associe aux
 * gâchettes (axe Z) et aux clics des sticks (host_settings_dat.h) ; ils viennent ici :
 *   - L2 / R2 : surface tactile arrière, moitié gauche / moitié droite ;
 *   - L3 / R3 : coins bas de l'écran tactile, à gauche / à droite (zones de 15 % de la
 *     largeur et 25 % de la hauteur, loin du jeu).
 * Le fichier ux0:data/pmw2/tactile_arriere_off.txt (contenu sans importance) coupe la
 * surface arrière, si elle se déclenche en tenant la console. Le journal note la première
 * utilisation de chacune de ces quatre commandes. */
#include "host.h"
#include "host_os.h"
#include "host_pad.h"

#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/io/stat.h>

static SceTouchPanelInfo s_back, s_front;
static int s_back_on = 1;

void host_pad_init(void) {
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &s_front);
    sceTouchGetPanelInfo(SCE_TOUCH_PORT_BACK, &s_back);
    char path[256];
    SceIoStat st;
    host_os_data_path("tactile_arriere_off.txt", path, sizeof path);
    s_back_on = sceIoGetstat(path, &st) < 0;
    host_log("Manette : L2/R2 = %s, L3/R3 = coins bas de l'écran tactile",
             s_back_on ? "surface arrière (moitié gauche / droite)" : "désactivées (tactile_arriere_off.txt)");
}
int host_pad_connected(int i) { return i == 0; }

static int16_t axis(unsigned char v, int invert) {
    int a = ((int)v - 128) * 256;
    if (invert) a = -a - 1;
    if (a > 32767) a = 32767;
    if (a < -32768) a = -32768;
    return (int16_t)a;
}

/* Position relative (0..1) d'un point dans la zone active d'une surface. */
static float rel(int v, int lo, int hi) { return hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.5f; }

static void first_use(int k) {
    static int seen[4];
    static const char *name[4] = {"L2 (surface arrière, à gauche)", "R2 (surface arrière, à droite)",
                                  "L3 (coin bas gauche de l'écran)", "R3 (coin bas droit de l'écran)"};
    if (!seen[k]) { seen[k] = 1; host_log("Manette : première utilisation de %s", name[k]); }
}

static SceCtrlData read_history(const SceCtrlData *samples, int count, uint32_t *pressed) {
    static uint64_t previous_time;
    static uint32_t previous_buttons;
    int step = samples[0].timeStamp <= samples[count - 1].timeStamp ? 1 : -1;
    SceCtrlData newest = samples[step > 0 ? count - 1 : 0];
    /* A long pause or suspension must not replay old button presses. */
    if (previous_time && newest.timeStamp - previous_time <= 250000u) {
        uint32_t held = previous_buttons;
        int index = step > 0 ? 0 : count - 1;
        for (int n = 0; n < count; ++n, index += step) {
            if (samples[index].timeStamp <= previous_time) continue;
            uint32_t buttons = samples[index].buttons;
            *pressed |= buttons & ~held;
            held = buttons;
        }
    }
    previous_time = newest.timeStamp;
    previous_buttons = newest.buttons;
    return newest;
}

static int read_pad(int i, HostPad *out, uint16_t *pressed) {
    memset(out, 0, sizeof *out);
    if (pressed) *pressed = 0;
    if (i != 0) return 0;
    SceCtrlData samples[16];
    int count = sceCtrlPeekBufferPositive(0, samples, pressed ? 16 : 1);
    if (count < 1) return 0;
    uint32_t edges = 0;
    SceCtrlData c = pressed ? read_history(samples, count, &edges) : samples[0];
    static const struct { uint32_t vita; uint16_t pad; } map[] = {
        {SCE_CTRL_CROSS, PAD_A}, {SCE_CTRL_CIRCLE, PAD_B}, {SCE_CTRL_SQUARE, PAD_X}, {SCE_CTRL_TRIANGLE, PAD_Y},
        {SCE_CTRL_LTRIGGER, PAD_LB}, {SCE_CTRL_RTRIGGER, PAD_RB}, {SCE_CTRL_SELECT, PAD_BACK},
        {SCE_CTRL_START, PAD_START}, {SCE_CTRL_UP, PAD_UP}, {SCE_CTRL_DOWN, PAD_DOWN}, {SCE_CTRL_LEFT, PAD_LEFT},
        {SCE_CTRL_RIGHT, PAD_RIGHT},
    };
    for (size_t k = 0; k < sizeof map / sizeof map[0]; k++) {
        if (c.buttons & map[k].vita) out->buttons |= map[k].pad;
        if (pressed && (edges & map[k].vita)) *pressed |= map[k].pad;
    }
    out->lx = axis(c.lx, 0);
    out->ly = axis(c.ly, 1);                                    /* XInput : vers le haut = positif */
    out->rx = axis(c.rx, 0);
    out->ry = axis(c.ry, 1);

    SceTouchData t;
    if (s_back_on && sceTouchPeek(SCE_TOUCH_PORT_BACK, &t, 1) > 0) {
        for (uint32_t k = 0; k < t.reportNum && k < SCE_TOUCH_MAX_REPORT; k++) {
            if (rel(t.report[k].x, s_back.minAaX, s_back.maxAaX) < 0.5f) { out->lt = 255; first_use(0); }
            else { out->rt = 255; first_use(1); }
        }
    }
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) > 0) {
        for (uint32_t k = 0; k < t.reportNum && k < SCE_TOUCH_MAX_REPORT; k++) {
            float x = rel(t.report[k].x, s_front.minAaX, s_front.maxAaX);
            float y = rel(t.report[k].y, s_front.minAaY, s_front.maxAaY);
            if (y < 0.75f) continue;
            if (x < 0.15f) { out->buttons |= PAD_LS; first_use(2); }
            else if (x > 0.85f) { out->buttons |= PAD_RS; first_use(3); }
        }
    }
    return 1;
}

int host_pad_read(int i, HostPad *out) { return read_pad(i, out, NULL); }

int host_pad_read_buffered(int i, HostPad *out, uint16_t *pressed) { return read_pad(i, out, pressed); }
