"""
Pile x87 en variables locales : réécrit le C traduit (work/pes5/c/split) pour que les valeurs
de la pile flottante x87 restent dans des variables locales (donc dans les registres du
processeur) au lieu de la mémoire.

Usage :
    python -I tools/pe2xrecomp/x87_regs.py work/pes5/c/split

Pourquoi : le traducteur représente la pile x87 par un tableau de 8 doubles (g_fp_stack) et
un index (g_fp_top) gardés dans le bloc de registres du thread. Chaque fld / fmul / fstp
recalcule l'index, écrit et relit la mémoire : sur ARM, une simple multiplication de
vecteur coûte ainsi une dizaine d'instructions de plus que nécessaire, et GCC ne peut garder
aucune valeur dans un registre (l'index n'est connu qu'à l'exécution).

Principe, à l'intérieur de chaque bloc de base (entre deux étiquettes, appels ou sauts) :
- la profondeur de la pile par rapport au début du bloc est connue à la traduction : fp_top(),
  fp_st1() et g_fp_stack[(g_fp_top + i) & 7] désignent une case fixe, gardée dans l'une des
  variables _x87_0 à _x87_7 (case relative au g_fp_top du début du bloc, modulo 8) ;
- une case lue pour la première fois dans le bloc est chargée depuis g_fp_stack ;
- une valeur dépilée est abandonnée (sur un vrai x87, la case devient vide) ;
- avant une étiquette, un saut, un retour, un appel ou une ligne non reconnue, les cases
  modifiées encore sur la pile sont écrites dans g_fp_stack, puis g_fp_top est mis à jour :
  la mémoire redevient la référence, comme avant la réécriture.
Les lignes que la passe ne sait pas traiter (pile modifiée sous condition, fnsave,
blocs conditionnels sur plusieurs lignes…) restent telles quelles : les macros fp_* d'origine
y travaillent sur la mémoire, mise à jour juste avant.

Les calculs restent les mêmes doubles IEEE, dans le même ordre : seul l'endroit où les
valeurs sont rangées change. Une fonction déjà réécrite est reconnue (_x87_0 déclaré).
"""
import argparse
import pathlib
import re
import sys

FUNC = re.compile(r'^void (sub_[0-9A-F]{8})\(void\)\n\{\n(.*?)^\}', re.S | re.M)
LABEL = re.compile(r'^loc_[0-9A-F]{8}: ;\s*$')
COMMENT = re.compile(r'/\*.*?\*/')
CALL = re.compile(r'\b([A-Za-z_]\w*)\s*\(')
CTRL = re.compile(r'\b(goto|return|break|continue|case|default)\b')
# Jetons de la pile x87, du plus précis au plus général.
TOKEN = re.compile(
    r'fp_push\('
    r'|fp_pop\(\)'
    r'|fp_top\(\)'
    r'|fp_st1\(\)'
    r'|fp_st\((\d+)\)'
    r'|g_fp_stack\[\(g_fp_top \+ (\d+)\) & 7u?\]'
    r'|\(g_fp_top & 7u\)'
    r'|\bg_fp_top\b|\bg_fp_stack\b')
ANY_FP = re.compile(r'\bfp_(push|pop|top|st1|st)\b|\bg_fp_(stack|top)\b')

# Fonctions et macros sans effet sur la pile x87 (mémoire du jeu, indicateurs, maths pures).
PURE = {
    'PUSH32', 'POP32', 'MEM8', 'MEM16', 'MEM32', 'MEMF', 'MEMD', 'SMEM8', 'SMEM16', 'SMEM32',
    'SMEM64', 'XBOX_PTR', 'LO8', 'HI8', 'LO16', 'SET_LO8', 'SET_HI8', 'SET_LO16', 'ZX8', 'ZX16',
    'SX8', 'SX16', 'ROL8', 'RECOMP_FP_PC', 'RECOMP_FCMP', 'RECOMP_FCMP_CC', 'RECOMP_PARITY8',
    'RECOMP_SIGNED', 'RECOMP_FLAG_WIDTH', 'RECOMP_DF_STEP', 'BSWAP32', 'fabs', 'sqrt', 'log2',
    'atan2', 'expm1', 'isfinite', 'memcpy', 'memset', 'recomp_fist', 'recomp_f80_load',
    'recomp_f80_store', 'recomp_frndint', 'recomp_fprem', 'recomp_fscale', 'recomp_x87_sin',
    'recomp_x87_cos', 'recomp_x87_sincos', 'recomp_x87_tan', 'recomp_fp_trig_in_range',
    'recomp_fxam', 'recomp_cvt_si32',
    'fp_push', 'fp_pop', 'fp_top', 'fp_st1', 'fp_st',
    'if', 'for', 'while', 'switch', 'sizeof', 'do',
}
PURE_PREFIX = ('CMP_', 'TEST_', 'MMX_', 'XMM_')


class Unsupported(Exception):
    pass


def is_pure(name):
    return name in PURE or name.startswith(PURE_PREFIX)


def mask_comments(line):
    """Remplace les commentaires par des espaces (mêmes positions)."""
    return COMMENT.sub(lambda m: ' ' * len(m.group(0)), line)


def split_statements(code):
    """Découpe une ligne en instructions (';' hors parenthèses et crochets), séparateurs gardés."""
    parts, depth, start = [], 0, 0
    for i, c in enumerate(code):
        if c in '([':
            depth += 1
        elif c in ')]':
            depth -= 1
        elif c == ';' and depth == 0:
            parts.append(code[start:i + 1])
            start = i + 1
    parts.append(code[start:])
    return parts


def matching_paren(s, open_idx):
    depth = 0
    for i in range(open_idx, len(s)):
        if s[i] == '(':
            depth += 1
        elif s[i] == ')':
            depth -= 1
            if depth == 0:
                return i
    raise Unsupported('parenthèse')


class Block:
    """État de la pile pendant un bloc : décalage o (empilements : o diminue) et cases."""

    def __init__(self):
        self.reset()

    def reset(self):
        self.o = 0
        self.valid = [False] * 8
        self.dirty = [False] * 8

    def active(self):
        return self.o != 0 or any(self.valid)

    def flush(self):
        """Écrit les cases modifiées et le nouvel index ; renvoie le texte C (ou '')."""
        out = [f'g_fp_stack[(g_fp_top + {k}u) & 7u] = _x87_{k};' for k in range(8) if self.dirty[k]]
        if self.o & 7:
            out.append(f'g_fp_top = (g_fp_top + {self.o & 7}u) & 7u;')
        self.reset()
        return ' '.join(out)


def slot_ref(blk, i, write, preloads, cond):
    k = (blk.o + i) & 7
    if (not write or cond) and not blk.valid[k]:
        preloads.append(f'_x87_{k} = g_fp_stack[(g_fp_top + {k}u) & 7u];')
        blk.valid[k] = True
    if write:
        blk.valid[k] = True
        blk.dirty[k] = True
    return f'_x87_{k}'


def rewrite_expr(blk, s, preloads, cond):
    """Réécrit les accès à la pile d'une expression sans fp_push ni fp_pop."""
    tokens = list(TOKEN.finditer(s))
    if not tokens:
        return s
    # Lectures d'abord (préchargements), écritures ensuite : `fp_top() = f(fp_top())` lit
    # la case avant de l'écrire.
    kinds = []
    for t in tokens:
        text = t.group(0)
        if text == 'fp_push(' or text == 'fp_pop()':
            raise Unsupported('empilement dans une expression')
        if text in ('g_fp_top', 'g_fp_stack'):
            raise Unsupported('accès direct à la pile')
        if text == '(g_fp_top & 7u)':
            kinds.append(('top', None))
            continue
        if text == 'fp_top()':
            i = 0
        elif text == 'fp_st1()':
            i = 1
        else:
            i = int(t.group(1) or t.group(2))
        after = s[t.end():].lstrip()
        before = s[:t.start()].rstrip()
        if re.match(r'(\+\+|--|[-+*/%&|^]=|<<=|>>=)', after) or before.endswith(('&', '++', '--')):
            raise Unsupported('affectation composée ou adresse')
        write = after.startswith('=') and not after.startswith('==')
        kinds.append(('slot', (i, write)))
    names = [None] * len(tokens)
    for n, (kind, arg) in enumerate(kinds):
        if kind == 'slot' and not arg[1]:
            names[n] = slot_ref(blk, arg[0], False, preloads, cond)
    for n, (kind, arg) in enumerate(kinds):
        if kind == 'slot' and arg[1]:
            names[n] = slot_ref(blk, arg[0], True, preloads, cond)
        elif kind == 'top':
            names[n] = f'((g_fp_top + {blk.o & 7}u) & 7u)' if blk.o & 7 else '(g_fp_top & 7u)'
    out, last = [], 0
    for t, name in zip(tokens, names):
        out.append(s[last:t.start()])
        out.append(name)
        last = t.end()
    out.append(s[last:])
    return ''.join(out)


def rewrite_statement(blk, st, preloads, cond):
    pushes = st.count('fp_push(')
    pops = st.count('fp_pop()')
    if pushes + pops == 0:
        return rewrite_expr(blk, st, preloads, cond)
    if cond or pushes + pops > 1:
        raise Unsupported('empilement conditionnel ou multiple')
    if pops:
        m = re.fullmatch(r'(\s*\{?\s*)fp_pop\(\)(\s*;?\s*)', st)
        if not m:
            raise Unsupported('fp_pop dans une expression')
        k = blk.o & 7
        blk.valid[k] = False        # valeur dépilée : abandonnée, comme une case x87 vide
        blk.dirty[k] = False
        blk.o += 1
        return f'{m.group(1)}(void)0{m.group(2)}'
    i = st.index('fp_push(')
    j = matching_paren(st, i + len('fp_push'))
    head, arg, tail = st[:i], st[i + len('fp_push('):j], st[j + 1:]
    if head.strip() not in ('', '{') or not re.fullmatch(r'\s*;?\s*', tail):
        raise Unsupported('fp_push dans une expression')
    arg = rewrite_expr(blk, arg, preloads, cond)
    blk.o -= 1
    k = blk.o & 7
    blk.valid[k] = True
    blk.dirty[k] = True
    return f'{head}_x87_{k} = ({arg}){tail}'


def rewrite_line(blk, code, cond):
    """Réécrit une ligne reconnue ; renvoie (préchargements, ligne) ou lève Unsupported."""
    saved = (blk.o, list(blk.valid), list(blk.dirty))
    preloads = []
    try:
        out = ''.join(rewrite_statement(blk, st, preloads, cond) for st in split_statements(code))
    except Unsupported:
        blk.o, blk.valid, blk.dirty = saved
        raise
    return preloads, out


def transform_function(body, stats):
    lines = body.split('\n')
    try:
        decl = lines.index('    #define fp_st1() fp_st(1)')
    except ValueError:
        return None
    if any('_x87_0' in l for l in lines):
        stats['déjà'] += 1
        return None
    out = lines[:decl + 1]
    out.append('    double _x87_0 = 0, _x87_1 = 0, _x87_2 = 0, _x87_3 = 0, _x87_4 = 0, _x87_5 = 0, '
               '_x87_6 = 0, _x87_7 = 0; /* pile x87 en registres (x87_regs.py) */')
    blk = Block()
    blocks = []                     # pile des blocs { } ouverts : True si conditionnel
    rewritten = 0

    def flush(indent):
        text = blk.flush()
        if text:
            out.append(f'{indent}{text} /* x87 : écriture */')
            stats['écritures'] += 1

    for line in lines[decl + 1:]:
        code = mask_comments(line)
        stripped = code.strip()
        indent = line[:len(line) - len(line.lstrip())] or '    '
        opens = code.count('{') - code.count('}')
        in_cond = any(blocks)
        if stripped.startswith('#'):
            if stripped.startswith('#undef fp_push'):
                flush(indent)
            out.append(line)
            continue
        if LABEL.match(line):
            flush('    ')
            out.append(line)
            continue
        calls = [n for n in CALL.findall(code) if not is_pure(n)]
        barrier = in_cond or bool(calls) or bool(CTRL.search(code))
        if opens > 0 and not re.match(r'\s*\{', code):
            barrier = True          # bloc conditionnel ou boucle sur plusieurs lignes
        has_fp = bool(ANY_FP.search(code))
        if has_fp and re.search(r'\b(for|while|do)\b', code):
            barrier = True          # boucle sur une ligne : la profondeur pourrait y varier
        if not barrier and has_fp:
            cond = stripped.startswith('if (') or stripped.startswith('if(')
            try:
                preloads, new = rewrite_line(blk, code, cond)
            except Unsupported:
                barrier = True
                stats['lignes non traitées'] += 1
            else:
                for p in preloads:
                    out.append(f'{indent}{p} /* x87 : lecture */')
                    stats['lectures'] += 1
                # Commentaires d'origine remis à leur place.
                keep = [(m.start(), m.group(0)) for m in COMMENT.finditer(line)]
                tail = ''.join(c for _, c in keep)
                new_line = COMMENT.sub('', new).rstrip()
                out.append(f'{new_line} {tail}'.rstrip() if tail else new_line)
                rewritten += 1
        elif not barrier:
            out.append(line)
        if barrier:
            flush(indent)
            out.append(line)
        # Blocs { } sur plusieurs lignes : un bloc conditionnel est entièrement laissé tel quel.
        if opens > 0:
            blocks.extend([not re.match(r'\s*\{', code) or in_cond] * opens)
        elif opens < 0:
            for _ in range(-opens):
                if blocks:
                    blocks.pop()
            if not any(blocks) and in_cond:
                blk.reset()
    stats['lignes réécrites'] += rewritten
    stats['fonctions'] += 1
    return '\n'.join(out)


def apply(split_dir, only=None):
    stats = {'fonctions': 0, 'déjà': 0, 'lignes réécrites': 0, 'lignes non traitées': 0,
             'lectures': 0, 'écritures': 0}
    for f in sorted(split_dir.glob('part_*.c')):
        text = f.read_text(encoding='utf-8')
        changed = []

        def repl(m):
            if only and m.group(1) not in only:
                return m.group(0)
            new = transform_function(m.group(2), stats)
            if new is None:
                return m.group(0)
            changed.append(m.group(1))
            return f'void {m.group(1)}(void)\n{{\n{new}}}'

        new_text = FUNC.sub(repl, text)
        if changed:
            f.write_text(new_text, encoding='utf-8', newline='\n')
            print(f'  {f.name} : {len(changed)} fonction(s)')
    print(', '.join(f'{k} {v}' for k, v in stats.items()))
    return 0


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Keep translated x87 values in local variables.')
    parser.add_argument('split_dir', type=pathlib.Path)
    parser.add_argument('--only', nargs='+', metavar='FUNCTION', help='Limit the rewrite to these symbols.')
    args = parser.parse_args()
    sys.exit(apply(args.split_dir, set(args.only or ())))
