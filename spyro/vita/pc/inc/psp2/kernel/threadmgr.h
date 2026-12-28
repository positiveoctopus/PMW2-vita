#pragma once
#include <unistd.h>
#define SCE_KERNEL_CPU_MASK_USER_0 0x10000
typedef int SceUID;
typedef unsigned SceSize;
static inline SceUID sceKernelCreateThread(const char *n, int (*f)(SceSize, void *), int p, int s, int a, int m, void *o) { return -1; }
static inline int sceKernelStartThread(SceUID t, SceSize n, void *a) { return 0; }
static inline int sceKernelDelayThread(unsigned us) { return usleep(us); }
