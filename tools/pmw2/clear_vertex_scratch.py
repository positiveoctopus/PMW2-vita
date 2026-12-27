"""Use a native zero fill for the vertex workspace in two profiled routines."""

import argparse
import re
from pathlib import Path


TARGETS = {"0055F690", "00560540"}
FUNCTION = re.compile(r"^void sub_([0-9A-F]{8})(?:_guest)?\(void\)\n\{.*?^\}", re.M | re.S)
STORE = "    { uint32_t _i; int32_t _st = RECOMP_DF_STEP(4); for (_i = 0; _i < ecx; _i++) MEM32(edi + _i*_st) = eax; edi += ecx * _st; }"
FAST_STORE = """    /* Vertex workspace: use the host's bulk zero fill for a forward, non-wrapping REP STOSD. */
    if (!g_df && eax == 0 && ecx && ecx <= (UINT32_MAX - edi) / 4u) {
        uint32_t bytes = ecx * 4u;
        memset((void *)XBOX_PTR(edi), 0, bytes);
        edi += bytes;
    } else {
    """ + STORE + "\n    }"


def rewrite(match):
    function = match[0]
    if match[1] not in TARGETS or FAST_STORE in function:
        return function
    if function.count(STORE) != 1:
        raise ValueError(f"Unexpected vertex workspace store in sub_{match[1]}")
    return function.replace(STORE, FAST_STORE)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    directory = parser.parse_args().directory
    for part in sorted(directory.glob("part_*.c")):
        text = part.read_text()
        if not any(f"void sub_{address}{suffix}(void)\n" in text
                   for address in TARGETS for suffix in ("", "_guest")):
            continue
        result = FUNCTION.sub(rewrite, text)
        if result != text:
            part.write_text(result)
            print(f"Native vertex workspace zero fill: {part.name}")


if __name__ == "__main__":
    main()
