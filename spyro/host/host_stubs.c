/* What the runtime expects from its window and pad libraries, which this test build leaves out. */
#include <stdint.h>
void xbox_FramebufferWindowSetTitle(const uint16_t *title, int n) { (void)title; (void)n; }
void xbox_FramebufferWindowSet(uint32_t va, uint32_t pitch) { (void)va; (void)pitch; }
void xbox_FramebufferWindowSetAA(uint32_t sy) { (void)sy; }
void xbox_FramebufferWindowStart(void) {}
void xbox_FramebufferWindowFrameStats(uint32_t n) { (void)n; }
void xbox_FramebufferWindowPresent(uint32_t va, uint32_t pitch) { (void)va; (void)pitch; }
int mkb_enabled(void) { return 0; }
int mkb_last_device_keyboard(void) { return 0; }
unsigned mkb_activity(void) { return 0; }
unsigned long xbox_InputGetState(unsigned long pad, void *state) { (void)pad; (void)state; return 1167; }
unsigned long xbox_InputSetState(unsigned long pad, void *v) { (void)pad; (void)v; return 1167; }
int xbox_FramebufferKeyDown(int key) { (void)key; return 0; }
int xbox_VideoIsPlaying(void) { return 0; }
int xbox_VideoPlayFile(const char *path) { (void)path; return 0; }
void dbg_pass(void) {}
/* no sound output: the APU model runs, its samples go nowhere */
int xa2_init(void) { return 0; }
void xa2_shutdown(void) {}
int xa2_is_active(void) { return 0; }
int xa2_submit_samples(const int16_t *s, int n) { (void)s; (void)n; return 0; }
int xa2_get_buffer_count(void) { return 0; }
int xa2_get_buffer_size(void) { return 0; }
int xa2_queued_samples(void) { return 0; }
uint64_t xa2_samples_played(void) { return 0; }
unsigned xa2_underruns(void) { return 0; }
void xa2_expect_drain(void) {}
int xbox_InputPadPresent(unsigned long pad) { (void)pad; return 0; }
