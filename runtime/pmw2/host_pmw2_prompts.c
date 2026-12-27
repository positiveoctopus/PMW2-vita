/* Select the game's PlayStation button atlas for the Vita pad. The PC
 * executable has a shared layout/draw fallback for four action glyphs when
 * their localized text pointers are null. Leave the strings and metrics for
 * regular text, d-pad arrows and actions without a face button alone. */
#include "host.h"

enum {
    /* Fallback atlas slots for glyphs 0x38–0x3B are 2, 0, 1, 3.
     * The PlayStation atlas is Triangle, Square, Circle, Cross. */
    GLYPH_CIRCLE = 0x38, GLYPH_SQUARE = 0x3A, GLYPH_CROSS = 0x3B,
    ATLAS_PLAYSTATION = 2,
    LANGUAGE_COUNT = 6,
};

static const uint32_t action_text[] = {0x695800, 0x695818, 0x695728, 0x695848};
static uint32_t pc_text[sizeof action_text / sizeof action_text[0]][LANGUAGE_COUNT];
static int text_saved, ps_prompts;

void sub_0043D0C0_guest(void);
void sub_0043A5F0_guest(void);
void sub_0043C260_guest(void);

void sub_0043D0C0(void) {
    sub_0043D0C0_guest();
    uint32_t atlas = MEM32(0x108BC20);  /* ps_butn.dds */
    int available = atlas && atlas != MEM32(0x70D34C);  /* missing-texture descriptor */
    if (available == ps_prompts) return;

    for (unsigned action = 0; action < sizeof action_text / sizeof action_text[0]; ++action) {
        for (unsigned language = 0; language < LANGUAGE_COUNT; ++language) {
            uint32_t entry = action_text[action] + language * 4;
            if (!text_saved) pc_text[action][language] = MEM32(entry);
            MEM32(entry) = available ? 0u : pc_text[action][language];
        }
    }
    text_saved = 1;
    ps_prompts = available;
    host_log("  control prompts: %s", available ? "PlayStation atlas" : "PC labels (PlayStation atlas unavailable)");
}

void sub_0043A5F0(void) {
    int is_control = ps_prompts && MEM16(0x6CEA42) == 1;  /* pending '*' markup */
    uint8_t token = is_control ? (uint8_t)ARG(0) : 0;
    sub_0043A5F0_guest();
    switch (token) {
    case 'D': case 'X': case 'x': SET_LO16(g_eax, GLYPH_CROSS); break;
    case 'C': case 'Q': SET_LO16(g_eax, GLYPH_CIRCLE); break;
    case 'S': case 's': SET_LO16(g_eax, GLYPH_SQUARE); break;
    }
}

void sub_0043C260(void) {
    /* The options menu can still change its own display selection. Use the
     * PlayStation atlas only for this native glyph draw. */
    uint32_t previous = MEM32(0x706B48);
    if (ps_prompts) MEM32(0x706B48) = ATLAS_PLAYSTATION;
    sub_0043C260_guest();
    if (ps_prompts) MEM32(0x706B48) = previous;
}
