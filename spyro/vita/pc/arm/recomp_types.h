// What src/native.c needs of the real one, for the ARM test: guest memory is one block
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t recomp_m8; typedef uint16_t __attribute__((aligned(1), may_alias)) recomp_m16;
typedef uint32_t __attribute__((aligned(1), may_alias)) recomp_m32; typedef float __attribute__((aligned(1), may_alias)) recomp_ufloat;
typedef void (*recomp_func_t)(void);
extern uint8_t *memory;
extern uint32_t g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_esp;
extern double g_fp_stack[8];
extern int g_fp_top;
#define XBOX_PTR(a) (memory + ((uint32_t)(a) & 0x3FFFFFF))
#define MEM8(a) (*XBOX_PTR(a))
#define MEM16(a) (*(recomp_m16 *)XBOX_PTR(a))
#define MEM32(a) (*(recomp_m32 *)XBOX_PTR(a))
#define SMEM32(a) ((int32_t)MEM32(a))
#define MEMF(a) (*(recomp_ufloat *)XBOX_PTR(a))
#define RECOMP_PROF_BACK() ((void)0)
#define RECOMP_FLAT_FN(va) ((recomp_func_t)0)
static inline recomp_func_t recomp_icall_slow(uint32_t a, uint32_t b, uint32_t c, int d) { return 0; }
#define recomp_atan2 atan2
#define recomp_x87_sin sin
#define recomp_fp_trig_in_range(x) (fabs(x) < 0x1p63)
