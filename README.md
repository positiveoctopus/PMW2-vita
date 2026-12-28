# PMW2-vita
Pac-Man World 2 PC static recomp targeting Vita hardware
# PMW2-vita

PC static recompilation of **Pac-Man World 2** targeting **PlayStation Vita** hardware.

The x86 code of `PMW2.exe` (together with `patch.dll`) is translated to C (`xboxrecomp` + PES5Vita PE adapter) and compiled for ARM (`arm-vita-eabi-gcc 15.2`, `-O2` Thumb-2), with Windows, Direct3D 9, DirectSound, and DirectInput reimplemented on top of `vitaGL` and the PS Vita system runtime. A 32-bit Linux build is also included for development and testing.

> **Legal & Game Data Notice:** This repository contains no original game code, assets, or copyrighted data. Everything generated in `work/` comes from your own legitimate copy of *Pac-Man World 2* (~505 MB extracted: `PMW2-1..4.dat`, `netdata/*.rar`, `music/*.ogg`, `Bink/*.bik`). See [NOTICE](NOTICE) for licenses and attributions of included tools.

---

## Altri giochi
*Spyro: A Hero's Tail* (Xbox) ha il suo repository: <https://github.com/positiveoctopus/Spyro-A-Hero-s-Tail---Vita>.
`tools/port/`: valutare un gioco Windows (`scan.py`), prepararlo (`new_game.py`) e compilarlo (`build.py`).

## Target Hardware & Performance Goals

* **Performance target:** Locked 30 FPS (vblank)
* **Vita clocks & system:** CPU 444 MHz / GPU 166 MHz (no overclock; Wi-Fi and Bluetooth disabled), 4 cores (`CapUnlocker`), RAM ≤ 381 MiB (DMR), VMEM ≤ 112 MiB
* **Rendering:** Direct3D 9 fixed-function pipeline over `vitaGL` (16:9 widescreen / 960×544 with `PMW2_WIDE=1` on PC)

---

## Recompilation Pipeline

```bash
python3 -I tools/pe2xrecomp/run_disasm.py game/PMW2.exe work/disasm
python3 -I tools/pmw2/flatten.py game/PMW2.exe game/patch.dll work/PMW2_flat.exe work/disasm/xrefs.json
echo 0x1101970 > work/seeds.txt
python3 -I tools/pe2xrecomp/run_disasm.py work/PMW2_flat.exe work/disasm_flat --seeds work/seeds.txt
python3 -I tools/pe2xrecomp/run_recomp.py work/PMW2_flat.exe work/disasm_flat --all -o work/c
python3 -I tools/pmw2/fix_c.py work/c/recompiled.c
```

## Installation & Running on PlayStation Vita
Make sure ur0:data/libshacccg.suprx is extracted on your Vita via ShaRKBR33D (required for vitaGL rendering).

Copy the game files from your PC installation (PMW2-1..4.dat, netdata, music, Bink) to ux0:data/pmw2/.

Install pmw2.vpk using VitaShell.

Runtime logs are written to ux0:data/pmw2/journal.txt.

## Runtime Configuration & Build Flags
ux0:data/pmw2/settings.cfg — Created automatically with [display] detail=0 if missing (0 low, 1 medium default); an existing file is left untouched.

ux0:data/pmw2/pcm/ — Decoded audio cache (with up to 8 MB RAM cache and full decode threshold at 256 KB, keeping larger music tracks streaming).

ux0:data/pmw2/nothread (or PMW2_NOTHREAD=1 on PC) — Disables running the renderer on a second core/thread.

Available build/test flags: PMW2_WIDE=1, GPU_VERTICES=1, PROFILE=1.

## Project Status & Open Tasks
Detailed hardware test logs, Linux/emulation verification, and current progress are documented in STATUS.md.

Key remaining tasks:

Performance tuning on Vita hardware to reach a steady 30 FPS in levels (animated/rebuilt vertex buffer overhead and game thread frame times).

Render-to-texture effects.

Measuring the software `.bik` playback on Vita hardware (the original files play directly, no conversion needed).

Replacing the 64 unread CRT _adj_fdiv_* stubs (0x625094–0x625512) with native implementations.
