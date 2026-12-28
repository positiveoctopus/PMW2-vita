/* How many ARM instructions a function of src/native.c takes, and how many the translated one took: cost.sh
 * The objects are the Vita build's own; qemu tells every instruction it runs.
 */
#include <stdio.h>
#include <stdlib.h>
#include "recomp_types.h"

uint8_t *memory, *g_xbox_bias[256];
uint32_t g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_esp, in[5];
double g_fp_stack[8], in_float;
int g_fp_top;
_Alignas(64) uint8_t registers[0x4000];
void enter(void (*f)(void));
#define ALL F(0023F110) F(0028D1C0) F(00297170) F(00239790) F(001BB110) F(00286630) F(00286680) F(002970D7) F(0029741D) F(001EC5C0) F(001D1DE0) F(001EC780) F(00274F08)
#define F(x) extern void sub_##x(void) __attribute__((weak));
ALL
#undef F
void none(void) { }
static void (*all[])(void) = {
#define F(x) sub_##x,
ALL
};
#include "arrange.h"

int main(int argc, char **argv) {
	const int which = atoi(argv[1]), times = atoi(argv[2]);
	memory = calloc(1, 0x4000000);
	for (int i = 0; i < 256; i++)
		g_xbox_bias[i] = memory;
	for (int i = 0; i < times; i++) {
		arrange(which);
		in[0] = g_eax, in[1] = g_ecx, in[2] = g_edx, in[3] = g_esp, in[4] = g_fp_top, in_float = g_fp_stack[3];
		enter(argc > 3 ? none : all[which]);
	}
	return 0;
}
