# Handoff: continuing the PMW2 Vita port

Read this, then `STATUS.md` (Italian: what is verified on the Vita, test by test) and `README.md`.
The owner is not a programmer: talk to them in Italian, plainly. They test on a real PS Vita and send back
`ux0:data/pmw2/journal.txt` (and crash dumps `*.psp2dmp` when there are any) plus photos.

## Rules agreed with the owner
- The repo never contains game code or data. `work/` and `game/` are gitignored. Built VPKs are sent to the owner
  directly, never committed. Ask before uploading any release.
- Commit and push after every change (branch `claude/pmw2-port`), so work survives an interrupted session.
- Every change also goes into this file (state, next steps, anything a new session must know), not only into
  `STATUS.md`: the owner may switch to another agent at any time.
- Keep `STATUS.md` honest: say what was measured on the Vita and what only on the PC test build.
- Performance targets: 30 FPS locked to vblank, 444 MHz CPU, 166 MHz GPU, 960x544, widescreen.

## Setup (from scratch)
1. Game files from the owner's own copy into `game/data/` (`PMW2.exe`, `patch.dll`, `PMW2-1..4.dat`, `music/`,
   `netdata/`, `Bink/`) and `game/PMW2_widescreen.EXE` (Jackfuste's widescreen fix, applied with `--mod`).
2. VitaSDK in `$HOME/vitasdk` (vdpm), with vitaGL (built with its default flags) and libvorbis/libogg.
3. Linux test build: `gcc-multilib`, `libosmesa6-dev:i386`, `libvorbis-dev:i386`; Python 3 with `pefile`, `capstone`.
4. Translation pipeline (about 3 minutes), then builds:
   ```
   python3 -I tools/pe2xrecomp/run_disasm.py game/data/PMW2.exe work/disasm
   python3 -I tools/pmw2/flatten.py game/data/PMW2.exe game/data/patch.dll work/PMW2_flat.exe work/disasm/xrefs.json --mod game/PMW2_widescreen.EXE
   cp tools/pmw2/seeds.txt work/seeds.txt
   python3 -I tools/pe2xrecomp/run_disasm.py work/PMW2_flat.exe work/disasm_flat --seeds work/seeds.txt
   python3 -I tools/pe2xrecomp/run_recomp.py work/PMW2_flat.exe work/disasm_flat --all -o work/c
   python3 -I tools/pmw2/fix_c.py work/c/recompiled.c
   bash runtime/linux/build_linux.sh        # also splits work/c and makes work/gen tables
   REBUILD_GUEST=1 bash runtime/vita/build_vita.sh   # -> work/vita/pmw2.vpk (~10 min the first time)
   ```
   Check the exact paths and options in the scripts if a step fails (this list was written from memory of the
   session; the scripts are the reference).

## When the game stops with "ARRÊT : appel indirect vers 0xXXXXXXXX ... aucune fonction traduite"
A function the static analysis missed. Add the address to `tools/pmw2/seeds.txt` (and `work/seeds.txt`), rerun
the pipeline from the second `run_disasm.py`, rebuild with `REBUILD_GUEST=1`. Then commit the seeds file.

## Linux test build (no Vita needed)
`work/linux/pmw2_linux` runs the game to the menu with OSMesa (software GL). Log: `work/linux_data/log.txt`.
Useful env: `PMW2_WIDE=1` (960x544 like the Vita), `PMW2_DUMP=1` (raw RGBA frames for numeric checks),
`PMW2_NOTHREAD=1` (renderer on the game thread), `PMW2_STATS=1`, `PMW2_GLDBG=<bits>`.
Verify rendering numerically (journal "screen (frame N)" lines: non-black %, average colour; menu at frame 1800
is about 90,107,82), do not look at screenshots of the game's characters.

## Architecture in one paragraph
x86 -> C (tools/pe2xrecomp, xboxrecomp-based) -> ARM. Windows/Direct3D 9/DirectSound/DirectInput are
reimplemented in `runtime/port` and `runtime/pmw2`. `runtime/pmw2/host_d3d9.c` records D3D state;
`runtime/pmw2/host_d3d9_gl.c` is the renderer on vitaGL: fixed-function D3D on the CPU (lighting in
`light_vertices`), compact vertex conversion, GL state shadowing, off-screen culling, and a render thread (the game
records each frame with copies of vertices, indices, textures and state; a second core executes it).
Translated game functions can be replaced by native ones: list them in `runtime/pmw2/overrides.txt`
(`tools/pmw2/apply_overrides.py` renames the translated ones to `sub_X_guest`); see `host_pmw2_ogg.c`
(Ogg Vorbis through native libvorbisfile + decoded PCM cache).
Vita detail: r9/r10 are reserved global registers for translated code; native libraries clobber them, so
callbacks from them into game code must restore them (`GUEST_CALL` in host_pmw2_ogg.c).

## State and next steps (December 2026)
- Menu: 30 FPS locked on the Vita with the render thread (test 12). Levels: ~8-13 FPS before the render thread.
- Render-thread crashes at level start, fixed one after the other:
  - test 12: the render thread read texture memory the game was freeing while loading -> textures now travel
    as commands with a copy of their data (`CMD_TEX`); the render thread reads no game memory at all;
  - test 13 (dump: `realloc` returned NULL in `arena_reserve`): while loading, the game draws for seconds without
    a flip and the command list grew until memory ran out -> past 8 MB the list is handed over mid-frame
    (`maybe_flush`/`handoff`); checked on PC with a 64 KB threshold.
    A second, complete dump of test 13 shows the same fault (same code offset +0x8c32, r0 = 0 after `_realloc_r`).
  - test 14: "out of memory for a 8194 KB command list": the Vita build's C heap (newlib) is only 24 MB
    (`_newlib_heap_size_user` in runtime/vita/host_vita_main.c). Now two fixed 8 MB command lists in their own
    memory block (`host_os_alloc_guest`), `ensure()` hands a list over before it fills; the in-RAM decoded-sound
    cache is capped at 8 MB. Keep large host buffers out of malloc on the Vita.
- Test 15 (Vita journal): the second render thread stayed enabled and the game passed the previous
  loading failure, reaching Forest 1 and later Forest 1A. At frame 2896 the runtime logged a missing
  indirect target at `0x0042C9F0` and exited through `sceKernelExitProcess`, returning to LiveArea without a dump.
  Added the observed address to `tools/pmw2/seeds.txt`.
- Test 16 (cloud build): rebuilt from the owner's uploaded PC executable, patch DLL and widescreen
  executable. The base executable and patch DLL hashes match the earlier inputs in `STATUS.md`; the
  widescreen patch applied 14 byte runs. Translated 10,143 functions and verified `sub_0042C9F0` is in
  the dispatch table and linked ARM ELF. VPK zip integrity and title ID `PMW200001` verified.
  VPK SHA-256: `684620314a70accd85a9eec5df03d4f2c78b1efca9503ba826b522e1d0a5f6cc`.
  On Vita, Test 16 went past the Test 15 stop in Forest 1A. It later exited at `0x011017EE`
  on an unimplemented `notrack call` in patch.dll, after the last logged sample at frame 4265
  (16.2 FPS; game 61.6 ms, rendering 54.1 ms, flip/GPU wait 0.3 ms).
  A local draft normalizes CET-prefixed indirect branches; its host return-address checks pass.
  The owner redirected work to performance before further compatibility fixes. The draft is in
  the local stash and the crash-fix VPK build is paused. The bridge is unpaired.
- Use Test 16 as the baseline for performance comparisons in Forest 1A before the stop. Across
  30 reports (frames 3508–4265), median FPS was 12.3, game time 78.1 ms including 0.05 ms
  waiting for the renderer, draw time 66.6 ms and flip/GPU wait 0.3 ms. This wait metric is not
  GPU execution time. Measure again with the same route, graphics settings, and clocks.
- Crash dumps: `parse_core.py DUMP --elf work/vita/pmw2.elf` (psp2-tooling devkit). A truncated `.psp2dmp.tmp`
  still parses if `read_notes` stops at the first note that runs past its segment instead of raising.
- Performance plan agreed with the owner (in this order, after test 14's journal):
  1. D3D fixed-function lighting and vertex transform in a custom vitaGL vertex shader (GPU is ~0.2 ms/frame
     busy; CPU lighting + conversion is most of the renderer's 40-55 ms); compare against the CPU path.
  2. Profile game functions inside a level and rewrite the hottest natively (game code 45-60 ms/frame).
  3. Spread vertex conversion over cores 3-4 if the renderer is still the bottleneck.
  4. Translator/compiler tuning (flags, single precision where the game does not need double).
- Next: prioritize profiling the game thread in the playable part of Forest 1A. Its median frame
  time exceeds the 33.3 ms target even when it spends effectively no time waiting for the renderer.
  Use per-function measurements to select the first native optimization. Repeat the same route to
  quantify the gain, then compare GPU fixed-function lighting against the existing CPU path.
  Keep compatibility work paused unless a stop prevents collecting a comparable performance sample.
- Known bugs: black strips in the top corners at 16:9 (the sky does not cover them with the widescreen fix,
  reproduced on PC with PMW2_WIDE=1); a ghost model missing behind the log in the menu (cause unknown).
- Not done: Bink movies (plan: H.264 with the Vita decoder), render-to-texture effects, analog movement,
  `_adj_fdiv_*` CRT stubs.
- Wanted by the owner: journal messages and comments in English or Italian instead of French (inherited from
  the PES5Vita runtime).
