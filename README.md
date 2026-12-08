# PMW2-vita
Pac-Man World 2 PC static recomp targeting Vita hardware.

L'x86 di `PMW2.exe` viene tradotto in C (xboxrecomp + adattatore PE di PES5Vita) e compilato per l'ARM della Vita,
con Windows, Direct3D 9, DirectSound e DirectInput riscritti sopra vitaGL e il sistema della Vita.
Il repository non contiene codice né dati del gioco: tutto ciò che sta in `work/` viene generato dalla propria copia.

Stato: vedi [STATUS.md](STATUS.md). Licenze degli strumenti inclusi: [NOTICE](NOTICE).

## Pipeline attuale
```
python3 -I tools/pe2xrecomp/run_disasm.py game/PMW2.exe work/disasm
python3 -I tools/pmw2/flatten.py game/PMW2.exe game/patch.dll work/PMW2_flat.exe work/disasm/xrefs.json
echo 0x1101970 > work/seeds.txt
python3 -I tools/pe2xrecomp/run_disasm.py work/PMW2_flat.exe work/disasm_flat --seeds work/seeds.txt
python3 -I tools/pe2xrecomp/run_recomp.py work/PMW2_flat.exe work/disasm_flat --all -o work/c
python3 -I tools/pmw2/fix_c.py work/c/recompiled.c
```
