"""
Lance le traducteur x86 -> C de xboxrecomp sur un exe PC, via l'adaptateur PE.

Usage (Git Bash, après `source /c/Gxming/PS2VITA/env.sh`) :
    python -I tools/pe2xrecomp/run_recomp.py game/PES5.exe work/pes5/disasm [options de tools.recomp]

Exemples :
    ... run_recomp.py game/PES5.exe work/pes5/disasm -f 0x0089E231      # une seule fonction, sur la sortie standard
    ... run_recomp.py game/PES5.exe work/pes5/disasm --all -o work/pes5/c  # tout l'exe

Les options après le dossier de désassemblage sont celles de `py -m tools.recomp`
(voir tools/research/xboxrecomp/tools/recomp/__main__.py).
"""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pe_adapter  # noqa: E402


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    pe_path, disasm_dir, extra = sys.argv[1], sys.argv[2], sys.argv[3:]
    pe_adapter.install(pe_path)

    from tools.recomp import __main__ as recomp_main

    # Le contrôle « données du désassemblage = ce binaire » lit un en-tête XBE : on le saute,
    # l'adaptateur garantissant déjà que tout vient du même PE.
    sys.argv = ["tools.recomp", pe_path, "--disasm-dir", disasm_dir, "--skip-binary-check",
                "--game-name", os.environ.get("GAME_TITLE", "Pac-Man World 2")] + extra
    recomp_main.main()
    return 0


if __name__ == "__main__":
    sys.exit(main())
