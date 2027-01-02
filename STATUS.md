# PMW2 Vita: stato

Target: 30 FPS bloccati (vblank), CPU 444 MHz / GPU 166 MHz (nessun overclock; Wi-Fi e Bluetooth spenti),
RAM ≤ 381 MiB (DMR), VMEM ≤ 112 MiB, 4 core (CapUnlocker). Rendering: Direct3D 9 sopra vitaGL.

## Build 7 sulla Vita (journal dell'utente, 68.655 fotogrammi, nessun crash, gioco chiuso dall'utente)
Foresta 1A 35 FPS mediani (Build 6: 28,8), disegno 9,1 ms (prima 32,7); mappa 27-34; Foresta 2 27-35; Foresta 3 ~34;
Foresta 4 30; Tree Tops 1 24-36; Tree Tops 2 38. Nei tratti lenti il limite è il thread del gioco (~40 ms).
In Tree Tops 1 il gioco esaurisce le 48 voci audio ("No sound voices free", 8.157 volte) e il mixer sale a 6,8 ms.

## Build 8 (NON ancora provata sulla Vita)
- Codice del gioco: chiamate indirette snelle (`RECOMP_LEAN_ICALL`) e ottimizzazione con i conteggi di esecuzione (PGO)
  raccolti in Vita3K su Foresta 1, Foresta 2 e Tree Tops 1, come nel porting di ObsCure.
- Audio: mixer NEON, ~3 volte più veloce del vecchio (qemu ARM; differenza massima 6 su 16 bit mono); il blocco
  dell'audio non è più tenuto durante il missaggio. Effetto in Tree Tops 1 da misurare sulla Vita.
- Registrazione dei disegni: uno stato già presente nella lista del fotogramma viene riusato, non ricopiato.
- Diagnostica: `samples.bin` (dove passa il tempo), elenco delle voci audio quando sono esaurite.
- Misurato in Vita3K (solo CPU del gioco, senza disegno, Build 7 e 8 insieme con gli stessi tasti):
  Tree Tops 1 5,02 -> 3,52 ms (-30%), Foresta 2 4,61 -> 3,81 ms (-17%). Una sola prova per livello.
- PC: 104 immagini su 104 identiche alla versione precedente (Tree Tops 1 e Foresta 2).
- Da capire: perché le 48 voci si esauriscono (non riprodotto né su PC né in Vita3K).

## Verificato sulla Vita (journal inviati dall'utente)
- Forest 1A, VPK prestazioni del 9 dicembre. Con `late_submit`, la mediana sale da
  12,05 a 14,6 FPS e l'attesa mediana del renderer scende da 14,9 a 0,0 ms.
  L'invio a fine fotogramma è ora predefinito nel sorgente. Restano 68,2 ms sul
  thread di gioco e 51,8 ms sul renderer nella prova su Vita.
- Prova 1: crash per accesso float non allineato (0x556992) -> accessi MEMF/MEMD/SMEM64 "packed". Corretto.
- Prova 2: nessun crash. Il gioco carica, anima il modello di Pac-Man (eventi "footstep") e gira a 30 fps
  stabili (56 disegni/fotogramma) dopo ~2 minuti di caricamento. Schermo nero: era ancora nella fase di
  caricamento/filmati (anche su PC quei primi fotogrammi sono neri: 0% di pixel colorati misurati).
  Causa della lentezza: la decodifica dei suoni .ogg nel codice tradotto (funzioni Vorbis 0x638C10/0x639710).
  Poi crash (psp2dmp): lettura a 0xD8D8D8DC nel codice mspace di SceLibKernel, sullo heap CDRAM di vitaGL
  (0x62000000) corrotto. Causa probabile: caricamento dei livelli mip uno per uno (vitaGL ridimensiona la
  memoria della texture con regole proprie e scrive oltre). Su Vita ora si carica solo il livello 0.
- Prova 3: crash al primo .ogg nel decoder nativo (dump: r9=0, r10=2 alla chiamata di fread 0x621599).
  libvorbis usa r9/r10, riservati al codice tradotto; i rappelli verso il gioco ora li ripristinano.
- Prova 4: arriva al menu e nel livello. 8-9 fps nel menu, ~4 fps nel livello (CPU-bound); suoni in 36 s.
  Modelli illuminati neri (luci di vitaGL), moiré sulle texture lontane (niente mipmap), immagine più scura.
  Correzioni: illuminazione D3D calcolata sulla CPU (stessa immagine su PC: colore medio menu 43,53,43 contro
  44,54,43); su Vita DXT decodificate in RGBA + glGenerateMipmap; niente glEnable(GL_TEXTURE_CUBE_MAP) su vitaGL;
  il journal divide il tempo per fotogramma in gioco / renderer / attesa GPU.
- Prova 5: texture corrette (mipmap ok). Menu ~9 fps: gioco ~40 ms, renderer ~70 ms, GPU 0,2 ms per fotogramma
  (la GPU non è il limite: 544p resta). Colore medio menu 45,54,43 = PC (43,53,43). Modelli ancora invisibili:
  i modelli usano colore = DIFFUSE, alfa = TEXTURE senza texture; in D3D vale bianco opaco, vitaGL dava alfa 0.
  Correzione: texture bianca 2x2 sugli stadi senza texture. Il journal divide anche il tempo del renderer.
- Prova 6: Pac-Man visibile nel menu. 9 fps, un core al 100% (PSVshell). Renderer ~72 ms: vertici ~30,
  stato GL ~18, invio/disegno ~24; gioco ~40 ms. Immagine scura: il gioco imposta una rampa gamma (SetGammaRamp,
  ~x2: input 128 -> bianco) che veniva ignorata. Ora applicata con un passaggio di fusione a tutto schermo
  (PC: colore medio menu 43,53,43 -> 90,107,82).

## Ottimizzazioni in corso (non ancora misurate sulla Vita)
1. Vertici: un tentativo di cache dei vertex buffer convertiti ha dato 0 riusi (il gioco riscrive quasi tutti i
   buffer a ogni fotogramma), quindi abbandonato. Al suo posto: vertice compatto da 32 byte, conversione per
   attributo con percorsi veloci (FLOAT3, D3DCOLOR, FLOAT2), solo i 2 set di coordinate usati; sulla Vita una sola
   copia nella memoria GPU (vglAllocFromScratch + vglBufferData) invece delle 4 copie per disegno di vitaGL, anche
   per gli indici. Controllo di visibilità sulla CPU solo ogni 16 fotogrammi. PC: immagine invariata (92,108,83).
2. Stato GL: ogni stato (test, fusione, nebbia, viewport, matrici, texture, combinatori, campionatori per texture,
   puntatori dei vertici) viene inviato a vitaGL solo quando cambia. PC: 0,4 -> 0,1 ms, immagine invariata.
4. Caricamenti: cache del suono decodificato (ux0:data/pmw2/pcm/, ~37 MB). Il gioco apre gli stessi .ogg più
   volte (1024 aperture, solo ~6 MB di suono diverso): già alla prima partenza si decodifica 6 MB invece di 72 MB,
   dalla seconda nulla (PC: 1024 file dalla cache in 0,02 s).
   Prova 8 (Vita): suoni decodificati 6 MB in 3,5 s invece di 36 s, ma ogni lettura dalla memory card ~20 ms
   (747 letture = 16 s), e crash entrando nel livello: le musiche (~2,9 MB di Ogg, ~33 MB decodificate) rientravano
   nel limite di 4 MB e venivano decodificate intere all'apertura, senza controllo dell'allocazione. Corretto: limite
   256 KB (solo effetti; musiche in streaming come prima), controllo dell'allocazione, e copia in RAM (fino a 32 MB)
   dei suoni già decodificati: le riaperture non leggono più la memory card.
- Prova 9 (Vita, livelli): ~8 fps. Stato GL 18 -> ~2 ms, invio 24 -> ~8 ms; vertici ancora 40-55 ms (i buffer
  vengono davvero riscritti a ogni fotogramma: animazione sulla CPU, misurato su PC con un hash al rilascio), gioco
  ~60 ms. Oltre metà dei disegni è fuori dall'inquadratura: ora scartati prima della conversione (scatola dei vertici
  proiettata). Illuminazione: posizione in vista calcolata solo se serve. Crash: chiamata indiretta a 0x00502AA0 non
  tradotta -> aggiunta come seme (work/seeds.txt: 0x1101970, 0x004A5308, 0x00502AA0), 10.141 funzioni.
- Striscia nera in alto ai lati (16:9): riprodotta su PC a 960x544 (PMW2_WIDE=1); il cielo non copre gli angoli col
  fix widescreen. Fantasma mancante nel menu: da capire.
- Dettaglio grafico (setup del PC, "Dettaglio grafico"): il gioco lo legge da settings.cfg, [display] detail
  (0 basso, 1 medio = predefinito), solo se il file esiste. Il runtime lo crea con detail=0 se manca
  (ux0:data/pmw2/settings.cfg); un file già presente non viene toccato. Effetto nei livelli: da misurare.
3. Renderer su un secondo core: il thread del gioco registra ogni fotogramma (disegni con copia dei vertici, degli
   indici e dello stato usato; clear; rilascio texture; flip) e un secondo thread lo esegue mentre il gioco calcola il
   successivo (un fotogramma di ritardo). PC: immagine uguale con e senza thread, 0 errori GL. Disattivabile:
   file ux0:data/pmw2/nothread (Vita) o PMW2_NOTHREAD=1 (PC).
   Prova 12 (Vita): menu a 30 fps fissi (gioco 17 ms, disegno 12 ms sul secondo core), poi crash senza dump
   all'avvio del livello. Causa probabile: il thread di disegno leggeva le texture nella memoria del gioco mentre il
   caricamento le liberava e riusava. Corretto: le texture passano anch'esse come comandi con una copia dei dati;
   il thread di disegno non legge più la memoria del gioco.
   Prova 13 (Vita): crash all'ingresso nel livello (dump: realloc NULL in arena_reserve). Durante il caricamento il
   gioco disegna per secondi senza flip e la lista dei comandi cresceva fino a esaurire la memoria. Corretto: oltre
   8 MB la lista passa subito al thread di disegno (PC: verificato anche con soglia 64 KB, immagine uguale).
   Prova 14 (Vita): "out of memory for a 8194 KB command list" all'ingresso nel livello: il tas C della Vita è di soli
   24 MB (_newlib_heap_size_user). Corretto: due liste fisse da 8 MB in un blocco di memoria proprio
   (host_os_alloc_guest), passate al thread di disegno prima di riempirsi; cache dei suoni in RAM ridotta a 8 MB.
   Prova 15 (Vita): il journal conferma il renderer sul secondo core e il caricamento di Forest 1 e Forest 1A.
   Dopo il fotogramma 2896, il runtime ha registrato la chiamata alla funzione non tradotta `0x0042C9F0`
   e ha chiuso il processo, tornando alla Home senza dump. Indirizzo aggiunto a `tools/pmw2/seeds.txt`.
   Nei campioni finali del livello: circa 10–17 FPS. Al fotogramma 2896: gioco 62,8 ms, renderer 60,7 ms,
   attesa flip/GPU 0,3 ms. RAM e VMEM di picco non misurate.
   Prova 16 (Vita): Forest 1A è proseguito oltre il punto della prova 15. Il runtime si è poi chiuso
   sull'istruzione `notrack call` a `0x011017EE` in patch.dll. Ultimo campione al fotogramma 4265:
   16,2 FPS, gioco 61,6 ms, renderer 54,1 ms, attesa flip/GPU 0,3 ms.
   Riferimento prestazioni in Forest 1A, 30 rapporti tra i fotogrammi 3508 e 4265: mediane di 12,3 FPS,
   78,1 ms per il thread del gioco (di cui 0,05 ms in attesa del renderer), 66,6 ms per il disegno e 0,3 ms
   di attesa flip/GPU. Priorità al profilo del thread di gioco sulla stessa sequenza.

- GPU + x87, journal Vita del 9 dicembre. Forest 1A raggiunto e completato, con ritorno
  alla mappa e ripresa del gioco. Mediane dei 67 rapporti tra i fotogrammi 1348 e 3407:
  15,0 FPS, 66,6 ms per il gioco, 48,6 ms per il renderer, 24,8 ms sui vertici. Tutti i
  disegni illuminati hanno usato il percorso GPU nel journal. Nessun riuso della cache dei
  vertici residenti. Il ritardo dei comandi segnalato non è quantificato dal journal.
- Transizioni della stessa prova: 33,94 s senza un nuovo fotogramma all'ingresso di Forest 1A,
  7,91 s al ritorno alla mappa e 28,49 s prima della ripresa successiva. Il watchdog ha
  registrato attività del gioco durante le attese, seguite dalla ripresa del rendering.

## Verificato solo nel cloud
- Il caricamento di Forest 1 riesce su Linux con l'ottimizzazione x87 della
  routine `0x00593A0D`. In 198 prove ARM in isolamento i risultati coincidono
  e la funzione esegue circa il 25–38% di istruzioni in meno, secondo la
  precisione. La durata del caricamento su Vita resta da misurare.
- Il thread di gioco riusa lo stato Direct3D già registrato senza ricopiarlo se
  coincide. Il renderer legge le posizioni alla sorgente per la visibilità e
  salta la conversione CPU per i disegni nativi GPU e per le mesh scartate.
  Il journal distingue i due costi. Test differenziali e avvio di Forest 1 su
  Linux passati. Tempi su Vita da misurare.
- Build prestazioni, input e caricamenti. Il renderer anticipa il primo blocco di comandi
  quando è libero e riusa le copie valide di vertici e indici nella stessa lista. I campioni
  recenti del pad conservano le pressioni brevi fino al prossimo aggiornamento del gioco.
  Con il renderer parallelo, dopo circa un secondo senza un nuovo fotogramma può comparire
  `CARICAMENTO...`. Il prossimo fotogramma normale prende il suo posto.
- Il decoder DXT `0x00594805` è stato verificato in emulazione ARM, con 4.716 casi identici
  alla versione precedente. In due modalità di precisione esegue circa il 7–9% di istruzioni
  in meno nella singola funzione. Su Linux, Forest 1 si avvia con o senza invio anticipato,
  senza errori GL. I log confermano il riuso di copie all'avvio e la misura per Croce.
  Restano da misurare su Vita FPS, risposta
  dei comandi e durata delle transizioni, e da verificare la commutazione del display.
- Nei blocchi di almeno un secondo tra due fotogrammi, il journal riporta tempo, chiamate e
  byte letti da `ReadFile`. Il tempo aggrega tutti i thread del gioco. Verificato su Linux
  e compilato per ARM. I tempi delle letture su Vita restano da raccogliere.
- I prompt dei tasti frontali utilizzano la grafica PlayStation della copia del gioco. Nel
  tutorial `*X` indica Croce e `*S` indica Quadrato. I test su Linux verificano che il renderer
  carichi la grafica PlayStation e che, in sua assenza, tornino le etichette PC.
- Premere Croce o Cerchio durante la sequenza iniziale chiude il filmato usando il percorso
  del gioco e riprende il caricamento. Il tasto resta consumato fino al rilascio. Il menu
  si apre su Linux con entrambe le pressioni e anche senza input. Bink resta senza decoder.
- Profilazione Linux x86-64 in Forest 1. Due routine di trasformazione 3D hanno raccolto il 21,1%
  dei 573 campioni del thread del gioco. Le build Linux e Vita applicano a queste routine la
  riscrittura x87 di PES5Vita per tenere i risultati intermedi in variabili locali. Il candidato
  ha raggiunto Forest 1 su Linux. In 6.048 casi in emulazione Cortex-A9 gli output coincidono
  considerando equivalenti i NaN con payload o segno diversi. Con buffer distinti e precisione
  x87 singola, le istruzioni eseguite scendono del 29% e del 39% nelle due routine. I tempi
  per fotogramma sulla Vita vanno misurati sul percorso del test 16 in Forest 1A.
- Formato vertici nativo e copia residente GPU, ispirati a PES5Vita e UG1VITA.
  Per i flussi compatibili si saltano conversione di colori, UV e normali e ricomposizione
  del buffer. Le porzioni statiche riutilizzate possono restare in un massimo di 512 KiB
  di CDRAM. Verificati cambi di versione, limiti, fallback e colori BGRA su Mesa.
  Build CPU e GPU compilate per ARM; copertura e prestazioni Vita da misurare.
- Candidato `GPU_VERTICES=1`: illuminazione e trasformazione dei vertici nello shader vitaGL
  per i disegni compatibili con zero o uno stadio texture 2D. Il journal conta disegni e vertici
  inviati al percorso GPU. Mesa ha verificato 384 combinazioni di illuminazione entro un byte
  RGBA rispetto al codice C, più texture, nebbia e test alfa su scene sintetiche. Verificati
  collegamento ARM e VPK. Copertura, fps, RAM e VMEM da misurare su Vita.
- Adattata da UG1VITA la moltiplicazione delle matrici con NEON, attiva con modalità
  floating point compatibile. Lo scarto fuori schermo e l'illuminazione riusano la
  stessa matrice mondo-vista. Verificati output identici per 2.496 prodotti in
  emulazione ARM, 524.288 vertici in test su PC e integrità del VPK candidato.
  Attivazione del ramo NEON, FPS, RAM e VMEM da misurare su Vita.
- Test 17: build Vita con l'ottimizzazione dell'illuminazione CPU e le chiamate indirette corrette.
  Collegamento ARM, integrità VPK e ID `PMW200001` verificati. Funzioni, etichette e riferimenti
  della nuova analisi coincidono con il test 16. Prova e misure sulla Vita ancora da fare.
- Illuminazione CPU ottimizzata: preparazione dei materiali e delle luci in base ai dati effettivamente
  usati, con riuso del vettore di vista tra luci speculari. Output identico bit per bit su 524.288 vertici
  sintetici e tempo della funzione ridotto del 5,5–7,1% nei tre casi misurati sul PC x86-64.
  Il guadagno sul tempo del fotogramma Vita rimane da misurare.
- Build di profilazione opzionale (`PROFILE=1`): produce nel journal ogni 5 secondi le 12 funzioni
  più campionate mentre il thread di gioco risulta in esecuzione. Il rapporto indica l'intervallo
  di fotogrammi e quanti campioni sono stati scartati. Compilazione ARM, collegamento del campionatore,
  integrità VPK e marcature dopo le chiamate verificati. Il test locale copre anche classifica,
  stampa e arresto del campionatore. Raccolta e costo della profilazione da misurare su Vita.
- Build test 16: 14 modifiche widescreen applicate, 10.143 funzioni tradotte, `0x0042C9F0` presente
  nella tabella delle chiamate e nel binario ARM collegato. Integrità VPK e ID `PMW200001` verificati.
- Traduzione delle chiamate e dei salti indiretti con prefisso `notrack`: il test di regressione
  verifica operando e indirizzo di ritorno. Tutte le 13 chiamate osservate in patch.dll sono
  tradotte, inclusa `0x011017EE`. Il superamento del punto di chiusura resta da provare sulla Vita.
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
- Ogg Vorbis nativo (runtime/pmw2/host_pmw2_ogg.c): le 5 funzioni vorbisfile chiamate dal gioco (ov_open, ov_info,
  ov_read, ov_pcm_seek, ov_clear) sostituite da libvorbisfile (VitaSDK su Vita). PC: 1024 file / 72 MB decodificati
  in 1,6 s in totale. Meccanismo generale: runtime/pmw2/overrides.txt + tools/pmw2/apply_overrides.py.
- Diagnostica nel journal: per ogni rapporto, dove cadono i disegni (in vista / fuori / dietro la camera, calcolato
  sulla CPU), errori GL, e ai fotogrammi 30/90/200/400/800/ogni 1800 la percentuale di pixel non neri sullo schermo.
  PC, menu: 97,8% di pixel colorati, 0 errori GL.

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

## Build ottimizzato draw-submission / 60 FPS / DMR / CapUnlocker (solo verifica build, non ancora provato su Vita)
- **Verificato in build (VitaSDK 2026.08.1-1, GCC 15.2.0, vitaGL r1539, `GPU_VERTICES=1`):**
  - 10.143/10.143 funzioni tradotte, 62 blocchi guest ARM + 28 moduli runtime compilati, `pmw2.elf` collegato (`text` 14,0 MB, `bss` 12,0 MB).
  - `pmw2.vpk` (7,5 MB, SHA-256 `c601fed3…5dd81`) supera `check_vpk.py` (0 errori, LiveArea PNG-8, `ATTRIBUTE2=12`) e `check_vpk_contents.py` (OK, 6 voci, nessun asset commerciale o modulo Sony incluso).
  - `PMW2_flat.exe` (3,2 MB, SHA-256 `b1e2e486…a35f7`) spostato fuori dal VPK in `ux0:data/pmw2/PMW2_flat.exe` (con fallback automatico ad `app0:PMW2_flat.exe`).
  - Modifiche applicate: split snapshot `RMaterialTex` (76 B), filtro stati D3D9 usati + guardie di uguaglianza, seriale trasformazioni in `early_visibility`, `MultiplyTransform` NEON, cache uniform GPU, fix collisione `float t` + precisioni shader SGX543MP4+, guardia chunk `0xC000` su `glDrawArrays`, audio NEON con timer `< 1 ms/frame`, framerate sbloccato fino a 60 FPS con V-Sync (+ toggle `cap_30fps`), XBAR a 166 MHz, `sceAppMgrGrowMemory` per DMR 381 MiB e sonda/pinning 4 core `CapUnlocker` (`no_pin_threads`).
- **NON ancora verificato su PS Vita reale:** FPS in Forest 1A / Forest 2, carico per core, attivazione DMR 381 MiB e CapUnlocker 4° core, resa shader, fisica sopra i 30 FPS e costo audio reale.


## Prova su Vita reale (Build 3) e correzione Build 4
- **Verificato su PS Vita reale (`journal.txt`, Build 3):**
  - Frequenze attive: CPU 444 MHz, Bus 222 MHz, GPU 166 MHz, XBAR 166 MHz.
  - CapUnlocker attivo: 4° core (`0x80000`) disponibile; `audio_mix` su Core 3 a `0,38 ms/frame` medi (`peak 29257/32767`, sotto il budget `< 1 ms/frame`).
  - GPU vertex lighting attivo: `1.468` disegni nativi/frame su GPU, `0` illuminati su CPU, frame 400 al `97,1%` non nero (`media 89,107,84`).
  - Menu principale a `20,4–22,8 FPS` (`gioco 43,9 ms`, `renderer 21,5 ms`, `attesa GPU 0,3 ms`); schermate di avvio fino a `59,4 FPS`.
  - DMR `sceAppMgrGrowMemory` non concesso (`0x8080201C`, attivo il fallback 365 MiB `ATTRIBUTE2=12`).
- **Problema diagnosticato su Vita (blocco a `Shell - QUEST ...` e loop audio 1 s):**
  - Il pinning rigido a singolo core (`Core 0 / Core 1 / Core 2`) bloccava i thread interni di vitaGL su Core 0 e schiacciava tutti i thread ausiliari (priorità 159) + `log_writer` (priorità 160, più bassa) su Core 2, impedendo il flush di `journal.txt` e affamando lo streaming Ogg.
  - `sceLibcHeapSize` (4 MiB) + `sceUserMainThreadStackSize` (8 MiB) sprecavano 12 MiB di RAM principale all'avvio, lasciando ~9 MiB liberi al sistema prima della transizione a Quest.
- **Build 4 (compilato e verificato nei gate, da riprovare su Vita reale):**
  - Modalità `safe-4core` predefinita: `game_main`, `render_gl`, `watchdog` e thread del gioco liberi sui Core 0–2 (`0x70000`, come `HEAD`), `audio_mix` dedicato sul 4° core (`0x80000` via CapUnlocker), `log_writer` libero su `0x70000` a priorità `158` per non perdere mai il log. Pinning rigido opzionale solo tramite `ux0:data/pmw2/pin_threads`.
  - Recuperati +12 MiB di RAM principale rimuovendo `sceLibcHeapSize`/`sceUserMainThreadStackSize` superflui; corretto il calcolo VMEM/RAM reale tramite `vglMemFree`.
  - `pmw2.vpk` (`7.825.703` byte, SHA-256 `39201df8…8854`): `check_vpk.py` 0 errori, `check_vpk_contents.py` OK (6 voci).


## Verificato su PS Vita reale — Build 4 (Forest 2 giocabile)
- **Stabilità:** zero freeze, zero crash, zero loop audio su 2.839+ frame (`mmenu` → `Quest Select` → `World Map` → `Forest 2` ×2).
- **Prestazioni reali:** Quest Select `36,4–37,7 FPS`, schermate transizione `57,3–60,4 FPS` (cap 60 FPS V-Sync confermato), World Map `18,8–23,9 FPS`, Forest 2 `14,5–21,3 FPS` (picchi `29,5 FPS`), frame 1800 al `92,5%` non nero, `100%` lighting vertici su GPU (`0` CPU), `renderer 18–37 ms`, attesa GPU `0,3 ms`.
- **Audio & memoria:** `audio_mix` sul 4° core CapUnlocker (`0x80000`) sempre sotto `1 ms/frame` (`0,45–0,73 ms` in gioco, max `0,96 ms`); `peak_ram ~300/365 MiB` (`vgl_free main=55 MiB`), `peak_vmem ~34/112 MiB` (`vgl_free vram=78–83 MiB`).
- **Colli di bottiglia confermati per la Fase 2:** caricamenti da `27–30 s` al 99,9% `[CPU-bound]` sui decoder texture DXT ricompilati (`0x00594805`, `0x00594B04`, `0x00589542`, `0x00589123`, con `ReadFile` a soli `24 ms`); gameplay Forest 2 `[CPU-bound: game code]` (`gioco 46–68 ms`, `attesa renderer 0,0 ms`).

## Build 5 — Caricamenti veloci, 3D NEON globale, barra animata e filmati hardware (verificato su build/test differenziali, da provare su Vita reale)
- **Schermata `LOADING...` animata con barra di attività reale:** usa il framebuffer già allocato (0 RAM extra); la barra dorata e i puntini si muovono solo mentre la CPU e il decoder texture avanzano davvero (e diventano rossi se l'attività si ferma per oltre 4 secondi).
- **Fase 2A (Caricamenti veloci, `host_pmw2_fastload.c`):** 8 funzioni D3DX9 DXT (`0x00593481`..`0x00589542`) riscritte in C/NEON nativo e verificate al 100% in test differenziale contro le funzioni originali tradotte (65.536/65.536 bit-exact su `Decode565`, 2.000/2.000 bit-exact su `EncodeDXT1`, 11.000 blocchi DXT1/3/5 e 60 righe non allineate verificate).
- **Fase 2B (Accelerazione FPS globale su tutti i livelli, `host_pmw2_fastmath.c`):** 3 funzioni 3D condivise da tutto il gioco (`0x005493B0` moltiplicazione matrici 4×4 NEON, `0x005495F0` trasformazione vertici 3D NEON, `0x0055F1A0` cache/espansione vertex buffer) verificate al 100% in test differenziale (20.000 casi matrici/vettori con aliasing + 200 casi bit-exact su tutti i 4 rami di `0x0055F1A0`).
- **Filmati Bink hardware (`SceAvPlayer`, `host_pmw2_bink.c`):** riproduce i filmati convertiti in H.264+AAC da `ux0:data/pmw2/bink/<nome>.mp4` con decoder hardware Vita (memoria PHYCONT dedicata + audio su porta separata); se gli `.mp4` mancano o il modulo fallisce, salta subito il filmato in sicurezza come nella Build 4. Incluso script Windows `convert_bink_to_vita_mp4.bat`.
- **Artefatto Build 5:** `pmw2.vpk` (`7836827` byte, SHA-256 `9e31666261cc6ec46b811598508bf58189c512a2741e252d4cab14a99b997543`), `check_vpk.py` 0 errori, `check_vpk_contents.py` OK (6 voci). **Prestazioni reali su PS Vita ancora da misurare con `journal.txt`.**


## Build 6 — filmati originali, LiveArea e profiler (verificato su Linux e in compilazione, da provare su Vita)
- **Filmati `.bik` senza conversione:** letti dalla cartella `Bink` del gioco con un FFmpeg ridotto ai soli decoder Bink.
  Su Linux, nel gioco vero, `logo`, `nvidia` e `intro` si vedono e si sentono. Fotogrammi identici a FFmpeg di sistema.
  Il tempo di decodifica sulla Vita non è ancora misurato (il journal lo riporta alla fine di ogni filmato).
- **LiveArea:** icona, sfondo e pulsante da SteamGridDB, scaricati in compilazione e mai inclusi nel repository.
- **Profiler (`PROFILE=1`):** 30 funzioni per rapporto e funzioni native riconosciute.
- **Ottimizzazioni del thread di gioco:** sugli stessi fotogrammi di Foresta 2, su Linux, il lavoro del processore scende
  di circa il 30% rispetto alla Build 5 (da 3,29–3,53 a 2,32–2,40 ms). Immagini uguali, salvo arrotondamenti
  invisibili nelle texture. Il guadagno reale in FPS sulla Vita non è ancora misurato.

## Build 7 — renderer (da provare su Vita)
- **Build 6 sulla Vita vera:** nessun crash in 14.246 fotogrammi; Foresta 1A 28,8 FPS (mediana), mappa 20-24 FPS;
  caricamento della mappa da 27 a 5 secondi. Il limite era il disegno, perché mancavano le luci calcolate dalla GPU.
- **Build 7:** luci di nuovo sulla GPU, geometria fissa conservata in memoria video, meno lavoro per ogni oggetto.
  Immagini identiche su Linux; guadagno in FPS sulla Vita da misurare.
