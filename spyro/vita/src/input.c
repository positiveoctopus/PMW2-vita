/* input.c -- XInput replaced by the console's own buttons, for Spyro: A Hero's Tail (Europe)
 *
 * From the FIFA Street 2 port (vitarchy/fifa-street-2-xbox-vita, GPL-3.0), with this game's addresses.
 * Same idea as dah2_input.c of DestroyAllHumans2-Vita (MIT): the game's USB driver never runs.
 */

#include <psp2/ctrl.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/touch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp_types.h"

#define ARG(n) MEM32(g_esp + 4 + 4 * (n))
#define RET(args, value) do { g_eax = (uint32_t)(value); g_esp += 4 + 4 * (args); } while (0)

#define TYPE_GAMEPAD 0x002E7974
#define PAD_HANDLE 0xDA200001u
#define NOT_CONNECTED 1167

enum { XB_A, XB_B, XB_X, XB_Y, XB_BLACK, XB_WHITE, XB_LT, XB_RT };

// XINPUT_GAMEPAD
typedef struct {
	uint16_t buttons;
	uint8_t analog[8];
	int16_t lx, ly, rx, ry;
} Gamepad;

static int16_t stick(uint8_t v, int invert) {
	int d = v - 128;
	if (d > -16 && d < 16)
		return 0;
	d *= invert ? -256 : 256;
	return d > 32767 ? 32767 : d;
}

// Rear touch, left and right halves: White and Black. Each look takes 45 us, so the game's thread does not wait for it
static volatile uint8_t touched[2];
static int touch_thread(SceSize size, void *arguments) {
	(void)size;
	(void)arguments;
	for (;;) {
		SceTouchData t = { 0 };
		uint8_t on[2] = { 0 };
		sceTouchPeek(SCE_TOUCH_PORT_BACK, &t, 1);
		for (int i = 0; i < t.reportNum; i++)
			on[t.report[i].x >= 960] = 255;
		touched[0] = on[0];
		touched[1] = on[1];
		sceKernelDelayThread(8000);
	}
	return 0;
}

static void read_pad(Gamepad *p) {
	static const struct { uint32_t vita; uint16_t xbox; } digital[] = {
		{ SCE_CTRL_UP, 0x01 }, { SCE_CTRL_DOWN, 0x02 }, { SCE_CTRL_LEFT, 0x04 }, { SCE_CTRL_RIGHT, 0x08 },
		{ SCE_CTRL_START, 0x10 }, { SCE_CTRL_SELECT, 0x20 },
	};
	static const struct { uint32_t vita; int xbox; } analog[] = {
		{ SCE_CTRL_CROSS, XB_A }, { SCE_CTRL_CIRCLE, XB_B }, { SCE_CTRL_SQUARE, XB_X }, { SCE_CTRL_TRIANGLE, XB_Y },
		{ SCE_CTRL_LTRIGGER, XB_LT }, { SCE_CTRL_RTRIGGER, XB_RT },
	};
	static int ready;
	SceCtrlData c = { 0 };
	if (!ready) {
		sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
		sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
		SceUID thread = sceKernelCreateThread("touch", touch_thread, 100, 0x1000, 0, SCE_KERNEL_CPU_MASK_USER_0, NULL);
		if (thread >= 0)
			sceKernelStartThread(thread, 0, NULL);
		ready = 1;
	}
	memset(p, 0, sizeof(*p));
	int got = sceCtrlPeekBufferPositive(0, &c, 1);
	{	// SPYRO_PADLOG=1: every change of the buttons as the console gives them
		static int on = -1;
		static uint32_t last;
		if (on < 0)
			on = getenv("SPYRO_PADLOG") != NULL;
		if (on && c.buttons != last) {
			last = c.buttons;
			fprintf(stderr, "[PAD] %08X, %d read, sticks %d,%d %d,%d\n", c.buttons, got, c.lx, c.ly, c.rx, c.ry);
		}
	}
	for (int i = 0; i < sizeof(digital) / sizeof(*digital); i++)
		if (c.buttons & digital[i].vita)
			p->buttons |= digital[i].xbox;
	for (int i = 0; i < sizeof(analog) / sizeof(*analog); i++)
		if (c.buttons & analog[i].vita)
			p->analog[analog[i].xbox] = 255;
	p->lx = stick(c.lx, 0);
	p->ly = stick(c.ly, 1);
	p->rx = stick(c.rx, 0);
	p->ry = stick(c.ry, 1);
	p->analog[XB_WHITE] = touched[0];
	p->analog[XB_BLACK] = touched[1];
}

// SPYRO_PAD=<frame>:<buttons>[:<frames>[:<every>:<times>]],...: a script for tests without hands, in reads of the pad (one a frame of the game).
// Buttons: a letter each (A B X Y, S start, u d l r the stick)
static void script(Gamepad *p) {
	static const char *text = (const char *)1;
	static uint32_t reads;
	if (text == (const char *)1)
		text = getenv("SPYRO_PAD");
	reads++;
	for (const char *s = text; s && *s; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL) {
		char buttons[16] = "";
		unsigned at = 0, hold = 4, every = 0, times = 1;
		if (sscanf(s, "%u:%15[A-Za-z]:%u:%u:%u", &at, buttons, &hold, &every, &times) < 2 || reads < at)
			continue;
		if (every && (reads - at) / every < times)
			at += (reads - at) / every * every;
		if (reads >= at + hold)
			continue;
		for (const char *b = buttons; *b; b++)
			switch (*b) {
			case 'A': p->analog[XB_A] = 255; break;
			case 'B': p->analog[XB_B] = 255; break;
			case 'X': p->analog[XB_X] = 255; break;
			case 'Y': p->analog[XB_Y] = 255; break;
			case 'S': p->buttons |= 0x10; break;
			case 'u': p->ly = 32767; break;
			case 'd': p->ly = -32768; break;
			case 'l': p->lx = -32768; break;
			case 'r': p->lx = 32767; break;
			}
	}
}

// XInitDevices(count, types)
void sub_002E8858(void) {
	RET(2, 0);
}

// XGetDevices(type): one gamepad in the first port, no memory units
void sub_002E885D(void) {
	RET(1, ARG(0) == TYPE_GAMEPAD);
}

// XInputOpen(type, port, slot, polling)
void sub_002E8AF8(void) {
	RET(4, ARG(0) == TYPE_GAMEPAD && ARG(1) == 0 ? PAD_HANDLE : 0);
}

// XInputClose(handle)
void sub_002E8B4E(void) {
	RET(1, 0);
}

// XInputGetState(handle, out)
void sub_002E8B5A(void) {
	static Gamepad last;
	static uint32_t packet;
	Gamepad now;
	if (ARG(0) != PAD_HANDLE) {
		RET(2, NOT_CONNECTED);
		return;
	}
	read_pad(&now);
	script(&now);
	if (memcmp(&now, &last, sizeof(now))) {
		last = now;
		packet++;
	}
	MEM32(ARG(1)) = packet;
	memcpy((void *)XBOX_PTR(ARG(1) + 4), &now, sizeof(now));
	RET(2, 0);
}

// XInputSetState(handle, feedback): no rumble motors
void sub_002E8BCD(void) {
	MEM32(ARG(1)) = 0;
	RET(2, 0);
}
