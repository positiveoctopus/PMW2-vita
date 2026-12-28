/* sound.c -- DirectSound replaced by the host mixer, for Spyro: A Hero's Tail (Europe)
 *
 * From the FIFA Street 2 port (vitarchy/fifa-street-2-xbox-vita, GPL-3.0). The game mixes everything itself into five
 * looping buffers of 8 KB; streams are only used by the films, which are skipped.
 * Object layout and mix bin handling follow dah2_dsound.c of DestroyAllHumans2-Vita (MIT).
 * All entries are stdcall.
 */

#include <math.h>
#include <psp2/kernel/processmgr.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp_types.h"
#include "mixer.h"

#define ARG(n) MEM32(g_esp + 4 + 4 * (n))
#define RET(args, value) do { g_eax = (uint32_t)(value); g_esp += 4 + 4 * (args); } while (0)
#define VOICE(o) ((int)MEM32((o) + 40) - 1)

// SPYRO_SOUND_TRACE=<lines>: the calls that move a buffer
static int trace_left = -1;
#define TRACE(...) do { \
	if (trace_left < 0) \
		trace_left = getenv("SPYRO_SOUND_TRACE") ? atoi(getenv("SPYRO_SOUND_TRACE")) : 0; \
	if (trace_left > 0) { \
		trace_left--; \
		fprintf(stderr, "[SOUND] %u " __VA_ARGS__); \
	} \
} while (0)
#define NOW (uint32_t)(sceKernelGetProcessTimeWide() / 1000)

extern uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment);

// Offsets: 4 references, 28 data, 32 size, 40 voice + 1
static uint32_t new_object(void) {
	uint32_t o = xbox_HeapAlloc(64, 16);
	memset((void *)XBOX_PTR(o), 0, 64);
	MEM32(o + 4) = 1;
	return o;
}

static float gain(int32_t volume) {
	return volume >= 0 ? 1.0f : volume <= -10000 ? 0.0f : powf(10.0f, volume / 2000.0f);
}

static void set_mix_bins(uint32_t o, uint32_t bins) {
	float l = 0.0f, r = 0.0f;
	int speakers = 0;
	if (!o || VOICE(o) < 0 || !bins || MEM32(bins) > 16)
		return;
	uint32_t pairs = MEM32(bins + 4);
	for (uint32_t i = 0; i < MEM32(bins) && pairs; i++) {
		float g = gain(MEM32(pairs + 8 * i + 4));
		switch (MEM32(pairs + 8 * i)) {
		case 0: case 4: l += g; speakers = 1; break;
		case 1: case 5: r += g; speakers = 1; break;
		case 2: l += 0.707f * g; r += 0.707f * g; speakers = 1; break;
		}
	}
	if (speakers)
		dah2_voice_mix2d(VOICE(o), l > 1.0f ? 1.0f : l, r > 1.0f ? 1.0f : r);
}

static uint32_t create_buffer(uint32_t desc) {
	uint32_t o = new_object();
	uint32_t bytes = MEM32(desc + 8), wfx = MEM32(desc + 12);
	int voice = wfx ? dah2_voice_new(0, MEM16(wfx), MEM16(wfx + 2), MEM32(wfx + 4), MEM16(wfx + 14), MEM16(wfx + 12)) : -1;
	static int shown;
	if (shown++ < 4 || voice < 0 || MEM16(wfx) != 0x69)
		fprintf(stderr, "[SOUND] buffer %08X voice %d format %X channels %d rate %u bytes %u flags %X\n", o, voice,
			wfx ? MEM16(wfx) : 0, wfx ? MEM16(wfx + 2) : 0, wfx ? MEM32(wfx + 4) : 0, bytes, MEM32(desc + 4));
	MEM32(o + 40) = voice + 1;
	set_mix_bins(o, MEM32(desc + 16));
	if (bytes) {
		uint32_t data = xbox_HeapAlloc(bytes, 32);
		memset((void *)XBOX_PTR(data), 0, bytes);
		MEM32(o + 28) = data;
		MEM32(o + 32) = bytes;
		if (voice >= 0)
			dah2_voice_set_data(voice, (const uint8_t *)XBOX_PTR(data), bytes);
	}
	return o;
}

// DirectSoundCreate(guid, out, unknown)
void sub_002B8046(void) {
	MEM32(ARG(1)) = new_object();
	dah2_audio_start();
	RET(3, 0);
}

// IDirectSound_CreateSoundBuffer(this, desc, out, unknown)
void sub_002B7E58(void) {
	MEM32(ARG(2)) = create_buffer(ARG(1));
	RET(4, 0);
}

// DirectSoundCreateStream(desc, out): only the films ask for one
void sub_002B808D(void) {
	fprintf(stderr, "[SOUND] a stream was asked for: not made\n");
	MEM32(ARG(1)) = 0;
	RET(2, 0x80004005u);
}

// IDirectSound_Release
void sub_002B5E32(void) {
	RET(1, 0);
}

// IDirectSoundBuffer_Release
void sub_002B5E48(void) {
	uint32_t o = ARG(0);
	if (o && MEM32(o + 4) && !--MEM32(o + 4) && VOICE(o) >= 0) {
		dah2_voice_free(VOICE(o));
		MEM32(o + 40) = 0;
	}
	RET(1, o ? MEM32(o + 4) : 0);
}

// Headroom, rolloff, filters: accepted and ignored
void sub_002B6CB4(void) { RET(3, 0); }
void sub_002B7E7C(void) { RET(3, 0); }
void sub_002B6CEC(void) { RET(2, 0); }
void sub_002B6D08(void) { RET(2, 0); }
void sub_002B6DDD(void) { RET(2, 0); }

// IDirectSound_SynchPlayback: the buffers were started by Play already
void sub_002B6CD4(void) { RET(1, 0); }

// DirectSoundDoWork
void sub_002B6DFF(void) { RET(0, 0); }

// IDirectSoundBuffer_SetVolume(this, hundredths of a decibel)
void sub_002B6DD8(void) {
	TRACE("volume %d %d\n", NOW, ARG(0) ? VOICE(ARG(0)) : -1, (int)ARG(1));
	if (ARG(0) && VOICE(ARG(0)) >= 0)
		dah2_voice_volume(VOICE(ARG(0)), (int32_t)ARG(1));
	RET(2, 0);
}

// IDirectSoundBuffer_SetMixBins and SetMixBinVolumes(this, bins)
void sub_002B727A(void) { set_mix_bins(ARG(0), ARG(1)); RET(2, 0); }
void sub_002B7296(void) { set_mix_bins(ARG(0), ARG(1)); RET(2, 0); }

// IDirectSoundBuffer_Play(this, reserved, reserved, flags)
void sub_002B6D24(void) {
	uint32_t o = ARG(0), flags = ARG(3);
	TRACE("play %d flags %X\n", NOW, o ? VOICE(o) : -1, flags);
	if (o && VOICE(o) >= 0)
		dah2_voice_play(VOICE(o), flags & 1, (flags & 2) != 0);
	RET(4, 0);
}

// IDirectSoundBuffer_Stop(this)
void sub_002B6D48(void) {
	if (ARG(0) && VOICE(ARG(0)) >= 0)
		dah2_voice_stop(VOICE(ARG(0)));
	RET(1, 0);
}

// IDirectSoundBuffer_SetLoopRegion(this, start, bytes)
void sub_002B6D60(void) {
	if (ARG(0) && VOICE(ARG(0)) >= 0)
		dah2_voice_loop(VOICE(ARG(0)), ARG(1), ARG(2));
	RET(3, 0);
}

// IDirectSoundBuffer_GetCurrentPosition(this, play, write)
void sub_002B6D9C(void) {
	uint32_t cursor = ARG(0) && VOICE(ARG(0)) >= 0 ? dah2_voice_get_cursor(VOICE(ARG(0))) : 0;
	TRACE("cursor %d %u\n", NOW, ARG(0) ? VOICE(ARG(0)) : -1, cursor);
	if (ARG(1))
		MEM32(ARG(1)) = cursor;
	if (ARG(2))
		MEM32(ARG(2)) = cursor;
	RET(3, 0);
}

// IDirectSoundBuffer_SetCurrentPosition(this, offset)
void sub_002B6DBC(void) {
	if (ARG(0) && VOICE(ARG(0)) >= 0)
		dah2_voice_set_cursor(VOICE(ARG(0)), ARG(1));
	RET(2, 0);
}

// IDirectSoundBuffer_SetFrequency(this, hertz)
void sub_002B725E(void) {
	if (ARG(0) && VOICE(ARG(0)) >= 0)
		dah2_voice_frequency(VOICE(ARG(0)), ARG(1));
	RET(2, 0);
}

// IDirectSoundBuffer_SetBufferData(this, data, bytes)
void sub_002B77D6(void) {
	uint32_t o = ARG(0), data = ARG(1), bytes = ARG(2);
	if (o) {
		MEM32(o + 28) = data;
		MEM32(o + 32) = bytes;
		if (VOICE(o) >= 0)
			dah2_voice_set_data(VOICE(o), data ? (const uint8_t *)XBOX_PTR(data) : NULL, data ? bytes : 0);
	}
	RET(3, 0);
}
