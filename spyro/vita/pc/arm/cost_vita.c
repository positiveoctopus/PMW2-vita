// See cost.c: the half that knows the Vita build's registers
#include <recomp_types.h>
extern uint32_t in[5];
extern double in_float;
extern uint8_t registers[];
void enter(void (*f)(void)) {
	uint32_t old;
	__asm__ volatile("mov %0, r9\n\tmov r9, %1" : "=&r"(old) : "r"(registers));
	g_eax = in[0], g_ecx = in[1], g_edx = in[2], g_esp = in[3];
	g_fp_top = in[4];
	g_fp_stack[in[4]] = in_float;
	f();
	__asm__ volatile("mov r9, %0" : : "r"(old));
}
