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

## Verificato e non verificato
- Verificato (`tests/xbox/run.sh`, circa 10 secondi): il nostro programma Xbox viene tradotto e gira su Linux, a 64 bit e
  a 32 bit con la finestra compatta. Tornano calcoli interi, SSE e x87, thread, lettura file, due triangoli disegnati
  dai comandi GPU (rasterizzatore software), registri AC97, USB e audio.
- L'edizione europea di `default.xbe` è riconosciuta; `translate.sh` la traduce (lento: vari minuti).
- **Non verificato**: Spyro avviato, su qualunque macchina; il runtime sulla Vita; le prestazioni.
  L'Xbox ha un Pentium III a 733 MHz, la Vita un Cortex-A9 a 444 MHz.

## Registri dei dispositivi
`mmio_calls.py` riscrive gli accessi ai registri audio e USB nel C tradotto. Trova da solo le funzioni che ne nominano
l'indirizzo. Una funzione che riceve solo il puntatore va elencata in `MMIO_FUNCTIONS`: la build Linux si ferma con
`[FAULT]` e la sua `sub_XXXXXXXX`.

## Grafica sulla Vita: VitaGXM (deciso il 2026-12-27, dopo sola lettura del codice)
[VitaGXM](https://github.com/hypnomalice/VitaGXM) 1.5.1 (commit `4ae7d6b`, MIT) invece di vitaGL, dietro `nv2a_backend.h`:
comandi NV2A e SceGxm sono vicini, non serve emulare OpenGL, e la CPU è il collo di bottiglia atteso.
Contro: ha pochi giorni; se delude si torna a vitaGL cambiando solo quel file. Gli shader derivano dai programmi del
gioco: si compilano sulla console al primo uso (`libshacccg.suprx` necessario) e si salvano; non si distribuiscono.
PMW2 resta su vitaGL.

## Prossimi passi
1. Avviare Spyro su Linux: servono anche gli altri file del disco (`estrai_xbe.py --tutto`).
2. **Prima del renderer Vita**, misurare il costo CPU per fotogramma. Se è troppo per 444 MHz, fermarsi e dirlo.
3. Renderer VitaGXM (su PC è Direct3D 11: 2.521 righe e shader generati).
4. Piattaforma Vita: memoria con kubridge, thread, file, audio, pad; poi il primo VPK.

## Licenze
In questo repository non c'è codice di spyro-aht-pc: viene scaricato in `work/`. Ciò che ne deriverà (renderer, avvio)
resterà GPL-3.0 con i crediti. La patch modifica xboxrecomp e ne segue la licenza. Nessun codice o dato del gioco.
