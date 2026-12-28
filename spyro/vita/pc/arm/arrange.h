// Something for each function of the list in test.c to work on
static uint64_t state = 88172645463325252ull;
static uint32_t rnd(void) { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return (uint32_t)(state >> 16); }
static float number(void) {
	switch (rnd() % 12) {
	case 0: return 0;
	case 1: return (float)(int)(rnd() % 5) - 2;
	case 2: return (int32_t)rnd() * 0x1p-20f;
	default: return (int32_t)rnd() * 0x1p-27f;
	}
}

static void arrange(unsigned f) {
	// Arguments and what they point to
	for (int k = 0; k < 0x140; k++)
		MEMF(0x1000 + k * 4) = number();
	g_esp = 0x8000;
	g_ecx = 0x1000 + (rnd() % 3) * 0x40;
	g_edx = 0x1100 + (rnd() % 8) * 4;
	for (int k = 1; k < 10; k++)
		MEM32(0x8000 + k * 4) = 0x1000 + rnd() % 8 * 0x40;
	MEM32(0x2947B0) = 0x4000, MEM32(0x2947B4) = 0x6000;
	g_fp_top = 3;
	g_fp_stack[3] = (int32_t)rnd() * (rnd() & 1 ? 0x1p-15 : 0x1p5);
	if (f == 4) // count
		MEM32(0x8008) = rnd() % 60;
	if (f == 6)
		MEM32(0x8004) = rnd() % 100;
	if (f == 9 || f == 10)
		MEM32(0x8000 + (f == 9 ? 8 : 4)) = 0x1200;
	if (f == 11)
		for (int k = 0; k < 64; k++)
			MEM16(0x1010 + k * 32) = k * 2 + 1 < 40 ? k * 2 + 1 : -(int)k, MEM16(0x1012 + k * 32) = k * 2 + 2 < 40 ? k * 2 + 2 : -(int)k;
	if (f == 11)
		g_ecx = 0x1000;
	if (f == 3) {
		// An animation: a key's place for each channel, then its powers and frames
		const uint32_t bones = 1 + rnd() % 6, frames = 2 + rnd() % 60;
		MEM16(g_ecx + 14) = frames;
		MEM32(0x8004) = 0x2000, MEM32(0x8008) = bones, MEM32(0x800C) = rnd() % (frames + 3) - 1;
		MEM32(0x8010) = 0x1400, MEM32(0x8014) = 0x1410, MEM32(0x8018) = 0x7000, MEM32(0x801C) = 0x7400, MEM32(0x8020) = 0x1420;
		MEM32(0x1400) = rnd(), MEM32(0x1410) = rnd();
		MEM32(0x1430) = 200, MEM32(0x1434) = 1, MEM32(0x1438) = 0;
		MEM16(0x2000) = 0x200;
		for (int k = 0; k < 0x500; k++)
			MEMF(0x2800 + k * 4) = number();
		uint32_t at = 0x2002;
		for (int k = 0; k < 40; k++) {
			MEM16(at) = 12, MEM16(at + 2) = 8;
			for (int j = 0; j < 6; j++)
				MEM16(at + 4 + j * 2) = (rnd() & 0x3F) | (j == 5 ? 1000 : rnd() % 30) << 6;
			at += 16;
		}
	}
}
