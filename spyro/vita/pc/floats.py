#!/usr/bin/env python3
"""The busy functions whose floats were on 4 bytes every time: floats.py <log of a CENSUS build> <log with SPYRO_PROF> [how many]
Writes spyro/vita/pgo/floats.txt. Only the busiest: an address off 4 bytes in a place nobody played yet would stop the Vita."""
import os
import re
import sys

census, profile = (open(f, errors='replace').read() for f in sys.argv[1:3])
seen = set(re.findall(r'^\[FLOAT\] seen (sub_[0-9A-F]{8})\b', census, re.M))
bad = set(re.findall(r'^\[FLOAT\] unaligned (sub_[0-9A-F]{8})\b', census, re.M))
samples = re.findall(r'^\[SAMPLE\]\s+(\d+)\s+(sub_[0-9A-F]{8})', profile, re.M)
busy = [name for count, name in sorted(samples, key=lambda s: -int(s[0]))][:int(sys.argv[3]) if len(sys.argv) > 3 else 150]
names = sorted(set(busy) & seen - bad)
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'pgo', 'floats.txt'), 'w') as f:
	f.write(''.join(n + '\n' for n in names))
print(len(names), 'functions;', len(bad), 'touch a float off 4 bytes')
