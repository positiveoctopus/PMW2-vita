"""Build a game pack: the user's exe -> C -> a Linux test program or a PS Vita package.

usage: python3 tools/port/build.py <id> [translate | linux | vita]   (default: linux)

  translate  exe -> work/<id>/c (only when the exe, the seeds or the translator changed)
  linux      32-bit test build, work/<id>/linux/<id>; run it from the repository root
  vita       work/<id>/vita/<id>.vpk (needs VitaSDK in $VITASDK or ~/vitasdk)

The exe and the game's files are read from game/<id>/. The package never contains them: on the Vita the runtime
loads ux0:data/<id>/<id>.exe, the same file as work/<id>/<id>.exe.
"""
import argparse
import concurrent.futures as cf
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack  # noqa: E402

ROOT = pack.ROOT
PE = "tools/pe2xrecomp"
TEMPLATES = "tools/research/xboxrecomp/templates/runtime"
PORT = ["main", "imports", "kernel32", "files", "user32", "system", "dinput8", "net", "media"]
RENDERER = {
    "d3d9": ["runtime/pmw2/host_d3d9.c", "runtime/pmw2/gen_d3d9_stubs.c", "runtime/pmw2/host_d3d9_gl.c"],
    "d3d8": ["runtime/ref_pes5/host_port_d3d8.c", "runtime/ref_pes5/host_port_d3d8_dev.c",
             "runtime/ref_pes5/host_port_d3d8_shader.c", "runtime/ref_pes5/gen_d3d8_stubs.c",
             "runtime/game/host_d3d8_glue.c"],
}
VITA_LIBS = """-lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -lSceShaccCg_stub -ltaihen_stub -lSceKernelDmacMgr_stub
    -lSceGxm_stub -lSceDisplay_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceAppUtil_stub -lSceCtrl_stub
    -lSceLibKernel_stub -lSceSysmem_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -lSceIofilemgr_stub
    -lSceRtc_stub -lScePower_stub -lSceAudio_stub -lSceTouch_stub -lSceSysmodule_stub -lkubridge_stub_weak -lstdc++
    -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -lc""".split()


def run(*cmd, env=None, quiet=False):
    cmd = [str(c) for c in cmd]
    r = subprocess.run(cmd, cwd=ROOT, env={**os.environ, **(env or {})}, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        print(r.stdout[-6000:])
        raise SystemExit(f"errore: {' '.join(cmd)[:300]}")
    if not quiet and r.stdout.strip():
        print("\n".join(r.stdout.strip().splitlines()[-3:]))
    return r.stdout


def py(script, *args, **kw):
    return run(sys.executable, "-I", script, *args, **kw)


def lines_of(path):
    """Addresses of a seeds or overrides file."""
    if not path.exists():
        return []
    return sorted({int(s, 16) for l in path.read_text(encoding="utf-8").splitlines() if (s := l.split("#")[0].strip())})


def digest(files, extra=""):
    h = hashlib.sha256(extra.encode())
    for f in files:
        h.update(str(f).encode() + b"\0" + Path(f).read_bytes())
    return h.hexdigest()


def translate(p):
    """exe -> split C files and tables. Skipped when nothing it depends on changed."""
    work, exe = p["work"], pack.exe_path(p)
    work.mkdir(parents=True, exist_ok=True)
    image, seeds = work / f"{p['id']}.exe", p["dir"] / "seeds.txt"
    overrides = p["dir"] / "overrides.txt"
    import pefile
    opt = pefile.PE(str(exe), fast_load=True).OPTIONAL_HEADER
    config = work / "gen" / "game_config.h"
    config.parent.mkdir(exist_ok=True)
    text = pack.config_header(p, opt.ImageBase, opt.SizeOfImage)
    if not config.exists() or config.read_text() != text:
        config.write_text(text)

    tools = sorted((ROOT / PE).glob("*.py")) + sorted((ROOT / "tools/research/xboxrecomp/tools").rglob("*.py")) + \
        [ROOT / "tools/pmw2/fix_c.py", ROOT / "tools/pmw2/apply_overrides.py"]
    key = digest([exe, *tools], repr((lines_of(seeds), lines_of(overrides), p["title"])))
    stamp = work / "translate.key"
    if stamp.exists() and stamp.read_text() == key:
        print("traduzione: invariata")
        return
    stamp.unlink(missing_ok=True)
    if image.exists():
        image.chmod(0o644)
    shutil.copyfile(exe, image)
    env = {"GAME_TITLE": p["title"]}
    print("== disassemblaggio")
    py(f"{PE}/run_disasm.py", image, work / "disasm", "--seeds", seeds, env=env)
    print("== traduzione in C")
    shutil.rmtree(work / "c", ignore_errors=True)
    py(f"{PE}/run_recomp.py", image, work / "disasm", "--all", "-o", work / "c", env=env)
    py("tools/pmw2/fix_c.py", work / "c" / "recompiled.c")
    split = work / "c" / "split"
    py(f"{PE}/split_c.py", work / "c" / "recompiled.c", split)
    py(f"{PE}/gen_tables.py", split, work / "gen")
    py("tools/pmw2/apply_overrides.py", overrides, split, quiet=True)
    py(f"{PE}/x87_regs.py", split)
    stamp.write_text(key)


def compile_all(cc, jobs, obj):
    """jobs: (source, flags). An object is rebuilt when its source, any header it used or its flags changed."""
    obj.mkdir(parents=True, exist_ok=True)
    todo, objects = [], []
    for src, flags in jobs:
        o = obj / (Path(src).stem + ".o")
        assert o not in objects, f"two sources named {o.stem}"
        objects.append(o)
        cmd = [cc, *flags, "-MMD", "-c", str(src), "-o", str(o)]
        cmdfile, dep = o.with_suffix(".cmd"), o.with_suffix(".d")
        if o.exists() and dep.exists() and cmdfile.exists() and cmdfile.read_text() == "\0".join(cmd):
            deps = dep.read_text().replace("\\\n", " ").split(": ", 1)[1].split()
            if all((ROOT / d).exists() and (ROOT / d).stat().st_mtime <= o.stat().st_mtime for d in deps):
                continue
        todo.append((cmd, cmdfile, o))

    def one(job):
        cmd, cmdfile, o = job
        cmdfile.unlink(missing_ok=True)
        r = subprocess.run(cmd, cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if r.returncode == 0:
            cmdfile.write_text("\0".join(cmd))
        return r.returncode, cmd, r.stdout

    print(f"== compilazione: {len(todo)} file su {len(jobs)}")
    failed = 0
    with cf.ThreadPoolExecutor(os.cpu_count()) as ex:
        for rc, cmd, out in ex.map(one, todo):
            if out.strip() and (rc or "runtime/" in cmd[-3] or "games/" in cmd[-3]):
                print(out[:3000])
            failed += rc != 0
    if failed:
        raise SystemExit(f"{failed} file non compilati")
    return objects


def rel(path):
    return str(Path(path).relative_to(ROOT))


def sources(p):
    guest = [rel(f) for f in sorted((p["work"] / "c" / "split").glob("part_*.c"))]
    guest += [rel(p["work"] / "gen" / n) for n in ("dispatch_table.c", "missing_stubs.c")]
    host = [f"runtime/common/host_{n}.c" for n in ("runtime", "heap", "dsound")]
    host += [f"runtime/port/host_port_{n}.c" for n in PORT] + RENDERER[p["renderer"]]
    if p.get("input") != "own":
        host.append("runtime/game/host_game_input.c")
    host += [rel(f) for f in sorted(p["dir"].glob("*.c"))]
    return guest, host


def includes(p, *first):
    dirs = [*first, rel(p["work"] / "gen"), "runtime/common", "runtime/port", "runtime/pmw2", "runtime/ref_pes5",
            "runtime/vita", TEMPLATES]
    return ['-DGAME_CONFIG_H="game_config.h"', *(x for d in dirs for x in ("-I", d))]


WARN = ["-Wall", "-Wno-unused-function", "-Wno-format", "-Wno-unused-variable", "-Wno-discarded-qualifiers",
        "-Wno-unused-but-set-variable"]


def linux(p):
    guest, host = sources(p)
    out = p["work"] / "linux"
    host += [f"runtime/linux/host_{n}.c" for n in ("os_linux", "linux_main", "gfx_linux", "profile_linux", "audio_linux")]
    base = ["-m32", "-msse2", "-mfpmath=sse", *includes(p)]
    gflags = [*base, "-O1", "-DRECOMP_FP_NEVER_PC24", "-fwrapv", "-fno-strict-aliasing", "-w",
              "-include", rel(p["work"] / "gen" / "missing_decls.h")]
    jobs = [(s, gflags) for s in guest] + [(s, [*base, "-O1", "-g", *WARN]) for s in host]
    objs = compile_all("gcc", jobs, out / "obj")
    exe = out / p["id"]
    run("gcc", "-m32", "-o", exe, *objs, "-lpthread", "-lm", "-L/usr/lib/i386-linux-gnu", "-l:libOSMesa.so.8")
    print(f"pronto: {rel(exe)}  (diario: {rel(p['work'] / 'linux_data' / 'log.txt')})")


def vita(p):
    sdk = Path(os.environ.get("VITASDK", Path.home() / "vitasdk"))
    if not (sdk / "bin" / "arm-vita-eabi-gcc").exists():
        raise SystemExit(f"VitaSDK non trovato in {sdk}")
    os.environ["VITASDK"] = str(sdk)
    os.environ["PATH"] = f"{sdk / 'bin'}{os.pathsep}{os.environ['PATH']}"
    guest, host = sources(p)
    out = p["work"] / "vita"
    inc = out / "inc"
    inc.mkdir(parents=True, exist_ok=True)
    if p["renderer"] == "d3d9":
        host.append("runtime/pmw2/host_d3d9_gpu_vertices.c")
        host.append("runtime/vita/host_gfx_vita.c")
    host += [f"runtime/vita/{n}.c" for n in ("host_os_vita", "host_pad_vita", "host_vita_main", "cpu_placement",
                                            "host_emutls_vita", "host_audio_vita", "host_profile_vita")]
    # gen_recomp_cpu.py rewrites its headers each time: keep their dates when nothing changed.
    before = {f: (f.read_bytes(), f.stat().st_mtime) for f in inc.glob("*.h")}
    py("runtime/vita/gen_recomp_cpu.py", f"{TEMPLATES}/recomp_types.h", inc, quiet=True)
    for f, (data, t) in before.items():
        if f.exists() and f.read_bytes() == data:
            os.utime(f, (t, t))
    cpu = ["-O2", "-mcpu=cortex-a9", "-mfpu=neon", "-mfloat-abi=hard", "-fwrapv", "-fno-strict-aliasing",
           "-include", rel(inc / "recomp_cpu_reg.h"), *includes(p, rel(inc))]
    gflags = [*cpu, "-DRECOMP_FP_NEVER_PC24", "-fstrict-aliasing", "-include", rel(inc / "guest_attrs.h"),
              "-include", rel(p["work"] / "gen" / "missing_decls.h"), "-w"]
    hflags = [*cpu, *WARN] + (["-DPMW2_GPU_VERTICES"] if p["renderer"] == "d3d9" else [])
    cc = "arm-vita-eabi-gcc"
    objs = compile_all(cc, [(s, gflags) for s in guest] + [(s, hflags) for s in host], out / "obj")
    elf = out / f"{p['id']}.elf"
    link(cc, elf, objs, out)
    package(p, elf, out)


def link(cc, elf, objs, out):
    """vita-elf-create needs about 3.6 KB free between the code segment and the data segment's page: when the code
    ends too close to a 4 KB boundary, .rodata is padded up to it and the program linked again."""
    pad_c, pad_o = out / "obj" / "zz_pad.c", out / "obj" / "zz_pad.o"
    pad = 0
    for _ in range(3):
        extra = []
        if pad:
            pad_c.write_text(f"__attribute__((used)) const unsigned char g_segment_pad[{pad}] = {{1}};\n")
            run(cc, "-c", pad_c, "-o", pad_o)
            extra = [pad_o]
        run(cc, "-Wl,-q", "-o", elf, *objs, *extra, *VITA_LIBS, quiet=True)
        seg = next(l.split() for l in run("arm-vita-eabi-readelf", "-lW", elf, quiet=True).splitlines()
                   if l.split()[:1] == ["LOAD"] and l.split()[6:8] == ["R", "E"])
        end = (int(seg[2], 16) + int(seg[4], 16)) % 4096
        if end == 0 or 4096 - end >= 3840:
            return
        pad += 4096 - end
    raise SystemExit("il segmento di codice non si allinea: vita-elf-create fallirebbe")


def package(p, elf, out):
    g, sce = p["id"], out / "sce_sys"
    run("vita-elf-create", elf, out / f"{g}.velf", quiet=True)
    run("vita-make-fself", "-c", out / f"{g}.velf", out / "eboot.bin", quiet=True)
    py("tools/vita_gates/make_placeholder_assets.py", sce, quiet=True)
    run("vita-mksfoex", "-s", f"TITLE_ID={p['title_id']}", "-s", f"APP_VER={p.get('version', '01.00')}",
        "-d", "ATTRIBUTE2=12", p["title"], out / "param.sfo", quiet=True)
    vpk = out / f"{g}.vpk"
    adds = [x for f in sorted(sce.rglob("*")) if f.is_file() for x in ("-a", f"{f}=sce_sys/{f.relative_to(sce)}")]
    run("vita-pack-vpk", "-s", out / "param.sfo", "-b", out / "eboot.bin", *adds, vpk, quiet=True)
    print(run(sys.executable, "tools/vita_gates/check_vpk.py", vpk, quiet=True).strip())
    print(run(sys.executable, "tools/vita_gates/check_vpk_contents.py", vpk, quiet=True).strip())
    print(f"pronto: {rel(vpk)} ({vpk.stat().st_size / 1e6:.1f} MB)\n"
          f"Sulla Vita: copiare in ux0:data/{g}/ i file del gioco e work/{g}/{g}.exe")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("id")
    ap.add_argument("target", nargs="?", default="linux", choices=["translate", "linux", "vita"])
    a = ap.parse_args()
    p = pack.load(a.id)
    translate(p)
    if a.target == "linux":
        linux(p)
    elif a.target == "vita":
        vita(p)
    return 0


if __name__ == "__main__":
    sys.exit(main())
