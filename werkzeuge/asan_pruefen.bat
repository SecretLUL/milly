@echo off
rem Baut Milly mit dem Fehlerpruef-Werkzeug AddressSanitizer und laesst damit
rem die Tests und zwei kurze, versteckte Spiellaeufe laufen. Findet Speicherfehler,
rem die sonst erst spaeter als Absturz auffallen wuerden (PLAN.md, Abschnitt 9).
setlocal
cd /d "%~dp0.."

call "%~dp0..\bauen.bat" asan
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
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\bot.txt --saat 5 --takte 300
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\bot.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 300 --ausgabe ergebnisse\asan\probe
if errorlevel 1 set "FEHLER=1"

echo.
echo === Belastungsszene (versteckt) mit AddressSanitizer ===
build\asan\bin\milly.exe --szene belastung --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 200 --ende-takt 300 --messen --aufwaermen 0 --ausgabe ergebnisse\asan\belastung
rem Rueckgabe 1 heisst hier nur "Messung zaehlt nicht als Nachweis" und ist kein Fehler.
if errorlevel 2 set "FEHLER=1"

echo.
echo === Szene Spiel: Kampf-Bot, versteckt und schnell, mit AddressSanitizer ===
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\kampf.txt --szene spiel --saat 5 --takte 1800
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\kampf.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 1800 --ausgabe ergebnisse\asan\spiel
if errorlevel 1 set "FEHLER=1"

echo.
echo === Schiessstand: Kampf-Bot mit voll bestueckter Waffe (Granatwerfer, Feuermodi, Brandmunition), mit AddressSanitizer ===
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\stand.txt --szene schiessstand --saat 5 --takte 1800 --bau optik=zf_4x,muendung=schalldaempfer,lauf=lauf_schwer,unterlauf=granatwerfer,magazin=magazin_trommel,munition=brandmunition,schaft=schaft_leicht,griff=griff_ergonomisch,seitenschiene=taschenlampe,abzug=feuermodus_umbau,umbau_kit=kaliber_umbau,kosmetik=anhaenger
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\stand.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 1800 --ausgabe ergebnisse\asan\stand
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\stand2.txt --szene schiessstand --saat 6 --takte 1200 --bau optik=waermebild,unterlauf=unterlauf_schrotflinte,munition=panzerbrechend,seitenschiene=laser
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\stand2.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 1200 --ausgabe ergebnisse\asan\stand2
if errorlevel 1 set "FEHLER=1"

echo.
rem Die Laeufe mit Ton laufen versteckt und mit Lautstaerke 0: Alle Klaenge werden
rem gemischt, sind aber nicht zu hoeren (stoert niemanden am PC).
echo === Schiessstand: mit Ton (Lautstaerke 0, alle Klaenge), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --abspielen ergebnisse\asan\stand.txt --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 700 --ausgabe ergebnisse\asan\stand_ton
if errorlevel 1 set "FEHLER=1"

echo.
echo === Szene Spiel: mit Ton (Lautstaerke 0), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --abspielen ergebnisse\asan\kampf.txt --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 300 --ausgabe ergebnisse\asan\spiel_ton
if errorlevel 1 set "FEHLER=1"

echo.
echo === Wellen-Modus (M3): Bot spielt 60 s, mit Ton (Lautstaerke 0), versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\wellen.txt --szene wellen --saat 5 --takte 4800 --bau optik=waermebild,seitenschiene=taschenlampe,unterlauf=granatwerfer,taktisch=rauch
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\wellen.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --screenshot-takt 4800 --ausgabe ergebnisse\asan\wellen
if errorlevel 1 set "FEHLER=1"

echo.
echo === Wellen-Modus (M3): alle Gegnertypen und Rauch, versteckt, mit AddressSanitizer ===
build\asan\bin\milly.exe --szene wellen --bau - --bauten ergebnisse\asan\bauten.toml --test-gegner --test-rauch 0,0,8 --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 120 --ende-takt 120 --ausgabe ergebnisse\asan\gegner
if errorlevel 1 set "FEHLER=1"

echo.
echo === M5a, Schritt 5 und 6: Fass direkt neben dir (Feuer, Rauch, wenig Gesundheit: Herzschlag und Daempfung), mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --abspielen werkzeuge\aufnahmen\fass_nah.txt --test-ort 11.8,0,4.5 --test-blick 0,0 --test-panzerung 0 --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 300 --ausgabe ergebnisse\asan\wenig_gesundheit
if errorlevel 1 set "FEHLER=1"
echo === M5a, Schritt 6: Kopfschuesse mit der L115A3 (Kill-Feed, Serie, Medaille, neue Toene), mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --abspielen werkzeuge\aufnahmen\kopfschuesse.txt --test-ort 0,0,4 --test-blick 0,0 --test-gegner --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 400 --ausgabe ergebnisse\asan\kopfschuesse
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --klaenge-schreiben ergebnisse\asan\klaenge
if errorlevel 1 set "FEHLER=1"

echo.
echo === Waffen (M4): Testmap mit Remington 870 und Glock 17, Bot wechselt die Waffen, mit Ton (Lautstaerke 0) ===
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\waffen.txt --szene spiel --saat 5 --takte 2400 --bau "primaer=schrotflinte;schrotflinte:optik=rotpunkt,magazin=patronenhalter,munition=drachenatem;pistole:muendung=schalldaempfer,abzug=vollautomatik_umbau,umbau_kit=karabiner_kit"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\waffen.txt --versteckt --lautstaerke 0 --fenster 960x540 --ende-takt 1000 --ausgabe ergebnisse\asan\waffen_ton
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\waffen.txt --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 2400 --ausgabe ergebnisse\asan\waffen
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\wellen_mp.txt --szene wellen --saat 5 --takte 3000 --bau "primaer=mp;mp:optik=holo,muendung=schalldaempfer,magazin=magazin_trommel,umbau_kit=kaliber_umbau"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\wellen_mp.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --screenshot-takt 3000 --ausgabe ergebnisse\asan\wellen_mp
if errorlevel 1 set "FEHLER=1"
rem Sniper-Einschub: L115A3 im Wellen-Modus (Repetieren, Wackeln, Durchschuss, Helm-Regel, Klaenge)
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\wellen_sniper.txt --szene wellen --saat 5 --takte 3000 --bau "primaer=scharfschuetze;scharfschuetze:unterlauf=zweibein,muendung=schalldaempfer,munition=panzerbrechend"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\wellen_sniper.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --screenshot-takt 3000 --ausgabe ergebnisse\asan\wellen_sniper
if errorlevel 1 set "FEHLER=1"
for %%w in (sturmgewehr mp schrotflinte pistole scharfschuetze) do (
  build\asan\bin\milly.exe --szene schiessstand --bau - --bauten ergebnisse\asan\bauten.toml --test-werkbank --test-werkbank-waffe %%w --versteckt --schnell --stumm --aufloesung 1280x720 --ausgabe ergebnisse\asan\werkbank_%%w
  if errorlevel 1 set "FEHLER=1"
)

echo.
echo === Fortschritt (M4b): Bot-Runde mit Perks, XP buchen, Spielstand speichern (Test-Datei), mit AddressSanitizer ===
if exist ergebnisse\asan\fortschritt rmdir /s /q ergebnisse\asan\fortschritt
mkdir ergebnisse\asan\fortschritt
build\asan\bin\milly.exe --erzeuge-aufnahme ergebnisse\asan\fortschritt.txt --szene wellen --saat 7 --takte 4800 --bau "primaer=mp;perks=schnelle_haende,munitionsgurt,zaeh;mp:optik=holo,kosmetik=tarn_diamant,anhaenger=anhaenger_stern"
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\fortschritt.txt --versteckt --schnell --lautstaerke 0 --aufloesung 1280x720 --heute 2026-11-21 --fortschritt ergebnisse\asan\fortschritt\spielstand.toml --screenshot-takt 4800 --ausgabe ergebnisse\asan\fortschritt_lauf1
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --abspielen ergebnisse\asan\fortschritt.txt --versteckt --schnell --stumm --aufloesung 1280x720 --heute 2026-11-22 --fortschritt ergebnisse\asan\fortschritt\spielstand.toml --ende-takt 2400 --ausgabe ergebnisse\asan\fortschritt_lauf2
if errorlevel 1 set "FEHLER=1"
echo kaputt [[[ > ergebnisse\asan\fortschritt\spielstand.toml
build\asan\bin\milly.exe --abspielen ergebnisse\asan\fortschritt.txt --versteckt --schnell --stumm --aufloesung 1280x720 --heute 2026-11-23 --fortschritt ergebnisse\asan\fortschritt\spielstand.toml --ende-takt 300 --ausgabe ergebnisse\asan\fortschritt_kaputt
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --szene schiessstand --sandkasten --bau "primaer=schrotflinte;taktisch=rauch;perks=sprintreflex,granatenguertel,schwere_weste;schrotflinte:umbau_kit=halbautomatik_umbau" --versteckt --schnell --stumm --aufloesung 1280x720 --screenshot-takt 200 --ende-takt 200 --ausgabe ergebnisse\asan\sandkasten
if errorlevel 1 set "FEHLER=1"
for %%t in (tarn_flecken tarn_tiger tarn_digital tarn_gold tarn_diamant) do (
  build\asan\bin\milly.exe --szene schiessstand --bau "primaer=sturmgewehr;sturmgewehr:kosmetik=%%t,anhaenger=anhaenger_wuerfel;pistole:kosmetik=%%t,anhaenger=anhaenger_marke" --bauten ergebnisse\asan\bauten.toml --test-werkbank --versteckt --schnell --stumm --aufloesung 1280x720 --ausgabe ergebnisse\asan\werkbank_%%t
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
  build\asan\bin\milly.exe --test-bild %%m --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 --ausgabe ergebnisse\asan\m5d_%%m
  if errorlevel 1 set "FEHLER=1"
)
rem Sandkasten-Ablauf: speichert wie beim echten Spielen, aber nur in die Dateien in ergebnisse\asan\m5d_ablauf.
if not exist ergebnisse\asan\m5d_ablauf mkdir ergebnisse\asan\m5d_ablauf
echo aktuell = "primaer=sturmgewehr"> ergebnisse\asan\m5d_ablauf\bauten.toml
if exist ergebnisse\asan\m5d_ablauf\spielstand.toml del ergebnisse\asan\m5d_ablauf\spielstand.toml
if exist ergebnisse\asan\m5d_ablauf\einstellungen.toml del ergebnisse\asan\m5d_ablauf\einstellungen.toml
for %%a in (sandkasten sandkasten_beenden schiessstand) do (
  build\asan\bin\milly.exe --test-ablauf %%a --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 --heute 2026-11-24 --fortschritt ergebnisse\asan\m5d_ablauf\spielstand.toml --bauten ergebnisse\asan\m5d_ablauf\bauten.toml --einstellungen ergebnisse\asan\m5d_ablauf\einstellungen.toml --ausgabe ergebnisse\asan\m5d_ablauf\%%a
  if errorlevel 1 set "FEHLER=1"
)
rem Koop-Reiter ohne Server (die Abfrage laeuft ins Leere), dann mit Server (Port 27992, beendet sich nach 60 s selbst)
rem und die Lobby: Das versteckte Spiel tritt dem Server wirklich bei.
build\asan\bin\milly.exe --test-bild koop --server 127.0.0.1 --port 27992 --test-bild-nach 4.5 --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --ausgabe ergebnisse\asan\m5d_koop_stumm
if errorlevel 1 set "FEHLER=1"
start "" /b build\asan\bin\milly_server.exe --koop --port 27992 --koop-dauer 60 > ergebnisse\asan\m5d_koop_server.txt 2>&1
build\asan\bin\milly.exe --test-bild koop --server 127.0.0.1 --port 27992 --test-bild-nach 5 --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --ausgabe ergebnisse\asan\m5d_koop
if errorlevel 1 set "FEHLER=1"
build\asan\bin\milly.exe --test-bild lobby --server 127.0.0.1 --port 27992 --name Asan --test-bild-nach 8 --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --ausgabe ergebnisse\asan\m5d_lobby
if errorlevel 1 set "FEHLER=1"
findstr /c:"Lobby Platz 1: Asan" ergebnisse\asan\m5d_lobby\protokoll.txt >nul
if errorlevel 1 ( echo FEHLER: Das Spiel kam nicht in die Koop-Lobby. & set "FEHLER=1" )
rem Warten, bis der Koop-Server sich selbst beendet hat (sonst bliebe er im Hintergrund stehen), und sein Ende pruefen.
powershell -NoProfile -Command "$p = Get-Process milly_server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\build\asan\bin\*' }; if ($p) { $p | Wait-Process -Timeout 90 -ErrorAction SilentlyContinue }"
findstr /c:"sauber beendet" ergebnisse\asan\m5d_koop_server.txt >nul
if errorlevel 1 ( echo FEHLER: Der Koop-Server hat sich nicht sauber beendet. & set "FEHLER=1" )
findstr /c:"AddressSanitizer" ergebnisse\asan\m5d_koop_server.txt >nul
if not errorlevel 1 ( echo FEHLER: AddressSanitizer meldet einen Fehler im Koop-Server, siehe ergebnisse\asan\m5d_koop_server.txt & set "FEHLER=1" )

echo.
if "%FEHLER%"=="0" ( echo AddressSanitizer: KEINE FEHLER GEFUNDEN ) else ( echo AddressSanitizer: FEHLER, siehe oben )
exit /b %FEHLER%
