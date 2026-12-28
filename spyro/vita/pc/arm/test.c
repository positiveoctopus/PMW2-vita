/* The vector code of src/native.c as this processor runs it, against its plain code (which check_native.sh compares with the
 * original in the game). Both built for ARM with the Vita's own options, under qemu: test.sh
 */
#include <stdio.h>
#include <stdlib.h>
#include "recomp_types.h"

uint8_t *memory;
uint32_t g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_esp;
double g_fp_stack[8];
int g_fp_top;
void none(void) { }
#define F(x) extern void neon_sub_##x(void), plain_sub_##x(void);
#define ALL F(0023F110) F(0028D1C0) F(00297170) F(00239790) F(001BB110) F(00286630) F(00286680) F(002970D7) F(0029741D) F(001EC5C0) F(001D1DE0) F(001EC780) F(00274F08)
ALL
#undef F
static struct { const char *name; void (*neon)(void), (*plain)(void); } all[] = {
#define F(x) { #x, neon_sub_##x, plain_sub_##x },
ALL
};

#include "arrange.h"

#define SIZE 0x10000
int main(int argc, char **argv) {
	const int cases = argc > 1 ? atoi(argv[1]) : 100000;
	uint8_t *first = malloc(SIZE), *second = malloc(SIZE);
	int bad = 0;
	memory = calloc(1, 0x4000000);
	for (unsigned f = 0; f < sizeof all / sizeof *all; f++) {
		int wrong = 0;
		const int n = !strcmp(all[f].name, "00239790") ? cases / 10 : cases;
		for (int i = 0; i < n; i++) {
			arrange(f);
			memcpy(first, memory, SIZE);
			uint32_t where[2] = { MEM32(0x2947B0) };
			const uint32_t a = g_eax, c = g_ecx, s = g_esp;
			all[f].plain();
			memcpy(second, memory, SIZE);
			memcpy(memory, first, SIZE);
			where[1] = MEM32(0x2947B0);
			MEM32(0x2947B0) = where[0];
			const uint32_t r = g_eax, e = g_esp;
			g_eax = a, g_ecx = c, g_esp = s, g_fp_top = 3;
			all[f].neon();
			int different = memcmp(second, memory, SIZE) || r != g_eax || e != g_esp || MEM32(0x2947B0) != where[1];
			// Two numbers that are not numbers are the same
			if (different && r == g_eax && e == g_esp && MEM32(0x2947B0) == where[1]) {
				different = 0;
				for (int k = 0; k < SIZE; k += 4) {
					float x, y;
					memcpy(&x, second + k, 4), memcpy(&y, memory + k, 4);
					different |= memcmp(&x, &y, 4) && (x == x || y == y);
				}
			}
			wrong += different;
		}
		printf("%s: %d cases, %d different\n", all[f].name, n, wrong);
		bad |= wrong;
	}
	return bad != 0;
}
