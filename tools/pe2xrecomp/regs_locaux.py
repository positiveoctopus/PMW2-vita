"""
Registres x86 en variables locales : réécrit le C traduit (work/pes5/c/split) pour que chaque
fonction travaille sur des copies locales de esp et eax (voir REGS plus bas).

Usage :
    python -I tools/pe2xrecomp/regs_locaux.py work/pes5/c/split

Pourquoi : dans le C traduit, eax, esp… sont des variables globales (sur la Vita, des cases
du bloc pointé par r10 ; sur PC, des variables propres au thread). GCC ne sait pas reporter
leur écriture d'un bloc de base à l'autre : chaque affectation de registre devient une
écriture en mémoire. Sur ARM, 8 % des instructions du code traduit écrivaient dans ce bloc
et 5 % le relisaient.

Principe :
- à l'entrée de la fonction, _r_eax… reçoivent les valeurs des registres globaux ; dans les
  lignes ordinaires, eax… deviennent _r_eax… (GCC les place dans les registres ARM) ;
- une ligne qui appelle une fonction (directe, indirecte, couche hôte, fonction non reconnue
  comme pure), qui retourne ou qui nomme un registre global travaille sur les registres
  globaux : les copies y sont écrites juste avant (les écritures inutiles, valeur
  inchangée depuis la dernière relecture, sont supprimées par GCC) et relues juste après ;
- un goto dans une telle ligne relit les copies avant de sauter.
Les fonctions où une instruction tient sur plusieurs lignes sans accolades (if suivi d'une
ligne seule…) restent telles quelles. Une fonction déjà réécrite est reconnue (_r_eax).
"""
import os
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).parent))
from x87_regs import CALL, COMMENT, FUNC, is_pure  # noqa: E402

ALL = ('eax', 'ecx', 'edx', 'ebx', 'esi', 'edi', 'esp')
# Registres gardés en variables locales : esp et eax seulement. Mesuré sur 5 lots (code ARM,
# fonctions chaudes du match) : esp et eax : -2,8 % d'instructions et -27 % de débordements
# sur la pile ARM ; 4 registres : +5 % d'instructions ; les 7 : +17 % (GCC manque de
# registres ARM, r9 et r10 étant réservés, et relit les 7 après chaque appel).
# Essais : X86_REGS_LOCAUX="esp" ou "eax ecx edx ebx esi edi esp"…
REGS = tuple(os.environ.get('X86_REGS_LOCAUX', 'esp eax').split())
REG = re.compile(r'\b(' + '|'.join(REGS) + r')\b')
# Une ligne qui nomme un registre global, gardé en local ou non, travaille sur les globaux.
GREG = re.compile(r'\bg_(' + '|'.join(REGS) + r')\b')
SYNC_OUT = ' '.join(f'g_{r} = _r_{r};' for r in REGS)
SYNC_IN = ' '.join(f'_r_{r} = g_{r};' for r in REGS)
DECL = ' '.join(f'__typeof__(g_{r}) _r_{r} = g_{r};' for r in REGS)


def split_code(line):
    """Morceaux (texte, est_un_commentaire) d'une ligne."""
    parts, last = [], 0
    for m in COMMENT.finditer(line):
        parts.append((line[last:m.start()], False))
        parts.append((m.group(0), True))
        last = m.end()
    parts.append((line[last:], False))
    return parts


def rename(line, prefix):
    return ''.join(t if com else REG.sub(lambda m: prefix + m.group(1), t) for t, com in split_code(line))


def code_of(line):
    return COMMENT.sub(' ', line)


def transform_function(body, stats):
    lines = body.split('\n')
    if any('_r_eax' in l for l in lines):
        stats['déjà'] += 1
        return None
    # Instruction sur plusieurs lignes sans accolades : fonction laissée telle quelle.
    for l in lines:
        c = code_of(l).strip()
        if not c or c.startswith('#') or c.endswith('\\'):
            continue
        if re.match(r'(if|else|for|while)\b', c) and not c.endswith((';', '{', '}')):
            stats['fonctions laissées'] += 1
            return None
    out = [f'    {DECL} /* registres x86 en variables locales (regs_locaux.py) */']
    in_define = False
    for l in lines:
        c = code_of(l)
        s = c.strip()
        if in_define or s.startswith('#'):
            in_define = s.endswith('\\')
            out.append(l)
            continue
        if not REG.search(c) and not GREG.search(c) and not re.search(r'\breturn\b', c) \
                and all(is_pure(n) for n in CALL.findall(c)):
            out.append(l)
            continue
        barrier = (bool(GREG.search(c)) or bool(re.search(r'\breturn\b', c))
                   or not all(is_pure(n) for n in CALL.findall(c)))
        if not barrier:
            out.append(rename(l, '_r_'))
            stats['lignes locales'] += 1
            continue
        # Ligne sur les registres globaux, entre écriture et relecture des copies.
        indent = l[:len(l) - len(l.lstrip())] or '    '
        new = rename(l, 'g_')
        new = ''.join(t if com else re.sub(r'\bgoto (loc_[0-9A-F]{8});', rf'{{ {SYNC_IN} goto \1; }}', t)
                      for t, com in split_code(new))
        out.append(f'{indent}{SYNC_OUT} /* registres : écriture */')
        out.append(new)
        out.append(f'{indent}{SYNC_IN} /* registres : relecture */')
        stats['lignes globales'] += 1
    # Fin de fonction atteinte sans return (le texte traduit tombe sur l'accolade finale).
    if out and out[-1] == '':
        out.pop()
    out.append(f'    {SYNC_OUT} /* registres : écriture (fin de fonction) */')
    out.append('')
    stats['fonctions'] += 1
    return '\n'.join(out)


def apply(split_dir):
    stats = {'fonctions': 0, 'déjà': 0, 'fonctions laissées': 0, 'lignes locales': 0, 'lignes globales': 0}
    for f in sorted(split_dir.glob('part_*.c')):
        text = f.read_text(encoding='utf-8')
        changed = [0]

        def repl(m):
            new = transform_function(m.group(2), stats)
            if new is None:
                return m.group(0)
            changed[0] += 1
            return f'void {m.group(1)}(void)\n{{\n{new}}}'

        new_text = FUNC.sub(repl, text)
        if changed[0]:
            f.write_text(new_text, encoding='utf-8', newline='\n')
            print(f'  {f.name} : {changed[0]} fonction(s)', flush=True)
    print(', '.join(f'{k} {v}' for k, v in stats.items()))
    return 0


if __name__ == '__main__':
    sys.exit(apply(pathlib.Path(sys.argv[1])))
