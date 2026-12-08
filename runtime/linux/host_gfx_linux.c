/* Linux test build: the renderer draws into an off-screen OSMesa buffer (software OpenGL, no window).
 * Screenshots: PMW2_SHOTS=<dir> saves a PNG every PMW2_SHOT_EVERY frames (default 300). */
#include "host.h"
#include "host_os.h"
#include "host_d3d9_gl.h"

#include <GL/osmesa.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static OSMesaContext s_ctx;
static uint8_t *s_buf;
static int s_w, s_h;
static uint32_t s_frame, s_every = 300, s_shots;
static const char *s_dir;

int host_gfx_begin(int w, int h) {
    if (s_ctx) return 0;
    s_ctx = OSMesaCreateContextExt(OSMESA_RGBA, 24, 8, 0, NULL);
    if (!s_ctx) return -1;
    s_w = w; s_h = h;
    s_buf = calloc((size_t)w * h, 4);
    if (!OSMesaMakeCurrent(s_ctx, s_buf, GL_UNSIGNED_BYTE, w, h)) return -1;
    OSMesaPixelStore(OSMESA_Y_UP, 0);        /* row 0 = top, like the screen */
    s_dir = getenv("PMW2_SHOTS");
    if (getenv("PMW2_SHOT_EVERY")) s_every = (uint32_t)atoi(getenv("PMW2_SHOT_EVERY"));
    host_log("  renderer: OSMesa %dx%d (%s)", w, h, (const char *)glGetString(GL_RENDERER));
    return 0;
}

/* PNG with stored (uncompressed) deflate blocks: no zlib needed */
static uint32_t crc_table[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) {
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t k = i;
            for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1;
            crc_table[i] = k;
        }
    c = ~c;
    while (n--) c = crc_table[(c ^ *p++) & 255] ^ (c >> 8);
    return ~c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n) {
    uint8_t h[8];
    be32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    uint32_t c = crc(crc(0, (const uint8_t *)type, 4), data, n);
    be32(h, c);
    fwrite(h, 1, 4, f);
}
static void write_png(const char *path, const uint8_t *rgba, int w, int h) {
    size_t raw_n = (size_t)h * (1 + (size_t)w * 3);
    uint8_t *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) {
        uint8_t *o = raw + (size_t)y * (1 + (size_t)w * 3);
        *o++ = 0;
        for (int x = 0; x < w; x++) { const uint8_t *p = rgba + ((size_t)y * w + x) * 4; *o++ = p[0]; *o++ = p[1]; *o++ = p[2]; }
    }
    size_t nblk = (raw_n + 65534) / 65535;
    uint8_t *z = malloc(raw_n + nblk * 5 + 6);
    size_t zn = 0;
    z[zn++] = 0x78; z[zn++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521u; b = (b + a) % 65521u; }
    for (size_t off = 0; off < raw_n; off += 65535) {
        uint32_t n = (uint32_t)(raw_n - off < 65535 ? raw_n - off : 65535);
        z[zn++] = off + n >= raw_n ? 1 : 0;
        z[zn++] = n & 255; z[zn++] = n >> 8; z[zn++] = ~n & 255; z[zn++] = (~n >> 8) & 255;
        memcpy(z + zn, raw + off, n); zn += n;
    }
    be32(z + zn, (b << 16) | a); zn += 4;
    FILE *f = fopen(path, "wb");
    if (f) {
        static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
        uint8_t ih[13];
        be32(ih, (uint32_t)w); be32(ih + 4, (uint32_t)h);
        ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
        fwrite(sig, 1, 8, f);
        chunk(f, "IHDR", ih, 13);
        chunk(f, "IDAT", z, (uint32_t)zn);
        chunk(f, "IEND", NULL, 0);
        fclose(f);
    }
    free(raw); free(z);
}

void host_gfx_present(void) {
    s_frame++;
    if (s_dir && s_every && s_frame % s_every == 0) {
        glFinish();
        char path[512];
        snprintf(path, sizeof path, "%s/frame_%06u.png", s_dir, s_frame);
        write_png(path, s_buf, s_w, s_h);
        if (s_shots++ < 3) host_log("  screenshot: %s", path);
    }
}

void host_gfx_thread_attach(void) { OSMesaMakeCurrent(s_ctx, s_buf, GL_UNSIGNED_BYTE, s_w, s_h); OSMesaPixelStore(OSMESA_Y_UP, 0); }
void host_gfx_thread_detach(void) { OSMesaMakeCurrent(NULL, NULL, GL_UNSIGNED_BYTE, 0, 0); }
