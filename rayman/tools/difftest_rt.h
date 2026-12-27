#include <stdarg.h>
#include <stdint.h>
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64;
typedef struct { const char *name; u32 (*run)(void); } Test;
typedef struct { u32 at; void *fn; } Code;
extern const Test tests[], *const tests_end;
extern const Code code[];
extern const int ncode;
void t_call(const char *name, int n, ...);
u32 t_ptr(u32), t_int(u32);
float t_float(u32);
static inline u32 t_bits(float f) { union { float f; u32 u; } x = {f}; return x.u; }
/* Known results (from the reference): return value, hashes of the memory and of the calls. */
typedef struct { u16 test, seed; u32 ret, mem, calls; } Case;
extern const Case cases[];
extern const int ncases;
int t_sequence(void (*say)(const char *), u32 (*microseconds)(void), u32 *spent);
