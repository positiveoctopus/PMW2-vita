# Prompt di passaggio consegne per un altro agente IA (PMW2-vita)

Copia e incolla tutto il blocco qui sotto come **primo messaggio** in Claude Code, Codex, Cursor, Gemini CLI o qualsiasi altro agente IA dopo aver aperto questa repository:

---

```text
Stai continuando il porting nativo di Pac-Man World 2 (PC x86 -> C ricompilato staticamente -> ARMv7) per PlayStation Vita in questa repository (`PMW2-vita`, branch `claude/pmw2-port`).

PRIMA DI TOCCHARE QUALSIASI FILE:
1. Leggi `HANDOFF.md`, `STATUS.md` e `README.md` per avere lo stato completo, i vincoli hardware e lo storico delle prove su PS Vita reale.

REGOLE OBBLIGATORIE CONCORDATE CON IL PROPRIETARIO:
- Rispondi sempre in italiano chiaro e diretto (senza gergo inutile).
- Non includere MAI nel repository o nel VPK file commerciali del gioco (`PMW2.exe`, `PMW2_flat.exe`, `PMW2-*.dat`, `.bik`, `.ogg`, `libshacccg.suprx`). `work/` e `game/` restano gitignored.
- Distingui SEMPRE in modo onesto ciò che è stato verificato solo in compilazione/test differenziale da ciò che è stato misurato su PS Vita reale tramite `ux0:data/pmw2/journal.txt`.
- Non inserire MAI un override C/NEON in `runtime/pmw2/overrides.txt` senza aver prima eseguito e superato al 100% un test differenziale automatico contro la rispettiva funzione `*_guest()`.
- Mantieni il supporto opzionale a CapUnlocker: il gioco deve funzionare sia CON sia SENZA CapUnlocker (modalità `safe-4core` in `runtime/vita/cpu_placement.c`: thread principali su `0x70000`, `audio_mix` su Core 3 `0x80000` solo se disponibile, `log_writer` su `0x70000` a priorità `158`).
- Ogni build VPK deve passare `python3 tools/vita_gates/check_vpk.py work/vita/pmw2.vpk` (0 errori) e `python3 tools/vita_gates/check_vpk_contents.py work/vita/pmw2.vpk` (OK).
- Aggiorna sempre `HANDOFF.md` e `STATUS.md` ad ogni modifica importante.

STATO ATTUALE DEL PROGETTO (Build 5 pronta per il test su Vita):
- Build 4 è stata VERIFICATA su PS Vita reale (`journal.txt`): 0 crash, 0 freeze, 0 loop audio su 2.839+ frame (`mmenu` -> `Quest Select` -> `World Map` -> `Forest 2` x2), 444/222/166/166 MHz, GPU vertex lighting 100% attivo (`0` draw illuminati su CPU), `audio_mix` su Core 3 a 0,45–0,73 ms/frame, VMEM 34/112 MiB, RAM ~300/365 MiB.
- Build 5 aggiunge (verificato al 100% in compilazione ARMv7 + test differenziali automatici su 36.000+ casi, IN ATTESA di verifica su Vita reale):
  1. Schermata `LOADING...` animata guidata dall'attività reale CPU + caricamento texture (`runtime/vita/host_gfx_vita.c`, `runtime/pmw2/host_d3d9_gl.c`), che si ferma e diventa rossa se l'attività si blocca > 4 s.
  2. Fase 2A — Accelerazione caricamenti (`runtime/pmw2/host_pmw2_fastload.c`): 8 funzioni D3DX9 DXT in C/NEON nativo (`0x00593481`, `0x00594805`, `0x00594945`, `0x005949C8`, `0x00593A0D`, `0x00593F84`, `0x00594B04`, `0x00589542`).
  3. Fase 2B — Accelerazione FPS globale 3D su tutti i livelli (`runtime/pmw2/host_pmw2_fastmath.c`): `0x005493B0` (mat4x4 NEON), `0x005495F0` (vec3xmat4 NEON), `0x0055F1A0` (cache VB + espansione triangoli).
  4. Filmati Bink via decoder hardware Sony `SceAvPlayer` (`runtime/pmw2/host_pmw2_bink.c` + `-lSceAvPlayer_stub_weak -lSceSysmodule_stub`) per `.mp4` convertiti in `ux0:data/pmw2/bink/` (script `tools/pmw2/convert_bink_to_vita_mp4.bat`), con fallback istantaneo sicuro se gli `.mp4` mancano.

COMANDI DI BUILD RAPIDI (richiedono VitaSDK + `game/data/` del proprietario):
  # Pipeline iniziale da zero (solo se `work/c/recompiled.c` non esiste):
  # vedi sezione Setup in HANDOFF.md
  # Build VPK Vita (incrementale):
  GPU_VERTICES=1 bash runtime/vita/build_vita.sh

PROSSIMI PASSI CONSIGLIATI:
1. Analizzare il prossimo `ux0:data/pmw2/journal.txt` della Build 5 fornito dall'utente (misurare nuovi tempi di caricamento, nuovi FPS nei livelli, stabilità barra LOADING e filmati).
2. (Richiesta utente) Valutare la riproduzione diretta dei filmati `.bik` SENZA conversione su PC integrando un decoder software `libavcodec`/`libavformat` (FFmpeg compilato per VitaSDK con solo demuxer `bink` + decoder video `bink` + decoder audio `binkaudio_dct`/`binkaudio_rdft` per tenere piccolo l'eboot) dentro `runtime/pmw2/host_pmw2_bink.c`, tenendo `SceAvPlayer` come percorso prioritario se esiste `.mp4`.
3. Continuare il profiling CPU-bound del gameplay verso i 30 FPS stabili su tutti i mondi.
```
