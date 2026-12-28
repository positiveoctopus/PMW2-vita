/* native_check.c -- NATIVE_CHECK build: every function of src/native.c next to the translated one it replaces, on what the
 * game itself passes. Both start from the same memory and registers; what they leave has to be the same, byte by byte.
 * [NATIVE] lines tell a difference, or how many calls went well. Built by check_native.sh.
 */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_types.h"

// name, whether eax counts, one call in how many, arguments the caller takes away itself (they are the function's to write on)
#define FUNCTIONS(F) \
	F(002970D7, 1, 211, 0) F(0029741D, 1, 101, 0) F(00297170, 1, 101, 0) F(0028D1C0, 0, 31, 0) F(0023F110, 0, 5, 0) F(001EC5C0, 1, 7, 3) \
	F(001D1DE0, 1, 31, 2) F(001EC780, 1, 3, 0) F(001D9280, 0, 1, 0) F(001BB110, 0, 1, 2) F(00201520, 1, 31, 0) F(00239790, 0, 1, 0) \
	F(002313D0, 1, 1, 0) F(00286630, 0, 211, 0) F(00286680, 0, 101, 0) F(00286CF0, 0, 61, 0) F(002884F0, 0, 101, 0) F(00274F08, 1, 211, 0)

#define sub_002970D7 nat_002970D7
#define sub_0029741D nat_0029741D
#define sub_00297170 nat_00297170
#define sub_0028D1C0 nat_0028D1C0
#define sub_0023F110 nat_0023F110
#define sub_001EC5C0 nat_001EC5C0
#define sub_001D1DE0 nat_001D1DE0
#define sub_001EC780 nat_001EC780
#define sub_001D9280 nat_001D9280
#define sub_001BB110 nat_001BB110
#define sub_00201520 nat_00201520
#define sub_00239790 nat_00239790
#define sub_002313D0 nat_002313D0
#define sub_00286630 nat_00286630
#define sub_00286680 nat_00286680
#define sub_00286CF0 nat_00286CF0
#define sub_002884F0 nat_002884F0
#define sub_00274F08 nat_00274F08
#include "native.c"
#undef sub_002970D7
#undef sub_0029741D
#undef sub_00297170
#undef sub_0028D1C0
#undef sub_0023F110
#undef sub_001EC5C0
#undef sub_001D1DE0
#undef sub_001EC780
#undef sub_001D9280
#undef sub_001BB110
#undef sub_00201520
#undef sub_00239790
#undef sub_002313D0
#undef sub_00286630
#undef sub_00286680
#undef sub_00286CF0
#undef sub_002884F0
#undef sub_00274F08

typedef struct { uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp; int top; double st[8]; } registers;
typedef struct { uint32_t va, size; uint8_t *before, *original; } region;
typedef struct { uint32_t calls, checked, wrong, again; } tally;
#define REGIONS 20000
#define ROOM 0x100000
static __thread region *R;
static __thread int count, inside;
static int same;
static __thread uint8_t *room, *next_room;

static registers take(void) {
	registers r = { g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_esp, g_fp_top };
	memcpy(r.st, g_fp_stack, sizeof r.st);
	return r;
}
static void give(const registers *r) {
	g_eax = r->eax, g_ecx = r->ecx, g_edx = r->edx, g_ebx = r->ebx, g_esi = r->esi, g_edi = r->edi, g_ebp = r->ebp, g_esp = r->esp;
	g_fp_top = r->top;
	memcpy(g_fp_stack, r->st, sizeof r->st);
}

static void look(uint32_t va, uint32_t size) {
	// (0x80000000 is the same memory by its physical address: another place than the title's low one)
	const uint32_t in = va >> 28 == 8 ? va & 0x0FFFFFFF : va;
	// Not into the next thread's stack: this one's ends on 64 KB
	const uint32_t end = (g_esp | 0xFFFF) + 1;
	if (va <= end && va + size > end)
		size = end - va & ~3u;
	if (!size)
		return;
	if (in < 0x10000 || in >= 0x3FF0000 || count == REGIONS || next_room + size * 2 > room + ROOM)
		return;
	for (int i = 0; i < count && i < 40; i++)
		if (va >= R[i].va && va + size <= R[i].va + R[i].size)
			return;
	R[count].va = va;
	R[count].size = size;
	R[count].before = next_room;
	R[count].original = next_room + size;
	next_room += size * 2;
	memcpy(R[count++].before, HOST(va), size);
}

static void compare(const char *name, void (*original)(void), void (*native)(void), int value, int every, int own, tally *t) {
	const uint32_t n = __atomic_add_fetch(&t->calls, 1, __ATOMIC_RELAXED);
	const uint32_t device = MEM32(0x2947A8), put = MEM32(0x2947B0);
	// Near its end the command buffer is sent and waited for: once only
	if (inside || (n > 600 && n % every) || put + 0x3000 > MEM32(0x2947B4) || (device && MEM32(device) + 0x3000 > MEM32(device + 4))) {
		native();
		return;
	}
	// A mesh's first ray reserves memory for its planes (0022DDC0 fills +0x70): twice gives two places
	if (native == nat_002313D0 && !MEM32(g_ecx + 0x70)) {
		native();
		return;
	}
	inside = 1;
	if (!R)
		R = malloc(REGIONS * sizeof *R), room = malloc(ROOM);
	count = 0;
	next_room = room;
	const registers in = take();
	look(in.esp, 0x80);
	// Little more than each one can touch: putting back what an interrupt wrote meanwhile stops the game
	const int graphics = native == nat_00286630 || native == nat_00286680 || native == nat_00286CF0 || native == nat_002884F0;
	const int matrix = native == nat_002970D7 || native == nat_0029741D || native == nat_00297170 || native == nat_0028D1C0 || native == nat_00274F08
		|| native == nat_00201520 || native == nat_0023F110;
	const uint32_t size = matrix ? 0x40 : 0x200;
	if (graphics) {
		look(put, 0x1000);
		look(0x294300, 0x700);
	}
	look(0x486C00, 0x500);
	if (device && graphics) {
		look(device, 0x1200);
		look(MEM32(device), 0x2000);
	}
	look(in.ecx, size);
	look(in.edx, size);
	for (int i = 1; i <= 9; i++)
		look(MEM32(in.esp + 4 * i), !matrix && (i == 1 || i == 6 || i == 7) ? 0x1000 : size);
	if (native == nat_001D9280)
		for (uint32_t list = in.ecx + 16; list != in.ecx + 56; list += 8)
			for (uint32_t at = MEM32(list); at; at = MEM32(at + 4))
				look(at, 8);
	if (count == REGIONS || next_room + 0x100 > room + ROOM)
		fprintf(stderr, "[NATIVE] %s: too much memory to compare\n", name);
	int tries = 0;
again:
	original();
	const registers a = take();
	for (int i = 0; i < count; i++) {
		memcpy(R[i].original, HOST(R[i].va), R[i].size);
	}
	for (int i = count - 1; i >= 0; i--)
		// Only what it wrote: another thread may have written the rest
		for (uint32_t k = 0; k + 4 <= R[i].size; k += 4)
			if (memcmp(R[i].original + k, R[i].before + k, 4))
				memcpy(HOST(R[i].va + k), R[i].before + k, 4);
	give(&in);
	// NATIVE_SAME=1: the original twice, to see what other threads change meanwhile
	(same ? original : native)();
	const registers b = take();
	int wrong = 0;
	if (a.esp != b.esp || a.ebx != b.ebx || a.esi != b.esi || a.edi != b.edi || (a.top & 7) != (b.top & 7) || (value && a.eax != b.eax))
		wrong = 1;
	uint32_t where = 0, x = 0, y = 0;
	for (int i = 0; i < count && !wrong; i++)
		if (memcmp(R[i].original, HOST(R[i].va), R[i].size))
			for (uint32_t k = 0; k < R[i].size; k += 4) {
				const uint32_t u = *(uint32_t *)(R[i].original + k), v = MEM32(R[i].va + k);
				// The stack below what the caller has is nobody's, and an interrupt counts in 0029645C and 00296F60
				if (u == v || (R[i].va + k < a.esp + own * 4 && R[i].va + k > a.esp - 0x4000) || (R[i].va + k) >> 12 == 0x296)
					continue;
				wrong = 2, where = R[i].va + k, x = u, y = v;
				break;
			}
	// Another thread may have written there meanwhile: a real difference is there the next times too
	if (wrong && ++tries < 4) {
		__atomic_add_fetch(&t->again, 1, __ATOMIC_RELAXED);
		for (int i = count - 1; i >= 0; i--)
			for (uint32_t k = 0; k + 4 <= R[i].size; k += 4)
				if (memcmp(R[i].original + k, R[i].before + k, 4))
					memcpy(HOST(R[i].va + k), R[i].before + k, 4);
		give(&in);
		goto again;
	}
	__atomic_add_fetch(&t->checked, 1, __ATOMIC_RELAXED);
	if (wrong && __atomic_add_fetch(&t->wrong, 1, __ATOMIC_RELAXED) <= 5) {
		if (wrong == 1)
			fprintf(stderr, "[NATIVE] %s DIFFERENT, call %u: eax %08X %08X esp %08X %08X top %d %d\n", name, n, a.eax, b.eax, a.esp, b.esp, a.top, b.top);
		else
			fprintf(stderr, "[NATIVE] %s DIFFERENT, call %u: at %08X %08X, not %08X (esp %08X ecx %08X arguments %08X %08X %08X)\n", name, n, where, y, x,
				in.esp, in.ecx, MEM32(in.esp + 4), MEM32(in.esp + 8), MEM32(in.esp + 12));
	}
	inside = 0;
	if (t->checked >= 1000 && !(t->checked & (t->checked - 1)))
		fprintf(stderr, "[NATIVE] %s: %u calls, %u compared, %u different (%u done again)\n", name, t->calls, t->checked, t->wrong, t->again);
}

#define F(x, value, every, own) extern void sub_##x##_game(void); \
	void sub_##x(void) { static tally t; compare(#x, sub_##x##_game, nat_##x, value, every, own, &t); }
FUNCTIONS(F)

__attribute__((constructor)) static void start(void) { same = getenv("NATIVE_SAME") != NULL; }
