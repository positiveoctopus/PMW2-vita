/* PMW2-specific imports and stubs for the portable layer (runtime/port).
 *   binkw32.dll                   -> movies from the game's .bik files (host_pmw2_bink.c, host_pmw2_bik.c)
 *   patch.dll!#1 (dummy1)         -> never called (it only makes Windows load patch.dll)
 * DirectSound and the rest shared by every game: runtime/port/host_port_media.c. */
#include "host_port.h"

static void w_patch_dummy1(void) { CDECL_RET(0); }

/* Bink: the game's .bik files, or a converted .mp4 when there is one (host_pmw2_bink.c). */
void pmw2_bink_open_8(void);
void pmw2_bink_close_4(void);
void pmw2_bink_set_volume_12(void);
void pmw2_bink_wait_4(void);
void pmw2_bink_do_frame_4(void);
void pmw2_bink_next_frame_4(void);
void pmw2_bink_copy_to_buffer_rect_44(void);
static void w__BinkSetSoundSystem_8(void) { STDCALL_RET(2, 1); }
static void w__BinkOpenDirectSound_4(void) { STDCALL_RET(1, 0); }

const HostShim host_port_game_shims[] = {
    {"#1", w_patch_dummy1},
    {"_BinkOpen@8", pmw2_bink_open_8}, {"_BinkClose@4", pmw2_bink_close_4},
    {"_BinkSetSoundSystem@8", w__BinkSetSoundSystem_8}, {"_BinkOpenDirectSound@4", w__BinkOpenDirectSound_4},
    {"_BinkSetVolume@12", pmw2_bink_set_volume_12}, {"_BinkWait@4", pmw2_bink_wait_4},
    {"_BinkDoFrame@4", pmw2_bink_do_frame_4}, {"_BinkNextFrame@4", pmw2_bink_next_frame_4},
    {"_BinkCopyToBufferRect@44", pmw2_bink_copy_to_buffer_rect_44},
};
const size_t host_port_game_shim_count = sizeof host_port_game_shims / sizeof host_port_game_shims[0];
