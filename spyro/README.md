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
- Verificato: i file del runtime (kernel, USB, audio, piattaforma) **compilano** a 32 bit su Linux con la patch.
- Verificato prima della patch: 32 dei 43 file di kernel, audio, USB, input e piattaforma compilano per ARM/Vita. Gli
  altri 11: `__int128` (3, corretto dalla patch), `mmap` (2), `tm_gmtoff` (1), un percorso di include (1), SDL o Windows (4).
- **Non verificato**: la patch non è mai stata eseguita. La traduzione del programma di prova non è stata fatta.
- Scritto da leggere come ipotesi: le prestazioni. L'Xbox ha un Pentium III a 733 MHz, la Vita un Cortex-A9 a 444 MHz.

## Prossimi passi
1. Tradurre il programma di prova ed eseguirlo su Linux, a 64 bit e con la finestra compatta. Atteso: `work/xbox_demo/expected.txt`.
2. Riscrivere gli accessi ai registri `0xFE8…`/`0xFEC…`/`0xFED…` nel C tradotto come chiamate `xbox_Mmio*`.
3. Tradurre `default.xbe` e avviarlo su Linux fino al menu.
4. **Prima di scrivere il renderer Vita**, misurare il costo CPU per fotogramma del codice tradotto. Se è troppo
   alto per 444 MHz, fermarsi e dirlo.
5. Renderer: riscrivere per vitaGL l'interfaccia `nv2a_backend.h` (su PC è Direct3D 11: 2.521 righe e shader generati).
6. Piattaforma Vita: `mmap` con kubridge, thread, file, audio, pad; poi il primo VPK.

## Licenze
In questo repository non c'è codice di spyro-aht-pc: viene scaricato in `work/`. Ciò che ne deriverà (renderer, avvio)
resterà GPL-3.0 con i crediti. La patch modifica xboxrecomp e ne segue la licenza. Nessun codice o dato del gioco.
