"""Start the port of another PC game: scans the user's exe and writes its pack in games/<id>/.

usage: python3 -I tools/port/new_game.py <id> <exe> --title "Name of the Game" --title-id ABCD00001 [--force]

The pack holds no game data: the exe's SHA-256, settings, addresses found while testing and our own C code. The
game's files go in game/<id>/, which git ignores.
"""
import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack  # noqa: E402
import scan  # noqa: E402

GAME_C = '''/* {title}: Windows functions and game functions written for this game only.
 *
 * host_port_game_shims: imports the shared runtime lacks, by name (middleware, unusual Windows calls).
 * An import nobody implements stops the game with its name in the log, when it is called.
 *
 * A translated function can also be replaced: list its address in overrides.txt and define it here as
 *     void sub_00401000(void) {{ ... }}      (the original stays callable as sub_00401000_guest)
 * Arguments are read with ARG(n); return with STDCALL_RET(count, value) or CDECL_RET(value). */
#include "host_port.h"
{stubs}
const HostShim host_port_game_shims[] = {{
{table}    {{"", NULL}},
}};
const size_t host_port_game_shim_count = sizeof host_port_game_shims / sizeof host_port_game_shims[0];
'''


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("id")
    ap.add_argument("exe", type=Path)
    ap.add_argument("--title", required=True)
    ap.add_argument("--title-id", required=True)
    ap.add_argument("--force", action="store_true", help="also when the scanner says the exe is not suitable")
    a = ap.parse_args()
    if not re.fullmatch(r"[a-z0-9_]{2,24}", a.id):
        raise SystemExit("id: solo minuscole, cifre e _")
    folder = pack.ROOT / "games" / a.id
    if (folder / "pack.json").exists():
        raise SystemExit(f"games/{a.id} esiste già")
    r = scan.scan(a.exe)
    scan.show(r)
    if r["type"] != "Windows PE":
        raise SystemExit("\nQuesta catena parte solo da un exe Windows x86.")
    if r["verdict"] == scan.NO and not a.force:
        raise SystemExit("\nNon creato: l'eseguibile non è adatto (--force per insistere).")
    p = {
        "id": a.id, "title": a.title, "title_id": a.title_id, "exe": a.exe.name, "sha256": r["sha256"],
        "renderer": r["renderer"] if r["renderer"] in ("d3d8", "d3d9") else "d3d9",
        "heap_mb": 96, "vmem_mb": 16, "windows_dir": f"C:\\Games\\{a.id}", "pad_device": False, "mouse_speed": 0,
        "keys": {"up": "UP", "down": "DOWN", "left": "LEFT", "right": "RIGHT", "ls_up": "UP", "ls_down": "DOWN",
                 "ls_left": "LEFT", "ls_right": "RIGHT", "cross": "ENTER", "circle": "ESC", "start": "ESC",
                 "square": "SPACE", "triangle": "LSHIFT", "select": "TAB"},
    }
    folder.mkdir(parents=True)
    (folder / "pack.json").write_text(json.dumps(p, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    (folder / "game.c").write_text(GAME_C.format(title=a.title.replace("*/", ""), stubs="", table=""), encoding="utf-8")
    (folder / "seeds.txt").write_text("# Entry points the analysis missed (seeds_observed.txt of a run), one address per line\n")
    (folder / "overrides.txt").write_text("# Translated functions replaced by C code in game.c, one address per line\n")
    pack.load(a.id)
    print(f"\nCreato games/{a.id}/. Copiare i file del gioco in game/{a.id}/, poi:\n"
          f"  python3 tools/port/build.py {a.id} linux")
    return 0


if __name__ == "__main__":
    sys.exit(main())
