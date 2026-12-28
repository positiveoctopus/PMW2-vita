/* system.c -- Parts of the Xbox library that make no sense on this console, for Spyro: A Hero's Tail (Europe)
 *
 * From the FIFA Street 2 port (vitarchy/fifa-street-2-xbox-vita, GPL-3.0).
 */

#include <stdio.h>
#include <string.h>

#include "recomp_types.h"

// The console's language, as XGetLanguage says it: 1 English, 3 German, 4 French, 5 Spanish, 6 Italian. SPYRO_LANG=<n> fixes it
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <stdlib.h>
#define DUTCH 100      // (the Xbox has no number for it, the game does have the texts)
int xbox_language(void) {
	static int language;
	if (!language) {
		const char *e = getenv("SPYRO_LANG");
		int own = -1;
		SceAppUtilInitParam init = { 0 };
		SceAppUtilBootParam boot = { 0 };
		sceAppUtilInit(&init, &boot);
		sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &own);
		language = e ? atoi(e) : own == SCE_SYSTEM_PARAM_LANG_GERMAN ? 3 : own == SCE_SYSTEM_PARAM_LANG_FRENCH ? 4 :
			own == SCE_SYSTEM_PARAM_LANG_SPANISH ? 5 : own == SCE_SYSTEM_PARAM_LANG_ITALIAN ? 6 :
			own == SCE_SYSTEM_PARAM_LANG_DUTCH ? DUTCH : 1;
	}
	return language;
}


// The processor tells what it is: a Pentium III with MMX and SSE (from xboxrecomp's kernel_hal.c, MIT)
__attribute__((weak)) void xbox_Cpuid(uint32_t leaf, uint32_t subleaf, uint32_t out[4]) {
	static const uint32_t answers[3][4] = {
		{ 2, 0x756E6547u, 0x6C65746Eu, 0x49656E69u }, { 0x683, 0, 0, 0x0383F9FFu }, { 0x03020101u, 0, 0, 0x0C040800u },
	};
	(void)subleaf;
	memcpy(out, answers[leaf > 2 ? 2 : leaf], 16);
}

// The picture in its own shape, 4:3 in the middle of the screen (nv2a_gpu_gl.inc). RECOMP_WIDESCREEN=1 stretches it
int host_present_43(void) {
	static int on = -1;
	if (on < 0) {
		const char *e = getenv("RECOMP_WIDESCREEN");
		on = !(e && e[0] == '1');
	}
	return on;
}
