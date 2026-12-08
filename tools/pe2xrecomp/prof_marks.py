"""
Marques de profil : copie le C traduit en ajoutant, pour le profileur de la Vita, l'adresse
de la fonction en cours dans le bloc de registres du thread (case 376 du bloc pointé par r10,
libre : voir runtime/vita/gen_recomp_cpu.py).

Usage :
    python -I tools/pe2xrecomp/prof_marks.py work/pes5/c/split work/pes5/c/split_profil

- à l'entrée de chaque fonction : PROF_ENTER(adresse) ;
- après chaque appel (direct ou indirect), la fonction se remarque : le temps passé après
  le retour lui revient. Le temps des fonctions de la couche hôte (Direct3D, fichiers…)
  appelées par un appel indirect est marqué par recomp_lookup_kernel (adresse 0xFE……).
Le thread d'échantillonnage (runtime/vita/host_profile_vita.c, compilé avec PES5_PROFIL)
lit cette case pour le thread du jeu. Coût : une écriture par entrée et par retour d'appel.
La version normale du jeu n'est pas concernée (copie à part, construite par
PROFIL=1 bash runtime/vita/build_vita.sh).
"""
import pathlib
import re
import shutil
import sys

FUNC = re.compile(r'^void sub_([0-9A-F]{8})\(void\)\n\{\n', re.M)
COMMENT = re.compile(r'/\*.*?\*/')
DEFINE = ('#define PROF_ENTER(va) (*(volatile uint32_t *)(recomp_cpu_base + 376) = (va))'
          ' /* marques de profil (prof_marks.py) */\n')


def mark(text):
    out, pos, n = [], 0, 0
    starts = list(FUNC.finditer(text))
    for i, m in enumerate(starts):
        out.append(text[pos:m.end()])
        va = m.group(1)
        out.append(f'    PROF_ENTER(0x{va}u);\n')
        end = starts[i + 1].start() if i + 1 < len(starts) else len(text)
        body = text[m.end():end].split('\n')
        for j, line in enumerate(body):
            code = COMMENT.sub('', line).rstrip()
            if ('RECOMP_ABI_CALL(' in code or 'RECOMP_ICALL' in code) and code.endswith((';', '}')):
                body[j] = f'{line} PROF_ENTER(0x{va}u);'
        out.append('\n'.join(body))
        pos = end
        n += 1
    out.append(text[pos:])
    return ''.join(out), n


def main(src, dst):
    src, dst = pathlib.Path(src), pathlib.Path(dst)
    dst.mkdir(parents=True, exist_ok=True)
    total = 0
    for f in sorted(src.glob('part_*.c')):
        text = f.read_text(encoding='utf-8')
        inc = '#include "recomp_types.h"\n'
        if inc not in text:
            sys.exit(f'{f.name} : en-tête inattendu')
        text = text.replace(inc, inc + DEFINE, 1)
        new, n = mark(text)
        (dst / f.name).write_text(new, encoding='utf-8', newline='\n')
        total += n
    for f in src.glob('*.json'):
        shutil.copy(f, dst / f.name)
    print(f'{total} fonctions marquées -> {dst}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
