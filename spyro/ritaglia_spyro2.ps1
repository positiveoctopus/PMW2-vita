# Ritaglia dagli archivi di Spyro: A Hero's Tail (Xbox, Europa) solo le parti che servono, in pezzi da allegare.
# Mettere questo file nella cartella BuildData, accanto a Filelist.000. Non modifica i file del gioco.
$ErrorActionPreference = 'Stop'
$dir = $PSScriptRoot
$pezzo = 20MB
$parti = '0,54796288,1386496 0,72148992,79872 0,73562112,354304 0,85315584,301056 0,87824384,528384 0,92469248,5251072 0,97947648,286720 0,168345600,774144 0,170004480,38912 0,188424192,4679680 1,137887744,1660928 1,140822528,1837056 4,41379840,1048576'
try {
    foreach ($n in 0,1,4) {
        if (-not (Test-Path (Join-Path $dir ('Filelist.00' + $n)))) { throw ('Manca Filelist.00' + $n + ' accanto a questo script.') }
    }
    Get-ChildItem $dir -Filter 'spyro_extra_*.bin' | Remove-Item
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
        $o = [IO.File]::Create((Join-Path $dir ('spyro_extra_{0:00}.bin' -f $k)))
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
    Write-Host ('Fatto: {0} file, da spyro_extra_01.bin in poi, in' -f $k)
    Write-Host $dir
} catch {
    Write-Host ('ERRORE: ' + $_.Exception.Message)
}
if (-not $env:SPYRO_NO_PAUSE) { Read-Host 'Premi Invio per chiudere' }
