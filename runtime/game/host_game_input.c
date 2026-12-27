/* Default controls of a game pack: the pad becomes the keyboard and mouse, from "keys" and "mouse_speed" in
 * pack.json. A game that needs more sets "input": "own" there and defines these two functions in its game.c
 * (runtime/pmw2/host_pmw2_input.c is an example). */
#include "host_port.h"
#include "host_pad.h"

#include <math.h>

uint32_t host_game_jump_sample(uint32_t frame) { (void)frame; return 0; }

static float stick(int16_t v) {
    float x = (float)v / 32767.0f, a = fabsf(x);
    const float dead = 0.18f;
    if (a < dead) return 0.0f;
    a = (a - dead) / (1.0f - dead);
    if (a > 1.0f) a = 1.0f;
    return copysignf(a * a, x);
}

/* keys: 256 DIK states (0/1); *dx, *dy: whole mouse units since the last call; buttons: 4 mouse buttons */
void host_game_virtual_input(uint8_t keys[256], int32_t *dx, int32_t *dy, uint8_t buttons[4]) {
    static const struct { uint16_t pad; uint8_t dik; } k_buttons[] = { GAME_BUTTON_KEYS };
    static const struct { int8_t dir; uint8_t dik; } k_sticks[] = { GAME_STICK_KEYS };
    static const struct { uint16_t pad; uint8_t button; } k_mouse[] = { GAME_MOUSE_BUTTONS };
    static float fx, fy;
    static uint64_t last;
    HostPad p;
    uint16_t pressed = 0;
#ifdef __vita__
    if (!host_pad_read_buffered(0, &p, &pressed)) memset(&p, 0, sizeof p);
#else
    if (!host_pad_read(0, &p)) memset(&p, 0, sizeof p);
#endif
    uint16_t b = p.buttons | pressed;
    const int16_t T = 16384;                  /* half deflection */
    const int dirs[4] = { p.lx < -T, p.lx > T, p.ly > T, p.ly < -T };
    for (int i = 0; k_buttons[i].pad; i++) keys[k_buttons[i].dik] |= (b & k_buttons[i].pad) != 0;
    for (int i = 0; k_sticks[i].dir >= 0; i++) keys[k_sticks[i].dik] |= dirs[k_sticks[i].dir] != 0;
    for (int i = 0; k_mouse[i].pad; i++) buttons[k_mouse[i].button] |= (b & k_mouse[i].pad) != 0;

    uint64_t now = host_os_perf_counter();
    float dt = last ? (float)(now - last) / (float)host_os_perf_frequency() : 0.0f;
    if (dt > 0.1f) dt = 0.1f;                 /* after a pause, do not jump the camera */
    last = now;
    fx += stick(p.rx) * GAME_MOUSE_SPEED * dt;
    fy -= stick(p.ry) * GAME_MOUSE_SPEED * dt;
    *dx = (int32_t)fx; fx -= (float)*dx;
    *dy = (int32_t)fy; fy -= (float)*dy;
}
