#!/usr/bin/env python3
"""The Vita's code for the Linux test build: postgen.py's output, except that this machine emulates the interrupt
registers' "write a one to clear". From tools/train/gen.py of the FIFA Street 2 port (GPL-3.0); here the functions that
the host replaces stay replaced, as on the Vita.
usage: gen_pc.py <folder with postgen.py> <generated folder> <output folder>"""
import os
import re
import sys

sys.path.insert(0, sys.argv[1])
sys.argv = ["postgen.py"] + sys.argv[2:4]
os.environ.setdefault("NATIVE", "native")  # src/native.c takes the place of what it replaces
import postgen

CLEAR = re.compile(r"if \(!\(MEM32\((\w+) \+ 0x400100\) &= ~(\w+)\)\) MEM32\(\w+ \+ 0x100\) &= ~0x1000u;")
CLEAR_VIDEO = re.compile(r"MEM32\((\w+) \+ 0x600100\) &= ~(\w+); MEM32\(\w+ \+ 0x100\) &= ~0x1000000u;")
vita_spins = postgen.spins


def spins(text):
    text = CLEAR.sub(r"if (!(MEM32(\1 + 0x400100) = \2, 0)) (void)0;", vita_spins(text))
    return CLEAR_VIDEO.sub(r"MEM32(\1 + 0x600100) = \2;", text)


postgen.spins = spins
postgen.main()
