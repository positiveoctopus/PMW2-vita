/* A tiny Windows "game" of our own, to test the whole chain without anyone's data (tests/port/run.py).
 * Without a C library, like the old MSVC games it stands for: imports kernel32, user32 and Direct3D only.
 *   1. computes a checksum with what translators get wrong (x87, 64-bit math, carries, signed shifts and divisions,
 *      switch tables, function pointers, string instructions, a thread, a file) and writes it to result.txt: the
 *      same exe under Wine gives the reference;
 *   2. draws 120 frames: a blue screen, a turning triangle and a textured square, then exits. */
#include <windows.h>
#ifdef USE_D3D8
#include <d3d8.h>
#define CREATE() Direct3DCreate8(D3D_SDK_VERSION)
typedef IDirect3D8 D3D; typedef IDirect3DDevice8 Dev; typedef IDirect3DVertexBuffer8 VB; typedef IDirect3DTexture8 Tex;
#else
#include <d3d9.h>
#define CREATE() Direct3DCreate9(D3D_SDK_VERSION)
typedef IDirect3D9 D3D; typedef IDirect3DDevice9 Dev; typedef IDirect3DVertexBuffer9 VB; typedef IDirect3DTexture9 Tex;
#endif

int _fltused = 1;
typedef struct { float x, y, z; DWORD c; float u, v; } Vtx;
#define FVF (D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1)

static unsigned h = 2166136261u;
static void mix(unsigned v) { for (int i = 0; i < 4; i++) { h = (h ^ (v & 255)) * 16777619u; v >>= 8; } }
static void mixf(float f) { union { float f; unsigned u; } x = { f }; mix(x.u); }

static __attribute__((noinline)) double x_sin(double a) { __asm__("fsin" : "+t"(a)); return a; }
static __attribute__((noinline)) double x_sqrt(double a) { __asm__("fsqrt" : "+t"(a)); return a; }
static __attribute__((noinline)) double x_atan2(double y, double x) { __asm__("fpatan" : "=t"(y) : "0"(x), "u"(y) : "st(1)"); return y; }

static __attribute__((noinline)) int op_add(int a, int b) { return (int)((unsigned)a + (unsigned)b); }
static __attribute__((noinline)) int op_mul(int a, int b) { return (int)((unsigned)a * (unsigned)b); }
static __attribute__((noinline)) int op_div(int a, int b) { return b ? a / b : 7; }
static __attribute__((noinline)) int op_sar(int a, int b) { return a >> (b & 31); }
static int (*const ops[])(int, int) = { op_add, op_mul, op_div, op_sar };

static __attribute__((noinline)) unsigned pick(unsigned n) {
    switch (n % 9) {
    case 0: return 0x11; case 1: return n * 3; case 2: return ~n; case 3: return n ^ 0x55AA; case 4: return n << 7;
    case 5: return n >> 3; case 6: return n - 1000; case 7: return n | 0x8000; default: return 1;
    }
}
static DWORD WINAPI worker(void *arg) {
    unsigned *p = arg, v = 1;
    for (int i = 0; i < 100000; i++) v = v * 1664525u + 1013904223u;
    *p = v;
    return 5;
}

static void compute(void) {
    unsigned s = 12345;
    for (int i = 0; i < 2000; i++) {
        s = s * 1103515245u + 12345u;
        int a = (int)s, b = (int)(s >> 11) - 90000;
        if (a != (int)0x80000000 || b != -1) mix((unsigned)ops[i & 3](a, b));
        mix(pick(s >> 5));
        unsigned long long w = (unsigned long long)s * (s ^ 0x9E3779B9u) + ((unsigned long long)s << 33);
        mix((unsigned)(w >> 32)); mix((unsigned)w);
        long long sw = (long long)w - 0x123456789LL;
        mix((unsigned)(sw >> 7)); mix(sw < 0);
        __asm__ volatile("addl %1, %0\n\tadcl $3, %0\n\tsbbl %1, %0\n\troll $5, %0" : "+r"(s) : "r"(b) : "cc");
        mix(s);
    }
    double acc = 0.25;
    for (int i = 1; i < 500; i++) {
        double t = i * 0.37;
        acc += x_sqrt(t) * 0.5 - x_atan2(t, 3.0 + acc * acc) * 0.125;
        if (acc > 10.0) acc -= 9.5;
        mixf((float)acc);
        mix((unsigned)(int)(acc * 1000.0));
    }
    char src[64], dst[64];
    for (int i = 0; i < 64; i++) src[i] = (char)(i * 7);
    { const char *a = src; char *b = dst; unsigned n = 64; __asm__ volatile("cld; rep movsb" : "+S"(a), "+D"(b), "+c"(n) : : "memory"); }
    { char *a = dst + 1; const char *b = dst; unsigned n = 40; __asm__ volatile("cld; rep movsb" : "+S"(b), "+D"(a), "+c"(n) : : "memory"); }
    for (int i = 0; i < 64; i++) mix((unsigned char)dst[i]);

    unsigned got = 0; DWORD tid, code = 0;
    HANDLE t = CreateThread(NULL, 0, worker, &got, 0, &tid);
    WaitForSingleObject(t, INFINITE);
    GetExitCodeThread(t, &code);
    CloseHandle(t);
    mix(got); mix(code);

    char buf[128]; DWORD n = 0;
    HANDLE f = CreateFileA("data\\level.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) { ReadFile(f, buf, sizeof buf, &n, NULL); CloseHandle(f); }
    mix(n);
    for (DWORD i = 0; i < n; i++) mix((unsigned char)buf[i]);
}

static void write_result(void) {
    char out[10]; DWORD n;
    for (int i = 0; i < 8; i++) { unsigned d = h >> (28 - 4 * i) & 15; out[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); }
    out[8] = '\n';
    HANDLE f = CreateFileA("result.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(f, out, 9, &n, NULL);
    CloseHandle(f);
}

static int s_quit;
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_DESTROY) s_quit = 1;
    return DefWindowProcA(w, m, a, b);
}

static void draw(void) {
    HINSTANCE inst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc = { sizeof wc, 0, proc, 0, 0, inst, NULL, NULL, NULL, NULL, "demo", NULL };
    RegisterClassExA(&wc);
    HWND win = CreateWindowExA(0, "demo", "demo", WS_POPUP, 0, 0, 640, 480, NULL, NULL, inst, NULL);
    D3D *d3d = CREATE();
    if (!win || !d3d) return;
    D3DPRESENT_PARAMETERS pp = { 640, 480, D3DFMT_X8R8G8B8, 1 };
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = win; pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE; pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    Dev *d = NULL;
    if (d3d->lpVtbl->CreateDevice(d3d, 0, D3DDEVTYPE_HAL, win, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &d) < 0 || !d) return;
    VB *vb = NULL; Tex *tex = NULL;
#ifdef USE_D3D8
    d->lpVtbl->CreateVertexBuffer(d, 9 * sizeof(Vtx), 0, FVF, D3DPOOL_MANAGED, &vb);
    d->lpVtbl->CreateTexture(d, 4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex);
#else
    d->lpVtbl->CreateVertexBuffer(d, 9 * sizeof(Vtx), 0, FVF, D3DPOOL_MANAGED, &vb, NULL);
    d->lpVtbl->CreateTexture(d, 4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, NULL);
#endif
    if (!vb || !tex) return;
    static const Vtx k[9] = {
        { -0.4f, -0.4f, 0, 0xFFFF0000, 0, 0 }, { 0, 0.5f, 0, 0xFFFF0000, 0, 0 }, { 0.4f, -0.4f, 0, 0xFFFF0000, 0, 0 },
        { 0.6f, 0.5f, 0.1f, 0xFFFFFFFF, 0, 0 }, { 0.95f, 0.5f, 0.1f, 0xFFFFFFFF, 1, 0 }, { 0.6f, 0.9f, 0.1f, 0xFFFFFFFF, 0, 1 },
        { 0.95f, 0.5f, 0.1f, 0xFFFFFFFF, 1, 0 }, { 0.95f, 0.9f, 0.1f, 0xFFFFFFFF, 1, 1 }, { 0.6f, 0.9f, 0.1f, 0xFFFFFFFF, 0, 1 },
    };
    void *p;
    vb->lpVtbl->Lock(vb, 0, 0, (void *)&p, 0);
    for (int i = 0; i < 9; i++) ((Vtx *)p)[i] = k[i];
    vb->lpVtbl->Unlock(vb);
    D3DLOCKED_RECT lr;
    tex->lpVtbl->LockRect(tex, 0, &lr, NULL, 0);
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) ((DWORD *)((char *)lr.pBits + y * lr.Pitch))[x] = 0xFF00FF00;
    tex->lpVtbl->UnlockRect(tex, 0);

    for (int frame = 0; frame < 120 && !s_quit; frame++) {
        MSG m;
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        d->lpVtbl->Clear(d, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF0000FF, 1.0f, 0);
        d->lpVtbl->BeginScene(d);
        D3DMATRIX id = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } }, rot = id;
        double a = (frame - 60) * 0.005;
        rot._11 = rot._22 = (float)x_sin(a + 1.57079632679); rot._12 = (float)x_sin(a); rot._21 = -rot._12;
        d->lpVtbl->SetTransform(d, D3DTS_VIEW, &id);
        d->lpVtbl->SetTransform(d, D3DTS_PROJECTION, &id);
        d->lpVtbl->SetRenderState(d, D3DRS_LIGHTING, FALSE);
        d->lpVtbl->SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);
#ifdef USE_D3D8
        d->lpVtbl->SetStreamSource(d, 0, vb, sizeof(Vtx));
        d->lpVtbl->SetVertexShader(d, FVF);
#else
        d->lpVtbl->SetStreamSource(d, 0, vb, 0, sizeof(Vtx));
        d->lpVtbl->SetFVF(d, FVF);
#endif
        d->lpVtbl->SetTransform(d, D3DTS_WORLDMATRIX(0), &rot);
        d->lpVtbl->SetTexture(d, 0, NULL);
        d->lpVtbl->SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
        d->lpVtbl->SetTextureStageState(d, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        d->lpVtbl->DrawPrimitive(d, D3DPT_TRIANGLELIST, 0, 1);
        d->lpVtbl->SetTransform(d, D3DTS_WORLDMATRIX(0), &id);
        d->lpVtbl->SetTexture(d, 0, (void *)tex);
        d->lpVtbl->SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        d->lpVtbl->SetTextureStageState(d, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        d->lpVtbl->DrawPrimitive(d, D3DPT_TRIANGLELIST, 3, 2);
        d->lpVtbl->EndScene(d);
        d->lpVtbl->Present(d, NULL, NULL, NULL, NULL);
    }
}

void start(void) {
    compute();
    write_result();
    draw();
    ExitProcess(0);
}
