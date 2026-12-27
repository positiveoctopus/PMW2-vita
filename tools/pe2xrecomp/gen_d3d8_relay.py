"""
Génère runtime/pc/gen_d3d8_relay.c : le relais de chaque méthode Direct3D 8 appelée
par le code traduit vers le vrai d3d8.dll de Windows.

Usage :
    python -I tools/pe2xrecomp/gen_d3d8_relay.py <chemin de d3d8.h> runtime/pc/gen_d3d8_relay.c

Source : d3d8.h de MinGW (fourni avec Zig), qui liste dans chaque interface toutes les
méthodes, héritées comprises, dans l'ordre de la table de méthodes.

Pour chaque méthode, la fonction générée lit les arguments sur la pile du jeu
(`this` = ARG(0)), les convertit selon leur type, appelle la vraie méthode, enveloppe
les objets Direct3D renvoyés, et rend le résultat au jeu (__stdcall).
Les méthodes listées dans HAND sont écrites à la main dans host_d3d8.c.
"""
import re
import sys

IFACES = ["IDirect3D8", "IDirect3DDevice8", "IDirect3DSwapChain8", "IDirect3DResource8",
          "IDirect3DBaseTexture8", "IDirect3DTexture8", "IDirect3DCubeTexture8", "IDirect3DVolumeTexture8",
          "IDirect3DVertexBuffer8", "IDirect3DIndexBuffer8", "IDirect3DSurface8", "IDirect3DVolume8"]
IFACE_SET = set(IFACES)

# Méthodes écrites à la main (host_d3d8.c). Clé : (interface, méthode) ou ("*", méthode).
HAND = {
    ("*", "QueryInterface"): "d3dh_QueryInterface",
    ("*", "AddRef"): "d3dh_AddRef",
    ("*", "Release"): "d3dh_Release",
    ("IDirect3D8", "CreateDevice"): "d3dh_IDirect3D8_CreateDevice",
    ("IDirect3DDevice8", "Reset"): "d3dh_IDirect3DDevice8_Reset",
    ("IDirect3DDevice8", "Present"): "d3dh_IDirect3DDevice8_Present",
    ("IDirect3DDevice8", "GetNPatchMode"): "d3dh_unsupported",
    ("IDirect3DVertexBuffer8", "Lock"): "d3dh_Buffer_Lock",
    ("IDirect3DVertexBuffer8", "Unlock"): "d3dh_Buffer_Unlock",
    ("IDirect3DIndexBuffer8", "Lock"): "d3dh_Buffer_Lock",
    ("IDirect3DIndexBuffer8", "Unlock"): "d3dh_Buffer_Unlock",
    ("IDirect3DTexture8", "LockRect"): "d3dh_Texture_LockRect",
    ("IDirect3DTexture8", "UnlockRect"): "d3dh_Texture_UnlockRect",
    ("IDirect3DCubeTexture8", "LockRect"): "d3dh_CubeTexture_LockRect",
    ("IDirect3DCubeTexture8", "UnlockRect"): "d3dh_CubeTexture_UnlockRect",
    ("IDirect3DSurface8", "LockRect"): "d3dh_Surface_LockRect",
    ("IDirect3DSurface8", "UnlockRect"): "d3dh_Surface_UnlockRect",
    ("IDirect3DSurface8", "GetContainer"): "d3dh_unsupported",
    ("IDirect3DVolumeTexture8", "LockBox"): "d3dh_unsupported",
    ("IDirect3DVolumeTexture8", "UnlockBox"): "d3dh_unsupported",
    ("IDirect3DVolume8", "LockBox"): "d3dh_unsupported",
    ("IDirect3DVolume8", "UnlockBox"): "d3dh_unsupported",
    ("IDirect3DVolume8", "GetContainer"): "d3dh_unsupported",
    ("IDirect3DSwapChain8", "GetBackBuffer"): None,   # générique
}

U32_RETURNS = {"HRESULT", "ULONG", "UINT", "DWORD", "WINBOOL", "BOOL", "HMONITOR", "D3DRESOURCETYPE"}

METHOD_RE = re.compile(r"STDMETHOD(?:_\(\s*([^,]+?)\s*,\s*(\w+)\s*\)|\(\s*(\w+)\s*\))\s*\((.*?)\)\s*PURE\s*;", re.S)


IIDS = {}


def guid_c(s: str) -> str:
    p = s.split("-")
    b = p[3] + p[4]
    data4 = ", ".join(f"0x{b[i:i + 2]}" for i in range(0, 16, 2))
    return f"{{0x{p[0]}, 0x{p[1]}, 0x{p[2]}, {{{data4}}}}}"


def parse(header: str):
    out = {}
    for iface in IFACES:
        m = re.search(r'DECLARE_INTERFACE_IID_\(\s*%s\s*,\s*\w+\s*,\s*"([0-9a-fA-F-]+)"\s*\)\s*\{(.*?)\n\};' % iface,
                      header, re.S)
        if not m:
            raise SystemExit(f"interface {iface} introuvable")
        IIDS[iface] = guid_c(m.group(1))
        methods = []
        for mm in METHOD_RE.finditer(m.group(2)):
            ret = (mm.group(1) or "HRESULT").strip()
            name = (mm.group(2) or mm.group(3)).strip()
            params = mm.group(4).strip()
            params = re.sub(r"^THIS_?\s*", "", params)
            plist = [] if not params else [p.strip() for p in params.split(",")]
            methods.append((ret, name, plist))
        out[iface] = methods
    return out


def classify(param: str):
    """Renvoie (genre, type C, nom) pour un paramètre."""
    p = " ".join(param.replace("CONST ", "const ").replace("struct ", "").split())
    m = re.match(r"(.*?)(\w+)$", p)
    ctype, name = m.group(1).strip(), m.group(2)
    stars = ctype.count("*")
    base = ctype.replace("*", "").replace("const", "").strip()
    if stars == 2 and base in IFACE_SET:
        return ("out_iface", base, name)
    if stars == 2:
        return ("out_other", ctype, name)
    if stars == 1 and base in IFACE_SET:
        return ("in_iface", base, name)
    if stars >= 1 or base in ("REFIID", "REFGUID"):
        return ("ptr", ctype if stars else base, name)
    if base == "float":
        return ("float", "float", name)
    return ("scalar", base, name)


def gen(ifaces) -> str:
    L = ['/* Généré par tools/pe2xrecomp/gen_d3d8_relay.py : ne pas modifier à la main. */',
         '#include "host_d3d8.h"', '']
    for iface, methods in ifaces.items():
        for idx, (ret, name, plist) in enumerate(methods):
            hand = HAND.get((iface, name), HAND.get(("*", name)))
            if (iface, name) in HAND and HAND[(iface, name)] is None:
                hand = None
            if hand:
                continue
            fn = f"rl_{iface}_{name}"
            L.append(f"static void {fn}(void) {{")
            L.append(f"    {iface} *self = ({iface} *)d3d8_host(ARG(0));")
            n = len(plist) + 1
            is_draw = iface == "IDirect3DDevice8" and name.startswith("Draw")
            if is_draw:
                # PES5_SKIP_DRAW : permet de retrouver à quoi correspond un appel de dessin
                L.append(f"    if (d3d8_draw_skip(self, {1 if name == 'DrawPrimitive' else 0})) {{ STDCALL_RET({n}, 0); return; }}")
            L.append(f'    D3D8_TRACEA("{iface}::{name}", {n - 1});')
            call_args, post = ["self"], []
            for i, prm in enumerate(plist, start=1):
                kind, ctype, pname = classify(prm)
                v = f"a{i}"
                if kind == "scalar":
                    L.append(f"    {ctype} {v} = ({ctype})ARG({i});")
                elif kind == "float":
                    L.append(f"    float {v}; {{ uint32_t _u = ARG({i}); memcpy(&{v}, &_u, 4); }}")
                elif kind == "ptr":
                    L.append(f"    {ctype} {v} = ({ctype})G2H_OR_NULL(ARG({i}));")
                elif kind == "in_iface":
                    L.append(f"    {ctype} *{v} = ({ctype} *)d3d8_host(ARG({i}));")
                elif kind == "out_iface":
                    L.append(f"    {ctype} *{v} = NULL;")
                    if ctype == "IDirect3DBaseTexture8":
                        post.append(f"    if (ARG({i})) MEM32(ARG({i})) = d3d8_wrap_basetex({v});")
                    else:
                        post.append(f'    if (ARG({i})) MEM32(ARG({i})) = d3d8_wrap({v}, "{ctype}");')
                    v = "&" + v
                else:
                    raise SystemExit(f"type non géré : {iface}::{name} {prm}")
                call_args.append(v)
            if iface == "IDirect3DDevice8" and name == "SetTexture":
                L.append("    if (g_d3d8_trace) d3d8_trace_texture(ARG(2), (IDirect3DBaseTexture8 *)a2);")
            if iface == "IDirect3DDevice8" and name == "SetStreamSource":
                L.append("    if (g_d3d8_trace) d3d8_trace_vb(ARG(2), a2, a3);")
            if iface == "IDirect3DDevice8" and name == "SetVertexShaderConstant":
                L.append("    if (g_d3d8_trace) d3d8_trace_vsconst(a1, (const float *)a2, a3);")
            if iface == "IDirect3DDevice8" and name == "CreateVertexShader":
                post.append('    d3d8_note_shader("vs", a1, a2, a3 ? *a3 : 0, (uint32_t)r);')
            if iface == "IDirect3DDevice8" and name == "CreatePixelShader":
                post.append('    d3d8_note_shader("ps", NULL, a1, a2 ? *a2 : 0, (uint32_t)r);')
            if iface == "IDirect3DDevice8" and name in ("SetTransform", "MultiplyTransform"):
                L.append("    if (g_d3d8_trace) d3d8_trace_matrix(a2);")
            call = f"self->lpVtbl->{name}({', '.join(call_args)})"
            if ret == "void":
                L.append(f"    {call};")
                L.extend(post)
                L.append(f"    STDCALL_RET({n}, 0);")
            elif ret in U32_RETURNS:
                L.append(f"    uint32_t r = (uint32_t){call};")
                L.extend(post)
                if ret == "HRESULT":
                    L.append(f'    if ((int32_t)r < 0) D3D8_FAIL("{iface}::{name}", r);')
                L.append(f"    STDCALL_RET({n}, r);")
            else:
                raise SystemExit(f"retour non géré : {iface}::{name} -> {ret}")
            L.append("}")
        # table des méthodes
        L.append(f"const HostShim d3d8_methods_{iface}[] = {{")
        for ret, name, plist in methods:
            hand = HAND.get((iface, name), HAND.get(("*", name)))
            if (iface, name) in HAND and HAND[(iface, name)] is None:
                hand = None
            L.append(f'    {{"{name}", {hand or f"rl_{iface}_{name}"}}},')
        L.append("};")
        L.append(f"const int d3d8_count_{iface} = {len(methods)};")
        L.append("")
    L.append("const D3D8Iface d3d8_ifaces[] = {")
    for iface in ifaces:
        L.append(f'    {{"{iface}", d3d8_methods_{iface}, {len(ifaces[iface])}, {IIDS[iface]}}},')
    L.append("};")
    L.append(f"const int d3d8_iface_count = {len(ifaces)};")
    return "\n".join(L) + "\n"


def main() -> int:
    header = open(sys.argv[1], encoding="utf-8", errors="replace").read()
    ifaces = parse(header)
    with open(sys.argv[2], "w", encoding="utf-8") as f:
        f.write(gen(ifaces))
    total = sum(len(v) for v in ifaces.values())
    hand = sum(1 for i, ms in ifaces.items() for (_, n, _) in ms if HAND.get((i, n), HAND.get(("*", n))))
    print(" ".join(f"{i}:{len(m)}" for i, m in ifaces.items()))
    print(f"{total} méthodes, dont {hand} écrites à la main -> {sys.argv[2]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
