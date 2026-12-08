#!/usr/bin/env bash
# Relance toute la chaîne de traduction de PES5.exe puis reconstruit pes5_pc.exe :
# désassemblage (avec les points d'entrée observés) -> traduction -> découpage -> tables -> compilation.
# Durée : ~15 min. Usage (racine du projet, Git Bash) : bash tools/pe2xrecomp/rebuild_all.sh
# SKIP_DISASM=1 : réutilise le désassemblage existant (~6 min), utile quand seul le traducteur change.
set -euo pipefail
cd "$(dirname "$0")/../.."
PY="tools/venv/Scripts/python.exe -I"
W=work/pes5
mkdir -p $W

# Points d'entrée observés : la liste versionnée (tools/pe2xrecomp/seeds_observed.txt), plus
# les adresses que le runtime PC a notées depuis dans work/pes5/seeds_observed.txt.
SEEDS=$W/seeds_tous.txt
{ cat tools/pe2xrecomp/seeds_observed.txt; [ -f $W/seeds_observed.txt ] && cat $W/seeds_observed.txt || true; } \
  | tr -d '\r' | sed -e '/^#/d' -e '/^[[:space:]]*$/d' | tr 'a-f' 'A-F' | sed 's/^0X/0x/' | sort -u > $SEEDS

if [ "${SKIP_DISASM:-0}" = "1" ]; then
  echo "== 1/5 Désassemblage : sauté (SKIP_DISASM=1, sortie existante réutilisée) =="
else
  echo "== 1/5 Désassemblage =="
  $PY tools/pe2xrecomp/run_disasm.py game/PES5.exe $W/disasm --seeds $SEEDS > $W/disasm.log 2>&1
  tail -3 $W/disasm.log
fi

echo "== 2/5 Traduction en C =="
rm -rf $W/c && mkdir -p $W/c
$PY tools/pe2xrecomp/run_recomp.py game/PES5.exe $W/disasm --all -o $W/c > $W/recomp_all.log 2>&1
grep -E 'functions \(|Translation Complete' $W/recomp_all.log | tail -2

echo "== 3/5 Découpage =="
$PY tools/pe2xrecomp/split_c.py $W/c/recompiled.c $W/c/split 4
$PY tools/pe2xrecomp/patch_c.py $W/c/split
# Pile x87 en variables locales (registres) ; vérifiable avec test_x87_regs.py sur une copie
# du C d'avant cette étape.
$PY tools/pe2xrecomp/x87_regs.py $W/c/split
# Registres x86 en variables locales de chaque fonction (même vérification).
$PY tools/pe2xrecomp/regs_locaux.py $W/c/split

echo "== 4/5 Tables =="
$PY tools/pe2xrecomp/gen_tables.py $W/c/split $W/gen

echo "== 5/5 Compilation =="
rm -f $W/obj32/part_*.o
REBUILD_GUEST=1 bash runtime/pc/build_pc.sh
