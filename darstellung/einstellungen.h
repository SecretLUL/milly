// Einstellungen des Spielers (Steuerung, Bild, Ton, Anzeige, Koop).
// Sie liegen in der Datei `einstellungen.toml` im Projektordner und lassen
// sich im Spiel über das Einstellungsmenü (vier Reiter) ändern (M5d, Schritt 15).
#pragma once

#include "darstellung/tasten.h"

#include <map>
#include <string>
#include <vector>

namespace milly {

// Grafikstufen (M5b, Entscheidung 10).
inline constexpr int GRAFIK_NIEDRIG = 0;
inline constexpr int GRAFIK_MITTEL = 1;
inline constexpr int GRAFIK_HOCH = 2;
inline constexpr int GRAFIK_ULTRA = 3;
inline constexpr int GRAFIK_EIGENE = 4;

// Fenster-Art (M5d, Schritt 15.3).
inline constexpr int FENSTER_VOLLBILD = 0;
inline constexpr int FENSTER_RANDLOS = 1;
inline constexpr int FENSTER_FENSTER = 2;

// Fadenkreuz-Formen und Farben (M5d, Schritt 15.5).
inline constexpr int FADENKREUZ_KREUZ = 0;
inline constexpr int FADENKREUZ_PUNKT = 1;
inline constexpr int FADENKREUZ_TFORM = 2;
inline constexpr int FADENKREUZ_KREIS = 3;
inline constexpr int FADENKREUZ_FORMEN = 4;

inline constexpr int FADENKREUZ_FARBEN = 12; // Weiß, Grün, Cyan, Gelb, Rot, Bernstein, Neongrün, Magenta, Orange, Violett, Hellblau, Schwarz

// Schmale Leistungs-Anzeige in der Ecke (M5d, Schritt 15.5).
inline constexpr int LEISTUNG_AUS = 0;
inline constexpr int LEISTUNG_FPS = 1;
inline constexpr int LEISTUNG_VOLL = 2; // FPS + Bildzeit + Ping (im Koop)

// Ein gemerkter Koop-Server (M5d, Koop-Reiter).
struct KoopFavorit {
    std::string name;
    std::string adresse;
    int port = 27015;
};
inline constexpr int KOOP_FAVORITEN_MAX = 5;

struct Einstellungen {
    // --- Reiter 1: Steuerung (M5d, Schritt 15.2) ---
    float mausEmpfindlichkeit = 1.0f; // 1.0 = Startwert; größer = schneller
    float zielEmpfindlichkeit = 1.0f; // zusätzlicher Faktor beim Zielen
    std::map<int, float> zoomEmpfindlichkeit; // Schlüssel = Zoom in Zehnteln (z. B. 10 = 1x, 25 = 2,5x); 1.0 = Standard
    bool mausUmkehren = false;        // Maus senkrecht umkehren
    bool zielenUmschalten = false;    // false = halten, true = umschalten
    bool duckenUmschalten = false;
    bool sprintenUmschalten = false;
    TastenBelegung tasten = standardTasten();

    // --- Reiter 2: Bild (M5b + M5d, Schritt 15.3) ---
    int fensterModus = FENSTER_RANDLOS; // 0 = Vollbild, 1 = Randloses Fenster, 2 = Fenster
    int aufloesungBreite = 0;            // 0 = Monitor-Auflösung
    int aufloesungHoehe = 0;             // 0 = Monitor-Auflösung
    float sichtfeld = 90.0f;             // waagerecht, in Grad
    float helligkeit = 1.0f;             // 0.5 bis 1.5 (1.0 = 100 %)
    int fpsLimit = 330;                  // 0 = unbegrenzt; Startwert: doppelte Bildwiederholrate des Monitors
    bool vsync = false;
    int grafikStufe = GRAFIK_HOCH;
    int schattenAufloesung = 2048;       // 1024, 2048 oder 4096
    bool fernSchatten = true;            // Schatten auch in der Ferne (Kaskade 2)
    int kantenglaettung = 4;             // 1 = aus, 2 = 2x, 4 = 4x
    int effektMenge = 2;                 // 0 = Niedrig (35 %), 1 = Mittel (65 %), 2 = Voll (100 %)
    bool bildeffekte = true;             // Leuchten (Bloom) und kurze Lichtblitze
    bool eckenschatten = true;           // Eckenschatten (SSAO)
    int bildGroesseProzent = 100;        // 50 bis 100 (3D-Auflösung; Anzeige bleibt immer scharf)

    // --- Reiter 3: Ton (M5c + M5d, Schritt 15.4) ---
    float lautstaerke = 0.7f;         // Gesamt, 0 bis 1
    float lautstaerkeEffekte = 1.0f;  // M5c: Waffen, Explosionen, Schritte, Welt
    float lautstaerkeTreffer = 1.0f;  // M5c: Hitmarker, Panzerung, Kopfschuss, Kill, Serien, Medaillen
    float lautstaerkeMusik = 0.55f;   // M5c: Musik (Menü, Werkbank, Akzente)
    float lautstaerkeMenue = 0.85f;   // M5c: Menü-Klicks, Wellen-Ansagen, Levelaufstieg, Warnungen
    bool stummImHintergrund = true;   // nach Alt-Tab schweigt das Spiel
    bool untertitel = true;           // dramatische Untertitel für Boss-Voice-Lines (z. B. Kommandant VEX)
    std::string tonGeraet;            // leer = Systemstandard, sonst Name des Ausgabegeräts

    // --- Reiter 4: Anzeige (M5a + M5d, Schritt 15.5) ---
    int fadenkreuzForm = FADENKREUZ_KREUZ;
    int fadenkreuzFarbe = 0;          // 0..11 (fadenkreuzFarbeName / fadenkreuzFarbeRgb)
    float fadenkreuzGroesse = 1.0f;   // 0.5 bis 2.0
    float fadenkreuzLuecke = 1.0f;    // 0.0 bis 2.5
    bool fadenkreuzPunkt = true;      // Mittelpunkt an/aus
    bool fadenkreuzDynamisch = true;  // öffnet sich beim Laufen und Schießen
    bool fadenkreuzUmriss = true;     // schwarzer Umriss um das Fadenkreuz
    float fadenkreuzUmrissDicke = 1.0f; // Stärke des Umrisses in Pixeln (0.5 bis 3.0)
    bool hitmarkerAn = true;
    bool schadenszahlen = false;      // Entscheidung 3: im Wellen-Modus aus, einschaltbar (im Schießstand immer an)
    bool killFeedAn = true;
    bool kompassAn = true;            // Entscheidung 13: Kompass-Leiste (Anzeige in Schritt 16.2)
    // Blut bei Treffern auf Gegner (M5e, Ammar 24.11.2026): 0 = Aus, 1 = Wenig (nur die kleine rote Trefferwolke aus
    // M5a), 2 = Viel (Spritzer, kräftiger Blutstoß beim Kill, Flecken an Boden und Wand). Ersetzt „trefferwolke“.
    int blut = 2;
    float kameraWackeln = 1.0f;       // Stärke des Kamera-Wackelns bei Explosionen/Treffern, 0 bis 1.5 (25er-Schritte)
    float anzeigeGroesse = 1.0f;      // Größe der Spiel-Anzeige (0.75 bis 1.50 in 25er-Schritten)
    bool fortschrittsring = true;     // dünner Fortschrittsring am Fadenkreuz (Nachladen, Platte, Aufheben)
    int leistungsAnzeige = LEISTUNG_AUS; // 0 = Aus, 1 = nur FPS, 2 = FPS + Bildzeit + Ping

    // Aussehen der Menüs und der Anzeige (M5d, Schritt 14).
    int schrift = 0;                  // 0 = Barlow Semi Condensed, 1 = Rajdhani, 2 = Chakra Petch (darstellung/schrift.h)
    std::string sprache = "en";       // Sprache der Menüs und Anzeige: "en" = English (Standard), "de" = Deutsch
    int akzent = 0;                   // 0 = Bernstein, 1 = Eisblau, 2 = Signalrot (darstellung/stil.h)

    // Koop-Multiplayer & Online-Konto (M6)
    std::string spielerName = "Spieler";
    std::string koopServer = "127.0.0.1";
    int koopPort = 27015;
    std::string kontoApi;
    // Favoriten im Koop-Reiter (höchstens KOOP_FAVORITEN_MAX).
    std::vector<KoopFavorit> koopFavoriten;
    // Sendet im normalen Spielbetrieb anonyme technische Berichte bei Abstürzen/Freezes an die Konto-API.
    bool diagnoseBerichte = true;

    // Hält alle Werte in sinnvollen Grenzen.
    void begrenze();

    // Individuelle Maus-Empfindlichkeit je Zoom-Stufe (0.10 bis 3.00; Standard 1.00).
    float zoomFaktor(float zoom) const;
    float zoomFaktorSchluessel(int zehntel) const;
    void setzeZoomFaktorSchluessel(int zehntel, float faktor);
};

// Zoom-Stufe in Zehnteln (10 = 1x, 25 = 2,5x, ..., 400 = 40x) und Text/TOML-Konvertierung.
int zoomZuSchluessel(float zoom);
std::string zoomSchluesselZuText(int zehntel);
std::string zoomSchluesselZuTomlName(int zehntel);
int parseZoomSchluesselAusTomlName(const std::string& suffix);

// Setzt alle Grafik-Einzelschalter passend zu einer der vier Stufen (0..3).
void wendeGrafikStufeAn(Einstellungen& e, int stufe);
// Prüft, ob die Einzelschalter exakt einer der vier Stufen entsprechen (sonst GRAFIK_EIGENE).
int erkenneGrafikStufe(const Einstellungen& e);
const char* grafikStufenName(int stufe);
const char* fensterModusName(int modus);
const char* fadenkreuzFormName(int form);
const char* fadenkreuzFarbeName(int farbe);
unsigned int fadenkreuzFarbeRgb(int farbe);
const char* leistungsAnzeigeName(int modus);

// Setzt genau einen Reiter auf seine Startwerte zurück (M5d, Schritt 15.1).
void setzeStandardSteuerung(Einstellungen& e);
void setzeStandardBild(Einstellungen& e);
void setzeStandardTon(Einstellungen& e);
void setzeStandardAnzeige(Einstellungen& e);

// Liest die Datei. Fehlt sie oder ist ein Wert unlesbar, bleibt der Startwert.
Einstellungen ladeEinstellungen(const std::string& datei);
bool speichereEinstellungen(const Einstellungen& einstellungen, const std::string& datei);

} // namespace milly
