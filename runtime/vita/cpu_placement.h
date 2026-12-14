#ifndef PMW2_VITA_CPU_PLACEMENT_H
#define PMW2_VITA_CPU_PLACEMENT_H

#include <stdint.h>

enum {
    PMW2_CORE_USER0 = 0x10000,
    PMW2_CORE_USER1 = 0x20000,
    PMW2_CORE_USER2 = 0x40000,
    PMW2_CORE_SYS3  = 0x80000,
    PMW2_CORE_ANY   = 0x70000
};

enum {
    PMW2_ROLE_MAIN = 0,
    PMW2_ROLE_RENDER = 1,
    PMW2_ROLE_AUDIO = 2,
    PMW2_ROLE_LOG = 3,
    PMW2_ROLE_OTHER = 4
};

void pmw2_cpu_init(void);
int  pmw2_cpu_has_core3(void);
void pmw2_cpu_register_current(const char *name, int role, uint32_t desired_mask);
void pmw2_cpu_uninherit_worker(void);
void pmw2_cpu_pin_log_thread(void);
void pmw2_cpu_report(void);

#endif
