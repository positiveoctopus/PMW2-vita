/* native.c -- The heaviest functions of Spyro: A Hero's Tail, written again for this processor.
 * Each one leaves the same bytes as the translated code: pc/native_check.c runs both on the game's own data and compares them.
 * Vector registers and ecx/edx are not left as the original does: no caller reads them.
 * GPL-3.0. The vector helpers follow native.c of the FIFA Street 2 port (vitarchy).
 */

#include <math.h>
#include <string.h>
#include <unistd.h>

#include "recomp_types.h"

// Not "void sub_" at the start of a line: postgen.py would take them as replaced
extern void sub_001B92A0_game(void);
extern void sub_001EB0A0(void);
extern void sub_001EDD00(void);
extern void sub_001F4C60(void);
extern void sub_0022DDC0(void);
extern void sub_0023EDF0(void);
extern void sub_00284380(void);
extern void sub_002846F0(void);
extern void sub_00284700(void);
extern void sub_00289A90(void);
extern void sub_0028CB40(void);

#define U8(p, o) (*(recomp_m8 *)((p) + (o)))
#define U16(p, o) (*(recomp_m16 *)((p) + (o)))
#define U32(p, o) (*(recomp_m32 *)((p) + (o)))
#define F32(p, o) (*(recomp_ufloat *)((p) + (o)))
#define HOST(va) ((uint8_t *)XBOX_PTR(va))
#define ARG(n) MEM32(g_esp + 4 * (n)) // from 1
#define ARGF(n) MEMF(g_esp + 4 * (n))
#define PUSH(v) (g_esp -= 4, MEM32(g_esp) = (v))
#define CALL(from, function) do { PUSH(from); function(); RECOMP_PROF_BACK(); } while (0)

// Any address will do for load4 and store4
#ifdef __ARM_NEON
#include <arm_neon.h>
typedef float32x4_t v4;
#define load4(p) vreinterpretq_f32_u8(vld1q_u8((const uint8_t *)(p)))
#define store4(p, v) vst1q_u8((uint8_t *)(p), vreinterpretq_u8_f32(v))
#define all4(x) vdupq_n_f32(x)
#define add4(a, b) vaddq_f32(a, b)
#define mul4(a, b) vmulq_f32(a, b)
#define half(v, i) ((i) < 2 ? vget_low_f32(v) : vget_high_f32(v))
#define scale4(a, v, i) vmulq_lane_f32(a, half(v, i), (i) & 1)
// Not fused on this processor: the product is rounded, as mulps and addps do
#define madd4(r, a, v, i) vmlaq_lane_f32(r, a, half(v, i), (i) & 1)
// a where x >= y, b elsewhere (and where they cannot be compared)
static inline __attribute__((always_inline)) v4 choose4(v4 x, v4 y, v4 a, v4 b) {
	uint32x4_t r;
	__asm__("vcge.f32 %q0, %q1, %q2" : "=w"(r) : "w"(x), "w"(y));
	return vbslq_f32(r, a, b);
}
#define last0(v) vsetq_lane_f32(0, v, 3)
#else
typedef float v4 __attribute__((vector_size(16)));
typedef int32_t i4 __attribute__((vector_size(16)));
static inline v4 load4(const void *p) { v4 v; memcpy(&v, p, 16); return v; }
#define store4(p, v) do { v4 _v = (v); memcpy(p, &_v, 16); } while (0)
#define all4(x) ((v4){ x, x, x, x })
#define add4(a, b) ((a) + (b))
#define mul4(a, b) ((a) * (b))
#define scale4(a, v, i) ((a) * (v)[i])
#define madd4(r, a, v, i) ((r) + (a) * (v)[i])
static inline v4 choose4(v4 x, v4 y, v4 a, v4 b) { i4 m = x >= y; return (v4)((m & (i4)a) | (~m & (i4)b)); }
static inline v4 last0(v4 v) { v[3] = 0; return v; }
#endif

/* ---- Matrices: four rows of four, a row times the matrix ---- */

// D3DXVec4Transform, on the x87: products are exact, sums are rounded to 53 bits, the end to 24
void sub_002970D7(void) {
	const uint32_t to = ARG(1);
	const uint8_t *v = HOST(ARG(2)), *m = HOST(ARG(3));
	const double x = F32(v, 0), y = F32(v, 4), z = F32(v, 8), w = F32(v, 12);
	const float r0 = x * F32(m, 0) + y * F32(m, 16) + z * F32(m, 32) + w * F32(m, 48);
	const float r1 = x * F32(m, 4) + y * F32(m, 20) + z * F32(m, 36) + w * F32(m, 52);
	const float r2 = x * F32(m, 8) + y * F32(m, 24) + z * F32(m, 40) + w * F32(m, 56);
	const float r3 = x * F32(m, 12) + y * F32(m, 28) + z * F32(m, 44) + w * F32(m, 60);
	uint8_t *d = HOST(to);
	F32(d, 0) = r0;
	F32(d, 4) = r1;
	F32(d, 8) = r2;
	F32(d, 12) = r3;
	g_eax = to;
	g_esp += 16;
}

// D3DXMatrixMultiply, on the x87. The sums go in this order in both of its loops
void sub_0029741D(void) {
	const uint32_t to = ARG(1);
	const uint8_t *a = HOST(ARG(2)), *b = HOST(ARG(3));
	float m[16], r[16];
	memcpy(m, b, 64);
	for (int i = 0; i < 4; i++) {
		const double x = F32(a, i * 16), y = F32(a, i * 16 + 4), z = F32(a, i * 16 + 8), w = F32(a, i * 16 + 12);
		r[i * 4] = (x * m[0] + z * m[8]) + (y * m[4] + w * m[12]);
		r[i * 4 + 1] = (x * m[1] + z * m[9]) + (y * m[5] + w * m[13]);
		r[i * 4 + 2] = (x * m[2] + z * m[10]) + (y * m[6] + w * m[14]);
		r[i * 4 + 3] = (x * m[3] + z * m[11]) + (y * m[7] + w * m[15]);
	}
	memcpy(HOST(to), r, 64);
	g_eax = to;
	g_esp += 16;
}

// D3DXMatrixTranspose
void sub_00297170(void) {
	const uint32_t to = ARG(1);
	const uint8_t *s = HOST(ARG(2));
	uint8_t *d = HOST(to);
#ifdef __ARM_NEON
	const uint32x4x2_t a = vtrnq_u32(vreinterpretq_u32_f32(load4(s)), vreinterpretq_u32_f32(load4(s + 16)));
	const uint32x4x2_t b = vtrnq_u32(vreinterpretq_u32_f32(load4(s + 32)), vreinterpretq_u32_f32(load4(s + 48)));
	vst1q_u8(d, vreinterpretq_u8_u32(vcombine_u32(vget_low_u32(a.val[0]), vget_low_u32(b.val[0]))));
	vst1q_u8(d + 16, vreinterpretq_u8_u32(vcombine_u32(vget_low_u32(a.val[1]), vget_low_u32(b.val[1]))));
	vst1q_u8(d + 32, vreinterpretq_u8_u32(vcombine_u32(vget_high_u32(a.val[0]), vget_high_u32(b.val[0]))));
	vst1q_u8(d + 48, vreinterpretq_u8_u32(vcombine_u32(vget_high_u32(a.val[1]), vget_high_u32(b.val[1]))));
#else
	uint32_t m[16];
	memcpy(m, s, 64);
	for (int i = 0; i < 16; i++)
		U32(d, i * 4) = m[(i & 3) * 4 + (i >> 2)];
#endif
	g_eax = to;
	g_esp += 12;
}

static inline v4 row_by(v4 row, const v4 m[4]) {
	v4 r = scale4(m[0], row, 0);
	r = madd4(r, m[1], row, 1);
	r = madd4(r, m[2], row, 2);
	return madd4(r, m[3], row, 3);
}

// The same product in Direct3D, on SSE: other bits
void sub_0028D1C0(void) {
	const uint8_t *a = HOST(ARG(2)), *b = HOST(ARG(3));
	uint8_t *d = HOST(ARG(1));
	const v4 m[4] = { load4(b), load4(b + 16), load4(b + 32), load4(b + 48) };
	const v4 r0 = row_by(load4(a), m), r1 = row_by(load4(a + 16), m);
	const v4 r2 = row_by(load4(a + 32), m), r3 = row_by(load4(a + 48), m);
	store4(d, r0);
	store4(d + 16, r1);
	store4(d + 32, r2);
	store4(d + 48, r3);
	g_esp += 16;
}

/* ---- Boxes: least and greatest corner, four floats each ---- */

// The box that holds a box after a matrix
void sub_0023F110(void) {
	uint8_t *box = HOST(g_ecx);
	const uint8_t *m = HOST(ARG(1));
	const v4 low = load4(box), high = load4(box + 16);
	v4 least = load4(m + 48), most = least;
#define AXIS(i) do { const v4 row = load4(m + (i) * 16), a = scale4(row, low, i), b = scale4(row, high, i); \
		least = add4(choose4(b, a, a, b), least); most = add4(choose4(a, b, a, b), most); } while (0)
	AXIS(0);
	AXIS(1);
	AXIS(2);
#undef AXIS
	store4(box, last0(least));
	store4(box + 16, last0(most));
	g_esp += 8;
}

// The eight corners through a matrix, with the sums of sub_002970D7 (x in bit 0, y in bit 1, z in bit 2): what they share is done once
static inline __attribute__((always_inline)) void corners(float to[4][8], const uint8_t *box, const uint8_t *m) {
	const double x0 = F32(box, 0), x1 = F32(box, 16), y0 = F32(box, 4), y1 = F32(box, 20), z0 = F32(box, 8), z1 = F32(box, 24);
	for (int k = 0; k < 4; k++) {
		const double mx = F32(m, k * 4), my = F32(m, k * 4 + 16), mz = F32(m, k * 4 + 32), mw = F32(m, k * 4 + 48);
		const double a0 = x0 * mx, a1 = x1 * mx, b0 = y0 * my, b1 = y1 * my, c0 = z0 * mz, c1 = z1 * mz;
		const double s0 = a0 + b0, s1 = a1 + b0, s2 = a0 + b1, s3 = a1 + b1;
		to[k][0] = s0 + c0 + mw;
		to[k][1] = s1 + c0 + mw;
		to[k][2] = s2 + c0 + mw;
		to[k][3] = s3 + c0 + mw;
		to[k][4] = s0 + c1 + mw;
		to[k][5] = s1 + c1 + mw;
		to[k][6] = s2 + c1 + mw;
		to[k][7] = s3 + c1 + mw;
	}
}

// Whether a box may be seen in a rectangle of the screen (all its corners on one side: no)
void sub_001EC5C0(void) {
	const uint8_t *rect = HOST(ARG(1));
	const float near_w = F32(rect, 16), left = F32(rect, 0), top = F32(rect, 4), right = F32(rect, 8), bottom = F32(rect, 12);
	const float cx = (float)SMEM32(0x4713C4), cy = (float)SMEM32(0x4713C8);
	float p[4][8];
	corners(p, HOST(ARG(2)), HOST(ARG(3)));
	uint32_t before = 0, out = 0;
	for (int i = 0; i < 8; i++) {
		const float w = p[3][i];
		if (near_w > w)
			before |= 1u << i;
		if (0 >= w)
			continue;
		const float over = 1.0f / w;
		const float x = over * p[0][i] - cx, y = over * p[1][i] - cy;
		if (left > x)
			out |= 1u << i;
		else if (x > right)
			out |= 0x100u << i;
		if (top > y)
			out |= 0x10000u << i;
		else if (y > bottom)
			out |= 0x1000000u << i;
	}
	g_eax = before == 0xFF || (out & 0xFF) == 0xFF || (out >> 8 & 0xFF) == 0xFF || (out >> 16 & 0xFF) == 0xFF
		|| out >> 24 == 0xFF ? 0 : 0xFFFFFFFFu;
	g_esp += 4;
}

// A box against the six planes of the view: -1 all inside, 0 all outside one of them, 1 across
void sub_001D1DE0(void) {
	float p[4][8];
	corners(p, HOST(ARG(1)), HOST(ARG(2)));
	uint32_t any = 0, all = 0x3F;
	for (int i = 0; i < 8; i++) {
		const float w = fabsf(p[3][i]), less = 0 - w;
		uint32_t c = 0;
		if (less > p[0][i])
			c = 2;
		else if (p[0][i] > w)
			c = 1;
		if (less > p[1][i])
			c |= 8;
		else if (p[1][i] > w)
			c |= 4;
		if (less > p[2][i])
			c |= 0x20;
		else if (p[2][i] > w)
			c |= 0x10;
		any |= c;
		all &= c;
	}
	g_eax = !any ? 0xFFFFFFFFu : !all;
	g_esp += 4;
}

/* ---- Walks through trees and lists ---- */

// The leaf of a tree of planes that holds a point
void sub_001EC780(void) {
	const uint8_t *tree = HOST(g_ecx);
	const float x = ARGF(1), y = ARGF(2), z = ARGF(3);
	int32_t at = 0;
	do {
		const uint8_t *n = tree + at * 32;
		const float d = F32(n, 4) * y + F32(n, 8) * z + F32(n, 0) * x + F32(n, 12);
		at = (int16_t)U16(n, 16 + (0 > d) * 2);
	} while (at >= 1);
	g_eax = -(uint32_t)at;
	g_esp += 20;
}

// One pass over five lists of free blocks, which puts nearer the order of their addresses
void sub_001D9280(void) {
	const uint32_t self = g_ecx, end = MEM32(self + 8);
	for (uint32_t list = self + 16; list != self + 56; list += 8) {
		uint32_t at = MEM32(list);
		while (at && at < end) {
			uint8_t *p = HOST(at);
			const uint32_t next = U32(p, 4);
			if (next && at > next) {
				const uint32_t was = U32(p, 0);
				uint8_t *q = HOST(next);
				MEM32(was + 4) = next;
				U32(q, 0) = was;
				const uint32_t after = U32(q, 4);
				U32(p, 0) = next;
				U32(p, 4) = after;
				if (after)
					MEM32(after) = at;
				U32(q, 4) = at;
			}
			at = next;
		}
	}
	g_esp += 4;
}

// Orders entries of 16 bytes by the float they begin with, the least first; equal ones stay as they are.
// The original exchanges neighbours until none is out of place
void sub_001BB110(void) {
	const int n = (int)ARG(2);
	uint8_t *p = HOST(ARG(1));
	for (int i = 1; i < n; i++) {
		const float key = F32(p, i * 16);
		if (!(F32(p, i * 16 - 16) > key))
			continue;
		const v4 entry = load4(p + i * 16);
		int j = i;
		do {
			store4(p + j * 16, load4(p + j * 16 - 16));
			j--;
		} while (j > 0 && F32(p, j * 16 - 16) > key);
		store4(p + j * 16, entry);
	}
	g_esp += 4;
}

/* ---- Animation ---- */

// Between two quaternions, by t
void sub_00201520(void) {
	const uint8_t *a = HOST(g_ecx);
	const uint8_t *b = HOST(ARG(2));
	uint8_t *to = HOST(ARG(1));
	const float ax = F32(a, 0), ay = F32(a, 4), az = F32(a, 8), aw = F32(a, 12);
	const float bx = F32(b, 0), by = F32(b, 4), bz = F32(b, 8), bw = F32(b, 12);
	const float t = ARGF(3);
	g_eax = ARG(1);
	float dot = bz * az + by * ay + bx * ax + aw * bw;
	const int other = 0 > dot;
	if (other)
		dot = 0 - dot;
	const double left = fabs(1.0 - (double)dot * dot);
	const float sine = left >= 0 ? (float)sqrt(left) : 0;
	if (!(left >= 0) || MEMF(0x33B430) > sine) {
		F32(to, 0) = ax;
		F32(to, 4) = ay;
		F32(to, 8) = az;
		F32(to, 12) = aw;
		g_esp += 16;
		return;
	}
	const float angle = (float)recomp_atan2(sine, dot), over = sine == 0 ? 0 : 1.0f / sine;
	double part = (double)angle * t, rest = angle - part;
	if (recomp_fp_trig_in_range(rest))
		rest = recomp_x87_sin(rest);
	const float ka = (float)(rest * over);
	if (recomp_fp_trig_in_range(part))
		part = recomp_x87_sin(part);
	float kb = (float)(part * over);
	if (other)
		kb = 0 - kb;
	F32(to, 0) = ax * ka + bx * kb;
	F32(to, 4) = ay * ka + by * kb;
	F32(to, 8) = az * ka + bz * kb;
	F32(to, 12) = aw * ka + bw * kb;
	g_esp += 16;
}

typedef struct {
	v4 c[6];      // the coefficients of four curves
	uint32_t channel[4];
	int count;
	uint8_t *place, *turn;
	float t[6];
} curves;

// The value of the curves at t, and each to its place: position x y z (5 4 3), quaternion x y z (2 1 0; w comes from the others)
static void curves_out(curves *q, int last) {
	v4 v = add4(mul4(q->c[1], all4(q->t[1])), q->c[0]);
	for (int k = 2; k < 6; k++)
		v = add4(v, mul4(q->c[k], all4(q->t[k])));
	float r[4];
	store4(r, v);
	for (int i = 0; i < q->count; i++) {
		uint8_t *p = q->place, *turn = q->turn;
		float z = r[i];
		switch (q->channel[i]) {
		case 4: F32(p, 4) = z; break;
		case 3: F32(p, 8) = z; F32(p, 12) = 1; q->place += 16; break;
		case 2: F32(turn, 0) = z; break;
		case 1: F32(turn, 4) = z; break;
		case 0: {
			// 4 more than z tells that w is negative
			const int minus = z >= 2;
			if (minus)
				z -= 4;
			const float x = F32(turn, 0), y = F32(turn, 4);
			float w = 1 - (last ? x * x + y * y + z * z : x * x + z * z + y * y);
			if (w > 0)
				w = minus ? -sqrtf(w) : sqrtf(w);
			F32(turn, 8) = z;
			F32(turn, 12) = w;
			q->turn += 16;
			break;
		}
		default: F32(p, 0) = z;
		}
	}
	q->count = 0;
}

// The pose of a skeleton at one frame: curves of up to five powers of the time, one for each channel of each bone
void sub_00239790(void) {
	const uint8_t *keys = HOST(ARG(1)), *moves = HOST(ARG(4)), *turns_only = HOST(ARG(5)), *head = HOST(ARG(8));
	const int bones = (int)ARG(2), frames = (int)MEM16(g_ecx + 14) - 1, asked = (int)ARG(3);
	const uint32_t t = (uint32_t)(asked >= frames ? frames : asked > 0 ? asked : 0);
	const uint32_t half1 = (uint32_t)((int32_t)(U32(head, 20) - 1) >> 7), half2 = (uint32_t)((int32_t)U32(head, 24) >> 7);
	const uint32_t length = U32(head, 16);
	curves q;
	q.t[1] = (float)(int32_t)t;
	q.t[2] = q.t[1] * q.t[1];
	q.t[3] = q.t[1] * q.t[2];
	q.t[4] = q.t[1] * q.t[3];
	q.t[5] = q.t[1] * q.t[4];
	q.count = 0;
	q.place = HOST(ARG(6));
	q.turn = HOST(ARG(7));
	memset(q.c, 0, sizeof q.c);
	const uint8_t *value = keys + U16(keys, 0) * 4, *curve = keys + 2;
	int bone = 0;
	do {
		const uint32_t word = (uint32_t)(bone >> 5) * 4, bit = (uint32_t)bone & 31;
		const int moved = U32(moves, word) >> bit & 1;
		for (int c = U32(turns_only, word) >> bit & 1 ? 5 : 2; c >= 0; c--) {
			const uint8_t *next_value = value + U16(curve, 0) * 4, *next_curve = curve + U16(curve, 2) * 2;
			float *lane = (float *)q.c + q.count;
			if (moved) {
				uint32_t until = length;
				if (half2) {
					const uint8_t *half = curve + half2 * 6;
					value += U16(half, -2) * 4;
					until = U16(half, 0);
					curve += U16(half, 2) * 2;
				} else
					curve += half1 * 6 + 4;
				uint32_t piece = U16(curve, 0), used = piece & 0x3F;
				until += piece >> 6;
				while (t > until) {
					value += __builtin_popcount(used) * 4;
					curve += 2;
					piece = U16(curve, 0);
					until += piece >> 6;
					used = piece & 0x3F;
				}
				for (int k = 0; k < 6; k++, used >>= 1) {
					if (used & 1) {
						memcpy(lane + k * 4, value, 4);
						value += 4;
					} else
						lane[k * 4] = 0;
				}
			} else
				for (int k = 0; k < 6; k++)
					lane[k * 4] = 0;
			q.channel[q.count] = (uint32_t)c;
			if (++q.count == 4)
				curves_out(&q, 0);
			value = next_value;
			curve = next_curve;
		}
	} while (++bone < bones);
	if (q.count)
		curves_out(&q, 1);
	g_esp += 40;
}

/* ---- Collision ---- */

typedef struct { float x, y, z; } v3;

static inline void call_at(uint32_t va, uint32_t from) {
	PUSH(from);
	const recomp_func_t f = RECOMP_FLAT_FN(va);
	(f ? f : recomp_icall_slow(va, from, g_esp, 1))();
}
static inline v3 at3(const uint8_t *p) { return (v3){ F32(p, 0), F32(p, 4), F32(p, 8) }; }
// Whether p is outside the side of a triangle that goes from a to b
static inline int outside(v3 a, v3 b, v3 n, v3 p) {
	const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
	const float cx = y * n.z - z * n.y, cy = n.x * z - n.z * x, cz = n.y * x - n.x * y;
	return cx * (p.x - b.x) + cz * (p.z - b.z) + cy * (p.y - b.y) > 0;
}

// A ray against the triangles of a mesh: the nearest one goes into the ray's own record
void sub_002313D0(void) {
	const uint32_t self = g_ecx, ray = ARG(1), owner = ARG(2), stack = g_esp;
	uint8_t *mesh = HOST(self), *r = HOST(ray);
	uint32_t hit = 0;
	if (!(ARG(3) & 1)) {
		PUSH(ray + 0x60);
		g_ecx = self + 0x10;
		CALL(0x002313FBu, sub_0023EDF0);
		if (!(g_eax & 0xFF))
			goto none;
		const uint32_t tree = U32(mesh, 0x44) ? self + 0x44 + U32(mesh, 0x44) : 0;
		if (tree) {
			const uint32_t inner = MEM32(tree);
			PUSH(ray);
			PUSH(inner ? tree + inner : 0);
			PUSH(tree + 4);
			CALL(0x00231421u, sub_001EDD00);
			g_esp += 12;
			if (!(g_eax & 0xFF))
				goto none;
		}
	}
	const uint32_t table = U32(mesh, 0x68) ? self + 0x68 + U32(mesh, 0x68) : 0;
	if (!table)
		goto none;
	PUSH(owner);
	g_ecx = self;
	CALL(0x00231459u, sub_0022DDC0);
	if (!g_eax)
		goto none;
	const uint8_t *plane = HOST(g_eax);
	uint32_t points;
	const int locked = owner && MEM8(owner + 12) & 1;
	if (locked) {
		PUSH(1);
		PUSH(owner);
		g_ecx = self;
		call_at(MEM32(U32(mesh, 0) + 0x14), 0x0023149Cu);
		points = g_eax;
	} else
		points = U32(mesh, 0x5C) ? self + 0x5C + U32(mesh, 0x5C) : 0;
	const uint8_t *vertex = HOST(points);
	const v3 from = at3(r), way = at3(r + 16);
	const int first_only = U8(r, 0xC1);
	uint32_t group = table + 8;
	for (int groups = MEM16(table); groups > 0; groups--) {
		uint32_t face = group + 4;
		for (int n = MEM16(group + 2); n > 0; n--, face += 10, plane += 16) {
			const v3 normal = at3(plane);
			const float along = normal.z * way.z + normal.y * way.y + normal.x * way.x;
			if (along == 0)
				continue;
			const float t = (normal.z * from.z + normal.y * from.y + normal.x * from.x + F32(plane, 12)) * (-1.0f / along);
			if (!(t >= 0) || !(F32(r, 0x90) >= t))
				continue;
			const uint8_t *f = HOST(face);
			const uint32_t kind = U16(f, 6), only = U32(r, 0xB8), never = U32(r, 0xBC);
			if ((only && !(kind & only)) || (never && kind & never))
				continue;
			const v3 a = at3(vertex + U16(f, 0) * 24), b = at3(vertex + U16(f, 2) * 24), c = at3(vertex + U16(f, 4) * 24);
			const v3 p = { way.x * t + from.x, way.y * t + from.y, way.z * t + from.z };
			if (outside(c, a, normal, p) || outside(a, b, normal, p) || outside(b, c, normal, p))
				continue;
			F32(r, 0x90) = t;
			memcpy(r + 0x80, plane, 16);
			U32(r, 0x9C) = self;
			U32(r, 0xA0) = owner;
			U32(r, 0xA4) = group;
			U32(r, 0xA8) = face;
			hit = 1;
			if (first_only)
				goto found;
		}
		group = face;
	}
	if (locked) {
		PUSH(owner);
		g_ecx = self;
		call_at(MEM32(U32(mesh, 0) + 0x18), 0x00231D58u);
	}
	if (hit) {
found:
		g_esp = stack;
		g_ecx = ray + 0x94;
		CALL(0x00231D6Bu, sub_001F4C60);
		g_ecx = ray;
		CALL(0x00231D72u, sub_001EB0A0);
		U8(r, 0xC0) |= 1;
	}
none:
	g_eax = hit;
	g_esp = stack + 16;
}

/* ---- Direct3D: words for the graphics processor ---- */

#define DEVICE MEM32(0x2947A8)
#define PUT MEM32(0x2947B0)
#define PUT_END MEM32(0x2947B4)

static inline uint32_t more_room(uint32_t from) {
	CALL(from, sub_002846F0);
	return g_eax;
}

// One vertex shader constant: number in ecx, four floats at edx
void sub_00286630(void) {
	const uint32_t number = g_ecx, from = g_edx;
	uint32_t p;
	while ((p = PUT) + 28 >= PUT_END)
		more_room(0x00286675u);
	PUT = p + 28;
	uint8_t *d = HOST(p);
	U32(d, 0) = 0x41EA4;
	U32(d, 4) = number;
	U32(d, 8) = 0x100B80;
	store4(d + 12, load4(HOST(from)));
	g_eax = p + 28;
	g_esp += 4;
}

// Several of them: how many floats is on the stack
void sub_00286680(void) {
	const uint32_t number = g_ecx;
	uint32_t p = PUT, left = ARG(1);
	const uint8_t *s = HOST(g_edx);
	while (p >= PUT_END)
		p = more_room(0x00286747u);
	U32(HOST(p), 0) = 0x41EA4;
	U32(HOST(p), 4) = number;
	p += 8;
	while (left >= 16) {
		uint8_t *d = HOST(p);
		U32(d, 0) = 0x400B80;
		const v4 a = load4(s), b = load4(s + 16), c = load4(s + 32), e = load4(s + 48);
		store4(d + 4, a);
		store4(d + 20, b);
		store4(d + 36, c);
		store4(d + 52, e);
		p += 68;
		s += 64;
		left -= 16;
		if (!left)
			goto done;
		if (left >= 16 && p >= PUT_END) {
			PUT = p;
			p = more_room(0x0028673Bu);
		}
	}
	U32(HOST(p), 0) = left << 18 | 0xB80;
	for (uint32_t i = 0; i < left; i++)
		U32(HOST(p), 4 + i * 4) = U32(s, i * 4);
	p += 4 + left * 4;
done:
	PUT = p;
	g_esp += 8;
}

static void let_streams_go(uint32_t device) {
	for (uint32_t i = 0; i < MEM32(device + 0xB04); i++) {
		const uint32_t buffer = MEM32(device + 0xB08 + i * 12);
		MEM32(buffer + 8) = MEM32(device + 0x2C);
		if (!((MEM32(buffer) += 0xFFF80000u) & 0x78FFFF)) {
			PUSH(buffer);
			CALL(0x00286D4Au, sub_00289A90);
		}
	}
}

// The vertex buffers of the next draws
void sub_00286CF0(void) {
	const uint32_t format = ARG(1), count = ARG(2), streams = ARG(3), device = DEVICE, stack = g_esp;
	if (!format) {
		MEM32(0x294308) = (MEM32(0x294308) & 0xBFFFFFFFu) | 0x70;
		let_streams_go(device);
		MEM32(device + 0xB04) = 0;
		g_esp = stack + 16;
		return;
	}
	for (uint32_t i = 0; i < count; i++)
		MEM32(MEM32(streams + i * 12)) += 0x80000;
	let_streams_go(device);
	MEM32(0x294308) = (MEM32(0x294308) & 0xFFFFFF8Fu) | 0x40000000;
	MEM32(device + 0xB00) = format;
	MEM32(device + 0xB04) = count;
	const uint8_t *s = HOST(streams);
	uint8_t *kept = HOST(device + 0xB08);
	for (uint32_t i = 0; i < count * 3; i++)
		U32(kept, i * 4) = U32(s, i * 4);
	uint32_t p = MEM32(device);
	if (p >= MEM32(device + 4))
		p = more_room(0x00286E25u);
	uint8_t *d = HOST(p);
	const uint8_t *e = HOST(format + 0x13);
	U32(d, 0) = 0x401720;
	U32(d, 0x44) = 0x401760;
	for (int i = 0; i < 16; i++, e += 16) {
		const uint8_t *from = s + U32(e, 0) * 12;
		U32(d, 4 + i * 4) = U32(e, 4) + MEM32(U32(from, 0) + 4) + U32(from, 8);
		U32(d, 0x48 + i * 4) = (U32(from, 4) << 8) + U32(e, 8);
	}
	MEM32(device) = p + 0x88;
	g_esp = stack + 16;
}

// DrawIndexedVertices: kind, how many indices, where
void sub_002884F0(void) {
	const uint32_t kind = ARG(1), device = DEVICE, stack = g_esp;
	uint32_t count = ARG(2);
	const uint8_t *index = HOST(ARG(3));
	uint8_t *dev = HOST(device);
	PUSH(U32(dev, 0x1C));
	g_ecx = device;
	CALL(0x0028850Du, sub_0028CB40);
	U32(dev, 8) |= 0x800;
	PUSH(0x209);
	CALL(0x00288523u, sub_00284700);
	uint32_t p = g_eax;
	U32(HOST(p), 0) = 0x417FC;
	U32(HOST(p), 4) = kind;
	p += 8;
	const uint32_t off = (0u - p) >> 2 & 7;
#define INDICES(n) do { uint8_t *d = HOST(p); U32(d, 0) = ((n) << 18) + 0x40001800; memcpy(d + 4, index, (n) * 4); \
		index += (n) * 4; p += (n) * 4 + 4; } while (0)
	if (count >= off * 2 + 0x3E) {
		if (off) {
			INDICES(off - 1);
			count -= (off - 1) * 2;
		}
		const uint32_t rest = count % 0x3FE;
		uint32_t n = rest < 0x3E ? 0x1FF : (((rest >> 1) + 1) & ~15u) - 1;
		do {
			INDICES(n);
			count -= n * 2;
			U32(dev, 0) = p;
			PUSH(0x204);
			CALL(0x002886AEu, sub_00284700);
			p = g_eax;
			n = 0x1FF;
		} while (count >= 0x3FE);
	}
	INDICES(count >> 1);
#undef INDICES
	uint8_t *d = HOST(p);
	if (count & 1) {
		U32(d, 0) = 0x41808;
		U32(d, 4) = U16(index, 0);
		d += 8;
		p += 8;
	}
	U32(d, 0) = 0x417FC;
	U32(d, 4) = 0;
	const uint32_t flags = U32(dev, 8);
	U32(dev, 0) = p + 8;
	U32(dev, 8) = flags & 0xFFFFE7FFu;
	if (flags & 0x1000) {
		PUSH(1);
		CALL(0x00288741u, sub_00284380);
	}
	g_esp = stack + 16;
}

/* ---- The C library ---- */

// _ftol2: the top of the x87 stack as a whole number, towards zero
void sub_00274F08(void) {
	const double v = g_fp_stack[g_fp_top];
	g_fp_top = (g_fp_top + 1) & 7;
	if (v > -2147483649.0 && v < 2147483648.0) {
		const int32_t whole = (int32_t)v;
		g_eax = (uint32_t)whole;
		g_edx = (uint32_t)(whole >> 31);
	} else if (v >= -0x1p63 && v < 0x1p63) {
		const int64_t whole = (int64_t)v;
		g_eax = (uint32_t)whole;
		g_edx = (uint32_t)((uint64_t)whole >> 32);
	} else {
		g_eax = 0;
		g_edx = 0x80000000u;
	}
	g_esp += 4;
}

/* ---- The main loop ---- */

// One step of the game, if its time has come. The game asks again and again, hundreds of thousands of times a second:
// while nothing it looks at has changed the answer is the same, and the other threads get the processor meanwhile
void sub_001B92A0(void) {
	static uint32_t seen[6];
	static int same;
	const uint32_t state = MEM32(0x4713C0);
	const uint32_t now[6] = { state, MEM8(state + 0x18), MEM32(state + 0x978), MEM32(state + 0x84), MEM32(0x34FBD0), 1 };
	if (now[1] == 1 && !memcmp(now, seen, sizeof now)) {
		MEM32(state + 0x54) = 0;
		g_eax |= 1;
		g_eax &= 0xFFFFFF01u;
		g_esp += 4;
		if (++same > 32)
			usleep(100);
		return;
	}
	same = 0;
	const uint32_t was = MEM32(0x4868EC);
	MEM32(0x4868EC) = 0xBAD5BAD5u; // a step writes it first of all
	sub_001B92A0_game();
	const int waited = MEM32(0x4868EC) == 0xBAD5BAD5u;
	if (waited)
		MEM32(0x4868EC) = was;
	if (waited && now[1] == 1 && MEM32(state + 0x978) == now[2])
		memcpy(seen, now, sizeof seen);
	else
		seen[5] = 0;
}
