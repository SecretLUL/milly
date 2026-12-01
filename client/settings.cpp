#include "client/settings.h"

#include "client/text.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace milly {

void wendeGrafikStufeAn(Einstellungen& e, int stufe) {
    switch (stufe) {
    case GRAFIK_NIEDRIG:
        e.grafikStufe = GRAFIK_NIEDRIG;
        e.schattenAufloesung = 1024;
        e.fernSchatten = false;
        e.kantenglaettung = 1;
        e.effektMenge = 0;
        e.bildeffekte = false;
        e.eckenschatten = false;
        e.bildGroesseProzent = 85;
        return;
    case GRAFIK_MITTEL:
        e.grafikStufe = GRAFIK_MITTEL;
        e.schattenAufloesung = 2048;
        e.fernSchatten = true;
        e.kantenglaettung = 2;
        e.effektMenge = 1;
        e.bildeffekte = true;
        e.eckenschatten = false;
        e.bildGroesseProzent = 100;
        return;
    case GRAFIK_ULTRA:
        e.grafikStufe = GRAFIK_ULTRA;
        e.schattenAufloesung = 4096;
        e.fernSchatten = true;
        e.kantenglaettung = 4;
        e.effektMenge = 2;
        e.bildeffekte = true;
        e.eckenschatten = true;
        e.bildGroesseProzent = 100;
        return;
    case GRAFIK_HOCH:
    default:
        e.grafikStufe = GRAFIK_HOCH;
        e.schattenAufloesung = 2048;
        e.fernSchatten = true;
        e.kantenglaettung = 4;
        e.effektMenge = 2;
        e.bildeffekte = true;
        e.eckenschatten = true;
        e.bildGroesseProzent = 100;
        return;
    }
}

int erkenneGrafikStufe(const Einstellungen& e) {
    for (int stufe = GRAFIK_NIEDRIG; stufe <= GRAFIK_ULTRA; ++stufe) {
        Einstellungen vergleich;
        wendeGrafikStufeAn(vergleich, stufe);
        if (e.schattenAufloesung == vergleich.schattenAufloesung && e.fernSchatten == vergleich.fernSchatten &&
            e.kantenglaettung == vergleich.kantenglaettung && e.effektMenge == vergleich.effektMenge &&
            e.bildeffekte == vergleich.bildeffekte && e.eckenschatten == vergleich.eckenschatten &&
            e.bildGroesseProzent == vergleich.bildGroesseProzent) {
            return stufe;
        }
    }
    return GRAFIK_EIGENE;
}

const char* grafikStufenName(int stufe) {
    switch (stufe) {
    case GRAFIK_NIEDRIG: return T("settings.graphics_low", "Low");
    case GRAFIK_MITTEL: return T("settings.graphics_medium", "Medium");
    case GRAFIK_HOCH: return T("settings.graphics_high", "High");
    case GRAFIK_ULTRA: return T("settings.graphics_ultra", "Ultra");
    default: return T("settings.graphics_custom", "Custom");
    }
}

const char* fensterModusName(int modus) {
    switch (modus) {
    case FENSTER_VOLLBILD: return T("settings.window_fullscreen", "Fullscreen");
    case FENSTER_RANDLOS: return T("settings.window_borderless", "Borderless Window");
    case FENSTER_FENSTER: return T("settings.window_windowed", "Window");
    default: return T("settings.window_borderless", "Borderless Window");
    }
}

const char* fadenkreuzFormName(int form) {
    switch (form) {
    case FADENKREUZ_KREUZ: return T("settings.cross", "Cross");
    case FADENKREUZ_PUNKT: return T("settings.dot", "Dot");
    case FADENKREUZ_TFORM: return T("settings.t_shape", "T-Shape");
    case FADENKREUZ_KREIS: return T("settings.circle", "Circle");
    default: return T("settings.cross", "Cross");
    }
}

const char* fadenkreuzFarbeName(int farbe) {
    switch (farbe) {
    case 0: return T("settings.white", "White");
    case 1: return T("settings.green", "Green");
    case 2: return T("settings.cyan", "Cyan");
    case 3: return T("settings.yellow", "Yellow");
    case 4: return T("settings.red", "Red");
    case 5: return T("settings.amber", "Amber");
    case 6: return T("settings.neon_green", "Neon Green");
    case 7: return T("settings.magenta", "Magenta");
    case 8: return T("settings.orange", "Orange");
    case 9: return T("settings.violet", "Violet");
    case 10: return T("settings.light_blue", "Light Blue");
    case 11: return T("settings.black", "Black");
    default: return T("settings.white", "White");
    }
}

unsigned int fadenkreuzFarbeRgb(int farbe) {
    switch (farbe) {
    case 1: return 0x4CE664;
    case 2: return 0x45E6F5;
    case 3: return 0xFFE048;
    case 4: return 0xFF453A;
    case 5: return 0xF2A93B;
    case 6: return 0x9BFF26;
    case 7: return 0xFF4FD8;
    case 8: return 0xFF8A2B;
    case 9: return 0xB26BFF;
    case 10: return 0x5CA8FF;
    case 11: return 0x14161A;
    case 0:
    default: return 0xF5F5F5;
    }
}

const char* leistungsAnzeigeName(int modus) {
    switch (modus) {
    case LEISTUNG_FPS: return T("settings.fps_only", "FPS only");
    case LEISTUNG_VOLL: return T("settings.fps_frame_time_ping", "FPS + frame time + ping");
    case LEISTUNG_AUS:
    default: return T("common.off", "Off");
    }
}

void setzeStandardSteuerung(Einstellungen& e) {
    const Einstellungen def;
    e.mausEmpfindlichkeit = def.mausEmpfindlichkeit;
    e.zielEmpfindlichkeit = def.zielEmpfindlichkeit;
    e.zoomEmpfindlichkeit.clear();
    e.mausUmkehren = def.mausUmkehren;
    e.zielenUmschalten = def.zielenUmschalten;
    e.duckenUmschalten = def.duckenUmschalten;
    e.sprintenUmschalten = def.sprintenUmschalten;
    e.tasten = def.tasten;
}

void setzeStandardBild(Einstellungen& e) {
    const Einstellungen def;
    e.fensterModus = def.fensterModus;
    e.aufloesungBreite = def.aufloesungBreite;
    e.aufloesungHoehe = def.aufloesungHoehe;
    e.sichtfeld = def.sichtfeld;
    e.helligkeit = def.helligkeit;
    e.fpsLimit = def.fpsLimit;
    e.vsync = def.vsync;
    wendeGrafikStufeAn(e, def.grafikStufe);
}

void setzeStandardTon(Einstellungen& e) {
    const Einstellungen def;
    e.lautstaerke = def.lautstaerke;
    e.lautstaerkeEffekte = def.lautstaerkeEffekte;
    e.lautstaerkeTreffer = def.lautstaerkeTreffer;
    e.lautstaerkeMusik = def.lautstaerkeMusik;
    e.lautstaerkeMenue = def.lautstaerkeMenue;
    e.stummImHintergrund = def.stummImHintergrund;
    e.untertitel = def.untertitel;
    e.tonGeraet = def.tonGeraet;
}

void setzeStandardAnzeige(Einstellungen& e) {
    const Einstellungen def;
    e.fadenkreuzForm = def.fadenkreuzForm;
    e.fadenkreuzFarbe = def.fadenkreuzFarbe;
    e.fadenkreuzGroesse = def.fadenkreuzGroesse;
    e.fadenkreuzLuecke = def.fadenkreuzLuecke;
    e.fadenkreuzPunkt = def.fadenkreuzPunkt;
    e.fadenkreuzDynamisch = def.fadenkreuzDynamisch;
    e.fadenkreuzUmriss = def.fadenkreuzUmriss;
    e.fadenkreuzUmrissDicke = def.fadenkreuzUmrissDicke;
    e.hitmarkerAn = def.hitmarkerAn;
    e.schadenszahlen = def.schadenszahlen;
    e.killFeedAn = def.killFeedAn;
    e.kompassAn = def.kompassAn;
    e.blut = def.blut;
    e.kameraWackeln = def.kameraWackeln;
    e.anzeigeGroesse = def.anzeigeGroesse;
    e.fortschrittsring = def.fortschrittsring;
    e.leistungsAnzeige = def.leistungsAnzeige;
}

void Einstellungen::begrenze() {
    mausEmpfindlichkeit = std::clamp(mausEmpfindlichkeit, 0.1f, 5.0f);
    zielEmpfindlichkeit = std::clamp(zielEmpfindlichkeit, 0.1f, 3.0f);
    for (auto it = zoomEmpfindlichkeit.begin(); it != zoomEmpfindlichkeit.end();) {
        if (it->first < 10 || it->first > 400) {
            it = zoomEmpfindlichkeit.erase(it);
        } else {
            it->second = std::clamp(it->second, 0.1f, 3.0f);
            ++it;
        }
    }
    for (int i = 0; i < AKTION_ANZAHL; ++i) {
        int& code = tasten[static_cast<std::size_t>(i)];
        if (code <= 0 || code > TASTE_CODE_MAUSRAD_RUNTER) code = standardTaste(static_cast<Aktion>(i));
    }

    fensterModus = std::clamp(fensterModus, FENSTER_VOLLBILD, FENSTER_FENSTER);
    if (aufloesungBreite <= 0 || aufloesungHoehe <= 0) {
        aufloesungBreite = 0;
        aufloesungHoehe = 0;
    } else {
        aufloesungBreite = std::clamp(aufloesungBreite, 800, 7680);
        aufloesungHoehe = std::clamp(aufloesungHoehe, 600, 4320);
    }
    sichtfeld = std::clamp(sichtfeld, 90.0f, 140.0f);
    helligkeit = std::clamp(helligkeit, 0.5f, 1.5f);
    fpsLimit = fpsLimit <= 0 ? 0 : std::clamp(fpsLimit, 30, 1000);

    if (schattenAufloesung <= 1024) schattenAufloesung = 1024;
    else if (schattenAufloesung <= 2048) schattenAufloesung = 2048;
    else schattenAufloesung = 4096;

    if (kantenglaettung <= 1) kantenglaettung = 1;
    else if (kantenglaettung <= 2) kantenglaettung = 2;
    else kantenglaettung = 4;

    effektMenge = std::clamp(effektMenge, 0, 2);
    blut = std::clamp(blut, 0, 2);
    bildGroesseProzent = std::clamp(((bildGroesseProzent + 2) / 5) * 5, 50, 100);
    grafikStufe = erkenneGrafikStufe(*this);

    lautstaerke = std::clamp(lautstaerke, 0.0f, 1.0f);
    lautstaerkeEffekte = std::clamp(lautstaerkeEffekte, 0.0f, 1.0f);
    lautstaerkeTreffer = std::clamp(lautstaerkeTreffer, 0.0f, 1.0f);
    lautstaerkeMusik = std::clamp(lautstaerkeMusik, 0.0f, 1.0f);
    lautstaerkeMenue = std::clamp(lautstaerkeMenue, 0.0f, 1.0f);

    fadenkreuzForm = std::clamp(fadenkreuzForm, 0, FADENKREUZ_FORMEN - 1);
    fadenkreuzFarbe = std::clamp(fadenkreuzFarbe, 0, FADENKREUZ_FARBEN - 1);
    fadenkreuzGroesse = std::clamp(fadenkreuzGroesse, 0.5f, 2.0f);
    fadenkreuzLuecke = std::clamp(fadenkreuzLuecke, 0.0f, 2.5f);
    fadenkreuzUmrissDicke = std::clamp(fadenkreuzUmrissDicke, 0.5f, 3.0f);
    kameraWackeln = std::clamp(kameraWackeln, 0.0f, 1.5f);
    anzeigeGroesse = std::clamp(anzeigeGroesse, 0.75f, 1.50f);
    leistungsAnzeige = std::clamp(leistungsAnzeige, LEISTUNG_AUS, LEISTUNG_VOLL);

    schrift = std::clamp(schrift, 0, 2);
    akzent = std::clamp(akzent, 0, 2);
    if (sprache != "de") sprache = "en";
    if (spielerName.empty()) spielerName = "Player";
    if (static_cast<int>(koopFavoriten.size()) > KOOP_FAVORITEN_MAX) koopFavoriten.resize(KOOP_FAVORITEN_MAX);
    for (KoopFavorit& f : koopFavoriten) {
        f.port = std::clamp(f.port, 1, 65535);
        if (f.name.empty()) f.name = f.adresse;
    }
    if (spielerName.size() > 24) spielerName.resize(24);
    if (koopServer.empty()) koopServer = "127.0.0.1";
    koopPort = std::clamp(koopPort, 1, 65535);
}

namespace {

std::string ohneAnfuehrung(std::string wert) {
    if (wert.size() >= 2 && wert.front() == '"' && wert.back() == '"') return wert.substr(1, wert.size() - 2);
    return wert;
}

std::string sauberText(std::string text) {
    text.erase(std::remove_if(text.begin(), text.end(),
                              [](char c) { return c == '"' || c == '#' || c == '\n' || c == '\r'; }),
               text.end());
    return text;
}

} // namespace

Einstellungen ladeEinstellungen(const std::string& datei) {
    Einstellungen e;
    std::ifstream ein(datei);
    std::string zeile;
    bool grafikStufeGelesen = false;
    bool einzelGrafikGelesen = false;
    bool tasteWaffeMesserGelesen = false;
    int geleseneStufe = GRAFIK_HOCH;
    while (std::getline(ein, zeile)) {
        // Einfaches Format: "name = wert", Kommentare mit #.
        // Bei Text in Anführungszeichen den Kommentar erst dahinter abschneiden.
        bool inText = false;
        for (std::size_t i = 0; i < zeile.size(); ++i) {
            if (zeile[i] == '"') inText = !inText;
            else if (zeile[i] == '#' && !inText) {
                zeile.erase(i);
                break;
            }
        }
        const std::size_t gleich = zeile.find('=');
        if (gleich == std::string::npos) continue;
        std::string name = zeile.substr(0, gleich), wert = zeile.substr(gleich + 1);
        auto kuerze = [](std::string& text) {
            const std::size_t a = text.find_first_not_of(" \t\r"), b = text.find_last_not_of(" \t\r");
            text = a == std::string::npos ? std::string() : text.substr(a, b - a + 1);
        };
        kuerze(name);
        kuerze(wert);
        if (wert.empty()) continue;

        const float zahl = static_cast<float>(std::atof(wert.c_str()));
        const std::string text = ohneAnfuehrung(wert);

        // --- Steuerung ---
        if (name == "mouse_sensitivity") e.mausEmpfindlichkeit = zahl;
        else if (name == "ads_sensitivity") e.zielEmpfindlichkeit = zahl;
        else if (name.rfind("zoom_sensitivity_", 0) == 0) {
            const int schluessel = parseZoomSchluesselAusTomlName(name.substr(21));
            char* ende = nullptr;
            const float f = std::strtof(wert.c_str(), &ende);
            if (schluessel >= 10 && ende != wert.c_str()) {
                e.zoomEmpfindlichkeit[schluessel] = f;
            }
        }
        else if (name == "invert_mouse") e.mausUmkehren = wert == "true";
        else if (name == "toggle_aim") e.zielenUmschalten = wert == "true";
        else if (name == "toggle_crouch") e.duckenUmschalten = wert == "true";
        else if (name == "toggle_sprint") e.sprintenUmschalten = wert == "true";
        else if (name.rfind("key_", 0) == 0) {
            const std::string kennung = name.substr(6);
            if (kennung == "waffe_messer") tasteWaffeMesserGelesen = true;
            for (int i = 0; i < AKTION_ANZAHL; ++i) {
                if (kennung == aktionKennung(static_cast<Aktion>(i))) {
                    const int code = tasteCodeAusText(text);
                    if (code > 0) e.tasten[static_cast<std::size_t>(i)] = code;
                    break;
                }
            }
        }
        // --- Bild ---
        else if (name == "window_mode") {
            if (text == "fullscreen" || text == "0") e.fensterModus = FENSTER_VOLLBILD;
            else if (text == "borderless" || text == "1") e.fensterModus = FENSTER_RANDLOS;
            else if (text == "window" || text == "2") e.fensterModus = FENSTER_FENSTER;
        } else if (name == "resolution_width") e.aufloesungBreite = static_cast<int>(zahl);
        else if (name == "resolution_height") e.aufloesungHoehe = static_cast<int>(zahl);
        else if (name == "fov") e.sichtfeld = zahl;
        else if (name == "brightness") e.helligkeit = zahl;
        else if (name == "fps_limit") e.fpsLimit = static_cast<int>(zahl);
        else if (name == "vsync") e.vsync = wert == "true";
        else if (name == "graphics_preset") {
            grafikStufeGelesen = true;
            if (text == "low" || text == "0") geleseneStufe = GRAFIK_NIEDRIG;
            else if (text == "medium" || text == "1") geleseneStufe = GRAFIK_MITTEL;
            else if (text == "high" || text == "2") geleseneStufe = GRAFIK_HOCH;
            else if (text == "ultra" || text == "3") geleseneStufe = GRAFIK_ULTRA;
            else geleseneStufe = GRAFIK_EIGENE;
            if (geleseneStufe <= GRAFIK_ULTRA && !einzelGrafikGelesen) wendeGrafikStufeAn(e, geleseneStufe);
        } else if (name == "shadow_resolution") {
            e.schattenAufloesung = static_cast<int>(zahl);
            einzelGrafikGelesen = true;
        } else if (name == "far_shadows") {
            e.fernSchatten = wert == "true";
            einzelGrafikGelesen = true;
        } else if (name == "msaa") {
            e.kantenglaettung = static_cast<int>(zahl);
            einzelGrafikGelesen = true;
        } else if (name == "effect_quality") {
            e.effektMenge = static_cast<int>(zahl);
            einzelGrafikGelesen = true;
        } else if (name == "post_effects") {
            e.bildeffekte = wert == "true";
            einzelGrafikGelesen = true;
        } else if (name == "ssao") {
            e.eckenschatten = wert == "true";
            einzelGrafikGelesen = true;
        } else if (name == "render_scale_percent") {
            e.bildGroesseProzent = static_cast<int>(zahl);
            einzelGrafikGelesen = true;
        }
        // --- Ton ---
        else if (name == "volume") e.lautstaerke = zahl;
        else if (name == "volume_effects") e.lautstaerkeEffekte = zahl;
        else if (name == "volume_hits") e.lautstaerkeTreffer = zahl;
        else if (name == "volume_music") e.lautstaerkeMusik = zahl;
        else if (name == "volume_menu") e.lautstaerkeMenue = zahl;
        else if (name == "mute_in_background") e.stummImHintergrund = wert == "true";
        else if (name == "subtitles") e.untertitel = wert == "true";
        else if (name == "audio_device") e.tonGeraet = text;
        // --- Anzeige ---
        else if (name == "crosshair_shape") {
            if (text == "cross" || text == "0") e.fadenkreuzForm = FADENKREUZ_KREUZ;
            else if (text == "dot" || text == "1") e.fadenkreuzForm = FADENKREUZ_PUNKT;
            else if (text == "t_shape" || text == "tform" || text == "2") e.fadenkreuzForm = FADENKREUZ_TFORM;
            else if (text == "circle" || text == "3") e.fadenkreuzForm = FADENKREUZ_KREIS;
        } else if (name == "crosshair_color") e.fadenkreuzFarbe = static_cast<int>(zahl);
        else if (name == "crosshair_size") e.fadenkreuzGroesse = zahl;
        else if (name == "crosshair_gap") e.fadenkreuzLuecke = zahl;
        else if (name == "crosshair_dot") e.fadenkreuzPunkt = wert == "true";
        else if (name == "crosshair_dynamic") e.fadenkreuzDynamisch = wert == "true";
        else if (name == "crosshair_outline") e.fadenkreuzUmriss = wert == "true";
        else if (name == "crosshair_outline_thickness") e.fadenkreuzUmrissDicke = zahl;
        else if (name == "hitmarker") e.hitmarkerAn = wert == "true";
        else if (name == "damage_numbers") e.schadenszahlen = wert == "true";
        else if (name == "kill_feed") e.killFeedAn = wert == "true";
        else if (name == "compass") e.kompassAn = wert == "true";
        else if (name == "blood") e.blut = static_cast<int>(zahl);
        // Alter Schalter (bis M5d): „aus“ bleibt aus, „an“ wird zur neuen Voreinstellung.
        else if (name == "hit_cloud") { if (wert != "true") e.blut = 0; }
        else if (name == "camera_shake") e.kameraWackeln = zahl;
        else if (name == "hud_scale") e.anzeigeGroesse = zahl;
        else if (name == "progress_ring") e.fortschrittsring = wert == "true";
        else if (name == "perf_overlay") e.leistungsAnzeige = static_cast<int>(zahl);
        // --- Aussehen & Koop ---
        else if (name == "font") e.schrift = static_cast<int>(zahl);
        else if (name == "accent") e.akzent = static_cast<int>(zahl);
        else if (name == "language") e.sprache = text;
        // Offline gibt es keinen eigenen Spielernamen (immer Standard „Spieler“); Online-Namen kommen vom Konto-Server.
        else if (name == "player_name") { /* bewusst ignoriert */ }
        else if (name == "coop_server") e.koopServer = text;
        else if (name == "coop_port") e.koopPort = static_cast<int>(zahl);
        else if (name == "account_api") e.kontoApi = text;
        else if (name == "diagnostics_reports") e.diagnoseBerichte = wert == "true";
        else if (name == "coop_favorites") {
            // Die Datei kennt Favoriten: Dann gilt ihre Liste (auch eine leere), nicht der Startwert.
            e.koopFavoriten.clear();
        } else if (name.rfind("coop_favorite_", 0) == 0) {
            // "Name;Adresse;Port"
            const std::size_t zweites = text.rfind(';');
            const std::size_t erstes =
                zweites == std::string::npos || zweites == 0 ? std::string::npos : text.rfind(';', zweites - 1);
            if (erstes != std::string::npos && static_cast<int>(e.koopFavoriten.size()) < KOOP_FAVORITEN_MAX) {
                KoopFavorit f;
                f.name = text.substr(0, erstes);
                f.adresse = text.substr(erstes + 1, zweites - erstes - 1);
                f.port = std::atoi(text.substr(zweites + 1).c_str());
                if (!f.adresse.empty()) e.koopFavoriten.push_back(f);
            }
        }
    }
    if (grafikStufeGelesen && !einzelGrafikGelesen && geleseneStufe <= GRAFIK_ULTRA) {
        wendeGrafikStufeAn(e, geleseneStufe);
    }
    // Migration (v10): bestehende settings.toml ohne taste_waffe_messer sauber umlegen,
    // damit Taste 4 (Messer ausrüsten) nicht mit Killstreak 1 kollidiert und C4 nicht mit Wellenrisiko (H).
    if (!tasteWaffeMesserGelesen) {
        const int code4 = tasteCodeAusText("4");
        const int code5 = tasteCodeAusText("5");
        const int code6 = tasteCodeAusText("6");
        const int code7 = tasteCodeAusText("7");
        const int codeH = tasteCodeAusText("H");
        const int codeJ = tasteCodeAusText("J");
        int& ks1 = e.tasten[static_cast<std::size_t>(Aktion::Killstreak1)];
        int& ks2 = e.tasten[static_cast<std::size_t>(Aktion::Killstreak2)];
        int& ks3 = e.tasten[static_cast<std::size_t>(Aktion::Killstreak3)];
        if (ks1 == code4 && ks2 == code5 && ks3 == code6) {
            ks1 = code5;
            ks2 = code6;
            ks3 = code7;
        }
        int& c4 = e.tasten[static_cast<std::size_t>(Aktion::C4Zuenden)];
        const int risiko = e.tasten[static_cast<std::size_t>(Aktion::WellenRisiko)];
        if (c4 == codeH && risiko == codeH) {
            c4 = codeJ;
        }
    }
    e.begrenze();
    return e;
}

bool speichereEinstellungen(const Einstellungen& e, const std::string& datei) {
    std::ofstream aus(datei, std::ios::binary);
    if (!aus) return false;
    const char* stufeText = e.grafikStufe == GRAFIK_NIEDRIG  ? "low"
                            : e.grafikStufe == GRAFIK_MITTEL ? "medium"
                            : e.grafikStufe == GRAFIK_HOCH   ? "high"
                            : e.grafikStufe == GRAFIK_ULTRA  ? "ultra"
                                                             : "custom";
    const char* fensterText = e.fensterModus == FENSTER_RANDLOS  ? "borderless"
                              : e.fensterModus == FENSTER_FENSTER ? "window"
                                                                  : "fullscreen";
    const char* fkFormText = e.fadenkreuzForm == FADENKREUZ_PUNKT   ? "dot"
                             : e.fadenkreuzForm == FADENKREUZ_TFORM ? "t_shape"
                             : e.fadenkreuzForm == FADENKREUZ_KREIS ? "circle"
                                                                    : "cross";

    aus << "# Einstellungen von Milly. Im Spiel über das Einstellungsmenü (F1 / Pause) änderbar.\n\n";
    aus << "# --- Steuerung ---\n";
    aus << "mouse_sensitivity = " << e.mausEmpfindlichkeit << "   # 1.0 = Startwert, größer = schneller\n";
    aus << "ads_sensitivity = " << e.zielEmpfindlichkeit << "   # zusätzlicher Faktor beim Zielen\n";
    for (const auto& [schluessel, faktor] : e.zoomEmpfindlichkeit) {
        aus << zoomSchluesselZuTomlName(schluessel) << " = " << faktor
            << "   # Zoom-Empfindlichkeit (" << zoomSchluesselZuText(schluessel) << ")\n";
    }
    aus << "invert_mouse = " << (e.mausUmkehren ? "true" : "false") << "         # Maus senkrecht umkehren\n";
    aus << "toggle_aim = " << (e.zielenUmschalten ? "true" : "false") << "     # false = halten, true = umschalten\n";
    aus << "toggle_crouch = " << (e.duckenUmschalten ? "true" : "false") << "\n";
    aus << "toggle_sprint = " << (e.sprintenUmschalten ? "true" : "false") << "\n";
    for (int i = 0; i < AKTION_ANZAHL; ++i) {
        const Aktion a = static_cast<Aktion>(i);
        aus << "key_" << aktionKennung(a) << " = \"" << tasteCodeZuText(e.tasten[static_cast<std::size_t>(i)]) << "\"\n";
    }

    aus << "\n# --- Bild ---\n";
    aus << "fenster_modus = \"" << fensterText << "\"   # vollbild, randlos, fenster\n";
    aus << "resolution_width = " << e.aufloesungBreite << "       # 0 = Monitor-Auflösung\n";
    aus << "resolution_height = " << e.aufloesungHoehe << "\n";
    aus << "fov = " << e.sichtfeld << "              # waagerecht, in Grad (90 bis 140)\n";
    aus << "brightness = " << e.helligkeit << "            # 0.5 bis 1.5 (1 = 100 %)\n";
    aus << "fps_limit = " << e.fpsLimit << "               # 0 = unbegrenzt\n";
    aus << "vsync = " << (e.vsync ? "true" : "false") << "\n";
    aus << "graphics_preset = " << stufeText << "          # niedrig, mittel, hoch, ultra, eigene\n";
    aus << "shadow_resolution = " << e.schattenAufloesung << " # 1024, 2048 oder 4096\n";
    aus << "far_shadows = " << (e.fernSchatten ? "true" : "false") << "        # Schatten auch in der Ferne\n";
    aus << "msaa = " << e.kantenglaettung << "        # 1 (aus), 2 oder 4\n";
    aus << "effect_quality = " << e.effektMenge << "           # 0 = Niedrig, 1 = Mittel, 2 = Voll\n";
    aus << "post_effects = " << (e.bildeffekte ? "true" : "false") << "         # Leuchten (Bloom) und kurze Lichtblitze\n";
    aus << "ssao = " << (e.eckenschatten ? "true" : "false") << "       # Eckenschatten (SSAO)\n";
    aus << "render_scale_percent = " << e.bildGroesseProzent << " # 3D-Auflösung in Prozent (50 bis 100)\n";

    aus << "\n# --- Ton ---\n";
    aus << "volume = " << e.lautstaerke << "           # Gesamt, 0 bis 1\n";
    aus << "volume_effects = " << e.lautstaerkeEffekte << "   # Waffen, Explosionen, Schritte, Welt (0 bis 1)\n";
    aus << "volume_hits = " << e.lautstaerkeTreffer << "   # Hitmarker, Kopfschuss, Kill, Serien, Medaillen (0 bis 1)\n";
    aus << "volume_music = " << e.lautstaerkeMusik << "     # Musik in Menü und Werkbank (0 bis 1)\n";
    aus << "volume_menu = " << e.lautstaerkeMenue << "     # Menü-Klicks, Ansagen, Levelaufstieg (0 bis 1)\n";
    aus << "mute_in_background = " << (e.stummImHintergrund ? "true" : "false") << " # nach Alt-Tab stumm\n";
    aus << "subtitles = " << (e.untertitel ? "true" : "false") << "         # Untertitel für Boss-Stimmen\n";
    aus << "ton_geraet = \"" << sauberText(e.tonGeraet) << "\"\n";

    aus << "\n# --- Anzeige ---\n";
    aus << "fadenkreuz_form = \"" << fkFormText << "\"   # kreuz, punkt, t_form, kreis\n";
    aus << "crosshair_color = " << e.fadenkreuzFarbe << "        # 0 bis 11\n";
    aus << "crosshair_size = " << e.fadenkreuzGroesse << "      # 0.5 bis 2.0\n";
    aus << "crosshair_gap = " << e.fadenkreuzLuecke << "       # 0.0 bis 2.5\n";
    aus << "crosshair_dot = " << (e.fadenkreuzPunkt ? "true" : "false") << "\n";
    aus << "crosshair_dynamic = " << (e.fadenkreuzDynamisch ? "true" : "false") << "\n";
    aus << "crosshair_outline = " << (e.fadenkreuzUmriss ? "true" : "false") << "    # schwarzer Umriss an/aus\n";
    aus << "crosshair_outline_thickness = " << e.fadenkreuzUmrissDicke << " # Stärke des Umrisses in Pixeln (0.5 bis 3.0)\n";
    aus << "hitmarker = " << (e.hitmarkerAn ? "true" : "false") << "\n";
    aus << "damage_numbers = " << (e.schadenszahlen ? "true" : "false") << "      # im Wellen-Modus (im Schießstand immer an)\n";
    aus << "kill_feed = " << (e.killFeedAn ? "true" : "false") << "\n";
    aus << "compass = " << (e.kompassAn ? "true" : "false") << "\n";
    aus << "blood = " << e.blut << "                   # Blut bei Treffern auf Gegner: 0 = Aus, 1 = Wenig, 2 = Viel\n";
    aus << "camera_shake = " << e.kameraWackeln << "     # Wackeln bei Explosionen, 0 bis 1.5 (25er-Schritte)\n";
    aus << "hud_scale = " << e.anzeigeGroesse << "    # 0.75 bis 1.50 (25er-Schritte)\n";
    aus << "progress_ring = " << (e.fortschrittsring ? "true" : "false") << "\n";
    aus << "perf_overlay = " << e.leistungsAnzeige << "      # 0 = Aus, 1 = Nur FPS, 2 = FPS + Bildzeit + Ping\n";

    aus << "\n# --- Aussehen & Koop ---\n";
    aus << "font = " << e.schrift << "                # Schrift: 0 = Barlow Semi Condensed, 1 = Rajdhani, 2 = Chakra Petch\n";
    aus << "accent = " << e.akzent << "                 # Akzentfarbe der Menüs: 0 = Bernstein, 1 = Eisblau, 2 = Signalrot\n";
    aus << "sprache = \"" << (e.sprache == "de" ? "de" : "en") << "\"             # Sprache: en = English, de = Deutsch\n";
    aus << "koop_server = \"" << sauberText(e.koopServer) << "\"\n";
    aus << "coop_port = " << e.koopPort << "\n";
    aus << "konto_api = \"" << sauberText(e.kontoApi) << "\"\n";
    aus << "diagnostics_reports = " << (e.diagnoseBerichte ? "true" : "false") << " # Anonyme Absturz- & Freeze-Berichte senden\n";
    // Favoriten des Koop-Reiters: "Name;Adresse;Port". Zeichen, die das Format stören würden, fallen weg.
    aus << "coop_favorites = " << e.koopFavoriten.size() << "\n";
    for (std::size_t i = 0; i < e.koopFavoriten.size(); ++i) {
        auto sauberFav = [](std::string t) {
            t.erase(std::remove_if(t.begin(), t.end(),
                                   [](char c) { return c == ';' || c == '"' || c == '#' || c == '\n' || c == '\r'; }),
                    t.end());
            return t;
        };
        const KoopFavorit& f = e.koopFavoriten[i];
        aus << "coop_favorite_" << (i + 1) << " = \"" << sauberFav(f.name) << ";" << sauberFav(f.adresse) << ";" << f.port << "\"\n";
    }
    return static_cast<bool>(aus);
}

int zoomZuSchluessel(float zoom) {
    if (zoom <= 1.05f) return 10;
    return std::clamp(static_cast<int>(std::lround(zoom * 10.0f)), 10, 400);
}

std::string zoomSchluesselZuText(int zehntel) {
    const int z = std::clamp(zehntel, 10, 400);
    const int ganz = z / 10;
    const int rest = z % 10;
    if (rest == 0) return std::to_string(ganz) + "x";
    return std::to_string(ganz) + "," + std::to_string(rest) + "x";
}

std::string zoomSchluesselZuTomlName(int zehntel) {
    const int z = std::clamp(zehntel, 10, 400);
    const int ganz = z / 10;
    const int rest = z % 10;
    if (rest == 0) return "zoom_sensitivity_" + std::to_string(ganz) + "x";
    return "zoom_sensitivity_" + std::to_string(ganz) + "_" + std::to_string(rest) + "x";
}

int parseZoomSchluesselAusTomlName(const std::string& suffix) {
    if (suffix.size() < 2) return 0;
    const char letztes = suffix.back();
    if (letztes != 'x' && letztes != 'X') return 0;
    const std::string kern = suffix.substr(0, suffix.size() - 1);
    if (kern.empty()) return 0;

    std::size_t trenner = std::string::npos;
    for (std::size_t i = 0; i < kern.size(); ++i) {
        if (kern[i] == '_' || kern[i] == '.') {
            if (trenner != std::string::npos) return 0;
            trenner = i;
        } else if (!std::isdigit(static_cast<unsigned char>(kern[i]))) {
            return 0;
        }
    }

    int zehntel = 0;
    if (trenner == std::string::npos) {
        if (kern.size() > 3) return 0;
        zehntel = std::atoi(kern.c_str()) * 10;
    } else {
        if (trenner == 0 || trenner + 1 >= kern.size()) return 0;
        const std::string links = kern.substr(0, trenner);
        const std::string rechts = kern.substr(trenner + 1);
        if (links.size() > 3 || rechts.size() != 1) return 0;
        zehntel = std::atoi(links.c_str()) * 10 + std::atoi(rechts.c_str());
    }
    if (zehntel < 10 || zehntel > 400) return 0;
    return zehntel;
}

float Einstellungen::zoomFaktor(float zoom) const {
    return zoomFaktorSchluessel(zoomZuSchluessel(zoom));
}

float Einstellungen::zoomFaktorSchluessel(int zehntel) const {
    const auto it = zoomEmpfindlichkeit.find(zehntel);
    if (it == zoomEmpfindlichkeit.end()) return 1.0f;
    return std::clamp(it->second, 0.1f, 3.0f);
}

void Einstellungen::setzeZoomFaktorSchluessel(int zehntel, float faktor) {
    if (zehntel < 10 || zehntel > 400) return;
    zoomEmpfindlichkeit[zehntel] = std::clamp(faktor, 0.1f, 3.0f);
}

} // namespace milly
