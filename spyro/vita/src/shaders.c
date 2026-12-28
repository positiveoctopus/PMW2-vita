/* shaders.c -- The shaders the VPK brings already compiled, put where vitaGL looks for them, for Spyro: A Hero's Tail (Europe)
 *
 * A shader the console has never met takes its compiler 0.3 to 1.6 s (measured on a console). shaders.bin (spyro/vita/shader_pack.py)
 * holds the known ones; each is written to vitaGL's cache once, and only where the console has none of its own. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

extern char vgl_shader_cache_path[256];

void spyro_shader_pack(void) {
	char path[320], *slash;
	uint32_t head[4], size, stamp = 0, i, made = 0, had = 0;
	uint8_t *all, *p, *end;
	SceIoStat st;
	const char *e = getenv("SPYRO_SHADERS");
	SceUID f = e && e[0] == '0' ? -1 : sceIoOpen("app0:shaders.bin", SCE_O_RDONLY, 0);
	if (f < 0) return;
	size = (uint32_t)sceIoLseek32(f, 0, SCE_SEEK_END);
	sceIoLseek32(f, 0, SCE_SEEK_SET);
	all = size > sizeof(head) && size < 0x2000000 ? malloc(size) : NULL;
	if (!all || sceIoRead(f, all, size) != (int)size) { sceIoClose(f); free(all); return; }
	sceIoClose(f);
	memcpy(head, all, sizeof(head));
	slash = strrchr(vgl_shader_cache_path, '/');
	// (another version of vitaGL's cache would not take them)
	if (memcmp(all, "SPSH", 4) || !slash || strncmp(slash + 1, (const char *)&head[2], 8)) {
		fprintf(stderr, "[SHADERS] shaders.bin is not for %s\n", vgl_shader_cache_path);
		free(all);
		return;
	}
	for (i = 0; i < size; i += 4) stamp = (stamp ^ *(uint32_t *)(all + i)) * 16777619u;
	snprintf(path, sizeof(path), "%s/spyro_%08X", vgl_shader_cache_path, (unsigned)stamp);
	if (sceIoGetstat(path, &st) >= 0) { free(all); return; }		// (done on another run)
	for (p = all + sizeof(head), end = all + size, i = 0; i < head[1] && p + 36 <= end; i++) {
		uint32_t n;
		memcpy(&n, p + 32, 4);
		if (n > (uint32_t)(end - p) - 36) break;
		snprintf(path, sizeof(path), "%s/%.31s", vgl_shader_cache_path, (const char *)p);
		if (sceIoGetstat(path, &st) >= 0 && st.st_size > 0)
			had++;
		else {
			char tmp[330];
			slash = strrchr(path, '/');
			*slash = 0;
			path[strlen(path) - 3] = 0;			// ".../v" or ".../f", then its folder
			sceIoMkdir(path, 0777);
			path[strlen(path)] = '/';
			sceIoMkdir(path, 0777);
			*slash = '/';
			snprintf(tmp, sizeof(tmp), "%s.tmp", path);
			f = sceIoOpen(tmp, SCE_O_CREAT | SCE_O_WRONLY | SCE_O_TRUNC, 0777);
			if (f >= 0) {
				const int w = sceIoWrite(f, p + 36, n);
				sceIoClose(f);
				if (w == (int)n && sceIoRename(tmp, path) >= 0) made++; else sceIoRemove(tmp);
			}
		}
		p += 36 + ((n + 3) & ~3u);
	}
	fprintf(stderr, "[SHADERS] %u in the VPK: %u put in the cache, %u already there\n", (unsigned)head[1], (unsigned)made, (unsigned)had);
	if (made + had == head[1]) {
		snprintf(path, sizeof(path), "%s/spyro_%08X", vgl_shader_cache_path, (unsigned)stamp);
		f = sceIoOpen(path, SCE_O_CREAT | SCE_O_WRONLY | SCE_O_TRUNC, 0777);
		if (f >= 0) sceIoClose(f);
	}
	free(all);
}
