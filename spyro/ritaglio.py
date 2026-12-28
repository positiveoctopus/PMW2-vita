"""Il minimo dei dati di Spyro per lavorare da remoto: scelta delle parti, script per Windows, ricostruzione.

    python3 -I spyro/ritaglio.py script | script2 | script3 <cartella con Filelist.bin e .cfi> <uscita.ps1>
    python3 -I spyro/ritaglio.py unisci | unisci2 | unisci3 <cartella con Filelist.bin e .cfi> <pezzo01> <pezzo02> ...

"unisci" crea accanto a Filelist.bin gli archivi Filelist.00N, della misura giusta: le parti non ricevute sono zeri.
"script2"/"unisci2" e "script3"/"unisci3" fanno il secondo e il terzo invio, che si aggiungono al primo.
"""
import re
import struct
import sys
import zlib
from pathlib import Path

LIST = re.compile(rb"x:\\[ -~]+?\.[a-z0-9]{3}")
SKIP_EDB = re.compile(r"test|realm[234]|c\d\d_r[234]|c\d\d_r1[bcz]|mr\d|hogwarts|model|realm1[bcz]|boss|robo|warr|yeti")
AUDIO = re.compile(r"audio\\(ita_sb_(generic|player_\w+|realm1a)|_mus_mfx_(titles|silence|stop|realm1a_roam|shop|challenge_\w+)|\w*details)\.sfx")


def entries(d):
    """(archivio, posizione, misura, nome), dall'indice del gioco"""
    b = (d / "Filelist.bin").read_bytes()
    names = [m.group().decode().split("_bin_xb\\")[-1] for m in LIST.finditer((d / "Filelist.cfi").read_bytes())][::-1]
    version, size, n = struct.unpack_from("<3I", b)
    if version != 7 or size != len(b) or n != len(names):
        raise SystemExit("indice non riconosciuto")
    p, out = 20, []
    for name in names:
        size, _, _, _, k = struct.unpack_from("<5I", b, p)
        p += 20
        for _ in range(k):
            at, archive = struct.unpack_from("<2I", b, p)
            p += 8
            out.append((archive, at, size, name))
    return sorted(out)


def wanted(name):
    if name.endswith(".edb"):
        return not SKIP_EDB.match(name)
    return not name.startswith("audio\\") or bool(AUDIO.fullmatch(name))


def ranges(d):
    """Le parti del primo invio: solo le misure dichiarate dall'indice."""
    out = []
    for archive, at, size, name in entries(d):
        if not wanted(name) or not size:
            continue
        if out and out[-1][0] == archive and at - (out[-1][1] + out[-1][2]) in range(0, 2048):
            out[-1][2] = at + size - out[-1][1]
        else:
            out.append([archive, at, size])
    return out


def ranges2(d):
    """Il secondo invio: cio' che segue la misura dichiarata, fino al file dopo (geometria e altro caricato a parte),
    e l'inizio delle voci italiane."""
    out, files = [], entries(d)
    for (archive, at, size, name), after in zip(files, files[1:]):
        gap = after[1] - (at + size) if after[0] == archive else 0
        if name == "audio\\ita__streamdata.sfx":
            out.append([archive, at, 1 << 20])
        elif wanted(name) and gap >= 2048 and name != "concept.edb":  # 13 MB di disegni preparatori
            out.append([archive, at + size, gap])
    return out


def ranges3(d):
    """Il terzo invio, per il filmato iniziale: il boss, la sua musica e altri 7 MB di voci italiane."""
    out, files = [], entries(d)
    for (archive, at, size, name), after in zip(files, files[1:]):
        if name == "bossred.edb":
            out.append([archive, at, after[1] - at])
        elif name == "audio\\_mus_mfx_dark_gem_01.sfx":
            out.append([archive, at, size])
        elif name == "audio\\ita__streamdata.sfx":
            out.append([archive, at + (1 << 20), 7 << 20])
    return out


PS1 = r'''# Ritaglia dagli archivi di Spyro: A Hero's Tail (Xbox, Europa) solo le parti che servono, in pezzi da allegare.
# Mettere questo file nella cartella BuildData, accanto a Filelist.000. Non modifica i file del gioco.
$ErrorActionPreference = 'Stop'
$dir = $PSScriptRoot
$pezzo = 20MB
$parti = '@PARTI@'
try {
    foreach ($n in @ARCHIVI@) {
        if (-not (Test-Path (Join-Path $dir ('Filelist.00' + $n)))) { throw ('Manca Filelist.00' + $n + ' accanto a questo script.') }
    }
    Get-ChildItem $dir -Filter 'spyro_pezzo_*.bin' | Remove-Item
    $tmp = Join-Path $dir 'spyro_ritaglio.tmp'
    $out = [IO.File]::Create($tmp)
    $gz = New-Object IO.Compression.GZipStream($out, [IO.Compression.CompressionMode]::Compress)
    $buf = New-Object byte[] 1048576
    $lista = $parti.Split(' ')
    $i = 0
    foreach ($p in $lista) {
        $v = $p.Split(',')
        $f = [IO.File]::OpenRead((Join-Path $dir ('Filelist.00' + $v[0])))
        [void]$f.Seek([int64]$v[1], [IO.SeekOrigin]::Begin)
        $resto = [int64]$v[2]
        while ($resto -gt 0) {
            $letti = $f.Read($buf, 0, [int][Math]::Min($resto, $buf.Length))
            if ($letti -le 0) { throw ('Filelist.00' + $v[0] + ' e'' incompleto.') }
            $gz.Write($buf, 0, $letti)
            $resto -= $letti
        }
        $f.Close()
        $i++
        Write-Progress -Activity 'Ritaglio in corso' -PercentComplete (100 * $i / $lista.Length)
    }
    $gz.Close(); $out.Close()
    $f = [IO.File]::OpenRead($tmp)
    $k = 0
    while ($f.Position -lt $f.Length) {
        $k++
        $o = [IO.File]::Create((Join-Path $dir ('spyro_pezzo_{0:00}.bin' -f $k)))
        $resto = [int64]$pezzo
        while ($resto -gt 0) {
            $letti = $f.Read($buf, 0, [int][Math]::Min($resto, $buf.Length))
            if ($letti -le 0) { break }
            $o.Write($buf, 0, $letti)
            $resto -= $letti
        }
        $o.Close()
    }
    $f.Close()
    Remove-Item $tmp
    Write-Host ''
    Write-Host ('Fatto: {0} file, da spyro_pezzo_01.bin in poi, in' -f $k)
    Write-Host $dir
} catch {
    Write-Host ('ERRORE: ' + $_.Exception.Message)
}
if (-not $env:SPYRO_NO_PAUSE) { Read-Host 'Premi Invio per chiudere' }
'''


def main(argv):
    m = re.fullmatch(r"(script|unisci)([23]?)", argv[0]) if len(argv) >= 3 else None
    if not m:
        raise SystemExit(__doc__)
    d = Path(argv[1])
    parts = {"": ranges, "2": ranges2, "3": ranges3}[m[2]](d)
    total = sum(r[2] for r in parts)
    if argv[0].startswith("script"):
        ps1 = PS1.replace("spyro_pezzo_", {"": "spyro_pezzo_", "2": "spyro_extra_", "3": "spyro_filmato_"}[m[2]])
        text = ps1.replace("@PARTI@", " ".join(",".join(map(str, r)) for r in parts))
        text = text.replace("@ARCHIVI@", ",".join(map(str, sorted({r[0] for r in parts}))))
        Path(argv[2]).write_bytes(text.replace("\n", "\r\n").encode("ascii"))
        print(f"{len(parts)} parti, {total:,} byte prima della compressione")
        return
    z = zlib.decompressobj(31)
    data = b"".join(z.decompress(Path(p).read_bytes()) for p in argv[2:]) + z.flush()
    if not z.eof or len(data) != total:
        raise SystemExit(f"pezzi mancanti o in disordine: {len(data):,} byte su {total:,}")
    ends = {}
    for archive, at, size, _ in entries(d):
        ends[archive] = max(ends.get(archive, 0), at + size)
    p = 0
    for archive, end in sorted(ends.items()):
        with open(d / f"Filelist.{archive:03}", "r+b" if m[2] else "wb") as f:
            for a, at, size in parts:
                if a == archive:
                    f.seek(at)
                    f.write(data[p:p + size])
                    p += size
            f.truncate((end + 2047) // 2048 * 2048)
    print(f"ricostruiti {len(ends)} archivi, {total:,} byte reali")


if __name__ == "__main__":
    main(sys.argv[1:])
