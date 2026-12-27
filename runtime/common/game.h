/* What differs from one game to the next. A game pack (games/<id>/pack.json) is turned by tools/port/build.py into
 * a header named by GAME_CONFIG_H, which defines everything below. Without it, this is Pac-Man World 2, built by
 * runtime/linux/build_linux.sh and runtime/vita/build_vita.sh. */
#ifndef GAME_H
#define GAME_H

#ifdef GAME_CONFIG_H
#include GAME_CONFIG_H
#else
#define GAME_PMW2 1
#define GAME_TITLE        "Pac-Man World 2"
#define GAME_EXE          "PMW2.exe"             /* name the game sees (GetModuleFileName, command line) */
#define GAME_IMAGE        "PMW2_flat.exe"        /* image the runtime loads */
#define GAME_VITA_DIR     "ux0:data/pmw2"
#define GAME_LINUX_IMAGE  "work/PMW2_flat.exe"   /* Linux test build: image, game files, work files */
#define GAME_LINUX_DIR    "game/data"
#define GAME_LINUX_DATA   "work/linux_data"
#define PORT_GAME_DIR     "C:\\Program Files\\Hip Games\\Pac-Man World 2"
#define GAME_WINMAIN      sub_005556C0
#define GAME_WINMAIN_VA   0x005556C0u
#define PMW2_PATCH_INIT   0x01101970u  /* patch.dll: the game's 25 MB memory pool (tools/pmw2/flatten.py) */
#define GAME_PAD_DEVICE   0            /* the pad is turned into keyboard + mouse (host_pmw2_input.c) */

/* Flattened image 0x00400000..0x01108000 (13 MB, of which 9.8 MB .brick zero-filled data; patch.dll at
 * 0x01100000, see tools/pmw2/flatten.py). 148 MB in all. */
#define GUEST_IMAGE_BASE  0x00400000u  /* the exe has no relocations */
#define GUEST_SPAN        0x09400000u
#define GUEST_HEAP_LO     0x01200000u  /* heap: 110 MB (incl. the 25 MB pool patch.dll's init takes) */
#define GUEST_HEAP_HI     0x08000000u
#define GUEST_VMEM_LO     0x08000000u  /* VirtualAlloc and game thread stacks: 16 MB */
#define GUEST_VMEM_HI     0x09000000u
#define GUEST_STACK_LO    0x09000000u  /* main thread stack: 1 MB */
#define GUEST_STACK_HI    0x09100000u
#define GUEST_TEB         0x09200000u  /* fake TEB (fs:) */
#define GUEST_PEB         0x09201000u
#endif

#endif
