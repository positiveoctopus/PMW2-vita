# Rayman 2 Revolution su PS Vita: prova tecnica

Strumenti per compilare per la Vita il codice C del gioco, partendo da [rayman2-revolution-pc](https://github.com/got4n/rayman2-revolution-pc) di got4n (commit `bb4200c`), e per controllare che calcoli le stesse cose. **Non è ancora un gioco avviabile.**

Qui c'è solo codice nostro. Il port e la decompilazione non dichiarano una licenza: `build.sh` li scarica, ma ciò che produce (compreso il VPK) contiene codice del gioco e non va distribuito.

## Uso

```bash
VITASDK=~/vitasdk rayman/build.sh ~/rayman-work
```

I pacchetti richiesti sono elencati in `build.sh`. Il gioco non serve.

## Come funziona

I dati del gioco contengono indirizzi della PS2. Il plugin LLVM `llvm/Guest32.cpp` li lascia come sono e aggiunge una costante solo quando si accede alla memoria: `reale = PS2 + BASE`, modulo 2³². Il calcolo vale anche per heap e stack, quindi non servono il blocco da 4 GB e il secondo stack usati dal port a 64 bit.

Il plugin limita anche il conteggio degli scorrimenti di bit. PS2 e x86 usano solo i 5 bit bassi, mentre l'ARM dà 0 da 32 in su: `GMT_fn_xTestCollideMaterialTypeOfIdentifier` (collisioni) dava un risultato diverso.

## Risultati del 27 dicembre 2026

| Controllo | Esito |
|---|---|
| File C del gioco compilati per Vita | 210 su 210 (esclusi i 21 del driver grafico PS2, che il port sostituisce) |
| Confronto con il riferimento, 8 giri di dati inventati | 15.359 confronti identici, 0 differenze non spiegate |
| Funzioni verificate almeno una volta | 2.432 su 3.231 |
| Funzioni mai arrivate in fondo in un confronto valido | 799 |
| Dimensione del codice rispetto a puntatori normali | +19% (603 KB contro 505 KB) |
| Caricamento a un indirizzo diverso (`check_relocs.py`) | 10.102 coppie di indirizzi corrette |
| VPK | creato, `check_vpk.py` senza errori |
| Prova su una Vita | **non fatta** |
| Velocità | **non misurata** |

Il riferimento è lo stesso C compilato per MIPS, la famiglia della CPU PS2, con gli indirizzi originali e senza il plugin. Le due versioni girano in qemu. Si confrontano valore restituito, memoria modificata e chiamate verso la piattaforma.

Limiti del confronto:

- I dati sono inventati: le 799 funzioni rimaste si fermano su entrambi i lati perché aspettano strutture sensate. Servono i dati del gioco.
- Il riferimento non riproduce le particolarità della FPU della PS2, e le riparazioni prese dal port (divisioni, cicli) sono comuni ai due lati.
- Sette confronti su 25.848 sono esclusi, con il motivo scritto in `tools/difftest.py`: letture non allineate che MIPS rifiuta, un NaN convertito in intero, un valore che il C non imposta.

## Prova sulla console

`raytest.vpk` esegue 1.888 casi con risultato noto e misura il tempo passato nelle funzioni del gioco. Schermo verde: tutto coincide. Rosso: qualcosa differisce. START per uscire. Il resoconto è in `ux0:data/raytest/report.txt`.

Il tempo misurato dice quanto costano queste funzioni, non quanti FPS farà il gioco.

## File

| File | Contenuto |
|---|---|
| `build.sh` | Tutti i passaggi, da una cartella vuota |
| `llvm/Guest32.cpp` | Il plugin degli indirizzi |
| `tools/arm_build.py` | Compila il C del gioco per ARM, Vita e MIPS |
| `tools/difftest.py`, `difftest_rt.*` | Il confronto |
| `tools/check_relocs.py` | Controlla il caricamento a un altro indirizzo |
| `tools/check_vpk.py`, `vita/sce_sys/` | Da [vita-port-skill](https://github.com/yannis100/vita-port-skill), licenza MIT (`LICENSE.vita-port-skill`) |
| `vita/` | L'app di prova |
