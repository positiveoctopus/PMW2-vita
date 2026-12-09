"""Instrument translated PMW2 functions for the opt-in Vita sampling build.

The current function is marked on entry and restored after translated calls.
The runtime marks Windows imports through the same per-thread slot.
"""
import pathlib
import re
import shutil
import sys

FUNC = re.compile(r'^void sub_([0-9A-F]{8})(?:_guest)?\(void\)\n\{\n', re.M)
COMMENT = re.compile(r'/\*.*?\*/')


def mark(text):
    out, pos, n = [], 0, 0
    starts = list(FUNC.finditer(text))
    for i, m in enumerate(starts):
        out.append(text[pos:m.end()])
        va = m.group(1)
        out.append(f'    HOST_PROFILE_MARK(0x{va}u);\n')
        end = starts[i + 1].start() if i + 1 < len(starts) else len(text)
        body = text[m.end():end].split('\n')
        for j, line in enumerate(body):
            code = COMMENT.sub('', line).rstrip()
            if ('RECOMP_ABI_CALL(' in code or 'RECOMP_ICALL' in code) and code.endswith((';', '}')):
                body[j] = f'{line} HOST_PROFILE_MARK(0x{va}u);'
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
        new, n = mark(text)
        target = dst / f.name
        if not target.is_file() or target.read_text(encoding="utf-8") != new:
            target.write_text(new, encoding="utf-8", newline="\n")
        total += n
    for f in src.glob('*.json'):
        shutil.copy(f, dst / f.name)
    print(f'{total} fonctions marquées -> {dst}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
