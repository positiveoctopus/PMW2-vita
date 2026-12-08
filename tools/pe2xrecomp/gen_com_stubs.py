"""
Génère runtime/pc/gen_com_stubs.c : pour des interfaces COM décrites dans les en-têtes
MinGW (dmusici.h, dsound.h…), une table de méthodes complète, dans l'ordre officiel,
dont chaque entrée est un « bouchon » qui :
  - dépile exactement ses arguments (__stdcall : `this` + paramètres) ;
  - journalise son nom (une fois) ;
  - renvoie E_NOTIMPL (ou 1/0 pour AddRef/Release).
Le runtime copie ces tables et remplace par nom les méthodes réellement écrites.

Usage :
    python -I tools/pe2xrecomp/gen_com_stubs.py <dossier des en-têtes> runtime/pc/gen_com_stubs.c
    python -I tools/pe2xrecomp/gen_com_stubs.py <dossier des en-têtes> runtime/port/gen_d3d8_stubs.c d3d8
"""
import re
import sys

SETS = {
    # DirectMusic et DirectSound 3D (runtime PC, host_dmusic.c / host_dmsynth.c)
    "dmusic": {
        "dmusici.h": ["IDirectMusicLoader8", "IDirectMusicPerformance8", "IDirectMusicAudioPath", "IDirectMusicGraph"],
        "dmusicc.h": ["IDirectMusicPort", "IDirectMusicPortDownload", "IDirectMusicDownload"],
        "dsound.h": ["IDirectSound3DListener", "IDirectSound3DBuffer"],
    },
    # Direct3D 8 de la couche portable (runtime/port/host_port_d3d8_dev.c)
    "d3d8": {
        "d3d8.h": ["IDirect3DDevice8", "IDirect3DTexture8", "IDirect3DCubeTexture8", "IDirect3DSurface8",
                   "IDirect3DVertexBuffer8", "IDirect3DIndexBuffer8", "IDirect3DSwapChain8"],
    },
}
# Direct3D 9 for PMW2 (runtime/pmw2/host_d3d9.c)
SETS["d3d9"] = {
    "d3d9.h": ["IDirect3D9", "IDirect3DDevice9", "IDirect3DTexture9", "IDirect3DCubeTexture9", "IDirect3DVolumeTexture9",
               "IDirect3DSurface9", "IDirect3DVolume9", "IDirect3DVertexBuffer9", "IDirect3DIndexBuffer9",
               "IDirect3DSwapChain9", "IDirect3DVertexShader9", "IDirect3DPixelShader9",
               "IDirect3DVertexDeclaration9", "IDirect3DStateBlock9", "IDirect3DQuery9"],
}
WANTED = SETS["dmusic"]

IFACE_RE = re.compile(r"DECLARE_INTERFACE_(?:IID_)?\(\s*(\w+)\s*,\s*(\w+)\s*(?:,\s*\"[^\"]*\")?\s*\)\s*\{(.*?)\n\};", re.S)
METHOD_RE = re.compile(r"STDMETHOD(?:_\(\s*([^,]+?)\s*,\s*(\w+)\s*\)|\(\s*(\w+)\s*\))\s*\((.*?)\)\s*PURE\s*;", re.S)


def parse(text):
    out = {}
    for m in IFACE_RE.finditer(text):
        name, base, body = m.group(1), m.group(2), m.group(3)
        methods = []
        for mm in METHOD_RE.finditer(body):
            ret = (mm.group(1) or "HRESULT").strip()
            mname = (mm.group(2) or mm.group(3)).strip()
            params = re.sub(r"^THIS_?\s*", "", mm.group(4).strip())
            nparams = 0 if not params else len(params.split(","))
            methods.append((mname, ret, nparams))
        out[name] = (base, methods)
    return out


def full_methods(name, ifaces):
    base, methods = ifaces[name]
    if methods and methods[0][0] == "QueryInterface":
        return methods                                    # l'en-tête répète déjà l'héritage
    if base == "IUnknown":
        inherited = [("QueryInterface", "HRESULT", 2), ("AddRef", "ULONG", 0), ("Release", "ULONG", 0)]
    else:
        inherited = full_methods(base, ifaces)
    return inherited + methods


def main() -> int:
    global WANTED
    inc, out = sys.argv[1], sys.argv[2]
    if len(sys.argv) > 3:
        WANTED = SETS[sys.argv[3]]
    L = ['/* Généré par tools/pe2xrecomp/gen_com_stubs.py : ne pas modifier à la main. */',
         '#include "host.h"', '', 'void host_com_stub_hit(const char *name, int nargs);', '']
    tables = []
    for header, names in WANTED.items():
        ifaces = parse(open(f"{inc}/{header}", encoding="utf-8", errors="replace").read())
        for name in names:
            methods = full_methods(name, ifaces)
            for mname, ret, n in methods:
                fn = f"stub_{name}_{mname}"
                if mname == "AddRef":
                    body = f"STDCALL_RET({n + 1}, 1);"
                elif mname == "Release":
                    body = f"STDCALL_RET({n + 1}, 0);"
                else:
                    body = f'host_com_stub_hit("{name}::{mname}", {n}); STDCALL_RET({n + 1}, 0x80004001u);'
                L.append(f"static void {fn}(void) {{ {body} }}")
            L.append(f"const HostShim gen_stubs_{name}[] = {{")
            L.extend(f'    {{"{m}", stub_{name}_{m}}},' for m, _, _ in methods)
            L.append("};")
            L.append(f"const int gen_stubs_{name}_count = {len(methods)};")
            L.append(f"const int gen_stubs_{name}_nargs[] = {{{', '.join(str(n) for _, _, n in methods)}}};")
            L.append("")
            tables.append((name, len(methods)))
    open(out, "w", encoding="utf-8").write("\n".join(L) + "\n")
    print(" ".join(f"{n}:{c}" for n, c in tables), "->", out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
