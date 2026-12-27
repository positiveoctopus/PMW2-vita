/* host_os.h for Linux (POSIX), 32-bit build (-m32): the same pointer size as the Vita, so the portable layer
 * (runtime/port) runs here exactly as it will on the console. Used to test the port without the console.
 *
 *   PMW2_EXE  : the flattened image (tools/pmw2/flatten.py), default work/PMW2_flat.exe
 *   PMW2_GAME : the game folder (PMW2-*.dat, netdata, music, Bink)
 *   PMW2_DATA : where the runtime writes its log, saves and work files (default work/linux_data)
 *
 * Graphics: host_os_gfx_init is provided by runtime/linux/host_gfx_linux.c (EGL, headless). */
#define _GNU_SOURCE
#include "host_os.h"
#include "game.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static const char *env_or(const char *name, const char *def) {
    const char *v = getenv(name);
    return v && *v ? v : def;
}

/* ---- Locks ---- */
struct HostLock { pthread_mutex_t m; };
HostLock *host_lock_create(void) {
    HostLock *l = malloc(sizeof *l);
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&l->m, &a);
    pthread_mutexattr_destroy(&a);
    return l;
}
void host_lock_enter(HostLock *l) { pthread_mutex_lock(&l->m); }
int host_lock_try(HostLock *l) { return pthread_mutex_trylock(&l->m) == 0; }
void host_lock_leave(HostLock *l) { pthread_mutex_unlock(&l->m); }

static pthread_mutex_t s_wake_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_wake_cv = PTHREAD_COND_INITIALIZER;
static volatile uint32_t s_wake_gen;
void host_os_wake_init(void) {}
uint32_t host_os_wake_gen(void) { return __atomic_load_n(&s_wake_gen, __ATOMIC_ACQUIRE); }
void host_os_wake_all(void) {
    pthread_mutex_lock(&s_wake_mx);
    __atomic_add_fetch(&s_wake_gen, 1u, __ATOMIC_SEQ_CST);
    pthread_cond_broadcast(&s_wake_cv);
    pthread_mutex_unlock(&s_wake_mx);
}
static void deadline(struct timespec *ts, uint32_t ms) {
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_sec += ms / 1000u;
    ts->tv_nsec += (long)(ms % 1000u) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) { ts->tv_sec++; ts->tv_nsec -= 1000000000L; }
}
void host_os_wait_wake(uint32_t seen, uint32_t max_ms) {
    struct timespec ts;
    deadline(&ts, max_ms);
    pthread_mutex_lock(&s_wake_mx);
    while (__atomic_load_n(&s_wake_gen, __ATOMIC_SEQ_CST) == seen)
        if (pthread_cond_timedwait(&s_wake_cv, &s_wake_mx, &ts) == ETIMEDOUT) break;
    pthread_mutex_unlock(&s_wake_mx);
}

/* Auto-reset event capped at one pending signal. */
struct HostEvent { pthread_mutex_t m; pthread_cond_t c; int set; };
HostEvent *host_os_event_create(void) {
    HostEvent *e = calloc(1, sizeof *e);
    pthread_mutex_init(&e->m, NULL);
    pthread_cond_init(&e->c, NULL);
    return e;
}
void host_os_event_signal(HostEvent *e) {
    pthread_mutex_lock(&e->m);
    e->set = 1;
    pthread_cond_signal(&e->c);
    pthread_mutex_unlock(&e->m);
}
void host_os_event_wait(HostEvent *e, uint32_t max_ms) {
    struct timespec ts;
    deadline(&ts, max_ms);
    pthread_mutex_lock(&e->m);
    while (!e->set)
        if (pthread_cond_timedwait(&e->c, &e->m, &ts) == ETIMEDOUT) break;
    e->set = 0;
    pthread_mutex_unlock(&e->m);
}

/* ---- Time ---- */
static uint64_t mono_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
static uint64_t s_t0;
__attribute__((constructor)) static void t0_init(void) { s_t0 = mono_us(); }
uint32_t host_os_thread_id(void) { return (uint32_t)syscall(SYS_gettid); }
uint32_t host_os_ticks_ms(void) { return (uint32_t)((mono_us() - s_t0) / 1000u); }
uint64_t host_os_perf_counter(void) { return mono_us(); }
uint64_t host_os_perf_frequency(void) { return 1000000u; }
void host_os_sleep_ms(uint32_t ms) {
    struct timespec t = { ms / 1000u, (long)(ms % 1000u) * 1000000L };
    nanosleep(&t, NULL);
}
uint64_t host_os_filetime_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return ((uint64_t)t.tv_sec + 11644473600ull) * 10000000ull + (uint64_t)t.tv_nsec / 100u;
}
void host_os_local_time(HostTime *o) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm t;
    localtime_r(&ts.tv_sec, &t);
    *o = (HostTime){ (uint16_t)(t.tm_year + 1900), (uint16_t)(t.tm_mon + 1), (uint16_t)t.tm_wday, (uint16_t)t.tm_mday,
                     (uint16_t)t.tm_hour, (uint16_t)t.tm_min, (uint16_t)t.tm_sec, (uint16_t)(ts.tv_nsec / 1000000L) };
}

/* ---- Log: stdout and <data>/log.txt ---- */
static FILE *s_logf;
const char *host_os_data_dir(void);
void host_os_log_write(const char *s, size_t n) {
    fwrite(s, 1, n, stdout);
    fflush(stdout);
    if (!s_logf) {
        char p[1024];
        host_os_data_path("log.txt", p, sizeof p);
        s_logf = fopen(p, "w");
    }
    if (s_logf) { fwrite(s, 1, n, s_logf); fflush(s_logf); }
}
const char *host_os_data_dir(void) {
    static char dir[1024];
    if (!dir[0]) {
        snprintf(dir, sizeof dir, "%s", env_or("PMW2_DATA", GAME_LINUX_DATA));
        mkdir(dir, 0777);
    }
    return dir;
}
void host_os_data_path(const char *name, char *out, size_t size) { snprintf(out, size, "%s/%s", host_os_data_dir(), name); }
void host_os_exit(int code) {
    fflush(stdout);
    if (s_logf) fflush(s_logf);
    _exit(code);
}

/* ---- Threads ---- */
typedef struct { void (*fn)(void *); void *arg; } ThreadStart;
static void *thread_tramp(void *p) {
    ThreadStart t = *(ThreadStart *)p;
    free(p);
    t.fn(t.arg);
    return NULL;
}
int host_os_thread_create(void (*fn)(void *), void *arg, uint32_t stack_bytes) {
    ThreadStart *t = malloc(sizeof *t);
    t->fn = fn;
    t->arg = arg;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, stack_bytes < (256u << 10) ? (256u << 10) : stack_bytes);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_t th;
    int r = pthread_create(&th, &a, thread_tramp, t);
    pthread_attr_destroy(&a);
    if (r != 0) { free(t); return 0; }
    return 1;
}
int host_os_has_focus(void) { return 1; }
int host_os_key_down(uint32_t dik) { (void)dik; return 0; }
void host_os_stack_report(void) {}
void host_os_thread_info(uint32_t tid, char *out, size_t size, uint64_t *cpu_us) {
    char p[128], buf[512];
    snprintf(p, sizeof p, "/proc/self/task/%u/stat", tid);
    *cpu_us = 0;
    FILE *f = fopen(p, "r");
    if (!f) { snprintf(out, size, "ended"); return; }
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    char *r = strrchr(buf, ')');
    char st = r && r[1] ? r[2] : '?';
    unsigned long ut = 0, stt = 0;
    if (r) sscanf(r + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &ut, &stt);
    *cpu_us = (uint64_t)(ut + stt) * (1000000u / (uint64_t)sysconf(_SC_CLK_TCK));
    snprintf(out, size, "state %c", st);
}
void host_cpu_enter(void) {}
void host_cpu_thread_run(void (*fn)(void *), void *arg) { fn(arg); }

/* ---- Startup ---- */
void *host_os_alloc_guest(uint32_t size) {
    void *m = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return m == MAP_FAILED ? NULL : m;
}
static void (*s_big_fn)(void);
static void *big_thread(void *a) { (void)a; s_big_fn(); return NULL; }
void host_os_run_big_thread(void (*fn)(void), uint32_t stack_bytes) {
    s_big_fn = fn;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, stack_bytes);
    pthread_t th;
    if (pthread_create(&th, &a, big_thread, NULL) != 0) { fprintf(stderr, "game thread: pthread_create failed\n"); _exit(3); }
    pthread_attr_destroy(&a);
    pthread_join(th, NULL);
}
const char *host_os_exe_file(void) { return env_or("PMW2_EXE", GAME_LINUX_IMAGE); }
const char *host_os_game_dir(void) { return env_or("PMW2_GAME", GAME_LINUX_DIR); }
const char *host_os_save_dir(void) {
    static char p[1024];
    host_os_data_path("save", p, sizeof p);
    mkdir(p, 0777);
    return p;
}

/* ---- Files ---- */
intptr_t host_os_open(const char *path, int flags) {
    int f = 0;
    if ((flags & HOST_OPEN_READ) && (flags & HOST_OPEN_WRITE)) f = O_RDWR;
    else if (flags & HOST_OPEN_WRITE) f = O_WRONLY;
    else f = O_RDONLY;
    if (flags & HOST_OPEN_CREATE) f |= O_CREAT;
    if (flags & HOST_OPEN_TRUNC) f |= O_TRUNC;
    int fd = open(path, f | O_LARGEFILE, 0666);
    return fd < 0 ? -1 : (intptr_t)fd;
}
int32_t host_os_read(intptr_t f, void *buf, uint32_t n) { return (int32_t)read((int)f, buf, n); }
int32_t host_os_write(intptr_t f, const void *buf, uint32_t n) { return (int32_t)write((int)f, buf, n); }
int64_t host_os_seek(intptr_t f, int64_t off, int whence) { return (int64_t)lseek64((int)f, off, whence); }
void host_os_close(intptr_t f) { close((int)f); }
int host_os_stat(const char *path, int *is_dir, int64_t *size) {
    struct stat64 s;
    if (stat64(path, &s) != 0) return -1;
    if (is_dir) *is_dir = S_ISDIR(s.st_mode);
    if (size) *size = (int64_t)s.st_size;
    return 0;
}
int host_os_mkdir(const char *path) { return mkdir(path, 0777) == 0 ? 0 : -1; }
int host_os_remove(const char *path, int is_dir) { return (is_dir ? rmdir(path) : unlink(path)) == 0 ? 0 : -1; }
typedef struct { DIR *d; char path[1024]; } Dir;
void *host_os_dir_open(const char *path) {
    DIR *d = opendir(path);
    if (!d) return NULL;
    Dir *r = malloc(sizeof *r);
    r->d = d;
    snprintf(r->path, sizeof r->path, "%s", path);
    return r;
}
int host_os_dir_next(void *dv, char *name, size_t size, int *is_dir, int64_t *bytes) {
    Dir *r = dv;
    struct dirent *e;
    while ((e = readdir(r->d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(name, size, "%s", e->d_name);
        char full[2048];
        snprintf(full, sizeof full, "%s/%s", r->path, e->d_name);
        int dir = 0;
        int64_t sz = 0;
        host_os_stat(full, &dir, &sz);
        if (is_dir) *is_dir = dir;
        if (bytes) *bytes = sz;
        return 1;
    }
    return 0;
}
void host_os_dir_close(void *dv) {
    Dir *r = dv;
    closedir(r->d);
    free(r);
}
