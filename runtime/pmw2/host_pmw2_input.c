/* PMW2 controls: the console's pad becomes the keyboard and mouse of the PC version (its joystick bindings
 * are not used). PMW2 reads every DirectInput device as buffered events (GetDeviceData); host_port_dinput8.c
 * turns the states built here into those events.
 *
 * Layout, after the PS2 original (X jump, Square rev roll) and the PC defaults (mouse buttons = jump and
 * rev roll, mouse = camera with no button held, WASD = move):
 *   left stick       -> W A S D (move)              D-pad    -> arrow keys (menus)
 *   right stick      -> mouse movement (camera)     Cross    -> left mouse button (jump) + Enter (menus)
 *   Square           -> right mouse button (rev roll)
 *   Circle / Start   -> Esc (back / pause)
 * Triangle, L, R and Select are provisional: Triangle -> C, L -> Q, R -> E, Select -> Tab (PC defaults whose
 * actions are not identified yet).
 *
 * Camera speed: ux0:data/pmw2/camera.txt (Linux: $PMW2_DATA/camera.txt) holds one number, the mouse speed at
 * full deflection in mouse units per second (default 900). The stick has a dead zone and a squared response
 * curve, and the speed follows real time, not the frame rate. */
#include "host_port.h"
#include "host_os.h"
#include "host_pad.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { DIK_ESC = 1, DIK_TAB = 15, DIK_Q = 16, DIK_W = 17, DIK_E = 18, DIK_ENTER = 28, DIK_A = 30, DIK_S = 31,
       DIK_D = 32, DIK_C = 46, DIK_UP = 200, DIK_LEFT = 203, DIK_RIGHT = 205, DIK_DOWN = 208 };

static float s_speed = 900.0f;
static float s_fx, s_fy;           /* fractional mouse movement carried to the next read */
static uint64_t s_last;
static int s_init;
static int s_intro_active, s_intro_skipped;
static uint16_t s_intro_buttons;
static int s_trace_input;
static uint16_t s_previous_buttons;
static uint32_t s_jump_frame = UINT32_MAX, s_jump_sample;

uint32_t host_game_jump_sample(uint32_t frame) { return s_jump_frame == frame ? s_jump_sample : 0; }

void sub_00442E00_guest(void);
void sub_0055B070_guest(void);

/* Only the startup sequence can latch the skip. Level and ending movies use
 * the same playback callback outside this scope. */
void sub_00442E00(void) {
    s_intro_active = 1;
    s_intro_skipped = 0;
    sub_00442E00_guest();
    s_intro_active = 0;
}

void sub_0055B070(void) {
    if (s_intro_active && !s_intro_skipped) {
        HostPad pad;
        if (host_pad_read(0, &pad)) {
            s_intro_buttons = pad.buttons & (PAD_A | PAD_B);
            if (s_intro_buttons) {
                s_intro_skipped = 1;
                host_log("  startup movies skipped (%s)", (s_intro_buttons & PAD_A) ? "Cross" : "Circle");
            }
        }
    }
    if (s_intro_active && s_intro_skipped) {
        /* Close any open movie and complete the movie loop normally. The
         * caller still runs its teardown and continues the startup sequence. */
        host_call_guest_cdecl(0x0055AF40u, 0, NULL);
        CDECL_RET(1);
        return;
    }
    sub_0055B070_guest();
}

static void init(void) {
    s_init = 1;
    char path[512];
    host_os_data_path("camera.txt", path, sizeof path);
    FILE *f = fopen(path, "r");
    int from_file = f != NULL;
    if (f) {
        float v;
        if (fscanf(f, "%f", &v) == 1 && v > 0.0f && v < 100000.0f) s_speed = v;
        fclose(f);
    }
    host_log("  controls: pad -> keyboard + mouse (camera speed %.0f, %s)", s_speed, from_file ? path : "default");
    int dir;
    int64_t size;
    host_os_data_path("input_timing", path, sizeof path);
    s_trace_input = getenv("PMW2_INPUT_TIMING") || host_os_stat(path, &dir, &size) == 0;
}

static float stick(int16_t v) {
    float x = (float)v / 32767.0f;
    float a = fabsf(x);
    const float dead = 0.18f;
    if (a < dead) return 0.0f;
    a = (a - dead) / (1.0f - dead);
    if (a > 1.0f) a = 1.0f;
    return copysignf(a * a, x);
}

/* keys: 256 DIK states (0/1); *dx, *dy: whole mouse units since the last call; buttons: 4 mouse buttons */
void host_game_virtual_input(uint8_t keys[256], int32_t *dx, int32_t *dy, uint8_t buttons[4]) {
    if (!s_init) init();
    HostPad p;
    uint16_t pressed = 0;
#ifdef __vita__
    if (!host_pad_read_buffered(0, &p, &pressed)) memset(&p, 0, sizeof p);
#else
    if (!host_pad_read(0, &p)) memset(&p, 0, sizeof p);
#endif
    uint16_t b = (p.buttons | pressed) & (uint16_t)~s_intro_buttons;
    s_intro_buttons &= p.buttons;           /* a skip press must not also activate the menu */
    if (s_trace_input && (b & ~s_previous_buttons & PAD_A)) {
        s_jump_frame = host_frame_count();
        s_jump_sample = host_os_ticks_ms();
    }
    s_previous_buttons = b;
    const int16_t T = 16384;                  /* half deflection: digital movement threshold */
    keys[DIK_A] |= p.lx < -T; keys[DIK_D] |= p.lx > T;
    keys[DIK_W] |= p.ly > T;  keys[DIK_S] |= p.ly < -T;
    keys[DIK_UP] |= (b & PAD_UP) != 0; keys[DIK_DOWN] |= (b & PAD_DOWN) != 0;
    keys[DIK_LEFT] |= (b & PAD_LEFT) != 0; keys[DIK_RIGHT] |= (b & PAD_RIGHT) != 0;
    keys[DIK_ENTER] |= (b & PAD_A) != 0;
    keys[DIK_ESC] |= (b & (PAD_B | PAD_START)) != 0;
    keys[DIK_C] |= (b & PAD_Y) != 0;
    keys[DIK_Q] |= (b & PAD_LB) != 0; keys[DIK_E] |= (b & PAD_RB) != 0;
    keys[DIK_TAB] |= (b & PAD_BACK) != 0;
    buttons[0] |= (b & PAD_A) != 0;           /* jump */
    buttons[1] |= (b & PAD_X) != 0;           /* rev roll */

    uint64_t now = host_os_perf_counter();
    float dt = s_last ? (float)(now - s_last) / (float)host_os_perf_frequency() : 0.0f;
    if (dt > 0.1f) dt = 0.1f;                 /* after a pause, do not jump the camera */
    s_last = now;
    s_fx += stick(p.rx) * s_speed * dt;
    s_fy -= stick(p.ry) * s_speed * dt;       /* stick up = mouse up (negative y) */
    *dx = (int32_t)s_fx; s_fx -= (float)*dx;
    *dy = (int32_t)s_fy; s_fy -= (float)*dy;
}
