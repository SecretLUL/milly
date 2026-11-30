#include "core/build.h"

#include "core/values.h"
#include "core/random.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace milly {

bool Bau::leer() const {
    return anzahl() == 0;
}

int Bau::anzahl() const {
    int n = 0;
    for (const std::string& t : teil) n += t.empty() ? 0 : 1;
    return n;
}

std::string alsText(const Bau& bau) {
    std::string text;
    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        const std::string& id = bau.teil[static_cast<std::size_t>(i)];
        if (id.empty()) continue;
        if (!text.empty()) text += ',';
        text += slotKennung(static_cast<Slot>(i));
        text += '=';
        text += id;
    }
    if (bau.rauch) {
        if (!text.empty()) text += ',';
        text += "taktisch=rauch";
    }
    return text.empty() ? "-" : text;
}

Bau bauAusText(const std::string& text) {
    Bau bau;
    std::size_t anfang = 0;
    while (anfang < text.size()) {
        std::size_t ende = text.find(',', anfang);
        if (ende == std::string::npos) ende = text.size();
        const std::string eintrag = text.substr(anfang, ende - anfang);
        const std::size_t gleich = eintrag.find('=');
        if (gleich != std::string::npos) {
            if (eintrag.substr(0, gleich) == "taktisch") {
                bau.rauch = eintrag.substr(gleich + 1) == "rauch";
            } else if (const std::optional<Slot> slot = slotAusKennung(eintrag.substr(0, gleich))) {
                bau.in(*slot) = eintrag.substr(gleich + 1);
            }
        }
        anfang = ende + 1;
    }
    return bau;
}

const AttachmentWerte* findeAttachment(const Werte& werte, const std::string& id, WaffenKlasse klasse) {
    if (id.empty()) return nullptr;
    for (const AttachmentWerte& a : werte.attachments) {
        if (a.id == id && a.klasse == klasse) return &a;
    }
    return nullptr;
}

int bereinige(Bau& bau, const Werte& werte, WaffenKlasse klasse) {
    int entfernt = 0;
    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        std::string& id = bau.teil[static_cast<std::size_t>(i)];
        if (id.empty()) continue;
        const AttachmentWerte* a = findeAttachment(werte, id, klasse);
        if (a && a->slot != static_cast<Slot>(i) && bau.in(a->slot).empty()) {
            // Das Teil steckt im falschen Slot, sein eigener ist frei: umstecken. So bleibt z. B.
            // ein alter Bau mit "kosmetik=anhaenger" (vor M4b) richtig erhalten.
            bau.in(a->slot) = id;
            id.clear();
            continue;
        }
        if (!a || a->slot != static_cast<Slot>(i)) {
            id.clear();
            ++entfernt;
        }
    }
    return entfernt;
}

std::vector<const AttachmentWerte*> teileVon(const Werte& werte, const Bau& bau, WaffenKlasse klasse) {
    std::vector<const AttachmentWerte*> teile;
    for (int i = 0; i < SLOT_ANZAHL; ++i) {
        const AttachmentWerte* a = findeAttachment(werte, bau.teil[static_cast<std::size_t>(i)], klasse);
        if (a && a->slot == static_cast<Slot>(i)) teile.push_back(a);
    }
    return teile;
}

std::vector<const AttachmentWerte*> teileFuer(const Werte& werte, WaffenKlasse klasse) {
    std::vector<const AttachmentWerte*> teile;
    for (const AttachmentWerte& a : werte.attachments) {
        if (a.klasse == klasse) teile.push_back(&a);
    }
    return teile;
}

bool hatSlot(const Werte& werte, WaffenKlasse klasse, Slot slot) {
    for (const AttachmentWerte& a : werte.attachments) {
        if (a.klasse == klasse && a.slot == slot) return true;
    }
    return false;
}

WaffenWerte berechneWaffe(const Werte& werte, const Bau& bau, WaffenKlasse klasse) {
    WaffenWerte w = werte.grundwaffe(klasse);
    float gewicht = w.gewichtKg;
    float magazin = static_cast<float>(w.magazin);

    for (const AttachmentWerte* a : teileVon(werte, bau, klasse)) {
        // Weniger oder mehr Kugeln pro Schuss (z. B. Flintenlaufgeschoss statt Schrot):
        // Der Schaden aller Kugeln zusammen bleibt gleich und verteilt sich neu.
        if (a->kugeln > 0 && a->kugeln != w.kugeln) {
            w.schaden *= static_cast<float>(w.kugeln) / static_cast<float>(a->kugeln);
            w.kugeln = a->kugeln;
        }
        w.schaden *= 1.0f + a->schaden;
        w.feuerrate *= 1.0f + a->feuerrate;
        w.reichweiteVoll *= 1.0f + a->reichweite;
        w.reichweiteMin *= 1.0f + a->reichweite;
        w.rueckstossHoch *= 1.0f + a->rueckstossHoch;
        w.rueckstossSeite *= 1.0f + a->rueckstossSeite;
        w.streuungHuefte *= 1.0f + a->streuungHuefte;
        w.streuungZiel *= 1.0f + a->streuungZiel;
        w.zielzeit *= 1.0f + a->zielzeit;
        w.sprintZuSchuss *= 1.0f + a->sprintZuSchuss;
        w.laufTempoFaktor *= 1.0f + a->laufTempo;
        w.zielTempoFaktor *= 1.0f + a->zielTempo;
        w.rutschTempoFaktor *= 1.0f + a->rutschTempo;
        w.nachladezeit *= 1.0f + a->nachladezeit;
        w.nachladenLeer *= 1.0f + a->nachladezeit; // M5a: auch das Chambern geht schneller
        w.lautstaerke *= 1.0f + a->lautstaerke;
        w.muendungsfeuerFaktor *= 1.0f + a->muendungsfeuer;
        w.schadenUngepanzertFaktor *= 1.0f + a->schadenUngepanzert;
        w.schadenGepanzertFaktor *= 1.0f + a->schadenGepanzert;
        magazin *= 1.0f + a->magazin;
        w.durchschlag += a->durchschlag;
        gewicht += a->gewichtKg;
        w.ziehen *= 1.0f + a->ziehen;
        w.schrotStreuung *= 1.0f + a->schrotStreuung;
        w.wackeln *= 1.0f + a->wackeln;
        w.helmDurchschlag = w.helmDurchschlag || a->helmDurchschlag;
        if (a->ohnePumpe) w.pumpe = false;
        if (a->keinEinzelnNachladen) w.einzelnNachladen = false;
        if (a->hatProjektilWirkung) w.projektilWirkung = a->projektilWirkung;
        if (a->explosionsRadiusFest > 0.0f) w.explosionsRadius += a->explosionsRadiusFest;
        w.explosionsRadius *= 1.0f + a->explosionsRadius;
        w.projektilTempo *= 1.0f + a->projektilTempo;
        if (a->projektilZuender > 0.0f) w.projektilZuender = a->projektilZuender;
        w.schnellePatronen = std::max(w.schnellePatronen, a->schnellePatronen);

        // Eine angebaute Optik ersetzt auch eine fest eingebaute (Sniper-Einschub: das 8x-Zielfernrohr der
        // L115A3); ihr eigener Zoom gilt dann, auch „kein Zoom“ beim Rotpunkt. Ohne eingebaute Optik ist das
        // dasselbe wie vorher (der Grundzoom ist dort 0).
        if (a->optik != OptikArt::Keine) {
            w.optik = a->optik;
            w.zoom = a->zoom;
        }
        if (a->zoom > 0.0f) w.zoom = a->zoom;
        if (a->unterlauf != UnterlaufArt::Keine) w.unterlauf = a->unterlauf;
        w.schalldaempfer = w.schalldaempfer || a->schalldaempfer;
        w.leuchtspur = w.leuchtspur && !a->leuchtspurAus;
        w.laser = w.laser || a->laser;
        w.lampe = w.lampe || a->lampe;
        w.feuermodi = w.feuermodi || a->feuermodi;
        if (a->zweibeinRueckstoss != 0.0f) {
            w.zweibein = true;
            w.zweibeinFaktor *= 1.0f + a->zweibeinRueckstoss;
        }
        w.schnellesNachladenFaktor *= 1.0f + a->schnellesNachladen;
        w.feuerstossFeuerrateFaktor *= 1.0f + a->feuerstossFeuerrate;
        if (a->brandDauer > 0.0f && a->brandSchadenProSekunde > 0.0f) {
            w.brandSchadenProSekunde += a->brandSchadenProSekunde;
            w.brandDauer = std::max(w.brandDauer, a->brandDauer);
        }
    }

    w.magazin = std::max(1, static_cast<int>(std::lround(magazin)));
    w.durchschlag = std::max(w.durchschlag, 0.0f);
    w.muendungsfeuerFaktor = std::max(w.muendungsfeuerFaktor, 0.0f);
    w.lautstaerke = std::max(w.lautstaerke, 0.0f);
    w.zweibeinFaktor = std::max(w.zweibeinFaktor, 0.0f);

    // Gewicht: Jedes Kilogramm über dem Grundgewicht bremst.
    w.gewichtGesamt = std::max(gewicht, 0.1f);
    const float mehr = w.gewichtGesamt - werte.grundwaffe(klasse).gewichtKg;
    const GewichtWerte& g = werte.gewicht;
    w.zielzeit *= std::max(1.0f + g.zielzeitProKg * mehr, 0.3f);
    w.sprintZuSchuss *= std::max(1.0f + g.sprintZuSchussProKg * mehr, 0.3f);
    w.laufTempoFaktor *= std::clamp(1.0f - g.laufTempoProKg * mehr, 0.4f, 1.3f);
    w.zielTempoFaktor = std::clamp(w.zielTempoFaktor, 0.5f, 1.45f);
    w.rutschTempoFaktor = std::clamp(w.rutschTempoFaktor, 0.6f, 1.35f);
    w.zielzeit = std::max(w.zielzeit, 0.02f);
    w.ziehen = std::max(w.ziehen, 0.05f);
    if (w.kugeln <= 1) w.schrotStreuung = 0.0f;

    // Optik mit Zoom: Das Sichtfeld wird beim Zielen enger, und die Maus wird
    // im selben Maß langsamer (sonst wäre das Bild nicht mehr zu kontrollieren).
    if (w.zoom > 0.0f) {
        const float grundZoom = 1.0f / std::max(w.zielSichtfeld, 0.01f);
        w.zielEmpfindlichkeit *= std::min(grundZoom / w.zoom, 1.0f);
        w.zielSichtfeld = 1.0f / w.zoom;
    }
    return w;
}

bool hatVorteil(const AttachmentWerte& a) {
    // Werte, bei denen MEHR besser ist.
    if (a.schaden > 0 || a.feuerrate > 0 || a.reichweite > 0 || a.laufTempo > 0 || a.zielTempo > 0 || a.rutschTempo > 0 ||
        a.magazin > 0) {
        return true;
    }
    if (a.schadenUngepanzert > 0 || a.schadenGepanzert > 0 || a.durchschlag > 0) return true;
    // Werte, bei denen WENIGER besser ist.
    if (a.rueckstossHoch < 0 || a.rueckstossSeite < 0 || a.streuungHuefte < 0 || a.streuungZiel < 0) return true;
    if (a.zielzeit < 0 || a.sprintZuSchuss < 0 || a.nachladezeit < 0 || a.lautstaerke < 0 || a.muendungsfeuer < 0) return true;
    // Besonderes Verhalten.
    if (a.optik != OptikArt::Keine || a.zoom > 0 || a.unterlauf != UnterlaufArt::Keine) return true;
    if (a.schalldaempfer || a.leuchtspurAus || a.laser || a.lampe || a.feuermodi) return true;
    if (a.zweibeinRueckstoss < 0 || a.schnellesNachladen < 0 || a.feuerstossFeuerrate > 0) return true;
    if (a.brandDauer > 0 && a.brandSchadenProSekunde > 0) return true;
    // M4: schneller ziehen; Schrotflinte (enger trifft weiter, breiter trifft nah
    // leichter; eine einzelne Kugel trifft weit), ohne Pumpen, Patronenhalter.
    if (a.ziehen < 0 || a.schrotStreuung != 0 || a.kugeln > 0 || a.ohnePumpe) return true;
    if (a.schnellePatronen > 0 && a.schnellesNachladen < 0) return true;
    // Sniper-Einschub: weniger Wackeln im Zielfernrohr, Schuss durch den Helm.
    if (a.wackeln < 0 || a.helmDurchschlag) return true;
    // Projektilwaffen (M32 GL, Taktische Armbrust): größerer Radius, schnellere Flugbahn, Schnelllader, Bolzen-Umbauten.
    if (a.explosionsRadius > 0 || a.explosionsRadiusFest > 0 || a.projektilTempo > 0 || a.keinEinzelnNachladen ||
        a.hatProjektilWirkung) {
        return true;
    }
    return false;
}

Bau generiereLeihWaffeBau(const Werte& werte, WaffenKlasse klasse, std::uint32_t saat) {
    Bau bau;
    Zufall rng(saat != 0u ? static_cast<std::uint64_t>(saat) : 0xA11CE5u);
    const std::vector<const AttachmentWerte*> alle = teileFuer(werte, klasse);
    if (alle.empty()) return bau;

    std::array<std::vector<const AttachmentWerte*>, SLOT_ANZAHL> jeSlot;
    for (const AttachmentWerte* t : alle) {
        const std::size_t s = static_cast<std::size_t>(t->slot);
        if (s < jeSlot.size()) jeSlot[s].push_back(t);
    }

    // Gameplay-Slots deterministisch voll ausrüsten (Umbau-Kit optional zu 40 %).
    for (int s = 0; s < SLOT_ANZAHL; ++s) {
        const Slot slot = static_cast<Slot>(s);
        const auto& liste = jeSlot[static_cast<std::size_t>(s)];
        if (liste.empty()) continue;

        if (slot == Slot::Kosmetik) {
            // Bevorzugt Animiert / Reaktiv / Metall-Skins für echten Legendär-Glanz.
            std::vector<const AttachmentWerte*> topSkins;
            for (const AttachmentWerte* t : liste) {
                if (t->skinKategorie == SkinKategorie::Animiert || t->skinKategorie == SkinKategorie::Reaktiv) {
                    topSkins.push_back(t);
                }
            }
            if (topSkins.empty()) {
                for (const AttachmentWerte* t : liste) {
                    if (t->skinKategorie == SkinKategorie::Metall) topSkins.push_back(t);
                }
            }
            const auto& pool = topSkins.empty() ? liste : topSkins;
            bau.in(slot) = pool[rng.ganzzahl(static_cast<std::uint32_t>(pool.size()))]->id;
        } else if (slot == Slot::UmbauKit) {
            if (rng.ganzzahl(10) < 4) {
                bau.in(slot) = liste[rng.ganzzahl(static_cast<std::uint32_t>(liste.size()))]->id;
            }
        } else {
            bau.in(slot) = liste[rng.ganzzahl(static_cast<std::uint32_t>(liste.size()))]->id;
        }
    }

    bereinige(bau, werte, klasse);
    return bau;
}

std::vector<Kennzahl> kennzahlen(const WaffenWerte& w) {
    std::vector<Kennzahl> k;
    auto zahl = [&k](const char* name, const char* einheit, float wert, float min, float max, bool hoeher,
                     int stellen) { k.push_back({name, einheit, wert, min, max, hoeher, stellen}); };
    // Die Bereiche der Balken passen zur Waffe (eine Schrotflinte hat z. B. viel
    // mehr Schaden pro Schuss und viel weniger Feuerrate als eine MP).
    const bool schrot = w.klasse == WaffenKlasse::Schrotflinte || w.klasse == WaffenKlasse::Aa12;
    const bool pistole = istPistole(w.klasse);
    const bool schwerePistole = w.klasse == WaffenKlasse::Deagle || w.klasse == WaffenKlasse::Revolver;
    const bool sniper = w.klasse == WaffenKlasse::Scharfschuetze;
    const bool lmg = w.klasse == WaffenKlasse::Lmg;
    const bool dmr = w.klasse == WaffenKlasse::Dmr;
    const bool rpg = w.klasse == WaffenKlasse::Rpg;
    const bool flamme = w.klasse == WaffenKlasse::Flammenwerfer;
    const bool werfer = w.klasse == WaffenKlasse::Granatwerfer || w.projektil;
    zahl("Schaden", "", w.schaden * static_cast<float>(std::max(w.kugeln, 1)), 0.0f,
         rpg ? 1500.0f : ((schrot || werfer) ? 260.0f : (sniper ? 200.0f : ((dmr || schwerePistole) ? 140.0f : 75.0f))), true, 0);
    zahl("Feuerrate", "/min", w.feuerrate, (schrot || sniper || werfer || dmr || schwerePistole) ? 0.0f : 180.0f,
         (schrot || sniper || werfer) ? 450.0f : ((dmr || schwerePistole) ? 700.0f : 2000.0f), true, 0);
    if (werfer) {
        zahl("Explosionsradius", "m", w.explosionsRadius, 0.0f, rpg ? 11.0f : 10.0f, true, 1);
        zahl("Flugtempo", "m/s", w.projektilTempo, 0.0f, 160.0f, true, 0);
    } else {
        zahl("Reichweite", "m", w.reichweiteVoll, 0.0f, sniper ? 150.0f : (dmr ? 100.0f : 60.0f), true, 0);
    }
    zahl("Rückstoß hoch", "°", w.rueckstossHoch, 0.0f,
         rpg ? 18.0f : ((schrot || sniper || werfer || schwerePistole) ? 15.0f : (dmr ? 7.0f : (lmg ? 5.0f : 4.5f))), false, 2);
    zahl("Rückstoß seitlich", "°", w.rueckstossSeite, 0.0f,
         (schrot || sniper || werfer || schwerePistole) ? 4.5f : ((dmr || lmg) ? 2.5f : 2.3f), false, 2);
    zahl("Hüftstreuung", "°", w.streuungHuefte, 0.0f, sniper ? 10.0f : (dmr ? 6.0f : 4.5f), false, 2);
    // Der Granatwerfer zielt schon nackt langsamer als ein Sturmgewehr (0,30 s); mit dem schwersten Bau
    // sind es 0,49 s. Sein Balken reicht deshalb weiter als der der leichten Waffen (0,45 s).
    zahl("Zielzeit", "s", w.zielzeit, 0.0f,
         (sniper || lmg || rpg) ? 0.85f : ((werfer || dmr || flamme || w.klasse == WaffenKlasse::Aa12) ? 0.6f : 0.45f), false, 3);
    zahl("Sprint zu Schuss", "s", w.sprintZuSchuss, 0.0f, (sniper || lmg || rpg) ? 0.6f : 0.45f, false, 3);
    zahl("Lauftempo", "%", 100.0f * w.laufTempoFaktor, 75.0f, 135.0f, true, 0);
    zahl("Tempo im Visier", "%", 100.0f * w.zielTempoFaktor, 50.0f, 150.0f, true, 0);
    zahl("Rutsch-Tempo", "%", 100.0f * w.rutschTempoFaktor, 60.0f, 140.0f, true, 0);
    zahl("Nachladezeit", "s", w.nachladezeit, 0.0f, w.klasse == WaffenKlasse::Schrotflinte ? 1.0f : ((lmg || flamme) ? 7.0f : 4.5f), false, 2);
    zahl("Magazin", "", static_cast<float>(w.magazin), 0.0f,
         w.klasse == WaffenKlasse::Schrotflinte ? 12.0f
         : (w.klasse == WaffenKlasse::Aa12 ? 24.0f
            : (werfer ? 12.0f : (sniper ? 24.0f : (dmr ? 40.0f : ((lmg || flamme) ? 220.0f : 80.0f))))),
         true, 0);
    zahl("Lautstärke", "%", 100.0f * w.lautstaerke, 0.0f, (sniper || lmg || schwerePistole || rpg) ? 220.0f : 140.0f, false, 0);
    if (!werfer) zahl("Durchschlag", "cm", 100.0f * w.durchschlag, 0.0f, 50.0f, true, 0);
    zahl("Gegen Ungepanzerte", "%", 100.0f * w.schadenUngepanzertFaktor, 50.0f, 150.0f, true, 0);
    zahl("Gegen Panzerung", "%", 100.0f * w.schadenGepanzertFaktor, 50.0f, rpg ? 340.0f : 280.0f, true, 0);
    zahl("Zoom", "x", w.zoom > 0.0f ? w.zoom : 1.0f / std::max(w.zielSichtfeld, 0.01f), 1.0f, 8.0f, true, 1);
    zahl("Ziehen", "s", w.ziehen, 0.0f, 1.2f, false, 2);
    // Sniper-Einschub: nur bei Waffen, die im Visier wackeln (sonst bliebe die Liste wie vorher).
    if (sniper || w.wackeln > 0.0f) zahl("Wackeln im Visier", "°", w.wackeln, 0.0f, 1.4f, false, 2);
    // Das M249 wiegt nackt 7,5 kg und mit dem schwersten Bau 14,0 kg: Es braucht einen längeren Balken als die L115A3.
    // Der M2 Flammenwerfer erreicht mit Zusatztank + schweren Teilen ~9,7 kg -> teilt sich die 12-kg-Skala mit der RPG-7.
    zahl("Gewicht", "kg", w.gewichtGesamt, pistole ? 0.0f : 0.8f,
         pistole ? 5.0f : (lmg ? 16.0f : (sniper ? 13.0f : ((rpg || flamme) ? 12.0f : 9.0f))), false, 2);
    return k;
}

std::array<KernBalken, KERNBALKEN_ANZAHL> kernBalken(const WaffenWerte& w) {
    // x / (x + halb): steigt immer weiter, erreicht 1 aber nie. `halb` ist der Wert, bei dem der Balken halb voll ist.
    auto saettigung = [](float x, float halb) { return x <= 0.0f ? 0.0f : x / (x + halb); };
    auto norm = [](float x, float von, float bis) { return std::clamp((x - von) / (bis - von), 0.0f, 1.0f); };

    std::array<KernBalken, KERNBALKEN_ANZAHL> b{};
    const int kugeln = std::max(w.kugeln, 1);
    const float schaden = w.schaden * static_cast<float>(kugeln);
    b[0] = {KernBalkenArt::Schaden, saettigung(schaden, 70.0f), schaden, kugeln, false};
    b[1] = {KernBalkenArt::Feuerrate, saettigung(w.feuerrate, 500.0f), w.feuerrate, 1, false};
    // Projektilwaffen (M32 GL, Armbrust, RPG-7) haben keinen Schadensabfall: Ihre „Reichweite“ ist das Flugtempo.
    if (w.projektil) b[2] = {KernBalkenArt::Reichweite, saettigung(w.projektilTempo, 70.0f), w.projektilTempo, 1, true};
    else b[2] = {KernBalkenArt::Reichweite, saettigung(w.reichweiteVoll, 35.0f), w.reichweiteVoll, 1, false};

    // Kontrolle: alles, was den Schuss vom Ziel wegträgt (Rückstoß, Streuung, Wackeln). Weniger ist besser.
    const float unruhe = w.rueckstossHoch + 0.7f * w.rueckstossSeite + 0.35f * w.streuungHuefte + w.streuungZiel +
                         0.8f * w.wackeln + 0.1f * w.schrotStreuung;
    const float kontrolle = 1.0f / (1.0f + std::max(unruhe, 0.0f) / 4.9f);
    b[3] = {KernBalkenArt::Kontrolle, kontrolle, 100.0f * kontrolle, 1, false};

    // Mobilität: wie schnell du dich mit der Waffe bewegst (Laufen, im Visier, Rutschen).
    const float mobilitaet = std::clamp(0.60f * norm(w.laufTempoFaktor, 0.70f, 1.20f) + 0.25f * norm(w.zielTempoFaktor, 0.6f, 1.4f) +
                                            0.15f * norm(w.rutschTempoFaktor, 0.6f, 1.4f),
                                        0.03f, 1.0f);
    b[4] = {KernBalkenArt::Mobilitaet, mobilitaet, 100.0f * mobilitaet, 1, false};

    // Handhabung: wie schnell die Waffe schussbereit ist (Zielen, Sprint zu Schuss, Ziehen, Nachladen).
    // Einzelnachladen zählt als vier Patronen, damit ein größeres Röhrenmagazin die Wertung nicht verschlechtert.
    const float nachladen = w.einzelnNachladen ? 4.0f * w.nachladezeit : w.nachladezeit;
    const float handhabung = std::clamp(1.0f - (0.40f * norm(w.zielzeit, 0.08f, 0.60f) + 0.20f * norm(w.sprintZuSchuss, 0.06f, 0.50f) +
                                                0.15f * norm(w.ziehen, 0.25f, 1.0f) + 0.25f * norm(nachladen, 1.0f, 5.5f)),
                                        0.03f, 1.0f);
    b[5] = {KernBalkenArt::Handhabung, handhabung, 100.0f * handhabung, 1, false};
    return b;
}

std::vector<WeitereAenderung> weitereAenderungen(const WaffenWerte& v, const WaffenWerte& n) {
    std::vector<WeitereAenderung> liste;
    auto zahl = [&liste](const char* kennung, float vorher, float nachher, const char* einheit, int stellen, int richtung) {
        // richtung: +1 höher ist besser, -1 niedriger ist besser, 0 weder noch.
        const float schwelle = 0.5f * std::pow(10.0f, -static_cast<float>(stellen));
        if (std::fabs(nachher - vorher) < schwelle) return;
        liste.push_back({kennung, false, vorher, nachher, einheit, stellen, nachher > vorher ? richtung : -richtung});
    };
    auto schalter = [&liste](const char* kennung, bool vorher, bool nachher, int wertungWennDa = 1) {
        if (vorher == nachher) return;
        liste.push_back({kennung, true, vorher ? 1.0f : 0.0f, nachher ? 1.0f : 0.0f, "", 0, nachher ? wertungWennDa : -wertungWennDa});
    };
    auto zoomVon = [](const WaffenWerte& w) { return w.zoom > 0.0f ? w.zoom : 1.0f / std::max(w.zielSichtfeld, 0.01f); };

    zahl("magazin", static_cast<float>(v.magazin), static_cast<float>(n.magazin), "", 0, 1);
    zahl("lautstaerke", 100.0f * v.lautstaerke, 100.0f * n.lautstaerke, "%", 0, -1);
    zahl("muendungsfeuer", 100.0f * v.muendungsfeuerFaktor, 100.0f * n.muendungsfeuerFaktor, "%", 0, -1);
    zahl("gegen_panzerung", 100.0f * v.schadenGepanzertFaktor, 100.0f * n.schadenGepanzertFaktor, "%", 0, 1);
    zahl("gegen_ungepanzerte", 100.0f * v.schadenUngepanzertFaktor, 100.0f * n.schadenUngepanzertFaktor, "%", 0, 1);
    zahl("durchschlag", 100.0f * v.durchschlag, 100.0f * n.durchschlag, "cm", 0, 1);
    zahl("explosionsradius", v.explosionsRadius, n.explosionsRadius, "m", 1, 1);
    zahl("zoom", zoomVon(v), zoomVon(n), "x", 1, 0);
    zahl("kugeln", static_cast<float>(std::max(v.kugeln, 1)), static_cast<float>(std::max(n.kugeln, 1)), "", 0, 0);
    zahl("brandschaden", v.brandSchadenProSekunde, n.brandSchadenProSekunde, "/s", 0, 1);
    zahl("zweibein", 100.0f * v.zweibeinFaktor, 100.0f * n.zweibeinFaktor, "%", 0, -1);
    zahl("zweites_nachladen", 100.0f * v.schnellesNachladenFaktor, 100.0f * n.schnellesNachladenFaktor, "%", 0, -1);
    zahl("feuerstoss", 100.0f * v.feuerstossFeuerrateFaktor, 100.0f * n.feuerstossFeuerrateFaktor, "%", 0, 1);
    zahl("schnelle_patronen", static_cast<float>(v.schnellePatronen), static_cast<float>(n.schnellePatronen), "", 0, 1);

    // Visiere ohne Zoom (das Zielfernrohr steht schon als Zoom-Zeile da).
    if (v.optik != n.optik) {
        auto optikKennung = [](OptikArt o) -> const char* {
            switch (o) {
            case OptikArt::Rotpunkt: return "optik_rotpunkt";
            case OptikArt::Holo: return "optik_holo";
            case OptikArt::Waermebild: return "optik_waermebild";
            default: return nullptr;
            }
        };
        if (const char* neu = optikKennung(n.optik)) schalter(neu, false, true);
        else if (const char* alt = optikKennung(v.optik)) schalter(alt, true, false);
    }
    if (v.unterlauf != n.unterlauf) {
        auto unterlaufKennung = [](UnterlaufArt u) -> const char* {
            switch (u) {
            case UnterlaufArt::Granatwerfer: return "unterlauf_granatwerfer";
            case UnterlaufArt::Schrotflinte: return "unterlauf_schrot";
            default: return nullptr;
            }
        };
        if (const char* neu = unterlaufKennung(n.unterlauf)) schalter(neu, false, true);
        else if (const char* alt = unterlaufKennung(v.unterlauf)) schalter(alt, true, false);
    }
    if (v.projektilWirkung != n.projektilWirkung) {
        auto wirkungKennung = [](ProjektilWirkung p) -> const char* {
            switch (p) {
            case ProjektilWirkung::Sprengbolzen: return "sprengbolzen";
            case ProjektilWirkung::Blendbolzen: return "blendbolzen";
            case ProjektilWirkung::Rauchbolzen: return "rauchbolzen";
            default: return nullptr;
            }
        };
        if (const char* neu = wirkungKennung(n.projektilWirkung)) schalter(neu, false, true);
        else if (const char* alt = wirkungKennung(v.projektilWirkung)) schalter(alt, true, false);
    }
    schalter("laser", v.laser, n.laser);
    schalter("lampe", v.lampe, n.lampe);
    schalter("feuermodi", v.feuermodi, n.feuermodi);
    schalter("keine_leuchtspur", !v.leuchtspur, !n.leuchtspur);
    schalter("helm_durchschlag", v.helmDurchschlag, n.helmDurchschlag);
    schalter("ohne_pumpe", !v.pumpe, !n.pumpe);
    schalter("trommel_nachladen", !v.einzelnNachladen, !n.einzelnNachladen);
    return liste;
}

PraxisWerte berechnePraxisWerte(const Werte& werte, const WaffenWerte& w, float referenzDistanz) {
    PraxisWerte p;
    const float soldatHp = std::max(werte.soldat.gesundheit, 1.0f);
    const float distanz = std::max(referenzDistanz, 0.0f);
    p.soldatGesundheit = soldatHp;
    p.referenzDistanz = distanz;

    const float kugeln = static_cast<float>(std::max(w.kugeln, 1));
    const float schutz = std::max(w.schadenUngepanzertFaktor, 0.0f);

    auto abfallBei = [&](float d) {
        if (d <= w.reichweiteVoll) return 1.0f;
        if (d >= w.reichweiteMin || w.reichweiteMin <= w.reichweiteVoll) return w.schadenMinFaktor;
        const float t = (d - w.reichweiteVoll) / (w.reichweiteMin - w.reichweiteVoll);
        return 1.0f + (w.schadenMinFaktor - 1.0f) * t;
    };
    auto schadenBei = [&](float d, bool kopf) {
        const float zone = kopf ? w.kopfFaktor : w.koerperFaktor;
        return std::max(0.0f, w.schaden * kugeln * zone * abfallBei(d) * schutz);
    };
    auto trefferFuer = [&](float schadenProSchuss) {
        if (schadenProSchuss <= 1.0e-4f) return 99;
        return std::max(1, static_cast<int>(std::ceil((soldatHp - 1.0e-4f) / schadenProSchuss)));
    };

    const float fernDistanz = std::max(w.reichweiteMin, w.reichweiteVoll + 1.0f);
    p.schadenNah = schadenBei(0.0f, false);
    p.schadenFern = schadenBei(fernDistanz, false);
    p.schadenKopfNah = schadenBei(0.0f, true);
    p.schadenKopfFern = schadenBei(fernDistanz, true);

    p.koerperTrefferNah = trefferFuer(p.schadenNah);
    p.koerperTrefferFern = trefferFuer(p.schadenFern);
    p.kopfTrefferNah = trefferFuer(p.schadenKopfNah);
    p.kopfTrefferFern = trefferFuer(p.schadenKopfFern);
    p.koerperTreffer25m = trefferFuer(schadenBei(distanz, false));
    p.kopfTreffer25m = trefferFuer(schadenBei(distanz, true));

    const float nachladenEinzel =
        w.einzelnNachladen ? w.nachladezeit * (w.schnellePatronen > 0 ? w.schnellesNachladenFaktor : 1.0f) : w.nachladezeit;
    float nachladenVollLeer = 0.0f;
    if (w.einzelnNachladen) {
        const int gesamt = std::max(w.magazin, 1);
        const int schnell = std::clamp(w.schnellePatronen, 0, gesamt);
        nachladenVollLeer = static_cast<float>(schnell) * w.nachladezeit * w.schnellesNachladenFaktor +
                            static_cast<float>(gesamt - schnell) * w.nachladezeit + w.nachladenLeer;
    } else {
        nachladenVollLeer = w.nachladezeit + w.nachladenLeer;
    }
    p.nachladenTaktisch = std::max(nachladenEinzel, 0.0f);
    p.nachladenLeer = std::max(nachladenVollLeer, 0.0f);
    p.einzelnNachladen = w.einzelnNachladen;

    const float schussAbstand = 60.0f / std::max(w.feuerrate, 1.0f);
    // Bei Einzelschuss-Waffen (Magazin = 1, z. B. Armbrust) bestimmt das Nachladen die echte Zeit zwischen zwei Schüssen.
    const float effektiverAbstand = (w.magazin <= 1) ? std::max(schussAbstand, p.nachladenLeer) : schussAbstand;
    p.dps = p.schadenNah / std::max(effektiverAbstand, 1.0e-4f);

    const float flugZeit = w.projektil ? (distanz / std::max(w.projektilTempo, 1.0f)) : 0.0f;
    p.ttkKoerper25m = static_cast<float>(std::max(0, p.koerperTreffer25m - 1)) * effektiverAbstand + flugZeit;
    p.ttkKopf25m = static_cast<float>(std::max(0, p.kopfTreffer25m - 1)) * effektiverAbstand + flugZeit;

    p.magazin = std::max(w.magazin, 1);
    p.gewichtKg = w.gewichtGesamt > 0.0f ? w.gewichtGesamt : w.gewichtKg;
    p.hoerweiteMeter = std::max(0.0f, werte.wahrnehmung.hoerweiteSchuss * w.lautstaerke);
    return p;
}

// --- Loadout (M4) ---------------------------------------------------------------

Loadout loadoutMit(const Bau& sturmgewehr) {
    Loadout l;
    l.bauVon(WaffenKlasse::Sturmgewehr) = sturmgewehr;
    l.bauVon(WaffenKlasse::Sturmgewehr).rauch = false;
    l.rauch = sturmgewehr.rauch;
    l.taktik = sturmgewehr.rauch ? TaktikArt::Rauch : TaktikArt::Blend;
    return l;
}

namespace {

// Der Kopf eines Loadout-Texts: Waffenplätze, Tödlich/Taktik/Feld, Perks, Kill-Serien (nur bei Abweichung vom Standard).
std::string loadoutKopf(const Loadout& l) {
    std::string text = std::string("primaer=") + waffenKennung(l.primaer);
    if (l.sekundaer != WaffenKlasse::Pistole) text += std::string(";sekundaer=") + waffenKennung(l.sekundaer);
    if (l.spezial != WaffenKlasse::Granatwerfer) text += std::string(";spezial=") + waffenKennung(l.spezial);
    if (l.toedlich != ToedlichArt::Splitter) text += std::string(";toedlich=") + toedlichKennung(l.toedlich);
    const TaktikArt takt = (l.taktik == TaktikArt::Blend && l.rauch) ? TaktikArt::Rauch : l.taktik;
    if (takt != TaktikArt::Blend) text += std::string(";taktisch=") + taktikKennung(takt);
    if (l.feld != FeldAusruestungArt::Munitionskiste) text += std::string(";feld=") + feldKennung(l.feld);
    std::string perks;
    for (const std::string& perk : l.perks) {
        if (perk.empty()) continue;
        perks += (perks.empty() ? "" : ",") + perk;
    }
    if (!perks.empty()) text += ";perks=" + perks;
    if (l.killstreaks != STANDARD_KILLSTREAKS) {
        text += ";killstreaks=";
        for (int i = 0; i < KILLSTREAK_PLAETZE; ++i) {
            if (i > 0) text += ',';
            text += killstreakKennung(l.killstreaks[static_cast<std::size_t>(i)]);
        }
    }
    return text;
}

// Hängt den Bau einer Waffe an (nichts, wenn nichts angebaut ist).
void haengeBauAn(std::string& text, const Loadout& l, WaffenKlasse klasse) {
    Bau bau = l.baue[static_cast<std::size_t>(klasse)];
    bau.rauch = false;
    if (bau.leer()) return;
    text += ';';
    text += waffenKennung(klasse);
    text += ':';
    text += alsText(bau);
}

} // namespace

std::string alsText(const Loadout& l) {
    std::string text = loadoutKopf(l);
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) haengeBauAn(text, l, static_cast<WaffenKlasse>(i));
    return text;
}

std::string alsTextMitgenommen(const Loadout& l) {
    std::string text = loadoutKopf(l);
    haengeBauAn(text, l, l.primaer);
    if (l.sekundaer != l.primaer) haengeBauAn(text, l, l.sekundaer);
    if (l.spezial != l.primaer && l.spezial != l.sekundaer) haengeBauAn(text, l, l.spezial);
    return text;
}

Loadout loadoutAusText(const std::string& text) {
    // Alter Text (vor M4): nur der Bau des Sturmgewehrs, z. B. "optik=rotpunkt,taktisch=rauch".
    if (text.find(';') == std::string::npos && text.find(':') == std::string::npos &&
        text.rfind("primaer=", 0) != 0 && text.rfind("sekundaer=", 0) != 0 && text.rfind("spezial=", 0) != 0 &&
        text.rfind("perks=", 0) != 0 && text.rfind("killstreaks=", 0) != 0) {
        return loadoutMit(bauAusText(text));
    }
    Loadout l;
    std::size_t anfang = 0;
    while (anfang <= text.size()) {
        std::size_t ende = text.find(';', anfang);
        if (ende == std::string::npos) ende = text.size();
        const std::string teil = text.substr(anfang, ende - anfang);
        const std::size_t doppel = teil.find(':');
        const std::size_t gleich = teil.find('=');
        if (doppel != std::string::npos && (gleich == std::string::npos || doppel < gleich)) {
            if (const std::optional<WaffenKlasse> k = waffeAusKennung(teil.substr(0, doppel))) {
                Bau bau = bauAusText(teil.substr(doppel + 1));
                bau.rauch = false;
                l.bauVon(*k) = bau;
            }
        } else if (gleich != std::string::npos) {
            const std::string name = teil.substr(0, gleich), wert = teil.substr(gleich + 1);
            if (name == "primaer") {
                if (const std::optional<WaffenKlasse> k = waffeAusKennung(wert); k && istPrimaer(*k)) l.primaer = *k;
            } else if (name == "sekundaer") {
                if (const std::optional<WaffenKlasse> k = waffeAusKennung(wert); k && istSekundaer(*k)) l.sekundaer = *k;
            } else if (name == "spezial") {
                if (const std::optional<WaffenKlasse> k = waffeAusKennung(wert); k && istSpezial(*k)) l.spezial = *k;
            } else if (name == "toedlich") {
                if (const std::optional<ToedlichArt> ta = toedlichAusKennung(wert)) l.toedlich = *ta;
            } else if (name == "taktisch") {
                if (const std::optional<TaktikArt> ta = taktikAusKennung(wert)) {
                    l.taktik = *ta;
                    l.rauch = (*ta == TaktikArt::Rauch);
                } else {
                    l.rauch = wert == "rauch";
                    l.taktik = l.rauch ? TaktikArt::Rauch : TaktikArt::Blend;
                }
            } else if (name == "feld") {
                if (const std::optional<FeldAusruestungArt> fa = feldAusKennung(wert)) l.feld = *fa;
            } else if (name == "perks") {
                std::size_t a = 0;
                std::size_t platz = 0;
                while (a <= wert.size() && platz < l.perks.size()) {
                    std::size_t e = wert.find(',', a);
                    if (e == std::string::npos) e = wert.size();
                    if (e > a) l.perks[platz++] = wert.substr(a, e - a);
                    a = e + 1;
                }
            } else if (name == "killstreaks") {
                std::size_t a = 0;
                std::size_t platz = 0;
                while (a <= wert.size() && platz < l.killstreaks.size()) {
                    std::size_t e = wert.find(',', a);
                    if (e == std::string::npos) e = wert.size();
                    if (e > a) {
                        if (const std::optional<KillstreakArt> ks = killstreakAusKennung(wert.substr(a, e - a))) {
                            l.killstreaks[platz] = *ks;
                        }
                    }
                    ++platz;
                    a = e + 1;
                }
            }
        }
        anfang = ende + 1;
    }
    return l;
}

int bereinige(Loadout& l, const Werte& werte) {
    int entfernt = 0;
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        entfernt += bereinige(l.baue[static_cast<std::size_t>(i)], werte, static_cast<WaffenKlasse>(i));
        l.baue[static_cast<std::size_t>(i)].rauch = false;
    }
    entfernt += ordnePerks(l.perks, werte);
    entfernt += ordneKillstreaks(l.killstreaks);
    if (!istPrimaer(l.primaer)) l.primaer = WaffenKlasse::Sturmgewehr;
    if (!istSpezial(l.spezial)) l.spezial = WaffenKlasse::Granatwerfer;
    if (perkWirkung(werte, l).dritterWaffenplatz) {
        // Mit Perk „Waffenmeister“ gehört eine zuvor gewählte Spezialwaffe in Platz 3, Platz 2 wird die Pistole.
        if (istSpezial(l.sekundaer)) {
            l.spezial = l.sekundaer;
            l.sekundaer = WaffenKlasse::Pistole;
        }
        if (!istPistole(l.sekundaer)) l.sekundaer = WaffenKlasse::Pistole;
    } else if (!istSekundaer(l.sekundaer)) {
        l.sekundaer = WaffenKlasse::Pistole;
    }
    if (l.taktik == TaktikArt::Blend && l.rauch) l.taktik = TaktikArt::Rauch;
    l.rauch = (l.taktik == TaktikArt::Rauch);
    return entfernt;
}

int anzahlWaffenPlaetze(const Loadout& loadout, const Werte& werte) {
    return perkWirkung(werte, loadout).dritterWaffenplatz ? 3 : 2;
}

bool istImLoadout(const Loadout& loadout, const Werte& werte, WaffenKlasse klasse) {
    const int n = anzahlWaffenPlaetze(loadout, werte);
    for (int i = 0; i < n; ++i) {
        if (loadout.waffeImPlatz(i) == klasse) return true;
    }
    return false;
}

bool perkPasstInPlatz(const Werte& werte, const std::string& id, int platz) {
    const PerkWerte* p = findePerk(werte, id);
    return p && platz >= 0 && platz < PERK_PLAETZE && (p->platz == 0 || p->platz == platz + 1);
}

int ordneKillstreaks(std::array<KillstreakArt, KILLSTREAK_PLAETZE>& killstreaks) {
    int korrigiert = 0;
    std::array<bool, KILLSTREAK_ANZAHL> benutzt{};
    std::array<bool, KILLSTREAK_PLAETZE> gueltig{};
    for (int i = 0; i < KILLSTREAK_PLAETZE; ++i) {
        const std::size_t idx = static_cast<std::size_t>(killstreaks[static_cast<std::size_t>(i)]);
        if (idx < static_cast<std::size_t>(KILLSTREAK_ANZAHL) && !benutzt[idx]) {
            benutzt[idx] = true;
            gueltig[static_cast<std::size_t>(i)] = true;
        } else {
            ++korrigiert;
        }
    }
    for (int i = 0; i < KILLSTREAK_PLAETZE; ++i) {
        if (gueltig[static_cast<std::size_t>(i)]) continue;
        for (int k = 0; k < KILLSTREAK_ANZAHL; ++k) {
            if (!benutzt[static_cast<std::size_t>(k)]) {
                killstreaks[static_cast<std::size_t>(i)] = static_cast<KillstreakArt>(k);
                benutzt[static_cast<std::size_t>(k)] = true;
                break;
            }
        }
    }
    return korrigiert;
}

void setzeKillstreakPlatz(Loadout& loadout, int platz, KillstreakArt art) {
    if (platz < 0 || platz >= KILLSTREAK_PLAETZE) return;
    if (static_cast<std::size_t>(art) >= static_cast<std::size_t>(KILLSTREAK_ANZAHL)) return;
    const std::size_t ziel = static_cast<std::size_t>(platz);
    if (loadout.killstreaks[ziel] == art) return;
    for (std::size_t i = 0; i < loadout.killstreaks.size(); ++i) {
        if (i != ziel && loadout.killstreaks[i] == art) {
            loadout.killstreaks[i] = loadout.killstreaks[ziel];
            break;
        }
    }
    loadout.killstreaks[ziel] = art;
}

int ordnePerks(std::array<std::string, PERK_PLAETZE>& liste, const Werte& werte) {
    std::array<std::string, PERK_PLAETZE> perks;
    int entfernt = 0;
    // Erst die Perks mit festem Platz: Der erste eines Platzes gewinnt.
    for (const std::string& id : liste) {
        if (id.empty()) continue;
        const PerkWerte* p = findePerk(werte, id);
        if (!p) {
            ++entfernt;
            continue;
        }
        if (p->platz < 1) continue;
        std::string& ziel = perks[static_cast<std::size_t>(std::min(p->platz, PERK_PLAETZE) - 1)];
        if (ziel.empty()) ziel = id;
        else ++entfernt;
    }
    // Dann die ohne festen Platz (alte perks.toml): auf die freien Plätze, keiner doppelt.
    for (const std::string& id : liste) {
        const PerkWerte* p = findePerk(werte, id);
        if (!p || p->platz >= 1) continue;
        bool gesetzt = std::find(perks.begin(), perks.end(), id) != perks.end();
        if (gesetzt) {
            ++entfernt;
            continue;
        }
        for (std::string& ziel : perks) {
            if (!ziel.empty()) continue;
            ziel = id;
            gesetzt = true;
            break;
        }
        if (!gesetzt) ++entfernt;
    }
    liste = perks;
    return entfernt;
}

PerkWirkung perkWirkung(const Werte& werte, const Loadout& l) {
    PerkWirkung w;
    // Die Perk-Regel gilt auch hier (je Platz einer), falls ein Loadout nicht bereinigt ankommt.
    std::array<std::string, PERK_PLAETZE> geordnet = l.perks;
    ordnePerks(geordnet, werte);
    for (const std::string& id : geordnet) {
        const PerkWerte* p = findePerk(werte, id);
        if (!p) continue;
        w.nachladeFaktor *= 1.0f + p->nachladezeit;
        w.sprintZuSchussFaktor *= 1.0f + p->sprintZuSchuss;
        w.platteFaktor *= 1.0f + p->platteEinsetzen;
        w.schrittHoerFaktor *= 1.0f + p->schrittHoerweite;
        w.regenerationFaktor *= 1.0f + p->regenerationVerzoegerung;
        w.beuteFaktor *= 1.0f + p->beuteChance;
        w.aufhebenFaktor *= 1.0f + p->aufhebenDauer;
        w.splitterGranaten += p->splitterGranaten;
        w.taktischeGranaten += p->taktischeGranaten;
        w.westenPlatten += p->westenPlatten;
        w.reserveMagazine += p->reserveMagazine;
        w.reservePatronenSchrot += p->reservePatronenSchrot;
        w.dritterWaffenplatz = w.dritterWaffenplatz || p->dritterWaffenplatz;
        w.reserveSpezial += p->reserveSpezial;
        for (int k = 0; k < WAFFEN_ANZAHL; ++k) {
            w.reserveSpezialWaffe[static_cast<std::size_t>(k)] += p->reserveSpezialFuer(static_cast<WaffenKlasse>(k));
        }
    }
    w.nachladeFaktor = std::max(w.nachladeFaktor, 0.05f);
    w.sprintZuSchussFaktor = std::max(w.sprintZuSchussFaktor, 0.05f);
    w.platteFaktor = std::max(w.platteFaktor, 0.05f);
    w.schrittHoerFaktor = std::max(w.schrittHoerFaktor, 0.0f);
    w.regenerationFaktor = std::max(w.regenerationFaktor, 0.0f);
    w.beuteFaktor = std::max(w.beuteFaktor, 0.0f);
    w.aufhebenFaktor = std::max(w.aufhebenFaktor, 0.05f);
    return w;
}

// --- Gespeicherte Loadouts -----------------------------------------------------

namespace {

int kompaktiereLoadoutPlaetze(BauSpeicher& speicher) {
    std::array<Loadout, BAU_PLAETZE> neuPlatz{};
    std::array<bool, BAU_PLAETZE> neuBelegt{};
    const int altAktiv = speicher.aktiverPlatz;
    int neuAktiv = 0;
    bool aktivGefunden = false;
    int n = 0;
    for (int i = 0; i < BAU_PLAETZE; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        if (!speicher.belegt[idx]) continue;
        neuPlatz[static_cast<std::size_t>(n)] = speicher.platz[idx];
        neuBelegt[static_cast<std::size_t>(n)] = true;
        if (i == altAktiv) {
            neuAktiv = n;
            aktivGefunden = true;
        }
        ++n;
    }
    speicher.platz = std::move(neuPlatz);
    speicher.belegt = neuBelegt;
    speicher.aktiverPlatz = aktivGefunden ? neuAktiv : 0;
    if (n > 0) speicher.aktiverPlatz = std::clamp(speicher.aktiverPlatz, 0, n - 1);
    return n;
}

} // namespace

int anzahlLoadoutPlaetze(const BauSpeicher& speicher) {
    int n = 0;
    for (bool b : speicher.belegt) {
        if (b) ++n;
    }
    return n;
}

void normalisiereLoadoutPlaetze(BauSpeicher& speicher, const Loadout& fallback) {
    const int n = kompaktiereLoadoutPlaetze(speicher);
    if (n == 0) {
        speicher.platz[0] = fallback;
        speicher.belegt[0] = true;
        speicher.aktiverPlatz = 0;
    }
}

int fuegeLoadoutPlatzHinzu(BauSpeicher& speicher, const Loadout& vorlage) {
    normalisiereLoadoutPlaetze(speicher, speicher.aktuell);
    const int n = anzahlLoadoutPlaetze(speicher);
    if (n >= BAU_PLAETZE) return -1;
    const std::size_t idx = static_cast<std::size_t>(n);
    speicher.platz[idx] = vorlage;
    speicher.belegt[idx] = true;
    speicher.aktiverPlatz = n;
    speicher.aktuell = vorlage;
    return n;
}

bool loescheLoadoutPlatz(BauSpeicher& speicher, int index) {
    const int n = kompaktiereLoadoutPlaetze(speicher);
    if (n <= 1 || index < 0 || index >= n) return false;
    for (int i = index; i + 1 < n; ++i) {
        speicher.platz[static_cast<std::size_t>(i)] = speicher.platz[static_cast<std::size_t>(i + 1)];
        speicher.belegt[static_cast<std::size_t>(i)] = speicher.belegt[static_cast<std::size_t>(i + 1)];
    }
    speicher.platz[static_cast<std::size_t>(n - 1)] = Loadout{};
    speicher.belegt[static_cast<std::size_t>(n - 1)] = false;
    if (speicher.aktiverPlatz == index) {
        speicher.aktiverPlatz = std::min(index, n - 2);
    } else if (speicher.aktiverPlatz > index) {
        --speicher.aktiverPlatz;
    }
    speicher.aktiverPlatz = std::clamp(speicher.aktiverPlatz, 0, n - 2);
    speicher.aktuell = speicher.platz[static_cast<std::size_t>(speicher.aktiverPlatz)];
    return true;
}

std::string alsText(const Aussehen& aussehen) {
    std::string aus;
    auto dazu = [&aus](const char* name, const std::string& id) {
        if (id.empty()) return;
        if (!aus.empty()) aus += ',';
        aus += name;
        aus += '=';
        aus += id;
    };
    dazu("skin", aussehen.skin);
    dazu("kopf", aussehen.kopf);
    dazu("gesicht", aussehen.gesicht);
    dazu("ruecken", aussehen.ruecken);
    dazu("bild", aussehen.bild);
    dazu("banner", aussehen.banner);
    return aus.empty() ? std::string("-") : aus;
}

Aussehen aussehenAusText(const std::string& text) {
    Aussehen aussehen;
    std::size_t anfang = 0;
    while (anfang < text.size()) {
        std::size_t ende = text.find(',', anfang);
        if (ende == std::string::npos) ende = text.size();
        const std::string eintrag = text.substr(anfang, ende - anfang);
        anfang = ende + 1;
        const std::size_t gleich = eintrag.find('=');
        if (gleich == std::string::npos) continue;
        const std::string name = eintrag.substr(0, gleich);
        const std::string id = eintrag.substr(gleich + 1);
        // Kennungen bestehen nur aus a-z, 0-9 und _ (so prüft es auch values.cpp); alles andere wird verworfen.
        bool gut = !id.empty() && id.size() <= 40;
        for (const char c : id) gut = gut && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
        if (!gut) continue;
        if (name == "skin") aussehen.skin = id;
        else if (name == "kopf") aussehen.kopf = id;
        else if (name == "gesicht") aussehen.gesicht = id;
        else if (name == "ruecken") aussehen.ruecken = id;
        else if (name == "bild") aussehen.bild = id;
        else if (name == "banner") aussehen.banner = id;
    }
    return aussehen;
}

std::string alsText(const BauSpeicher& speicher) {
    std::string aus;
    aus += "# Loadouts von Milly. Wird von der Werkbank geschrieben (Taste B im Spiel).\n";
    aus += "# primaer = Primaerwaffe, taktisch = taktische Granate, danach der Bau jeder Waffe.\n";
    aus += "aktuell = \"" + alsText(speicher.aktuell) + "\"\n";
    // Spieler-Profil: nur wenn etwas gewählt ist (alte Dateien und alte Tests bleiben Zeichen für Zeichen gleich).
    if (!speicher.aussehen.leer()) aus += "aussehen = \"" + alsText(speicher.aussehen) + "\"\n";
    if (speicher.aktiverPlatz >= 0 && speicher.aktiverPlatz < BAU_PLAETZE &&
        speicher.belegt[static_cast<std::size_t>(speicher.aktiverPlatz)]) {
        aus += "aktiv = " + std::to_string(speicher.aktiverPlatz + 1) + "\n";
    }
    for (int i = 0; i < BAU_PLAETZE; ++i) {
        if (!speicher.belegt[static_cast<std::size_t>(i)]) continue;
        aus += "platz_" + std::to_string(i + 1) + " = \"" + alsText(speicher.platz[static_cast<std::size_t>(i)]) + "\"\n";
    }
    return aus;
}

BauSpeicher bauSpeicherAusText(const std::string& text, const Werte& werte) {
    BauSpeicher speicher;
    bool hatAktiv = false;
    std::size_t anfang = 0;
    while (anfang <= text.size()) {
        std::size_t ende = text.find('\n', anfang);
        if (ende == std::string::npos) ende = text.size();
        std::string zeile = text.substr(anfang, ende - anfang);
        anfang = ende + 1;
        // Sehr einfaches Format wie bei den Einstellungen: "name = wert", Kommentare mit #.
        const std::size_t raute = zeile.find('#');
        if (raute != std::string::npos) zeile.erase(raute);
        const std::size_t gleich = zeile.find('=');
        if (gleich == std::string::npos) continue;
        std::string name = zeile.substr(0, gleich), wert = zeile.substr(gleich + 1);
        auto kuerze = [](std::string& s) {
            const std::size_t a = s.find_first_not_of(" \t\r\""), b = s.find_last_not_of(" \t\r\"");
            s = a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        kuerze(name);
        kuerze(wert);
        if (wert.empty()) continue;

        if (name == "aktiv") {
            const int nummer = std::atoi(wert.c_str());
            if (nummer >= 1 && nummer <= BAU_PLAETZE) {
                speicher.aktiverPlatz = nummer - 1;
                hatAktiv = true;
            }
            continue;
        }
        if (name == "aussehen") {
            speicher.aussehen = aussehenAusText(wert);
            continue;
        }

        Loadout bau = loadoutAusText(wert);
        bereinige(bau, werte);
        if (name == "aktuell") {
            speicher.aktuell = bau;
        } else if (name.rfind("platz_", 0) == 0) {
            const int nummer = std::atoi(name.c_str() + 6);
            if (nummer >= 1 && nummer <= BAU_PLAETZE) {
                speicher.platz[static_cast<std::size_t>(nummer - 1)] = bau;
                speicher.belegt[static_cast<std::size_t>(nummer - 1)] = true;
            }
        }
    }
    if (!hatAktiv || speicher.aktiverPlatz < 0 || speicher.aktiverPlatz >= BAU_PLAETZE ||
        !speicher.belegt[static_cast<std::size_t>(speicher.aktiverPlatz)]) {
        int treffer = -1;
        for (int i = 0; i < BAU_PLAETZE; ++i) {
            if (speicher.belegt[static_cast<std::size_t>(i)] && speicher.platz[static_cast<std::size_t>(i)] == speicher.aktuell) {
                treffer = i;
                break;
            }
        }
        if (treffer < 0) {
            for (int i = 0; i < BAU_PLAETZE; ++i) {
                if (speicher.belegt[static_cast<std::size_t>(i)]) {
                    treffer = i;
                    break;
                }
            }
        }
        speicher.aktiverPlatz = treffer >= 0 ? treffer : 0;
    }
    return speicher;
}

BauSpeicher ladeBauSpeicher(const std::string& datei, const Werte& werte) {
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) return BauSpeicher{};
    std::string inhalt((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
    return bauSpeicherAusText(inhalt, werte);
}

bool speichereBauSpeicher(const BauSpeicher& speicher, const std::string& datei) {
    std::ofstream aus(datei, std::ios::binary);
    if (!aus) return false;
    const std::string inhalt = alsText(speicher);
    aus.write(inhalt.data(), static_cast<std::streamsize>(inhalt.size()));
    return static_cast<bool>(aus);
}

} // namespace milly
