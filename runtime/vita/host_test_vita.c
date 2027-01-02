/* Test builds only (TEST=1 or PGO=gen in build_vita.sh), for runs in Vita3K:
 *   ux0:data/pmw2/test_env.txt : NAME=value lines, set as environment variables before the game starts
 *     (PES5_KEYS: scripted keys, PMW2_STEP_US: fixed clock, PMW2_END: last frame)
 *   PGO=gen: at frame PMW2_END the execution counts are written to ux0:data/pmw2/profile.bin, which
 *     tools/pmw2/pgo_unpack.py turns into .gcda files. */
#ifdef PMW2_TEST
#include "host.h"
#include "host_os.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t s_end;

void host_test_start(void) {
    char path[256], line[2048];
    host_os_data_path("test_env.txt", path, sizeof path);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *value = strchr(line, '=');
        if (!value) continue;
        *value++ = 0;
        setenv(line, value, 1);
        host_log("  test: %s=%s", line, value);
    }
    if (f) fclose(f);
    const char *end = getenv("PMW2_END");
    s_end = end ? (uint32_t)atoi(end) : 0;
}

#ifdef PGO_GEN
struct gcov_info;                                                 /* vitasdk has no gcov.h */
void __gcov_info_to_gcda(const struct gcov_info *, void (*)(const char *, void *),
                         void (*)(const void *, unsigned, void *), void *(*)(unsigned, void *), void *);
extern const struct gcov_info *const __start_gcov_infos[], *const __stop_gcov_infos[];
static uint8_t *s_data;
static uint32_t s_size, s_room;
static char s_name[400];
static void on_name(const char *name, void *arg) { (void)arg; snprintf(s_name, sizeof s_name, "%s", name); }
static void on_data(const void *data, unsigned n, void *arg) {
    (void)arg;
    if (s_size + n <= s_room) memcpy(s_data + s_size, data, n);
    s_size += n;
}
static void *on_alloc(unsigned n, void *arg) { (void)arg; return malloc(n); }
static void write_counts(void) {
    char path[256];
    host_os_data_path("profile.bin", path, sizeof path);
    FILE *f = fopen(path, "wb");
    s_data = malloc(s_room = 8u << 20);
    unsigned files = 0;
    for (const struct gcov_info *const *i = __start_gcov_infos; f && s_data && i < __stop_gcov_infos; i++) {
        if (!*i) continue;
        s_size = 0;
        __gcov_info_to_gcda(*i, on_name, on_data, on_alloc, NULL);
        if (s_size > s_room) { host_log("  counts: %s does not fit", s_name); continue; }
        uint32_t head[2] = { (uint32_t)strlen(s_name), s_size };
        fwrite(head, 4, 2, f);
        fwrite(s_name, 1, head[0], f);
        fwrite(s_data, 1, s_size, f);
        files++;
    }
    if (f) fclose(f);
    free(s_data);
    host_log("  counts of %u files written", files);
}
#endif

void host_d3d9_present_hook(void) {
    extern volatile uint32_t g_host_frames;
    if (!s_end || g_host_frames != s_end) return;
#ifdef PGO_GEN
    write_counts();
#endif
    host_log("  test: end at frame %u", s_end);
    host_os_exit(0);
}
#endif
