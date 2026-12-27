# Piano: base comune per portare giochi RenderWare su PS Vita

Stato: percorso A avviato, A2 superata in emulazione ([risultati](../rayman/README.md)). Percorso B non iniziato. Verifiche del 27 dicembre 2026.

## In breve

- **Obiettivo:** una base riusabile che, dato l'eseguibile PC di un gioco RenderWare 3.x e un pacchetto specifico del gioco, produca un VPK per Vita.
- **Non obiettivo:** un convertitore automatico. Ogni gioco avrà firme, patch, controlli e prove proprie.
- **Scelta principale:** il gioco e RenderWare vengono ricompilati insieme, poi si sostituiscono con codice ARM nativo solo le funzioni RenderWare che pesano di più. Le strutture in memoria restano quelle originali.
- **Due percorsi**, scelti fra i candidati dell'utente (Cold Fear, Obscure, Rayman 2 Revolution):
  - **A – Rayman 2 Revolution:** port nativo dal codice decompilato. È la via più rapida a un gioco che funziona, ma non passa dalla ricompilazione.
  - **B – Obscure:** gioco pilota della base riusabile descritta in questo documento.
- **Ordine:** prima A, poi B.
- **Primo passo del percorso B:** uno scanner che dica se un `.exe` usa RenderWare, in quale versione e quante funzioni si riconoscono. Decide se il resto del piano ha senso.

## Cosa è stato verificato

| Fatto | Fonte | Conseguenza |
|---|---|---|
| Molti binari RenderWare contengono stringhe come `@@(#)$Id: //RenderWare/RW36Active/...` | `tools/func_id/rw_identifier.py` di xboxrecomp | Versione e moduli si trovano senza simboli, se le stringhe ci sono |
| xboxrecomp (MIT, con parti LGPL) classifica già le funzioni RenderWare per modulo | come sopra | Lo scanner parte da lì, non da zero |
| Le firme a byte valgono solo fra versioni uguali: con versioni diverse ha trovato 1 funzione su 908 | `tools/symbols/rw_port.py` | Serve un database di firme per versione |
| Esistono firme IDA pubbliche per RenderWare, ma solo 3.6.0.3 / VC7 / D3D9, senza licenza dichiarata | [renderware3-flirt](https://github.com/ifarbod/renderware3-flirt) | Utili solo se il pilota usa la stessa versione; origine da chiarire prima di usarle |
| La ricompilazione PC x86 + D3D8 → Vita è già riuscita: Silent Hill 3 dichiara 30 FPS stabili | [matfsouza/sh3vita](https://github.com/matfsouza/sh3vita), GPL-3.0 | Il livello L0 è realistico, anche su un gioco pesante |
| librw (MIT) non supporta i livelli BSP, e `World::render` è commentato come "very wrong" | README e `src/world.cpp` | Non può sostituire tutto RenderWare |
| Alcune strutture di librw differiscono dall'originale: `Texture` ha un campo che "actually not in RW", `Raster` usa interi con la nota "use bytes" | `src/rwobjects.h` | Scambiare gli oggetti fra gioco e librw non è sicuro |
| librw ha un backend OpenGL ES 2.0 con skinning a 64 ossa e matfx | `src/gl/` | Buona base per shader e pipeline |
| Radical separa motore generico e "game pack" legato agli hash dei file | `docs/game-pack.md`, `docs/gate.md` | Modello da copiare per struttura e prove |

### Non ancora verificato

- **`Obscure.exe` contiene le stringhe `$Id` di RenderWare?** Serve l'eseguibile. L'uso di RenderWare risulta da Wikipedia e non è stato controllato sui file; la versione è ignota.
- **Come il port attuale gestisce la memoria del gioco.** Qui il repo contiene solo il README: mancano `tools/`, `STATUS.md` e il codice.
- **Quanto tempo di CPU passa davvero dentro RenderWare.** Senza questa misura il guadagno è un'ipotesi.

## Confronto dei candidati

| | Rayman 2 Revolution | Obscure | Cold Fear |
|---|---|---|---|
| Piattaforma di partenza | Solo PS2 | PC (Steam) | PC (GOG, Steam) o Xbox |
| RenderWare | Sì, 3.04 secondo l'autore della decompilazione | Sì, versione ignota | Sì, versione ignota |
| Codice disponibile | [Decompilazione](https://github.com/got4n/rayman-revolution-decomp) dichiarata al 100% e [port PC](https://github.com/got4n/rayman2-revolution-pc) completo | Solo [formati dei file](https://github.com/Al-Hydra/HydraVision-Obscure-010-Editor-Templates) | [Port Switch](https://github.com/gerisson1996/COLD-FEAR-NX-PORT) da Xbox |
| Peso | Basso: nato per 32 MB di RAM e 30 FPS | Medio: Pentium III 1 GHz, 256 MB | Alto: su Switch scende a 23-26 FPS nelle aree pesanti |
| Protezione | Non rilevante | StarForce nella copia su disco; nessuna indicata per Steam | SafeDisc su disco; GOG senza DRM |
| Port Vita trovati | Nessuno | Nessuno | Nessuno |
| Esito | **Percorso A** | **Percorso B** | Rinviato |

Cold Fear è rinviato per le prestazioni: la CPU della Switch è molto più veloce di quella della Vita e il gioco non regge sempre i 30 FPS nemmeno lì.

## Percorso A: Rayman 2 Revolution

Il port PC compila il codice C del gioco e sostituisce in blocco il driver grafico che chiamava RenderWare. Non serve quindi ricreare RenderWare.

| Parte del port PC | Dimensione | Lavoro per Vita |
|---|---|---|
| `decomp/`, codice del gioco | circa 110.000 righe | Ricompilare per ARM |
| `gli/render_vk.c`, Vulkan | circa 1.900 righe | Riscrivere con vitaGL o GXM |
| Resto di `gli/`, scena e materiali | circa 7.100 righe | In gran parte riusabile, poi ottimizzare |
| `host/`, finestre, input, menu, memoria | circa 11.900 righe | Sostituire le parti PC con quelle Vita |
| `ubisound/`, driver audio | circa 11.000 righe | Ricompilare, uscita su `sceAudioOut` |
| Filmati con FFmpeg | piccola | Convertire in MP4 e usare `sceAvPlayer` |

**Punto tecnico più delicato: gli indirizzi.** I dati del gioco contengono puntatori a 32 bit con gli indirizzi della PS2. Il port PC li tratta come distanze da una base, con passaggi propri su LLVM (`base32.py`, `irfix.py`). La Vita è a 32 bit, quindi le strutture mantengono la dimensione giusta, ma quegli indirizzi non saranno liberi: serve una tecnica simile. I passaggi del port sono scritti per macchine a 64 bit; per ARM ne abbiamo scritto uno più semplice, `rayman/llvm/Guest32.cpp`.

**Licenza.** Nessuno dei due repository dichiara una licenza. Prima di pubblicare un port derivato serve il permesso dell'autore. Il suo README è critico verso l'uso dell'IA: va detto apertamente come si lavora.

### Fasi

1. **A1 – Port PC su Linux.** Compilarlo e avviarlo con la copia dell'utente. *Decisione:* se non parte, il percorso si ferma. **Stato:** compilato; senza il gioco si ferma con un messaggio chiaro, come previsto. Resta da avviarlo con la copia dell'utente.
2. **A2 – Prova ARM.** Un livello di memoria e una decina di file del gioco compilati per Vita, con test sugli indirizzi. *Decisione:* se la tecnica non regge, si valuta la correzione dei puntatori al caricamento. **Stato:** la tecnica regge: 210 file su 210 compilati, 2.432 funzioni verificate su 3.231, nessuna differenza non spiegata. Manca la prova su console.
3. **A3 – Avvio su Vita senza grafica.** Caricamento dei dati e ciclo di gioco, con diario su file.
4. **A4 – Grafica.** Menu, poi primo livello, con shader precompilati.
5. **A5 – Audio, comandi, salvataggi, filmati.**
6. **A6 – Prestazioni.** Obiettivo: 30 FPS stabili, come su PS2, a 444 MHz. Da misurare su console: oggi non c'è alcun dato.

## Percorso B: base RenderWare

Tutto ciò che segue riguarda questo percorso.

## Architettura

```
gioco.exe ──► scanner ──► disassemblaggio ──► C ricompilato ──► ARM
                 │                                 │
                 ▼                                 ▼
        database firme RW  ─────►  sostituzioni native (gioco/versione)
                                                   │
                       runtime comune: Win32 · D3D8/9 · audio · input · video
                                                   │
                                            vitaGL ──► VPK
```

### Livelli di sostituzione

| Livello | Cosa diventa nativo | Rischio | Uso |
|---|---|---|---|
| **L0** | Solo Direct3D, sotto RenderWare | Basso | Sempre, è la base funzionante |
| **L1** | Funzioni isolate: matrici, vettori, skinning, copia dei vertici | Basso | Appena c'è un profilo |
| **L2** | Pipeline di disegno di `RpAtomic`, settori del mondo, Im2D/Im3D | Medio | Dove L1 non basta |
| **L3** | Tutto RenderWare sostituito da librw | Alto | Escluso |

L1 e L2 leggono le strutture originali, quindi evitano i due ostacoli peggiori: la disposizione diversa di librw e il BSP mancante, perché la visita del livello resta quella del gioco. librw serve come fonte di shader, pipeline e lettori di formati.

Ogni sostituzione deve potersi disattivare da configurazione. Così un errore si isola confrontando le due versioni.

### Struttura proposta

```
rwkit/
  scan/        scanner e rapporto
  sigs/        firme per versione (solo hash e maschere, mai codice originale)
  recomp/      adattatore PE + traduttore x86 → C
  runtime/     Win32, D3D8/9, audio, input, file, video
  native/      sostituzioni L1/L2 per versione di RenderWare
  tests/       prove senza dati di gioco
games/<gioco>/
  pack.json    SHA-256 dell'exe, versione RW, sostituzioni attive, controlli, dati VPK
  patches/     correzioni specifiche
```

`rwkit/` nasce in questo repo. Diventerà un repo separato solo quando un secondo gioco lo userà.

## Fasi

Le soglie sono proposte iniziali, da correggere con i primi dati.

### Fase 0 – Basi
- Caricare nel repo il codice del port esistente, senza eseguibili, dati o C generato.
- Registrare versioni e licenze degli strumenti usati.
- Portare le correzioni di xboxrecomp nella versione usata qui. Il progetto `hl2-recomp` elenca errori silenziosi di traduzione validi per qualsiasi gioco: `rep movs` sovrapposti, `bt`/`bts` in memoria, flag di carry, chiamate in coda.

**Fatto quando:** il port si ricompila da un clone pulito più i file dell'utente.

### Fase 1 – Scanner
Dato un `.exe`, e se disponibile la cartella dati, produce un rapporto testuale e JSON con:
- tipo di PE, versione DirectX, eventuale protezione o compressione dell'eseguibile;
- versione di RenderWare dalle stringhe `$Id`;
- conferma dalla versione scritta nei blocchi DFF/TXD, quando gli archivi sono leggibili;
- moduli presenti (core, world, skin, hanim, matfx) e funzioni riconosciute;
- altri componenti: Bink, Miles, FMOD, DirectSound, DirectInput;
- giudizio: *candidato*, *incerto*, *non adatto*, con i motivi.

Limite: un gioco senza stringhe `$Id` può comunque usare RenderWare. In quel caso il risultato è *incerto*, mai *no*.

**Fatto quando:** dà il risultato giusto su almeno 3 giochi RenderWare noti e 3 che non lo usano.

### Fase 2 – Gioco pilota: Obscure (PC)

- **Versione di riferimento:** quella Steam, se in possesso dell'utente. La copia su disco usa StarForce ed è esclusa.
- **Tecnica già provata:** Silent Hill 3 per PC, dello stesso genere e periodo, gira già su Vita per ricompilazione.
- **Punti delicati:** memoria (256 MB richiesti su PC), effetti di luce, nessuna mappa pubblica delle funzioni.

Riserva: *Tony Hawk's Pro Skater 3* (PC). È più leggero e meglio documentato: dati RenderWare 3.1 e oltre 200 indirizzi noti grazie a [PARTYMOD](https://github.com/PARTYMANX/partymod-thps3).

Scartati perché già su Vita: [Worms 3D](https://github.com/Rinnegatamante/worms-3d-vita), [SpongeBob: Battle for Bikini Bottom](https://github.com/Rinnegatamante/bfbb-vita), Tony Hawk's Underground 1 e 2.

**Decisione:** se lo scanner non riconosce il motore in Obscure, o l'eseguibile è cifrato, si passa alla riserva.

### Fase 3 – Pilota a L0
- Prima su Linux a 32 bit, poi su Vita.
- Percorso di prova ripetibile: avvio, menu, primo livello, con input registrato.
- Profilo su Vita reale: tempo in RenderWare, gioco, Direct3D/vitaGL e attesa GPU.

**Decisione:** si passa a L1/L2 solo se RenderWare pesa almeno il 20% del tempo di frame. Sotto quella soglia conviene ottimizzare altrove.

### Fase 4 – Sostituzioni native
Ordine previsto, da adattare al profilo:
1. matrici e vettori con NEON;
2. skinning, su CPU con NEON oppure nello shader;
3. creazione dei vertex buffer, con cache per la geometria statica;
4. disegno diretto di atomic e settori, saltando il Direct3D emulato;
5. Im2D/Im3D raggruppati.

Per ognuna: confronto dei risultati fra versione originale e nativa su dati catturati, confronto delle immagini, misura su console.

**Fatto quando:** il primo livello regge 30 FPS a 444 MHz, senza differenze visive non spiegate.

### Fase 5 – Secondo gioco
Un titolo con la **stessa versione** di RenderWare. È la vera prova che la base sia riusabile.

**Fatto quando:** almeno metà delle sostituzioni native funziona senza modifiche. Solo allora si separa `rwkit` e si aggiungono altre versioni.

## Rischi

| Rischio | Effetto | Contromisura |
|---|---|---|
| Funzioni RenderWare inline o modificate dallo studio | Sostituzioni incomplete | L'originale ricompilato resta sempre disponibile |
| Mancano firme per una versione | Più lavoro manuale | Identificare per stringhe, vicinanza e costanti; salvare le firme trovate |
| Eseguibile protetto (StarForce, SafeDisc) | Analisi impossibile | Lo scanner lo segnala e il gioco viene escluso |
| Errori silenziosi nella traduzione x86 | Bug casuali | Prove per istruzione e confronto con l'originale |
| Memoria insufficiente | Crash o caricamenti | Budget misurato dalla Fase 3, texture ridotte o compresse |
| Precisione x87 diversa da ARM | Fisica o animazioni sbagliate | Prove mirate, doppia precisione solo dove serve |

## Regole legali

- Nel repo non entrano eseguibili, dati, C generato o byte estratti dai giochi.
- Non si usano l'SDK RenderWare trapelato né codice che ne deriva.
- Non si copia codice da re3/reVC: vale solo come riferimento sul fatto che librw può reggere un gioco completo.
- I port di Silent Hill 3 sono GPL-3.0: riusarne codice obbliga a pubblicare il port con la stessa licenza. Studiarne l'approccio no.
- Ogni gioco richiede una copia legittima, controllata tramite SHA-256.
- Le parti LGPL di xboxrecomp (audio APU e GPU NV2A dell'Xbox) non servono per i giochi PC e restano fuori.

## Prossimi passi

1. Eseguire `raytest.vpk` su una Vita: conferma il codice ARM e dà la prima misura di tempo.
2. Avviare il port PC con la copia dell'utente e misurare quanta CPU usa la logica di gioco in un livello pesante. Va fatto prima di A3: se non rientra nei core della Vita, il percorso si ferma.
3. Chiedere all'autore il permesso per un port Vita.
4. Solo dopo, scrivere lo scanner e provarlo su Obscure (percorso B).

## Fonti

[radical](https://github.com/xob0t/radical) · [librw](https://github.com/aap/librw) (`18532c2`) · [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) (`e71693b`) · [hl2-recomp](https://github.com/sp00nznet/hl2-recomp) · [re3](https://github.com/halpz/re3)
