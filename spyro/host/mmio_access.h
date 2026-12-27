/* Checked accesses for functions that touch device registers (spyro/mmio_calls.py). */
#ifndef MMIO_ACCESS_H
#define MMIO_ACCESS_H
#include "platform/xbox_window.h"
#define MMIO_R(bits, T, a) __extension__({ uint32_t a_ = (uint32_t)(a); \
    XBOX_IS_MMIO(a_) ? (T)xbox_MmioRead(a_, bits / 8) : (T)MEM##bits(a_); })
#define MMIO_W(bits, a, v) do { uint32_t a_ = (uint32_t)(a); uint32_t v_ = (uint32_t)(v); \
    if (XBOX_IS_MMIO(a_)) xbox_MmioWrite(a_, v_, bits / 8); else MEM##bits(a_) = v_; } while (0)
#define MMIO_R8(a)  MMIO_R(8, uint8_t, a)
#define MMIO_R16(a) MMIO_R(16, uint16_t, a)
#define MMIO_R32(a) MMIO_R(32, uint32_t, a)
#define MMIO_S8(a)  MMIO_R(8, int8_t, a)
#define MMIO_S16(a) MMIO_R(16, int16_t, a)
#define MMIO_S32(a) MMIO_R(32, int32_t, a)
#define MMIO_W8(a, v)  MMIO_W(8, a, v)
#define MMIO_W16(a, v) MMIO_W(16, a, v)
#define MMIO_W32(a, v) MMIO_W(32, a, v)
#endif
