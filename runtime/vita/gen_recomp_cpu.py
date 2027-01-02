"""Prépare pour la Vita une copie de recomp_types.h où l'état du processeur x86 ne passe
plus par des variables __thread, et les réglages propres au code traduit.

Sur la Vita, une variable __thread coûte un appel de fonction par accès (emutls). Or
le code traduit lit et écrit sans cesse eax, esp, etc. Ici :
  - r10 pointe sur un bloc propre à chaque thread, qui contient tous ces registres :
    g_eax devient *(unsigned long *)(recomp_cpu_base + décalage), soit une seule instruction ;
  - r9 contient l'adresse de la mémoire du jeu : MEM32(a) devient ldr rd, [r9, ra].

Les registres sont déclarés « unsigned long » et « long », et non uint32_t et int comme
la mémoire du jeu : le code traduit étant compilé avec -fstrict-aliasing, GCC sait qu'une
écriture en mémoire du jeu ne les modifie pas et peut les garder dans de vrais registres
entre deux appels, au lieu de les relire après chaque accès.

guest_attrs.h, inclus de force dans le code traduit seulement :
  - place les fonctions de runtime/vita/hot_functions.txt (les plus utilisées en match,
    d'après le profileur) côte à côte dans .text.hot ;
  - redirige celles de NATIVE vers les versions écrites à la main (host_native.c). La
    version traduite reste compilée, en symbole faible.

Le modèle d'origine n'est pas modifié (tools/research/ reste tel quel). La version PC
continue à l'utiliser directement.

Usage : gen_recomp_cpu.py <recomp_types.h d'origine> <dossier de sortie>"""
import pathlib
import re
import sys

SIZES = {"uint32_t": 4, "int": 4, "uint16_t": 2, "double": 8, "RecompXmm": 16, "RecompMmx": 8}
REG_TYPE = {"uint32_t": "unsigned long", "int": "long"}
DECL = re.compile(r"^extern RECOMP_TLS (\w+) ([^;]+);(.*)$")
XBOX_PTR = "#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset)"
HERE = pathlib.Path(__file__).resolve().parent

# Arrondi à 24 bits des opérations x87 (précision « simple » du mot de contrôle, celle
# que Direct3D impose) : le cas rare (hors de la plage des float) appelle frexp et ldexp.
# Pour GCC, un appel peut lire ou écrire toute la mémoire : avant chaque opération
# flottante, il réécrivait la pile x87 émulée et son sommet dans le bloc du processeur,
# et les relisait après. Le cas rare passe dans une fonction à part déclarée « const »
# (elle ne touche que ses arguments) : la pile peut rester dans les registres.
ROUND24_OLD = """static inline double recomp_fp_round24(double x) {
    double ax = fabs(x);
    int e;
    if ((ax <= 3.4028234663852886e38 && ax >= 1.1754943508222875e-38) || ax == 0.0
        || x != x || ax == INFINITY)
        return (double)(float)x;
    x = frexp(x, &e);                      /* |x| in [0.5, 1): float-exact range */
    return ldexp((double)(float)x, e);
}"""
ROUND24_NEW = """__attribute__((const, noinline, cold)) static double recomp_fp_round24_wide(double x) {
    int e;
    x = frexp(x, &e);                      /* |x| in [0.5, 1): float-exact range */
    return ldexp((double)(float)x, e);
}
static inline double recomp_fp_round24(double x) {
    double ax = fabs(x);
    if ((ax <= 3.4028234663852886e38 && ax >= 1.1754943508222875e-38) || ax == 0.0
        || x != x || ax == INFINITY)
        return (double)(float)x;
    return recomp_fp_round24_wide(x);
}"""


UNALIGNED = [
    ("#define SMEM64(addr) (*(volatile int64_t  *)XBOX_PTR(addr))",
     "typedef struct __attribute__((packed)) { int64_t v; } rc_u_i64;\n"
     "typedef struct __attribute__((packed)) { float v; } rc_u_f32;\n"
     "typedef struct __attribute__((packed)) { double v; } rc_u_f64;\n"
     "#define SMEM64(addr) (((volatile rc_u_i64 *)XBOX_PTR(addr))->v)"),
    ("#define MEMF(addr)   (*(volatile float    *)XBOX_PTR(addr))",
     "#define MEMF(addr)   (((volatile rc_u_f32 *)XBOX_PTR(addr))->v)"),
    ("#define MEMD(addr)   (*(volatile double   *)XBOX_PTR(addr))",
     "#define MEMD(addr)   (((volatile rc_u_f64 *)XBOX_PTR(addr))->v)"),
]


def native_list():
    f = HERE / "native_functions.txt"
    if not f.exists():
        return []
    return [l.split()[0] for l in f.read_text(encoding="utf-8").splitlines() if l.strip() and not l.startswith("#")]


def main(src, out_dir):
    out_dir = pathlib.Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    offset = 0
    count = 0
    lines = []
    found_ptr = False
    for line in pathlib.Path(src).read_text(encoding="utf-8").splitlines():
        if line.strip() == XBOX_PTR:
            lines.append("#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + (uintptr_t)recomp_mem_base)")
            found_ptr = True
            continue
        m = DECL.match(line)
        if not m:
            lines.append(line)
            continue
        ctype, names, _ = m.groups()
        size = SIZES[ctype]
        reg = REG_TYPE.get(ctype, ctype)
        for item in names.split(","):
            a = re.fullmatch(r"\s*(\w+)(?:\[(\d+)\])?\s*", item)
            name, n = a.group(1), a.group(2)
            offset = (offset + size - 1) & ~(size - 1)
            if n:
                lines.append(f"#define {name} (({reg} *)(recomp_cpu_base + {offset}))")
                offset += size * int(n)
            else:
                lines.append(f"#define {name} (*({reg} *)(recomp_cpu_base + {offset}))")
                offset += size
            count += 1
        if ctype.startswith("Recomp"):
            lines.append(f'_Static_assert(sizeof({ctype}) == {size}, "taille de {ctype}");')
    if count < 30 or not found_ptr:
        sys.exit(f"modèle inattendu : {count} registres, XBOX_PTR {'trouvé' if found_ptr else 'absent'}")
    profile_offset = (offset + 3) & ~3
    size = (profile_offset + 4 + 63) & ~63
    text = "\n".join(lines) + "\n"
    if ROUND24_OLD not in text:
        sys.exit("modèle inattendu : recomp_fp_round24 introuvable")
    text = text.replace(ROUND24_OLD, ROUND24_NEW)
    # ARM: VLDR/VSTR (float, double) and LDRD/STRD (64-bit) fault on addresses that are not 4-aligned, which x86
    # accepts (PMW2 divides by a float at 0x556992). Packed structs make GCC use unaligned-safe loads and stores.
    for old, new in UNALIGNED:
        if old not in text:
            sys.exit(f"modèle inattendu : {old!r} introuvable")
        text = text.replace(old, new)
    (out_dir / "recomp_types.h").write_text(
        "/* Généré par runtime/vita/gen_recomp_cpu.py : ne pas modifier. */\n" + text,
        encoding="utf-8", newline="\n")
    (out_dir / "recomp_cpu_reg.h").write_text(
        "/* Généré par runtime/vita/gen_recomp_cpu.py : ne pas modifier. */\n"
        "#ifndef RECOMP_CPU_REG_H\n#define RECOMP_CPU_REG_H\n"
        "#define HOST_CPU_IN_REG 1\n"
        f"#define RECOMP_CPU_SIZE {size}\n"
        "#ifdef PMW2_PROFILE\n"
        f"#define HOST_PROFILE_SLOT(cpu) ((unsigned int *)((cpu) + {profile_offset}))\n"
        "#define HOST_PROFILE_MARK(va) __atomic_store_n(HOST_PROFILE_SLOT(recomp_cpu_base), (va), __ATOMIC_RELAXED)\n"
        "#endif\n"
        'register char *recomp_cpu_base __asm__("r10");   /* registres x86 du thread */\n'
        'register char *recomp_mem_base __asm__("r9");    /* mémoire du jeu */\n'
        "#endif\n", encoding="utf-8", newline="\n")

    attrs = ["/* Généré par runtime/vita/gen_recomp_cpu.py : ne pas modifier. */"]
    native = native_list()
    for va in native:
        attrs.append(f"void host_native_{va}(void) __attribute__((weak));")
        attrs.append(f"#define sub_{va} host_native_{va}")
    hot = pathlib.Path(sys.argv[3]) if len(sys.argv) > 3 else HERE / "hot_functions.txt"
    nhot = 0
    if hot.exists():
        for l in hot.read_text(encoding="utf-8").splitlines():
            if l.strip() and not l.startswith("#"):
                attrs.append(f"void sub_{l.split()[0]}(void) __attribute__((hot));")
                nhot += 1
    (out_dir / "guest_attrs.h").write_text("\n".join(attrs) + "\n", encoding="utf-8", newline="\n")
    print(f"{count} registres x86, bloc de {size} octets, {nhot} fonctions chaudes, {len(native)} natives")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
