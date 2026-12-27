# Ritaglia dagli archivi di Spyro: A Hero's Tail (Xbox, Europa) solo le parti che servono, in pezzi da allegare.
# Mettere questo file nella cartella BuildData, accanto a Filelist.000. Non modifica i file del gioco.
$ErrorActionPreference = 'Stop'
$dir = $PSScriptRoot
$pezzo = 20MB
$parti = '0,0,5689344 0,7127040,6594560 0,39397376,1466368 0,54601728,194560 0,56182784,15966208 0,72228864,1333248 0,73916416,1902592 0,81733632,3581952 0,85616640,2207744 0,88352768,4116480 0,97720320,227328 0,166033408,2312192 0,169119744,884736 0,170043392,18380800 0,215781376,227328 1,91123712,403456 1,93177856,20045824 1,137883648,4096 1,139548672,1273856 1,142659584,2054144 1,147378176,221184 1,149923840,366769 1,203851776,20944 2,144680960,20944 3,21329920,20944 3,166096896,20944 3,256020480,5623712 4,41357312,20944 4,185753600,20944 5,96122880,387584 5,187863040,8800000 6,58755072,8898964'
try {
    foreach ($n in 0,1,2,3,4,5,6) {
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
