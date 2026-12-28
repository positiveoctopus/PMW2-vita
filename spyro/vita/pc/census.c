// CENSUS build: which translated functions touch floats that are not on 4 bytes. After src/vita_prof.c of the FIFA Street 2 port (GPL-3.0).
#include <stdint.h>
#include <stdio.h>

static void memory_wrong(const char *what, uint32_t va)
{
	static int told;
	if (told++ < 50)
		fprintf(stderr, "[MEM] %s: %08X from %p\n", what, va, __builtin_return_address(1));
}
void recomp_stk_violation(uint32_t va) { memory_wrong("not low, or not aligned", va); }
void recomp_block_violation(uint32_t va) { memory_wrong("not in the block", va); }
void recomp_membase_violation(uint32_t reg, int32_t off) { memory_wrong("another block", reg + off); }

void recomp_float_site(uint32_t va, uint8_t *site, const char *function)
{
	if (!*site) {
		*site = 1;
		fprintf(stderr, "[FLOAT] seen %s\n", function);
	}
	if (va & 3) {
		*site = 2;
		fprintf(stderr, "[FLOAT] unaligned %s %08X\n", function, va);
	}
}
