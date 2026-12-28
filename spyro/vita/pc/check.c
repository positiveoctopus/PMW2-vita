// CHECK build: what postgen.py, calls.py and live.py took for granted, looked at while the game runs. Each line is a mistake
// of theirs (or of a function the host replaced); a value nobody should have read shows as BADxxxxx. After src/vita_prof.c of the
// FIFA Street 2 port (GPL-3.0).
#include <stdint.h>
#include <stdio.h>

#define ONCE(a, b) do { static struct { uintptr_t x, y; } seen[256]; static int count; int i; \
	for (i = 0; i < count && (seen[i].x != (uintptr_t)(a) || seen[i].y != (uintptr_t)(b)); i++) ; \
	if (i < count || count == 256) return; seen[count].x = (uintptr_t)(a); seen[count++].y = (uintptr_t)(b); } while (0)

void recomp_call_wrong(uint32_t site, uint32_t expected, uint32_t registers, uint32_t was)
{
	ONCE(site, 0);
	fprintf(stderr, "[CALL] at %08X: registers %03X changed (checked %03X), was %08X\n", site, registers, expected, was);
}

void recomp_call_stale(uint32_t site, const char *caller, uint32_t registers, uint32_t local)
{
	ONCE(site, caller);
	fprintf(stderr, "[STALE] %s at %08X: registers %03X, local %08X\n", caller, site, registers, local);
}

void recomp_x87_wrong(const char *function, int expected, int found)
{
	ONCE(function, 0);
	fprintf(stderr, "[X87] %s: expected %d, found %d\n", function, expected, found & 7);
}
