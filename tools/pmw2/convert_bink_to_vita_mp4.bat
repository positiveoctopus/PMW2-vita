@echo off
setlocal enabledelayedexpansion

echo ============================================================================
echo  Pac-Man World 2 (PS Vita) - Convertitore filmati Bink (.bik) -> MP4 Vita
echo ============================================================================
echo.
echo Questo script converte tutti i file .bik trovati nella cartella corrente
echo (o nella sottocartella "Bink" / "bink") in file .mp4 compatibili con il
echo decoder hardware SceAvPlayer della PlayStation Vita (H.264 Main 3.1 + AAC).
echo.
echo I file convertiti vengono salvati nella cartella "vita_bink_mp4".
echo Copia poi tutti i .mp4 nella PS Vita in:  ux0:data/pmw2/bink/
echo.

set "FFMPEG=ffmpeg"
if exist "%~dp0ffmpeg.exe" set "FFMPEG=%~dp0ffmpeg.exe"

"%FFMPEG%" -version >nul 2>&1
if errorlevel 1 (
    echo [ERRORE] ffmpeg non trovato!
    echo Scarica ffmpeg per Windows da https://www.gyan.dev/ffmpeg/builds/
    echo e metti ffmpeg.exe nella stessa cartella di questo script (o nel PATH).
    echo.
    pause
    exit /b 1
)

if not exist "%~dp0vita_bink_mp4" mkdir "%~dp0vita_bink_mp4"

set /a COUNT=0
set /a OK=0
set /a FAIL=0

for %%D in ("%~dp0." "%~dp0Bink" "%~dp0bink" "%~dp0Movies" "%~dp0movies") do (
    if exist "%%~D\*.bik" (
        for %%F in ("%%~D\*.bik") do (
            set /a COUNT+=1
            set "STEM=%%~nF"
            set "OUT=%~dp0vita_bink_mp4\!STEM!.mp4"
            echo [!COUNT!] Conversione: %%~nxF  -^>  !STEM!.mp4
            "%FFMPEG%" -y -v error -stats -i "%%~fF" ^
                -vf "scale='min(640,trunc(iw/16)*16)':'min(480,trunc(ih/16)*16)'" ^
                -c:v libx264 -profile:v main -level:v 3.1 -pix_fmt yuv420p -r 30 -crf 20 ^
                -c:a aac -b:a 128k -ar 48000 -ac 2 ^
                -movflags +faststart ^
                "!OUT!"
            if errorlevel 1 (
                echo     [ERRORE] Impossibile convertire %%~nxF
                set /a FAIL+=1
            ) else (
                set /a OK+=1
            )
        )
    )
)

echo.
if !COUNT! EQU 0 (
    echo [AVVISO] Nessun file .bik trovato!
    echo Metti questo script nella cartella del gioco PC Pac-Man World 2
    echo (o direttamente dentro la cartella Bink con i file .bik) e riavvialo.
) else (
    echo ============================================================================
    echo  Completato: !OK! convertiti con successo, !FAIL! errori.
    echo  Copia i file da "vita_bink_mp4\*.mp4" in "ux0:data/pmw2/bink/" sulla Vita!
    echo ============================================================================
)
echo.
pause
