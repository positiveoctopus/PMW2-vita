"""Make the two sprite-list loops of the translated game skip empty lists with a native scan.

Both loops walk 8192 list heads every frame and nearly all of them are empty. The native helper
(pmw2_next_list, runtime/pmw2/host_pmw2_fastmath.c) returns the next used head, or the last one, so the
loops still end by themselves. Idempotent.

usage: skip_empty_lists.py work/c/split
"""
import sys
from pathlib import Path

DECL = "uint32_t pmw2_next_list(uint32_t base, uint32_t offset);"
PATCHES = {
    # function: (label at the top of the loop, code put after it)
    "sub_005661F0": ("loc_005662F0: ;\n",
        "    eax = pmw2_next_list(MEM32(esp + 0x34) == ebx ? 0xE70710u : 0xE78718u, eax); MEM32(esp + 0x2C) = eax;\n"),
    "sub_00566780": ("loc_005668A3: ;\n",
        "    ebp = 0xE68708u + pmw2_next_list(0xE68708u, ebp - 0xE68708u); MEM32(esp + 0x24) = ebp;\n"),
}

done = set()
for part in sorted(Path(sys.argv[1]).glob("part_*.c")):
    text = new = part.read_text()
    for name, (label, code) in PATCHES.items():
        head = f"void {name}(void)\n{{"
        start = new.find(head)
        if start < 0:
            continue
        end = new.index("\n}", start)
        body = new[start:end]
        if body.count(label) != 1:
            raise SystemExit(f"{name}: loop not found")
        if code not in body:
            new = new[:start] + body.replace(label, label + code) + new[end:]
            if DECL not in new:
                at = new.index(head)
                new = new[:at] + DECL + "\n" + new[at:]
        done.add(name)
    if new != text:
        part.write_text(new)
        print("empty lists skipped: " + part.name)
if done != set(PATCHES):
    raise SystemExit("skip_empty_lists: missing " + " ".join(sorted(set(PATCHES) - done)))
