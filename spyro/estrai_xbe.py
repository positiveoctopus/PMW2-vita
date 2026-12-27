"""Prende default.xbe (o tutti i file) da un'immagine Xbox .xiso/.iso e riconosce l'edizione di Spyro: A Hero's Tail.

uso: python3 -I spyro/estrai_xbe.py <gioco.xiso> [cartella]          solo default.xbe (predefinito: game/spyro)
     python3 -I spyro/estrai_xbe.py <gioco.xiso> [cartella] --tutto  tutti i file del disco
    python3 -I spyro/estrai_xbe.py <gioco.xiso> --elenco            solo nomi e dimensioni, non estrae niente

Serve solo Python 3. L'immagine viene letta, mai modificata. Uscita: 0 edizione nota, 2 sconosciuta, 1 errore.
"""
import hashlib
import struct
import sys
from pathlib import Path

MAGIC = b"MICROSOFT*XBOX*MEDIA"
PARTITIONS = (0, 0x18300000)          # xiso ridotto, disco Xbox completo
EDITIONS = {                          # SHA-1 di default.xbe, da spyro-aht-pc/src/edition.h
    "4f1658aac4a644b7b3db3abf31663f38882e9520": "USA (solo inglese)",
    "6497fe791466e1f3ec144f48ff2d026c2ce552df": "Europa (con italiano)",
}


def read(f, at, n):
    f.seek(at)
    data = f.read(n)
    if len(data) != n:
        raise SystemExit("immagine troncata")
    return data


def files(f, base, sector, size, prefix=""):
    """(percorso, posizione, dimensione) di ogni file; ogni cartella del disco è un albero binario."""
    if not size:
        return
    table, todo, seen = read(f, base + sector * 2048, size), [0], set()
    while todo:
        at = todo.pop()
        if at in seen or at + 14 > size:
            continue
        seen.add(at)
        left, right, sec, length, attr, n = struct.unpack_from("<HHIIBB", table, at)
        if left == 0xFFFF:
            continue
        todo += [x * 4 for x in (left, right) if x]
        name = table[at + 14:at + 14 + n].decode("latin-1")
        if not name or name in (".", "..") or "/" in name or "\\" in name:
            raise SystemExit("nome di file non valido nell'immagine")
        if attr & 0x10:
            yield from files(f, base, sec, length, prefix + name + "/")
        else:
            yield prefix + name, base + sec * 2048, length


def main(argv):
    everything = "--tutto" in argv
    only_list = "--elenco" in argv
    argv = [a for a in argv if a not in ("--tutto", "--elenco")]
    if not 1 <= len(argv) <= 2:
        raise SystemExit(__doc__)
    out = Path(argv[1] if len(argv) == 2 else "game/spyro")
    with open(argv[0], "rb") as f:
        for base in PARTITIONS:
            f.seek(base + 0x10000)
            head = f.read(28)
            if head[:20] == MAGIC and len(head) == 28:
                break
        else:
            raise SystemExit("non è un'immagine di un disco Xbox")
        listing = list(files(f, base, *struct.unpack_from("<II", head, 20)))
        if only_list:
            for name, _, size in listing:
                print(f"{size:>12,}  {name}")
            print(f"{sum(x[2] for x in listing):>12,}  totale")
            return 0
        xbe = next((x for x in listing if x[0].lower() == "default.xbe"), None)
        if not xbe:
            raise SystemExit("default.xbe non trovato")
        for name, at, size in listing if everything else [xbe]:
            path = out / name
            path.parent.mkdir(parents=True, exist_ok=True)
            f.seek(at)
            with open(path, "wb") as g:
                while size:
                    data = f.read(min(size, 1 << 20))
                    if not data:
                        raise SystemExit("immagine troncata")
                    g.write(data)
                    size -= len(data)
    path = out / xbe[0]
    sha = hashlib.sha1(path.read_bytes()).hexdigest()
    print(f"{path}: {xbe[2]} byte, SHA-1 {sha}")
    print("Edizione:", EDITIONS.get(sha, "sconosciuta (non è una delle due che il port conosce)"))
    return 0 if sha in EDITIONS else 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
