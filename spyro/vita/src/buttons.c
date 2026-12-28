/* The Vita's buttons in the game's messages: cross, circle, square, triangle and SELECT in place of A, B, X, Y and BACK. The pictures are
 * drawn here, nothing comes from a disc or from Sony's own ones. L and R are the same letters on both consoles.
 * SPYRO_BUTTONS=xbox (env.txt): the game's own */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 64

static float seg(float x, float y, float ax, float ay, float bx, float by) {     // the distance from a line
	const float dx = bx - ax, dy = by - ay;
	float t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy);
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return hypotf(x - ax - t * dx, y - ay - t * dy);
}

static float cover(float d) { return d < -.5f ? 1 : d > .5f ? 0 : .5f - d; }      // of a pixel, d outside the edge

static float sign(int b, float x, float y) {
	const float r = 14, w = 3.2f;
	float d, e;
	switch (b) {
	case 'A': d = seg(x, y, -12, -12, 12, 12); e = seg(x, y, -12, 12, 12, -12); return (d < e ? d : e) - w;
	case 'B': return fabsf(hypotf(x, y) - r) - w;
	case 'X': d = fmaxf(fabsf(x), fabsf(y)); return fabsf(d - 12) - w;
	case 'Y':
		d = seg(x, y, 0, -16, 15, 10); e = seg(x, y, 0, -16, -15, 10); if (e < d) d = e;
		e = seg(x, y, -15, 10, 15, 10); return (e < d ? e : d) - w;
	}
	return 99;
}

// SELECT, 5 by 7
static const uint8_t k_text[6][7] = {
	{ 15, 16, 16, 14, 1, 1, 30 }, { 31, 16, 16, 30, 16, 16, 31 }, { 16, 16, 16, 16, 16, 16, 31 },
	{ 31, 16, 16, 30, 16, 16, 31 }, { 14, 17, 16, 16, 16, 17, 14 }, { 31, 4, 4, 4, 4, 4, 4 },
};

static void draw(int b, uint8_t *p) {
	static const uint8_t ink[4][3] = { { 130, 180, 255 }, { 255, 105, 100 }, { 255, 150, 220 }, { 90, 230, 190 } };
	const uint8_t *c = b == 'A' ? ink[0] : b == 'B' ? ink[1] : b == 'X' ? ink[2] : ink[3];
	for (int j = 0; j < N; j++)
		for (int i = 0; i < N; i++, p += 4) {
			const float x = i + .5f - N / 2, y = j + .5f - N / 2, sel = b == 'S';
			const float d = sel ? hypotf(fmaxf(fabsf(x) - 17, 0), y) - 14 : hypotf(x, y) - 31;     // the button's edge
			const float g = fmaxf(0, 1 - hypotf(x + 9, (y + (sel ? 9 : 17)) * 1.6f) / 24);              // light from the top left
			float ink_a = 0;
			if (sel) {
				const int tx = i - 9, ty = j - 28;
				if (tx >= 0 && tx < 48 && ty >= 0 && ty < 7 && tx % 8 < 5) ink_a = k_text[tx / 8][ty] >> (4 - tx % 8) & 1;
			} else
				ink_a = cover(sign(b, x, y));
			for (int k = 0; k < 3; k++) {
				const float body = (k == 2 ? 58 : 46) * (1 - .35f * (y / 32)) + 95 * g, rim = cover(-(d + 2.5f)) * .55f;
				float v = body + (120 - body) * rim;
				v += ((sel ? 240 : c[k]) - v) * ink_a;
				p[k] = v < 0 ? 0 : v > 255 ? 255 : (uint8_t)v;
			}
			p[3] = (uint8_t)(255 * cover(d));
		}
}

// Called for each compressed picture of 16x16 or 32x32 (format DXT3) before it goes to the graphics chip: the 64x64 RGBA one to use
// in its place, or NULL. Known by the first 256 bytes
const void *spyro_button(const uint8_t *data, uint32_t w, uint32_t h) {
	static const struct { uint32_t key; uint8_t w, b; } known[] = {
		{ 0xD16D3757u, 16, 'A' }, { 0x442D9705u, 16, 'B' }, { 0x525CBB36u, 16, 'X' }, { 0x783DDD96u, 16, 'Y' }, { 0x1F021C51u, 32, 'S' },
	};
	static uint8_t *pic[5];
	static int on = -1;
	uint32_t key = 2166136261u;
	if (on < 0) { const char *e = getenv("SPYRO_BUTTONS"); on = !(e && !strcmp(e, "xbox")); }
	if (!on || w != h || (w != 16 && w != 32)) return NULL;
	for (int i = 0; i < 256; i++) key = (key ^ data[i]) * 16777619u;
	for (int i = 0; i < 5; i++)
		if (known[i].key == key && known[i].w == w) {
			if (!pic[i] && (pic[i] = malloc(N * N * 4))) {
				draw(known[i].b, pic[i]);
				fprintf(stderr, "[BUTTONS] %c: the Vita's\n", known[i].b);
			}
			return pic[i];
		}
	return NULL;
}

// Called with what each file read has brought. The button turning over a character one can talk to is a model of its own: panel.edb has
// the Y of the Xbox and the triangle of the PlayStation next to each other (models 13h and 12h of its list), and the script that shows
// one of them says which by number
void spyro_file_read(uint8_t *data, uint32_t n) {
	const char *e = getenv("SPYRO_BUTTONS");
	static const uint8_t panel[8] = { 'M', 'O', 'E', 'G', 0x28, 0, 0, 1 };
	static const uint32_t was[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0x82000013u };
	if (n < 0x8200 || memcmp(data, panel, sizeof panel) || (e && !strcmp(e, "xbox"))) return;
	for (uint32_t i = 0x8000; i + 12 <= 0x8200; i += 4)
		if (!memcmp(data + i, was, sizeof was)) {
			data[i + 8] = 0x12;
			fprintf(stderr, "[BUTTONS] the triangle over the characters\n");
			return;
		}
}
