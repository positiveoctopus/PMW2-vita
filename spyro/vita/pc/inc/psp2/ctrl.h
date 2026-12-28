/* Just enough of VitaSDK's names for src/input.c, src/sound.c and src/system.c to run in the Linux test build:
 * nobody at the pad (SPYRO_PAD scripts still work), console in Italian. */
#pragma once
#include <stdint.h>
#include <time.h>
enum { SCE_CTRL_SELECT = 1, SCE_CTRL_START = 8, SCE_CTRL_UP = 0x10, SCE_CTRL_RIGHT = 0x20, SCE_CTRL_DOWN = 0x40, SCE_CTRL_LEFT = 0x80,
	SCE_CTRL_LTRIGGER = 0x100, SCE_CTRL_RTRIGGER = 0x200, SCE_CTRL_TRIANGLE = 0x1000, SCE_CTRL_CIRCLE = 0x2000,
	SCE_CTRL_CROSS = 0x4000, SCE_CTRL_SQUARE = 0x8000, SCE_CTRL_MODE_ANALOG_WIDE = 2 };
typedef struct { uint32_t buttons; uint8_t lx, ly, rx, ry; } SceCtrlData;
static inline int sceCtrlSetSamplingMode(int m) { return 0; }
static inline int sceCtrlPeekBufferPositive(int port, SceCtrlData *c, int n) { c->buttons = 0; c->lx = c->ly = c->rx = c->ry = 128; return 1; }
