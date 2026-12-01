@echo off
rem Baut Milly mit dem Fehlerpruef-Werkzeug AddressSanitizer und laesst damit
rem die Tests und zwei kurze, versteckte Spiellaeufe laufen. Findet Speicherfehler,
rem die sonst erst spaeter als Absturz auffallen wuerden (PLAN.md, Abschnitt 9).
setlocal
cd /d "%~dp0.."

call "%~dp0build.bat" asan
if errorlevel 1 exit /b 1

rem Die AddressSanitizer-Laufzeit liegt beim Compiler. Dafuer die Compiler-Umgebung laden.
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set "VCVARS="
for /f "delims=" %%i in ('vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul') do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul

set "FEHLER=0"
echo.
echo === Tests des Spielkerns mit AddressSanitizer ===
build\asan\bin\milly_tests.exe
if errorlevel 1 set "FEHLER=1"

echo.
echo === Probe (Bot-Aufnahme, versteckt) mit AddressSanitizer ===
build\asan\bin\milly.exe --create-recording output\asan\bot.txt --seed 5 --ticks 300
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\bot.txt --hidden --fast --mute --resolution 1280x720 --screenshot-tick 300 --output output\asan\probe
if errorlevel 1 set "FEHLER=1"

echo.
echo === Belastungsszene (versteckt) mit AddressSanitizer ===
build\asan\bin\milly.exe --scene stress --hidden --fast --mute --resolution 1280x720 --screenshot-tick 200 --end-tick 300 --benchmark --warmup 0 --output output\asan\stress
rem Rueckgabe 1 heisst hier nur "Messung zaehlt nicht als Nachweis" und ist kein Fehler.
if errorlevel 2 set "FEHLER=1"

echo.
echo === Szene Spiel: Kampf-Bot, versteckt und schnell, mit AddressSanitizer ===
build\asan\bin\milly.exe --create-recording output\asan\kampf.txt --scene spiel --seed 5 --ticks 1800
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\kampf.txt --hidden --fast --mute --resolution 1280x720 --screenshot-tick 1800 --output output\asan\spiel
if errorlevel 1 set "FEHLER=1"

echo.
echo === Schiessstand: Kampf-Bot mit voll bestueckter Waffe (Granatwerfer, Feuermodi, Brandmunition), mit AddressSanitizer ===
build\asan\bin\milly.exe --create-recording output\asan\stand.txt --scene range --seed 5 --ticks 1800 --build optic=zf_4x,muzzle=silencer,lauf=lauf_schwer,unterlauf=grenade_launcher,magazin=magazin_trommel,munition=brandmunition,schaft=schaft_leicht,griff=griff_ergonomisch,seitenschiene=taschenlampe,abzug=feuermodus_umbau,umbau_kit=kaliber_umbau,cosmetic=charm
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\stand.txt --hidden --fast --mute --resolution 1280x720 --screenshot-tick 1800 --output output\asan\stand
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --create-recording output\asan\stand2.txt --scene range --seed 6 --ticks 1200 --build optic=waermebild,unterlauf=unterlauf_shotgun,munition=panzerbrechend,seitenschiene=laser
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\stand2.txt --hidden --fast --mute --resolution 1280x720 --screenshot-tick 1200 --output output\asan\stand2
if errorlevel 1 set "FEHLER=1"

echo.
rem Die Laeufe mit Ton laufen versteckt und mit Lautstaerke 0: Alle Klaenge werden
rem gemischt, sind aber nicht zu hoeren (stoert niemanden am PC).
echo === Schiessstand: mit Ton (Lautstaerke 0, alle Klaenge), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --replay output\asan\stand.txt --hidden --volume 0 --window 960x540 --end-tick 700 --output output\asan\stand_ton
if errorlevel 1 set "FEHLER=1"

echo.
echo === Szene Spiel: mit Ton (Lautstaerke 0), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --replay output\asan\kampf.txt --hidden --volume 0 --window 960x540 --end-tick 300 --output output\asan\spiel_ton
if errorlevel 1 set "FEHLER=1"

echo.
echo === Wellen-Modus (M3): Bot spielt 60 s, mit Ton (Lautstaerke 0), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --create-recording output\asan\wellen.txt --scene wellen --seed 5 --ticks 4800 --build optic=waermebild,seitenschiene=taschenlampe,unterlauf=grenade_launcher,tactical=rauch
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\wellen.txt --hidden --fast --volume 0 --resolution 1280x720 --screenshot-tick 4800 --output output\asan\wellen
if errorlevel 1 set "FEHLER=1"

echo.
echo === Wellen-Modus (M3): alle Gegnertypen und Rauch, versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --scene wellen --build - --builds output\asan\builds.toml --test-enemies --test-smoke 0,0,8 --hidden --fast --mute --resolution 1280x720 --screenshot-tick 120 --end-tick 120 --output output\asan\gegner
if errorlevel 1 set "FEHLER=1"

echo.
echo === M5a, Schritt 5 und 6: Fass direkt neben dir (Feuer, Rauch, wenig Gesundheit: Herzschlag und Daempfung), mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --replay tools\recordings\barrel_near.txt --test-pos 11.8,0,4.5 --test-look 0,0 --test-armor 0 --hidden --volume 0 --window 960x540 --end-tick 300 --output output\asan\wenig_gesundheit
if errorlevel 1 set "FEHLER=1"
echo === M5a, Schritt 6: Kopfschuesse mit der L115A3 (Kill-Feed, Serie, Medaille, neue Toene), mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --replay tools\recordings\headshots.txt --test-pos 0,0,4 --test-look 0,0 --test-enemies --hidden --volume 0 --window 960x540 --end-tick 400 --output output\asan\kopfschuesse
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --export-sounds output\asan\klaenge
if errorlevel 1 set "FEHLER=1"

echo.
echo === Waffen (M4): Testmap mit Remington 870 und Glock 17, Bot wechselt die Waffen, mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --create-recording output\asan\waffen.txt --scene spiel --seed 5 --ticks 2400 --build "primary=shotgun;shotgun:optic=red_dot,magazin=patronenhalter,munition=drachenatem;pistol:muzzle=silencer,abzug=vollautomatik_umbau,umbau_kit=karabiner_kit"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\waffen.txt --hidden --volume 0 --window 960x540 --end-tick 1000 --output output\asan\waffen_ton
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\waffen.txt --hidden --fast --mute --resolution 1280x720 --screenshot-tick 2400 --output output\asan\waffen
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --create-recording output\asan\wellen_mp.txt --scene wellen --seed 5 --ticks 3000 --build "primary=mp;mp:optic=holo,muzzle=silencer,magazin=magazin_trommel,umbau_kit=kaliber_umbau"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\wellen_mp.txt --hidden --fast --volume 0 --resolution 1280x720 --screenshot-tick 3000 --output output\asan\wellen_mp
if errorlevel 1 set "FEHLER=1"
rem Sniper-Einschub: L115A3 im Wellen-Modus (Repetieren, Wackeln, Durchschuss, Helm-Regel, Klaenge)
build\asan\bin\milly.exe --create-recording output\asan\wellen_sniper.txt --scene wellen --seed 5 --ticks 3000 --build "primary=sniper_rifle;sniper_rifle:unterlauf=zweibein,muzzle=silencer,munition=panzerbrechend"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\wellen_sniper.txt --hidden --fast --volume 0 --resolution 1280x720 --screenshot-tick 3000 --output output\asan\wellen_sniper
if errorlevel 1 set "FEHLER=1"
for %%w in (assault_rifle mp shotgun pistol sniper_rifle) do (
  build\asan\bin\milly.exe --scene range --build - --builds output\asan\builds.toml --test-workbench --test-workbench-weapon %%w --hidden --fast --mute --resolution 1280x720 --output output\asan\werkbank_%%w
  if errorlevel 1 set "FEHLER=1"
)

echo.
echo === Fortschritt (M4b): Bot-Runde mit Perks, XP buchen, Spielstand speichern (Test-Datei), mit AddressSanitizer ===
if exist output\asan\progress rmdir /s /q output\asan\progress
mkdir output\asan\progress
build\asan\bin\milly.exe --create-recording output\asan\progress.txt --scene wellen --seed 7 --ticks 4800 --build "primary=mp;perks=schnelle_haende,munitionsgurt,zaeh;mp:optic=holo,cosmetic=camo_diamant,charm=charm_stern"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\progress.txt --hidden --fast --volume 0 --resolution 1280x720 --heute 2026-11-21 --save output\asan\progress\save.toml --screenshot-tick 4800 --output output\asan\progress_lauf1
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --replay output\asan\progress.txt --hidden --fast --mute --resolution 1280x720 --heute 2026-11-22 --save output\asan\progress\save.toml --end-tick 2400 --output output\asan\progress_lauf2
if errorlevel 1 set "FEHLER=1"
echo kaputt [[[ > output\asan\progress\save.toml
build\asan\bin\milly.exe --replay output\asan\progress.txt --hidden --fast --mute --resolution 1280x720 --heute 2026-11-23 --save output\asan\progress\save.toml --end-tick 300 --output output\asan\progress_kaputt
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --scene range --sandbox --build "primary=shotgun;tactical=rauch;perks=sprintreflex,granatenguertel,schwere_weste;shotgun:umbau_kit=halbautomatik_umbau" --hidden --fast --mute --resolution 1280x720 --screenshot-tick 200 --end-tick 200 --output output\asan\sandbox
if errorlevel 1 set "FEHLER=1"
for %%t in (camo_flecken camo_tiger camo_digital camo_gold camo_diamant) do (
  build\asan\bin\milly.exe --scene range --build "primary=assault_rifle;assault_rifle:cosmetic=%%t,charm=charm_wuerfel;pistol:cosmetic=%%t,charm=charm_marke" --builds output\asan\builds.toml --test-workbench --hidden --fast --mute --resolution 1280x720 --output output\asan\werkbank_%%t
  if errorlevel 1 set "FEHLER=1"
)
build\asan\bin\milly_server.exe --fast --mortal --duration 240 --seed 3 --build "primary=shotgun;perks=schnelle_haende,munitionsgurt,zaeh"
if errorlevel 1 set "FEHLER=1"

echo.
echo === Server (M3): 50 Gegner, 60 s im Schnelldurchlauf, mit AddressSanitizer ===
build\asan\bin\milly_server.exe --fast --duration 60 --enemies 50
if errorlevel 1 set "FEHLER=1"

echo.
echo === M5d: Menues, Kamerafahrt, Sandkasten-Ablauf, Koop-Reiter und Koop-Lobby (versteckt), mit AddressSanitizer ===
for %%m in (main_menu spielen first_run pause pause_progress frage werkbank loadout progress progress_weapons statistik settings results fahrt loading update icons) do (
  build\asan\bin\milly.exe --test-image %%m --hidden --mute --window 1280x720 --resolution 1280x720 --seed 7 --output output\asan\m5d_%%m
  if errorlevel 1 set "FEHLER=1"
)
rem Sandkasten-Ablauf: speichert wie beim echten Spielen, aber nur in die Dateien in output\asan\m5d_ablauf.
if not exist output\asan\m5d_ablauf mkdir output\asan\m5d_ablauf
echo aktuell = "primary=assault_rifle"> output\asan\m5d_ablauf\builds.toml
if exist output\asan\m5d_ablauf\save.toml del output\asan\m5d_ablauf\save.toml
if exist output\asan\m5d_ablauf\settings.toml del output\asan\m5d_ablauf\settings.toml
for %%a in (sandbox sandbox_quit range) do (
  build\asan\bin\milly.exe --test-flow %%a --hidden --mute --window 1280x720 --resolution 1280x720 --seed 7 --heute 2026-11-24 --save output\asan\m5d_ablauf\save.toml --builds output\asan\m5d_ablauf\builds.toml --settings output\asan\m5d_ablauf\settings.toml --output output\asan\m5d_ablauf\%%a
  if errorlevel 1 set "FEHLER=1"
)
rem Koop-Reiter ohne Server (die Abfrage laeuft ins Leere), dann mit Server (Port 27992, beendet sich nach 60 s selbst)
rem und die Lobby: Das versteckte Spiel tritt dem Server wirklich bei.
build\asan\bin\milly.exe --test-image koop --server 127.0.0.1 --port 27992 --test-image-after 4.5 --hidden --mute --window 1280x720 --resolution 1280x720 --output output\asan\m5d_koop_stumm
if errorlevel 1 set "FEHLER=1"
start "" /b build\asan\bin\milly_server.exe --coop --port 27992 --coop-duration 60 > output\asan\m5d_coop_server.txt 2>&1
build\asan\bin\milly.exe --test-image koop --server 127.0.0.1 --port 27992 --test-image-after 5 --hidden --mute --window 1280x720 --resolution 1280x720 --output output\asan\m5d_koop
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --test-image lobby --server 127.0.0.1 --port 27992 --name Asan --test-image-after 8 --hidden --mute --window 1280x720 --resolution 1280x720 --output output\asan\m5d_lobby
if errorlevel 1 set "FEHLER=1"
findstr /c:"Lobby Platz 1: Asan" output\asan\m5d_lobby\protokoll.txt >nul
if errorlevel 1 ( echo FEHLER: Das Spiel kam nicht in die Koop-Lobby. & set "FEHLER=1" )
rem Warten, bis der Koop-Server sich selbst beendet hat (sonst bliebe er im Hintergrund stehen), und sein Ende pruefen.
powershell -NoProfile -Command "$p = Get-Process milly_server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\build\asan\bin\*' }; if ($p) { $p | Wait-Process -Timeout 90 -ErrorAction SilentlyContinue }"
findstr /c:"sauber beendet" output\asan\m5d_coop_server.txt >nul
if errorlevel 1 ( echo FEHLER: Der Koop-Server hat sich nicht sauber beendet. & set "FEHLER=1" )
findstr /c:"AddressSanitizer" output\asan\m5d_coop_server.txt >nul
if not errorlevel 1 ( echo FEHLER: AddressSanitizer meldet einen Fehler im Koop-Server, siehe output\asan\m5d_coop_server.txt & set "FEHLER=1" )

echo.
if "%FEHLER%"=="0" ( echo AddressSanitizer: KEINE FEHLER GEFUNDEN ) else ( echo AddressSanitizer: FEHLER, siehe oben )
exit /b %FEHLER%
