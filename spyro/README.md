# Spyro: A Hero's Tail (Xbox) su PS Vita: inizio del port

Stato: **preparazione**. Non esiste ancora un VPK e il gioco non è mai stato avviato da questo progetto.

## Perché questo gioco
- Esiste già un port PC per ricompilazione statica della versione Xbox:
  [spyro-aht-pc](https://github.com/Starkka15/spyro-aht-pc) (GPL-3.0), con il suo runtime
  [xboxrecomp](https://github.com/Starkka15/xboxrecomp) (MIT, parti LGPL). Usa la stessa famiglia di traduttore di PMW2.
  L'autore dichiara di aver giocato l'apertura e Dragon Village: il resto del gioco è da verificare anche su PC.
- L'alternativa, *Stuart Little 3: Big Photo Adventure*, è uscita solo per PS2: servirebbe un traduttore MIPS e un
  runtime per Emotion Engine, VU e GS, che qui non esistono.

## Che cosa serve dal proprietario
La **propria copia** Xbox del gioco (codice VU-052). Un'immagine `.xiso` o `.iso`, ridotta o completa, va bene.

| Edizione | SHA-1 di `default.xbe` | Lingue |
| --- | --- | --- |
| Europa | `6497fe791466e1f3ec144f48ff2d026c2ce552df` | italiano, inglese, francese, tedesco, spagnolo, olandese |
| USA | `4f1658aac4a644b7b3db3abf31663f38882e9520` | inglese |

```bash
python3 -I spyro/estrai_xbe.py gioco.xiso
```

Scrive `game/spyro/default.xbe` (ignorato da git) e dice quale edizione è. Con `--tutto` estrae anche i dati.
Per la traduzione basta `default.xbe`; per avviare il gioco servono tutti i file.
**Non caricare l'immagine né `default.xbe` in questo repository o in una sua release: è pubblico.**

## Contenuto
- `fetch.sh`: scarica i due progetti in `work/spyro/`, a commit fissati, e applica `patches/`.
- `save_patch.sh`: riscrive `patches/` dopo una modifica in `work/spyro/`.
- `patches/xboxrecomp.patch`: finestra di memoria compatta (`XBOX_COMPACT_WINDOW`), sotto.
- `translate.sh`: da `default.xbe` al C, in `work/spyro/gen` (codice del gioco: mai nel repository).
- `build_linux.sh`, `host/`: programma di prova Linux. `mmio_calls.py`: registri dei dispositivi.
- `letture.py`: quali file del gioco ha letto l'ultima prova.
- `ritaglio.py`: script Windows che ritaglia dagli archivi solo menu e primo livello, e ricostruzione qui.
- `estrai_xbe.py`: estrazione dal disco. Prova: `python3 -I tests/spyro/test_estrai_xbe.py`.
- `../tests/xbox/`: un piccolo programma Xbox nostro (`make_xbe.sh`), per collaudare la catena senza dati di nessuno.

## La memoria su una macchina a 32 bit
Il runtime originale occupa 4 GB di indirizzi: RAM, 28 copie della RAM, una seconda zona da 64 MB per la memoria
contigua, i registri. Sulla Vita non ci sta. La patch elimina i quattro bit alti di ogni indirizzo (`XBOX_FOLD`):

| Indirizzo Xbox | Posizione nella finestra da 256 MB |
| --- | --- |
| `0x00000000`, `0x80000000`, `0xF0000000` | gli stessi 64 MB di RAM, come sulla console |
| `0xFD000000` (GPU) | `0x0D000000` |
| `0xFE800000` (audio, USB) | `0x0E800000` |

Heap e memoria contigua si dividono la stessa RAM (`RECOMP_HEAP_MB`, predefinito 20: da regolare sul gioco).
I registri con un modello dietro (audio, USB) si raggiungono con `xbox_MmioRead`/`xbox_MmioWrite`, invece
che intercettando errori di pagina.

## Verificato e non verificato (2026-12-27)
- `default.xbe` europeo: tradotte 14.023 funzioni su 14.023, 1,5 milioni di righe di C (circa 15 minuti). Compila su Linux a 32 bit.
- **Spyro si avvia su Linux** con la finestra di memoria compatta: crea i salvataggi, inizializza USB, Direct3D e DirectSound,
  pulisce lo schermo, avvia il secondo thread ed entra nel ciclo principale. Con i dati ritagliati
  arriva alla scena del titolo (27/12/2026): personaggi, farfalle e cornice si vedono; sfondo e scritte no, perché mancava la
  seconda parte dei file `.edb` (sta dopo la misura dichiarata dall'indice, fino al file seguente: `ritaglia_spyro2.ps1`).
  I filmati `.xmv` assenti vengono saltati. La lingua è l'italiano (`RECOMP_LANGUAGE=6`).
- Il disegnatore software fa ~1,5 fotogrammi al secondo: `RECOMP_DRAW_EVERY=30` ne disegna uno ogni 30 e fa correre il resto
  (senza disegno il titolo va a ~29 e il ciclo principale aspetta il tempo). `RECOMP_FB_DUMP=<prefisso>` scrive le immagini.
- Memoria all'avvio: 50,9 MB contigui (un blocco da 37) più circa 1 MB di heap. Con `RECOMP_HEAP_MB=2` entra nei 64 MB,
  con meno di 3 MB liberi: da ricontrollare in gioco.
- `tests/xbox/run.sh` (circa 10 secondi): il nostro programma Xbox gira a 64 e 32 bit con i risultati attesi.
- **Non verificato**: uso del menu, livelli, audio, qualunque cosa sulla Vita, prestazioni.

Comandi: `spyro/fetch.sh`, `spyro/translate.sh`, `spyro/build_spyro_linux.sh`, `spyro/run_linux.sh 30`;
`spyro/where_linux.sh` dice dove è fermo il gioco.

## Registri dei dispositivi
`mmio_calls.py` riscrive gli accessi ai registri audio e USB nel C tradotto. Trova da solo le funzioni che ne nominano
l'indirizzo. Una funzione che riceve solo il puntatore va elencata in `MMIO_FUNCTIONS`: la build Linux si ferma con
`[FAULT]` e la sua `sub_XXXXXXXX`.

## Riferimento per la Vita: FIFA Street 2
[fifa-street-2-xbox-vita](https://github.com/vitarchy/fifa-street-2-xbox-vita) (GPL-3.0, commit `6ca08de`; il suo runtime deriva da
[DestroyAllHumans2-Vita](https://github.com/arielxflores/DestroyAllHumans2-Vita), MIT) è un altro gioco Xbox tradotto con
xboxrecomp che gira su Vita. L'autore dichiara 57,7-60 FPS, a **500 MHz** con CapUnlocker. È la base per la parte Vita:
- `vita/ext`: kernel, memoria, thread per Vita. Usa la nostra stessa maschera `& 0x0FFFFFFF`.
- `pc/gpu`: comandi NV2A, vertex program e combiner verso vitaGL, con shader salvati.
- `vita/tools/postgen.py`, registri in `r9`, clang con LTO e profilo: ciò che rende veloce il codice tradotto.
- Da rifare per Spyro: indirizzi, funzioni riscritte a mano (`native.c`, `logic.c`, `d3d.c`), suono, profilo, memoria.
- Il suo VPK contiene il codice tradotto del gioco: qui non si pubblica, si consegna solo al proprietario.

**Grafica: vitaGL con il renderer di quel port**, già provato su Vita. VitaGXM (1.5.1, pochi giorni di vita, solo letto) era la
prima scelta quando il renderer andava scritto da zero; resta l'alternativa se vitaGL risultasse il limite misurato.

## Prossimi passi
1. Dati del disco (`estrai_xbe.py --tutto`), poi arrivare al menu su Linux.
2. Misurare il costo CPU per fotogramma. Se è troppo per la Vita, dirlo prima di proseguire.
3. Portare Spyro sul runtime Vita di FIFA Street 2; primo VPK da provare sulla console.

## Licenze
In questo repository non c'è codice di spyro-aht-pc: viene scaricato in `work/`. Ciò che ne deriverà (renderer, avvio)
resterà GPL-3.0 con i crediti. La patch modifica xboxrecomp e ne segue la licenza. Nessun codice o dato del gioco.
