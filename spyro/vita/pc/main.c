/* main.c -- Spyro: A Hero's Tail (Xbox, Europe) recompilation, Linux test build of the Vita's code
 *
 * From the FIFA Street 2 port (vitarchy/fifa-street-2-xbox-vita, GPL-3.0).
 *
 * Boot order from xboxrecomp's new-game template (MIT). The crash report follows
 * main_linux.c of DestroyAllHumans2-Vita (MIT).
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include <xbox/xboxrecomp.h>

#ifndef SIGEV_THREAD_ID
#define SIGEV_THREAD_ID 4
#endif

#define ENTRY_POINT 0x0026E189
#define CODE_START 0x00011000
#define CODE_END 0x002EF01C

// Where D3D keeps the pointer to its device; the device keeps the pointer to the word the GPU writes its progress to
#define D3D_DEVICE_PTR 0x002947A8

typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern MCPXAPUState *g_apu_state;
extern void nv2a_pb_set_semaphore_target(uint32_t guest_va);
extern void xbox_OhciInit(void);
extern int xbox_PosixMmioFault(void *context, uintptr_t fault);
extern void xbe_entry_point(void);
extern int recomp_dispatch_init(void);
extern void xbox_path_init(const char *game_dir, const char *save_dir);
extern ptrdiff_t g_xbox_mem_offset;
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;
extern __thread uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi;

static void crash_handler(int sig, siginfo_t *info, void *context) {
	// Sound and USB registers are unmapped on purpose; the runtime emulates the access and resumes
	if ((sig == SIGSEGV || sig == SIGBUS) && xbox_PosixMmioFault(context, (uintptr_t)info->si_addr))
		return;
	uintptr_t rip = ((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
	Dl_info symbol;
	fprintf(stderr, "\n[CRASH] signal %d, guest address 0x%08X\n", sig, (uint32_t)((uintptr_t)info->si_addr - g_xbox_mem_offset));
	if (dladdr((void *)rip, &symbol) && symbol.dli_sname)
		fprintf(stderr, "  in %s+0x%lX\n", symbol.dli_sname, (unsigned long)(rip - (uintptr_t)symbol.dli_saddr));
	fprintf(stderr, "  eax %08X ecx %08X edx %08X ebx %08X esi %08X edi %08X esp %08X\n", g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp);
	fprintf(stderr, "  last indirect calls:");
	for (int i = 0; i < 16; i++)
		fprintf(stderr, " %08X", g_icall_trace[(g_icall_trace_idx + i) & 15]);
	// Lifted calls push their guest return address, so the chain is on the guest stack
	fprintf(stderr, "\n  guest return addresses:");
	const uint32_t *stack = (const uint32_t *)(g_xbox_mem_offset + g_esp);
	for (int i = 0, shown = 0; g_esp && i < 512 && shown < 24; i++) {
		if (stack[i] >= CODE_START && stack[i] < CODE_END) {
			fprintf(stderr, " %08X", stack[i]);
			shown++;
		}
	}
	fprintf(stderr, "\n");
	_exit(128 + sig);
}

// SIGUSR1 sent to one thread prints where it is (tools/session.sh stacks)
static void stack_handler(int sig, siginfo_t *info, void *context) {
	void *frames[40];
	char line[4096];
	int n = backtrace(frames, 40);
	int length = snprintf(line, sizeof(line), "[STACK] %d eax %08X ecx %08X esi %08X edi %08X ebx %08X esp %08X:", gettid(), g_eax, g_ecx, g_esi, g_edi, g_ebx, g_esp);
	for (int i = 2; i < n && length < (int)sizeof(line) - 100; i++) {
		Dl_info symbol;
		if (dladdr(frames[i], &symbol) && symbol.dli_sname)
			length += snprintf(line + length, sizeof(line) - length, " %.60s", symbol.dli_sname);
	}
	line[length++] = '\n';
	write(2, line, length);
}

// SPYRO_PROF=<from>:<to> (seconds of the run): where the game's thread is, four samples a millisecond (the processor's own clock ticks too slowly for it),
// written at the end of that time as "[SAMPLE] <count> <function>"
#define SAMPLES (1 << 19)
static uintptr_t *samples;
static volatile uint32_t sample_count;

static void sample_handler(int sig, siginfo_t *info, void *context) {
	const uint32_t i = sample_count;
	if (i < SAMPLES) {
		samples[i] = ((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
		sample_count = i + 1;
	}
}

static int sample_order(const void *a, const void *b) {
	const uintptr_t x = *(const uintptr_t *)a, y = *(const uintptr_t *)b;
	return x < y ? -1 : x > y;
}

static void *sample_thread(void *arg) {
	unsigned from = 0, to = 0;
	timer_t timer;
	sscanf(getenv("SPYRO_PROF"), "%u:%u", &from, &to);
	samples = malloc(SAMPLES * sizeof(*samples));
	struct sigaction action = { .sa_sigaction = sample_handler, .sa_flags = SA_SIGINFO | SA_RESTART };
	sigaction(SIGPROF, &action, NULL);
	struct sigevent event = { .sigev_notify = SIGEV_THREAD_ID, .sigev_signo = SIGPROF };
	event._sigev_un._tid = getpid();	// the first thread is the game's
	if (timer_create(CLOCK_MONOTONIC, &event, &timer))
		return NULL;
	sleep(from);
	const struct itimerspec every = { { 0, 250000 }, { 0, 250000 } }, never = { 0 };
	timer_settime(timer, 0, &every, NULL);
	sleep(to - from);
	timer_settime(timer, 0, &never, NULL);
	usleep(10000);
	qsort(samples, sample_count, sizeof(*samples), sample_order);
	fprintf(stderr, "[SAMPLE] %u in %u seconds\n", sample_count, to - from);
	const char *name = NULL;
	uint32_t run = 0;
	for (uint32_t i = 0; i <= sample_count; i++) {
		Dl_info symbol = { 0 };
		const char *next = NULL;
		if (i < sample_count)
			next = dladdr((void *)samples[i], &symbol) && symbol.dli_sname ? symbol.dli_sname : symbol.dli_fname ? symbol.dli_fname : "?";
		if (name && (!next || strcmp(next, name))) {
			fprintf(stderr, "[SAMPLE] %u %s\n", run, name);
			run = 0;
		}
		name = next;
		run++;
	}
	return NULL;
}

#ifdef TRAIN
// The counts of clang's instrumentation, when the test is stopped
extern int __llvm_profile_write_file(void);
static void train_end(int sig) {
	__llvm_profile_write_file();
	_exit(0);
}
#endif

static void *hardware_thread(void *arg) {
	uint32_t current = 0;
	for (;; usleep(500)) {
		const uint32_t device = *(volatile uint32_t *)(g_xbox_mem_offset + D3D_DEVICE_PTR);
		if (device < 0x10000 || device >= 0x84000000u)
			continue;
		const uint32_t word = *(volatile uint32_t *)(g_xbox_mem_offset + device + 0x30);
		if (word == current || word < 0x80000000u || word >= 0x84000000u || (word & 3))
			continue;
		current = word;
		nv2a_pb_set_semaphore_target(current);
		fprintf(stderr, "[HOST] GPU semaphore at 0x%08X\n", current);
	}
	return NULL;
}

static void *load_file(const char *path, size_t *size) {
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	*size = ftell(f);
	fseek(f, 0, SEEK_SET);
	void *data = malloc(*size);
	if (data && fread(data, 1, *size, f) != *size) {
		free(data);
		data = NULL;
	}
	fclose(f);
	return data;
}

// Runtime switches this game cannot do without; the environment still wins
static void set_defaults(void) {
	setenv("RECOMP_PB_EXEC", "1", 0);
	setenv("RECOMP_GPU", "1", 0);
	setenv("RECOMP_VBLANK", "paced", 0);
	setenv("RECOMP_AC97_READY", "1", 0);
	setenv("RECOMP_HIDE_FILES", ".xmv", 0);
	// The XDK's multimedia timer thread waits on an event it builds on its own stack;
	// without this no timer ever fires and the movies stay on their first frame
	setenv("RECOMP_TITLE_KEVENTS", "1", 0);
	// D3D sleeps on such an event too, until the graphics interrupt says the GPU got there
	setenv("RECOMP_PGRAPH_TRAP", "1", 0);
	// With that interrupt on, the pad driver loses its polling unless only one of
	// interrupts, DPCs and raised code runs at a time, as on the console's single CPU
	setenv("RECOMP_DISPATCH_GATE", "1", 0);
	// Contiguous memory is given back between matches (without it the arena runs out after five to ten of them)
	setenv("RECOMP_HEAP_RECLAIM", "1", 0);
}

int main(int argc, char *argv[]) {
	const char *game_dir = argc > 1 ? argv[1] : "game";
	const char *save_dir = argc > 2 ? argv[2] : NULL;
	static char signal_stack[65536];
	stack_t stack = { .ss_sp = signal_stack, .ss_size = sizeof(signal_stack) };
	struct sigaction action = { .sa_sigaction = crash_handler, .sa_flags = SA_SIGINFO | SA_ONSTACK };
	char path[1024];
	size_t size;

	set_defaults();
	setvbuf(stdout, NULL, _IONBF, 0);
	sigaltstack(&stack, NULL);
	sigaction(SIGSEGV, &action, NULL);
	sigaction(SIGBUS, &action, NULL);
	sigaction(SIGILL, &action, NULL);
	sigaction(SIGFPE, &action, NULL);

	struct sigaction stack_action = { .sa_sigaction = stack_handler, .sa_flags = SA_SIGINFO | SA_RESTART };
	void *unused[1];
	backtrace(unused, 1); // Loads the unwinder outside the signal handler
	sigaction(SIGUSR1, &stack_action, NULL);

	snprintf(path, sizeof(path), "%s/default.xbe", game_dir);
	void *xbe = load_file(path, &size);
	if (!xbe || !xbox_MemoryLayoutInit(xbe, size)) {
		fprintf(stderr, "Cannot load %s\n", path);
		return 1;
	}
	g_xbox_mem_offset = xbox_GetMemoryOffset();
	if (getenv("RECOMP_AC97_READY"))
		g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
	xbox_OhciInit(); // Does nothing unless RECOMP_USB is set
	xbox_kernel_init();
	xbox_path_init(game_dir, save_dir);
	xbox_kernel_bridge_init();
	g_esp = XBOX_STACK_TOP;
	recomp_dispatch_init();
	pthread_t thread;
	pthread_create(&thread, NULL, hardware_thread, NULL);
	if (getenv("SPYRO_PROF"))
		pthread_create(&thread, NULL, sample_thread, NULL);
#ifdef TRAIN
	signal(SIGTERM, train_end);
#endif
	xbox_WatchdogStart();
	printf("Entering the game at 0x%08X\n", ENTRY_POINT);
	xbe_entry_point();
	printf("The game returned\n");
	return 0;
}

// mixer.c's thread. The Vita's version (win32_compat.c) also picks its core and priority
int xbox_host_thread_start(void *(*function)(void *), void *arg, int role, size_t stack) {
	pthread_t thread;
	return pthread_create(&thread, NULL, function, arg) || pthread_detach(thread);
}

// What the Vita's headers call and the desktop runtime does not have: an indirect call to something that is not code
void recomp_icall_not_code_site(uint32_t va, uint32_t site, uint32_t esp) {
	static struct { uint32_t site, times; } seen[64];
	int i = 0;
	while (i < 64 && seen[i].site && seen[i].site != site)
		i++;
	if (i < 64 && !seen[i].times++) {
		seen[i].site = site;
		fprintf(stderr, "[ICALL] 0x%08X is not code, called at 0x%08X\n", va, site);
	}
}
