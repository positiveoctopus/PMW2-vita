# PMW2 Vita: stato

Target: 30 FPS bloccati (vblank), CPU 444 MHz / GPU 166 MHz (nessun overclock; Wi-Fi e Bluetooth spenti),
RAM ≤ 381 MiB (DMR), VMEM ≤ 112 MiB, 4 core (CapUnlocker). Rendering: Direct3D 9 sopra vitaGL.

## Verificato sulla Vita
- (niente: la console non è collegata)

## Verificato solo nel cloud
- Build Linux di prova (32 bit come la Vita, runtime/linux/build_linux.sh): il codice tradotto esegue l'avvio del
  runtime C, l'init di patch.dll (pool di 25 MB) e WinMain fino a Direct3DCreate9. 210/210 import dell'exe e 49/49 di
  patch.dll hanno un'implementazione (molte provvisorie: Bink disattivato, finestre di dialogo annullate).
- Widescreen: le 14 modifiche del fix di Jackfuste applicate in build dalla copia dell'utente (--mod).
- PMW2.exe (SHA-256 7a1bfd48…78ee) + patch.dll (616e5455…3b81): immagine unificata (tools/pmw2/flatten.py),
  67 hook di patch.dll applicati in anticipo (53 scritti in .text, 14 chiamanti reindirizzati), patch.dll a 0x1100000.
- Ricerca funzioni: 10.116 funzioni (10.023 exe + 93 patch.dll).
- Traduzione x86 -> C: 10.132 funzioni, 0 errori, 1,52 M righe; 9 salti verso indirizzi spazzatura -> rc_bad_target.
- Il C compila per ARM (arm-vita-eabi-gcc 15.2, -O2 Thumb-2): 16 blocchi, 16,0 MB di codice, 8,5 min su 4 core.

## Da fare / noto
- 64 stub CRT `_adj_fdiv_*` (0x625094–0x625512) non letti: da sostituire con codice nativo.
- patch.dll init (0x1101970): pool di 25 MB del gioco (globali 0x706aa8–0x706abc) da chiamare all'avvio.
- Registri x86 senza emutls (come PES5 gen_recomp_cpu.py), runtime Vita, D3D9 su vitaGL, DirectSound,
  DirectInput, Bink, build Linux di prova.

## Dati del gioco (release privata test_vita, 505 MB estratti)
- `PMW2-1..4.dat` (92 MB): archivi cifrati/compressi, li apre il codice del gioco stesso.
- `netdata/*.rar` (87 MB, 52 file): archivi RAR con i livelli (decompressi dal codice del gioco).
- `music/*.ogg` (168 MB, 81 file): Vorbis 44,1 kHz stereo. Da sostituire con un decoder nativo (budget audio < 1 ms).
- `Bink/*.bik` (154 MB, 6 file): 640×480 a 29,97 fps, audio Bink 48 kHz. Piano: convertirli in H.264 + AAC
  durante la build, per la decodifica hardware della Vita (sceAvPlayer).
