# Piano: base comune per portare giochi RenderWare su PS Vita

Stato: proposta, nessun codice scritto. Verifiche del 27 dicembre 2026.

## In breve

- **Obiettivo:** una base riusabile che, dato l'eseguibile PC di un gioco RenderWare 3.x e un pacchetto specifico del gioco, produca un VPK per Vita.
- **Non obiettivo:** un convertitore automatico. Ogni gioco avrà firme, patch, controlli e prove proprie.
- **Scelta principale:** il gioco e RenderWare vengono ricompilati insieme, poi si sostituiscono con codice ARM nativo solo le funzioni RenderWare che pesano di più. Le strutture in memoria restano quelle originali.
- **Gioco pilota:** *Tony Hawk's Pro Skater 3* (PC, 2002), al posto di Pac-Man World 2. Motivi nella Fase 2.
- **Primo passo:** uno scanner che dica se un `.exe` usa RenderWare, in quale versione e quante funzioni si riconoscono. Decide se il resto del piano ha senso.

## Cosa è stato verificato

| Fatto | Fonte | Conseguenza |
|---|---|---|
| Molti binari RenderWare contengono stringhe come `@@(#)$Id: //RenderWare/RW36Active/...` | `tools/func_id/rw_identifier.py` di xboxrecomp | Versione e moduli si trovano senza simboli, se le stringhe ci sono |
| xboxrecomp (MIT, con parti LGPL) classifica già le funzioni RenderWare per modulo | come sopra | Lo scanner parte da lì, non da zero |
| Le firme a byte valgono solo fra versioni uguali: con versioni diverse ha trovato 1 funzione su 908 | `tools/symbols/rw_port.py` | Serve un database di firme per versione |
| Esistono firme IDA pubbliche per RenderWare, ma solo 3.6.0.3 / VC7 / D3D9, senza licenza dichiarata | [renderware3-flirt](https://github.com/ifarbod/renderware3-flirt) | Non coprono il pilota (3.1 / D3D8); origine da chiarire prima di usarle |
| La ricompilazione PC x86 + D3D8 → Vita è già riuscita: Silent Hill 3 dichiara 30 FPS stabili | [matfsouza/sh3vita](https://github.com/matfsouza/sh3vita), GPL-3.0 | Il livello L0 è realistico, anche su un gioco pesante |
| librw (MIT) non supporta i livelli BSP, e `World::render` è commentato come "very wrong" | README e `src/world.cpp` | Non può sostituire tutto RenderWare |
| Alcune strutture di librw differiscono dall'originale: `Texture` ha un campo che "actually not in RW", `Raster` usa interi con la nota "use bytes" | `src/rwobjects.h` | Scambiare gli oggetti fra gioco e librw non è sicuro |
| librw ha un backend OpenGL ES 2.0 con skinning a 64 ossa e matfx | `src/gl/` | Buona base per shader e pipeline |
| Radical separa motore generico e "game pack" legato agli hash dei file | `docs/game-pack.md`, `docs/gate.md` | Modello da copiare per struttura e prove |

### Non ancora verificato

- **`Skate3.exe` contiene le stringhe `$Id` di RenderWare?** Serve l'eseguibile. La versione 3.1 è nota dai file dati, non dal codice.
- **Come il port attuale gestisce la memoria del gioco.** Qui il repo contiene solo il README: mancano `tools/`, `STATUS.md` e il codice.
- **Quanto tempo di CPU passa davvero dentro RenderWare.** Senza questa misura il guadagno è un'ipotesi.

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

### Fase 2 – Gioco pilota: Tony Hawk's Pro Skater 3 (PC)

Perché questo gioco:

- **Motore confermato:** i dati PC sono flussi RenderWare 3.1 (`.bsp`, `.dff`, `.tdx`) e le texture sono native D3D8.
- **Leggero:** le fonti sui requisiti non concordano, ma indicano circa un Pentium II/III e 32-64 MB di RAM.
- **Eseguibile piccolo:** 1.908.736 byte, contro i 3.338.240 di `sh3.exe`, già portato su Vita con la stessa tecnica.
- **Codice già in parte mappato:** [partymod-thps3](https://github.com/PARTYMANX/partymod-thps3) (MIT) usa oltre 200 indirizzi della versione 1.01, comprese alcune funzioni RenderWare. [thug2-thps3-level-converter](https://github.com/CanuckAussieKev/thug2-thps3-level-converter) documenta i formati e altri indirizzi.
- **Nessun port Vita trovato** al 27 dicembre 2026, cercando su GitHub e sul web.

Versione di riferimento: `Skate3.exe` inglese (USA) con patch 1.01. L'SHA-256 va preso dalla copia dell'utente.

Punti delicati:

- Neversoft ha aggiunto dati e funzioni propri ai settori del livello. Le sostituzioni native L2 del mondo saranno in parte specifiche di questo gioco.
- Le texture sono tutte a 32 bit con un solo livello di dettaglio. Vanno compresse e dotate di mipmap in una preparazione su PC.
- Il gioco richiede il disco. La protezione esatta dell'eseguibile va controllata con lo scanner; se è cifrato il pilota si ferma.
- I filmati vanno convertiti, l'online resta escluso.

Alternative scartate:

| Gioco | Motivo |
|---|---|
| Worms 3D | [Port Vita](https://github.com/Rinnegatamante/worms-3d-vita) già pubblicato |
| SpongeBob: Battle for Bikini Bottom | [Port Vita](https://github.com/Rinnegatamante/bfbb-vita) già pubblicato |
| Tony Hawk's Underground 1 e 2 | Port Vita già esistenti |
| Sonic Heroes | Riserva. Molto documentato e un [progetto Vita](https://github.com/ThanicMeme-maker/Heroes-Vita) è solo uno scheletro, ma è più pesante e la comunità lavora soprattutto sulla versione GameCube |
| Pac-Man World 2 | RenderWare non confermato. Il suo port continua a parte |

**Decisione:** se lo scanner non riconosce il motore in `Skate3.exe`, o l'eseguibile è cifrato, si passa a Sonic Heroes.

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

1. Scrivere lo scanner (Fase 1). Non richiede il codice mancante e si prova con PE sintetici.
2. Eseguirlo su `Skate3.exe` 1.01 dalla copia dell'utente.
3. Se è *candidato*, avviare la ricompilazione su Linux (Fase 3).
4. Caricare il codice del port di Pac-Man World 2 (Fase 0), utile come base per `recomp/` e `runtime/`.

## Fonti

[radical](https://github.com/xob0t/radical) · [librw](https://github.com/aap/librw) (`18532c2`) · [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) (`e71693b`) · [hl2-recomp](https://github.com/sp00nznet/hl2-recomp) · [re3](https://github.com/halpz/re3)
