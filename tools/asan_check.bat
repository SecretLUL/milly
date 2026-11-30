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
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\bot.txt --saat 5 --takte 300
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\bot.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 300 --ausgabe output\asan\probe
if errorlevel 1 set "FEHLER=1"

echo.
echo === Belastungsszene (versteckt) mit AddressSanitizer ===
build\asan\bin\milly.exe --szene belastung --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 200 --ende-takt 300 --messen --aufwaermen 0 --ausgabe output\asan\belastung
rem Rueckgabe 1 heisst hier nur "Messung zaehlt nicht als Nachweis" und ist kein Fehler.
if errorlevel 2 set "FEHLER=1"

echo.
echo === Szene Spiel: Kampf-Bot, versteckt und schnell, mit AddressSanitizer ===
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\kampf.txt --szene spiel --saat 5 --takte 1800
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\kampf.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 1800 --ausgabe output\asan\spiel
if errorlevel 1 set "FEHLER=1"

echo.
echo === Schiessstand: Kampf-Bot mit voll bestueckter Waffe (Granatwerfer, Feuermodi, Brandmunition), mit AddressSanitizer ===
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\stand.txt --szene schiessstand --saat 5 --takte 1800 --bau optik=zf_4x,muendung=schalldaempfer,lauf=lauf_schwer,unterlauf=granatwerfer,magazin=magazin_trommel,munition=brandmunition,schaft=schaft_leicht,griff=griff_ergonomisch,seitenschiene=taschenlampe,abzug=feuermodus_umbau,umbau_kit=kaliber_umbau,kosmetik=anhaenger
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\stand.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 1800 --ausgabe output\asan\stand
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\stand2.txt --szene schiessstand --saat 6 --takte 1200 --bau optik=waermebild,unterlauf=unterlauf_schrotflinte,munition=panzerbrechend,seitenschiene=laser
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\stand2.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 1200 --ausgabe output\asan\stand2
if errorlevel 1 set "FEHLER=1"

echo.
rem Die Laeufe mit Ton laufen versteckt und mit Lautstaerke 0: Alle Klaenge werden
rem gemischt, sind aber nicht zu hoeren (stoert niemanden am PC).
echo === Schiessstand: mit Ton (Lautstaerke 0, alle Klaenge), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --abspielen output\asan\stand.txt --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 700 --ausgabe output\asan\stand_ton
if errorlevel 1 set "FEHLER=1"

echo.
echo === Szene Spiel: mit Ton (Lautstaerke 0), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --abspielen output\asan\kampf.txt --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 300 --ausgabe output\asan\spiel_ton
if errorlevel 1 set "FEHLER=1"

echo.
echo === Wellen-Modus (M3): Bot spielt 60 s, mit Ton (Lautstaerke 0), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\wellen.txt --szene wellen --saat 5 --takte 4800 --bau optik=waermebild,seitenschiene=taschenlampe,unterlauf=granatwerfer,taktisch=rauch
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\wellen.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --screenshot-takt 4800 --ausgabe output\asan\wellen
if errorlevel 1 set "FEHLER=1"

echo.
echo === Wellen-Modus (M3): alle Gegnertypen und Rauch, versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --szene wellen --bau - --bauten output\asan\builds.toml --test-gegner --test-rauch 0,0,8 --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 120 --ende-takt 120 --ausgabe output\asan\gegner
if errorlevel 1 set "FEHLER=1"

echo.
echo === M5a, Schritt 5 und 6: Fass direkt neben dir (Feuer, Rauch, wenig Gesundheit: Herzschlag und Daempfung), mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --abspielen tools\recordings\barrel_near.txt --test-ort 11.8,0,4.5 --test-blick 0,0 --test-panzerung 0 --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 300 --ausgabe output\asan\wenig_gesundheit
if errorlevel 1 set "FEHLER=1"
echo === M5a, Schritt 6: Kopfschuesse mit der L115A3 (Kill-Feed, Serie, Medaille, neue Toene), mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --abspielen tools\recordings\headshots.txt --test-ort 0,0,4 --test-blick 0,0 --test-gegner --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 400 --ausgabe output\asan\kopfschuesse
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --klaenge-schreiben output\asan\klaenge
if errorlevel 1 set "FEHLER=1"

echo.
echo === Waffen (M4): Testmap mit Remington 870 und Glock 17, Bot wechselt die Waffen, mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\waffen.txt --szene spiel --saat 5 --takte 2400 --bau "primaer=schrotflinte;schrotflinte:optik=rotpunkt,magazin=patronenhalter,munition=drachenatem;pistole:muendung=schalldaempfer,abzug=vollautomatik_umbau,umbau_kit=karabiner_kit"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\waffen.txt --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 1000 --ausgabe output\asan\waffen_ton
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\waffen.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 2400 --ausgabe output\asan\waffen
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\wellen_mp.txt --szene wellen --saat 5 --takte 3000 --bau "primaer=mp;mp:optik=holo,muendung=schalldaempfer,magazin=magazin_trommel,umbau_kit=kaliber_umbau"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\wellen_mp.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --screenshot-takt 3000 --ausgabe output\asan\wellen_mp
if errorlevel 1 set "FEHLER=1"
rem Sniper-Einschub: L115A3 im Wellen-Modus (Repetieren, Wackeln, Durchschuss, Helm-Regel, Klaenge)
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\wellen_sniper.txt --szene wellen --saat 5 --takte 3000 --bau "primaer=scharfschuetze;scharfschuetze:unterlauf=zweibein,muendung=schalldaempfer,munition=panzerbrechend"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\wellen_sniper.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --screenshot-takt 3000 --ausgabe output\asan\wellen_sniper
if errorlevel 1 set "FEHLER=1"
for %%w in (sturmgewehr mp schrotflinte pistole scharfschuetze) do (
  build\asan\bin\milly.exe --szene schiessstand --bau - --bauten output\asan\builds.toml --test-werkbank --test-werkbank-waffe %%w --versteckt --schnell --stumm --aufloesung 1280x720 --ausgabe output\asan\werkbank_%%w
  if errorlevel 1 set "FEHLER=1"
)

echo.
echo === Fortschritt (M4b): Bot-Runde mit Perks, XP buchen, Spielstand speichern (Test-Datei), mit AddressSanitizer ===
if exist output\asan\fortschritt rmdir /s /q output\asan\fortschritt
mkdir output\asan\fortschritt
build\asan\bin\milly.exe --erzeuge-aufnahme output\asan\fortschritt.txt --szene wellen --saat 7 --takte 4800 --bau "primaer=mp;perks=schnelle_haende,munitionsgurt,zaeh;mp:optik=holo,kosmetik=tarn_diamant,anhaenger=anhaenger_stern"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\fortschritt.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --heute 2026-11-21 --fortschritt output\asan\fortschritt\save.toml --screenshot-takt 4800 --ausgabe output\asan\fortschritt_lauf1
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen output\asan\fortschritt.txt --versteckt --schnell --stumm --aufloesung 1280x720 --heute 2026-11-22 --fortschritt output\asan\fortschritt\save.toml --ende-takt 2400 --ausgabe output\asan\fortschritt_lauf2
if errorlevel 1 set "FEHLER=1"
echo kaputt [[[ > output\asan\fortschritt\save.toml
build\asan\bin\milly.exe --abspielen output\asan\fortschritt.txt --versteckt --schnell --stumm --aufloesung 1280x720 --heute 2026-11-23 --fortschritt output\asan\fortschritt\save.toml --ende-takt 300 --ausgabe output\asan\fortschritt_kaputt
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --szene schiessstand --sandkasten --bau "primaer=schrotflinte;taktisch=rauch;perks=sprintreflex,granatenguertel,schwere_weste;schrotflinte:umbau_kit=halbautomatik_umbau" --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 200 --ende-takt 200 --ausgabe output\asan\sandkasten
if errorlevel 1 set "FEHLER=1"
for %%t in (tarn_flecken tarn_tiger tarn_digital tarn_gold tarn_diamant) do (
  build\asan\bin\milly.exe --szene schiessstand --bau "primaer=sturmgewehr;sturmgewehr:kosmetik=%%t,anhaenger=anhaenger_wuerfel;pistole:kosmetik=%%t,anhaenger=anhaenger_marke" --bauten output\asan\builds.toml --test-werkbank --versteckt --schnell --stumm --aufloesung 1280x720 --ausgabe output\asan\werkbank_%%t
  if errorlevel 1 set "FEHLER=1"
)
build\asan\bin\milly_server.exe --schnell --sterblich --dauer 240 --saat 3 --bau "primaer=schrotflinte;perks=schnelle_haende,munitionsgurt,zaeh"
if errorlevel 1 set "FEHLER=1"

echo.
echo === Server (M3): 50 Gegner, 60 s im Schnelldurchlauf, mit AddressSanitizer ===
build\asan\bin\milly_server.exe --schnell --dauer 60 --gegner 50
if errorlevel 1 set "FEHLER=1"

echo.
echo === M5d: Menues, Kamerafahrt, Sandkasten-Ablauf, Koop-Reiter und Koop-Lobby (versteckt), mit AddressSanitizer ===
for %%m in (hauptmenue spielen erster_start pause pause_fortschritt frage werkbank loadout fortschritt fortschritt_waffen statistik einstellungen auswertung fahrt ladebild update symbole) do (
  build\asan\bin\milly.exe --test-bild %%m --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 --ausgabe output\asan\m5d_%%m
  if errorlevel 1 set "FEHLER=1"
)
rem Sandkasten-Ablauf: speichert wie beim echten Spielen, aber nur in die Dateien in output\asan\m5d_ablauf.
if not exist output\asan\m5d_ablauf mkdir output\asan\m5d_ablauf
echo aktuell = "primaer=sturmgewehr"> output\asan\m5d_ablauf\builds.toml
if exist output\asan\m5d_ablauf\save.toml del output\asan\m5d_ablauf\save.toml
if exist output\asan\m5d_ablauf\settings.toml del output\asan\m5d_ablauf\settings.toml
for %%a in (sandkasten sandkasten_beenden schiessstand) do (
  build\asan\bin\milly.exe --test-ablauf %%a --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 --heute 2026-11-24 --fortschritt output\asan\m5d_ablauf\save.toml --bauten output\asan\m5d_ablauf\builds.toml --einstellungen output\asan\m5d_ablauf\settings.toml --ausgabe output\asan\m5d_ablauf\%%a
  if errorlevel 1 set "FEHLER=1"
)
rem Koop-Reiter ohne Server (die Abfrage laeuft ins Leere), dann mit Server (Port 27992, beendet sich nach 60 s selbst)
rem und die Lobby: Das versteckte Spiel tritt dem Server wirklich bei.
build\asan\bin\milly.exe --test-bild koop --server 127.0.0.1 --port 27992 --test-bild-nach 4.5 --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --ausgabe output\asan\m5d_koop_stumm
if errorlevel 1 set "FEHLER=1"
start "" /b build\asan\bin\milly_server.exe --koop --port 27992 --koop-dauer 60 > output\asan\m5d_koop_server.txt 2>&1
build\asan\bin\milly.exe --test-bild koop --server 127.0.0.1 --port 27992 --test-bild-nach 5 --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --ausgabe output\asan\m5d_koop
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --test-bild lobby --server 127.0.0.1 --port 27992 --name Asan --test-bild-nach 8 --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --ausgabe output\asan\m5d_lobby
if errorlevel 1 set "FEHLER=1"
findstr /c:"Lobby Platz 1: Asan" output\asan\m5d_lobby\protokoll.txt >nul
if errorlevel 1 ( echo FEHLER: Das Spiel kam nicht in die Koop-Lobby. & set "FEHLER=1" )
rem Warten, bis der Koop-Server sich selbst beendet hat (sonst bliebe er im Hintergrund stehen), und sein Ende pruefen.
powershell -NoProfile -Command "$p = Get-Process milly_server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\build\asan\bin\*' }; if ($p) { $p | Wait-Process -Timeout 90 -ErrorAction SilentlyContinue }"
findstr /c:"sauber beendet" output\asan\m5d_koop_server.txt >nul
if errorlevel 1 ( echo FEHLER: Der Koop-Server hat sich nicht sauber beendet. & set "FEHLER=1" )
findstr /c:"AddressSanitizer" output\asan\m5d_koop_server.txt >nul
if not errorlevel 1 ( echo FEHLER: AddressSanitizer meldet einen Fehler im Koop-Server, siehe output\asan\m5d_koop_server.txt & set "FEHLER=1" )

echo.
if "%FEHLER%"=="0" ( echo AddressSanitizer: KEINE FEHLER GEFUNDEN ) else ( echo AddressSanitizer: FEHLER, siehe oben )
exit /b %FEHLER%
