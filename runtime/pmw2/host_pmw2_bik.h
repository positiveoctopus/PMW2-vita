/* Software playback of the game's own .bik files (host_pmw2_bik.c). One movie at a time, like the game. */
#ifndef HOST_PMW2_BIK_H
#define HOST_PMW2_BIK_H
#include <stdint.h>

typedef struct { uint32_t width, height, frames, rate_num, rate_den; } BikInfo;

int  pmw2_bik_open(const char *host_path, BikInfo *info);   /* 1: playing */
void pmw2_bik_close(void);
void pmw2_bik_volume(int volume);                           /* 0..32768 */
/* Frame number (1-based) when a new frame is due, else 0. A movie that ends early reports its last frame. */
uint32_t pmw2_bik_poll(void);
void pmw2_bik_rewind(void);                                 /* looping movies: play again from frame 1 */
/* Copies part of the current frame; fmt: BINKSURFACE code (1..10). */
void pmw2_bik_copy(uint8_t *dst, int32_t pitch, uint32_t dst_h, uint32_t dst_x, uint32_t dst_y,
                   uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h, uint32_t fmt);
void pmw2_bik_yuv_row(uint8_t *out, const uint8_t *y, const uint8_t *u, const uint8_t *v,
                      uint32_t x0, uint32_t n, uint32_t fmt);
#endif
