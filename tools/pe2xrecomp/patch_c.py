"""
Corrections ciblées du C traduit (work/pes5/c/split), appliquées après chaque traduction.

Usage :
    python -I tools/pe2xrecomp/patch_c.py work/pes5/c/split

Chaque correction remplace une ligne exacte, à l'intérieur d'une étiquette précise (ou du
début de la fonction, avant sa première étiquette) : si le texte attendu n'est pas trouvé
(traducteur modifié…), le script s'arrête au lieu de compiler un jeu différent sans le
dire. Une correction déjà appliquée est reconnue.

Corrections :

1. Rythme des images (sub_00410930, appelée juste avant chaque Present).
   Le jeu compte des tranches de 1/60 s (QueryPerformanceCounter, ou timeGetTime). Avant
   d'afficher une image, il avance son heure cible d'une tranche, puis attend qu'elle arrive.
   Il retient le nombre de tranches écoulées (0xE953CC) : la boucle du jeu (sub_00401BB0)
   saute alors l'affichage d'autant d'images moins une (deux au plus), pour que le match
   garde sa vitesse normale même quand l'appareil est trop lent.
   - En mode « automatique » ([esp+0x24] = 0, menus), une image trop longue fait recaler
     l'heure cible sur l'heure actuelle (0x410AFB), sans attendre.
   - En mode « strict » ([esp+0x24] = 1, matchs), il ajoute des tranches jusqu'à en trouver
     une dans le futur, puis l'attend : une image de 40 ms dure 50 ms. Sur la Vita, cette
     attente coûtait 7 à 10 ms par image affichée, et plafonnait le match à 20 images/s.
   Correction : en mode strict, une fois les tranches demandées passées sans attente (en
   retard), le jeu compte encore les tranches déjà écoulées, mais n'attend plus la suivante :
   l'heure cible reste sur la dernière tranche passée (le retard de moins d'une tranche est
   gardé pour l'image suivante). Le nombre de tranches est donc exact, et le saut d'images
   du jeu garde la vitesse du match. Quand le jeu est en avance (PC), rien ne change.
   (Une première version recalait l'heure cible comme le mode automatique : le jeu affichait
   alors toutes les images, mais le match ralentissait d'autant.)

2. Compteur de tours de la boucle du jeu (sub_00401BB0, un tour = un pas du match, affiché
   ou non) : g_pes5_tours, défini dans runtime/common/host_runtime.c, sert à mesurer la
   vitesse réelle du match (60 tours/s = vitesse normale).
"""
import pathlib
import re
import sys

# Tranche suivante dans le futur, alors que le jeu est en retard (mode strict, tranches
# demandées déjà passées) : condition commune aux deux horloges.
LATE = "MEM32(esp + 0x24) != 0 && (int32_t)MEM32(esp + 0x14) >= (int32_t)MEM32(esp + 0x1C)"

PATCHES = [
    # (fonction, étiquette ou None pour le début de la fonction, ligne d'origine, ligne corrigée)
    ("sub_00410930", None,
     "    int _cf = 0; /* carry flag */",
     "    int _cf = 0; /* carry flag */"
     " uint32_t _sv_t0 = 0, _sv_t1 = 0, _sv_r0 = 0, _sv_r1 = 0; /* (corrigé) heure cible avant la tranche essayée */"),
    # Horloge QueryPerformanceCounter : heure cible [esp+0x28..0x2C], reste de la division esi:ebx.
    ("sub_00410930", "loc_00410A00",
     "    eax = MEM32(0xE953F0);",
     "    _sv_t0 = MEM32(esp + 0x28); _sv_t1 = MEM32(esp + 0x2C); _sv_r0 = esi; _sv_r1 = ebx; /* (corrigé) */"
     " eax = MEM32(0xE953F0);"),
    ("sub_00410930", "loc_00410A58",
     "    edx = MEM32(esp + 0x18);",
     f"    if ({LATE}) {{ MEM32(esp + 0x28) = _sv_t0; MEM32(esp + 0x2C) = _sv_t1; esi = _sv_r0; ebx = _sv_r1;"
     " goto loc_00410B06; } /* (corrigé) en retard : tranches passées comptées, sans attendre la suivante */"
     " edx = MEM32(esp + 0x18);"),
    # Horloge timeGetTime : heure cible esi, reste edi.
    ("sub_00410930", "loc_00410B5F",
     "    edi = edi + 0x3E8;",
     "    _sv_r0 = esi; _sv_t0 = edi; /* (corrigé) */ edi = edi + 0x3E8;"),
    ("sub_00410930", "loc_00410B7A",
     "    edx = MEM32(esp + 0x18);",
     f"    if ({LATE}) {{ esi = _sv_r0; edi = _sv_t0; goto loc_00410BC6; }}"
     " /* (corrigé) en retard : tranches passées comptées, sans attendre la suivante */"
     " edx = MEM32(esp + 0x18);"),
    ("sub_00401BB0", "loc_00401D2F",
     "    PUSH32(esp, 0x00401D42u); RECOMP_ABI_CALL(0x00431D90u, sub_00431D90); /* call 0x00431D90 */",
     "    { extern volatile uint32_t g_pes5_tours; g_pes5_tours++; } /* (ajout) tours de la boucle du jeu */"
     " PUSH32(esp, 0x00401D42u); RECOMP_ABI_CALL(0x00431D90u, sub_00431D90); /* call 0x00431D90 */"),
]

LABEL = re.compile(r"^loc_[0-9A-F]{8}: ;$")


def apply(split_dir: pathlib.Path) -> int:
    files = sorted(split_dir.glob("part_*.c"))
    cache = {}
    done = 0
    for func, label, old, new in PATCHES:
        target = None
        for f in files:
            text = cache.get(f) or f.read_text(encoding="utf-8")
            if re.search(rf"^void {func}\(void\)$", text, re.M):
                target, src = f, text
                break
        if target is None:
            sys.exit(f"correction impossible : {func} introuvable")
        lines = src.split("\n")
        where = label or "début"
        try:
            start = lines.index(f"void {func}(void)")
            if label:
                lab = lines.index(f"{label}: ;", start)
                end = lab + 1
            else:
                lab = end = start + 1
        except ValueError:
            sys.exit(f"correction impossible : {func} / {where} introuvable")
        while end < len(lines) and not LABEL.match(lines[end]) and lines[end] != "}":
            end += 1
        block = lines[lab:end]
        if new in block:
            print(f"  {func} {where} : déjà corrigé")
            cache[target] = src
            continue
        if block.count(old) != 1:
            sys.exit(f"correction impossible : ligne attendue absente dans {func} {where}")
        lines[lab + block.index(old)] = new
        cache[target] = "\n".join(lines)
        print(f"  {func} {where} : corrigé ({target.name})")
        done += 1
    for f, text in cache.items():
        if text != f.read_text(encoding="utf-8"):
            f.write_text(text, encoding="utf-8", newline="\n")
    print(f"{done} correction(s) appliquée(s)")
    return 0


if __name__ == "__main__":
    sys.exit(apply(pathlib.Path(sys.argv[1])))
