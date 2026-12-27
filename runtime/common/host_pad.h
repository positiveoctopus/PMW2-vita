/* Manettes virtuelles : interface portable entre l'émulation DirectInput (host_dinput8.c)
 * et la plateforme. PC : XInput (host_pad_pc.c). Vita : sceCtrl (à venir).
 *
 * L'état suit la disposition XInput : boutons (bits ci-dessous), gâchettes 0..255,
 * sticks -32768..32767 (y vers le haut positif). */
#ifndef HOST_PAD_H
#define HOST_PAD_H

#include <stdint.h>

#define HOST_PAD_MAX 4

enum {
    PAD_UP = 0x0001, PAD_DOWN = 0x0002, PAD_LEFT = 0x0004, PAD_RIGHT = 0x0008,
    PAD_START = 0x0010, PAD_BACK = 0x0020, PAD_LS = 0x0040, PAD_RS = 0x0080,
    PAD_LB = 0x0100, PAD_RB = 0x0200,
    PAD_A = 0x1000, PAD_B = 0x2000, PAD_X = 0x4000, PAD_Y = 0x8000,
};

typedef struct {
    uint16_t buttons;
    uint8_t lt, rt;
    int16_t lx, ly, rx, ry;
} HostPad;

/* Identifiant d'instance DirectInput de la manette virtuelle i :
 * {50533256-4954-0041-8000-504144000000 + i} (« PS2VITA PAD »). Le même sert dans settings.dat. */
static inline void host_pad_guid(int i, uint8_t out[16]) {
    static const uint8_t g[16] = {0x56, 0x32, 0x53, 0x50, 0x54, 0x49, 0x41, 0x00,
                                  0x80, 0x00, 'P', 'A', 'D', 0x00, 0x00, 0x00};
    for (int k = 0; k < 16; k++) out[k] = g[k];
    out[15] = (uint8_t)i;
}

void host_pad_init(void);
/* Manette n° i branchée ? (lecture instantanée, sans tenir compte du premier plan) */
int host_pad_connected(int i);
/* État de la manette i ; renvoie 0 si elle est débranchée. */
int host_pad_read(int i, HostPad *out);
#ifdef __vita__
/* Also return press edges retained in the controller's recent sample history. */
int host_pad_read_buffered(int i, HostPad *out, uint16_t *pressed);
#endif

#endif
