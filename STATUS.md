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

- Build Linux: il gioco arriva al menu principale e lo disegna con il renderer OpenGL (OSMesa, software):
  ~455 chiamate di disegno per fotogramma, ~50 fps in software, 90 s senza blocchi. Pipeline fissa D3D9 (il gioco
  non crea shader): texture (DXT diretti, altri formati convertiti), stati, stadi texture (GL_COMBINE), luci, nebbia.
- Correzioni: `DC D0` a 0x4A5690 (alias x87 non decodificabile) -> NOP; caso di switch 0x4A5308 come seme;
  le funzioni che "cadono" nella successiva la chiamano (fix_c.py); ascoltatore 3D DirectSound; SetWindowPos
  invia WM_SIZE; larghezza/altezza schermo (0x7C417C/0x7C4180, usate dal fix widescreen) impostate a CreateDevice.
- Il renderer e il runtime Vita compilano con vitaGL (nessuna funzione GL mancante).

## Installazione sulla Vita (prima prova, non ancora verificata)
1. `ur0:data/libshacccg.suprx` (estratto dalla propria Vita con ShaRKBR33D): senza, vitaGL non disegna.
2. Copiare la cartella del gioco del PC (PMW2-1..4.dat, netdata, music, Bink) in `ux0:data/pmw2/`.
3. Installare `pmw2.vpk` (VitaShell). Il log è in `ux0:data/pmw2/journal.txt`: mandarlo dopo la prova.

## Da fare / noto
- Render su texture (effetti): per ora saltato. Filmati Bink: non riprodotti.
- 64 stub CRT `_adj_fdiv_*` (0x625094–0x625512) non letti: da sostituire con codice nativo.
- Registri x86 senza emutls (come PES5 gen_recomp_cpu.py), runtime Vita, D3D9 su vitaGL, DirectSound,
  DirectInput, Bink, build Linux di prova.

## Dati del gioco (release privata test_vita, 505 MB estratti)
- `PMW2-1..4.dat` (92 MB): archivi cifrati/compressi, li apre il codice del gioco stesso.
- `netdata/*.rar` (87 MB, 52 file): archivi RAR con i livelli (decompressi dal codice del gioco).
- `music/*.ogg` (168 MB, 81 file): Vorbis 44,1 kHz stereo. Da sostituire con un decoder nativo (budget audio < 1 ms).
- `Bink/*.bik` (154 MB, 6 file): 640×480 a 29,97 fps, audio Bink 48 kHz. Piano: convertirli in H.264 + AAC
  durante la build, per la decodifica hardware della Vita (sceAvPlayer).
