// Hauptprogramm der Darstellung: Ton der Spielereignisse (Refactoring Phase 6d, aus main.cpp verschoben) –
// Schussklänge, Verdeckung durch Wände, Raum-Hall, Umgebungs-Grundton, die Ereignis-Klänge eines Takts,
// die Entscheidung für Herzschlag/gedämpften Ton bei wenig Gesundheit und der Ton pro Bild (aus spiele()).
#include "client/main_internal.h"

#include "client/effects.h"
#include "client/coop_client.h"
#include "client/options.h"
#include "client/audio_extras.h"
#include "core/tick.h"

#include <algorithm>
#include <cmath>

namespace milly::haupt_intern {

namespace {

bool istBossTyp(GegnerTyp t) {
    return t == GegnerTyp::Juggernaut || t == GegnerTyp::Pyromane || t == GegnerTyp::Phantom ||
           t == GegnerTyp::Techniker || t == GegnerTyp::KommandantVex;
}

int findeNaechstenBoss(const std::vector<SoldatZustand>& soldaten, Vec3 ort, GegnerTyp typ, float maxAbstand) {
    int bester = -1;
    float besteDist = maxAbstand;
    for (std::size_t i = 0; i < soldaten.size(); ++i) {
        const SoldatZustand& g = soldaten[i];
        if (!g.lebt || g.puppe || g.typ != typ) continue;
        const float d = laenge((g.figur.pos + Vec3{0.0f, 1.0f, 0.0f}) - ort);
        if (d < besteDist) {
            besteDist = d;
            bester = static_cast<int>(i);
        }
    }
    return bester;
}

bool istBossInNaehe(const std::vector<SoldatZustand>& soldaten, Vec3 ort, float maxAbstand) {
    for (const SoldatZustand& g : soldaten) {
        if (!g.lebt || g.puppe || !istBossTyp(g.typ)) continue;
        if (laenge((g.figur.pos + Vec3{0.0f, 1.0f, 0.0f}) - ort) < maxAbstand) return true;
    }
    return false;
}

} // namespace

// Schuss der eigenen Waffe (M4: jede Waffe klingt anders), mit oder ohne Schalldämpfer.
Klang schussKlang(std::uint8_t waffe, bool gedaempft) {
    switch (static_cast<WaffenKlasse>(waffe)) {
    case WaffenKlasse::Mp: return gedaempft ? Klang::SchussMpGedaempft : Klang::SchussMp;
    case WaffenKlasse::Schrotflinte: return gedaempft ? Klang::SchussSchrotGedaempft : Klang::SchussSchrot;
    case WaffenKlasse::Pistole: return gedaempft ? Klang::SchussPistoleGedaempft : Klang::SchussPistole;
    case WaffenKlasse::Scharfschuetze: return gedaempft ? Klang::SchussSniperGedaempft : Klang::SchussSniper;
    case WaffenKlasse::Lmg: return gedaempft ? Klang::SchussLmgGedaempft : Klang::SchussLmg;
    case WaffenKlasse::Granatwerfer: return Klang::SchussGranatwerfer;
    case WaffenKlasse::Dmr: return gedaempft ? Klang::SchussDmrGedaempft : Klang::SchussDmr;
    case WaffenKlasse::SturmgewehrLeise: return Klang::SchussVal;
    case WaffenKlasse::Deagle: return gedaempft ? Klang::SchussDeagleGedaempft : Klang::SchussDeagle;
    case WaffenKlasse::Revolver: return Klang::SchussRevolver;
    case WaffenKlasse::Aa12: return gedaempft ? Klang::SchussAa12Gedaempft : Klang::SchussAa12;
    case WaffenKlasse::P90: return gedaempft ? Klang::SchussP90Gedaempft : Klang::SchussP90;
    case WaffenKlasse::Vector: return gedaempft ? Klang::SchussVectorGedaempft : Klang::SchussVector;
    case WaffenKlasse::Armbrust: return Klang::SchussArmbrust;
    case WaffenKlasse::Rpg: return Klang::SchussRpg;
    case WaffenKlasse::Flammenwerfer: return Klang::SchussFlammenwerfer;
    case WaffenKlasse::Sturmgewehr: break;
    }
    return gedaempft ? Klang::SchussGedaempft : Klang::Schuss;
}

// M5c, Schritt 11: Liegt eine Wand der Map zwischen Hörer und Schallquelle?
bool schallVerdeckt(const std::vector<Block>& bloecke, Vec3 hoerer, Vec3 ort) {
    const Vec3 diff = ort - hoerer;
    const float abst = laenge(diff);
    if (abst < 0.8f) return false;
    const Vec3 dir = diff * (1.0f / abst);
    const float maxAbst = abst - 0.35f;
    for (const Block& b : bloecke) {
        if (b.art == BlockArt::Markierung) continue;
        // Schnelle Kugel-Vorauswahl
        const float r = 0.5f * laenge(b.groesse) + 0.1f;
        const Vec3 zuBlock = b.mitte - hoerer;
        const float proj = skalar(zuBlock, dir);
        if (proj < -r || proj > maxAbst + r) continue;
        const float d = strahlTrifftQuader(hoerer, dir, b.lage());
        if (d > 0.25f && d < maxAbst) return true;
    }
    return false;
}

// M5c, Schritt 11: Raum-Hall je nach Umgebung (Halle stark, Büro/Container mittel, Freifläche trocken).
float raumHallAnteil(Szene szene, const std::vector<Block>& bloecke, Vec3 auge) {
    if (szene == Szene::Wellen) {
        // Große Halle im Norden: x -24..16, z -39..-15, Höhe 9 m
        if (auge.x >= -24.2f && auge.x <= 16.2f && auge.z >= -39.2f && auge.z <= -14.8f && auge.y < 9.2f) return 0.50f;
        // Bürogebäude im Westen: x -54..-30, z -24..-8, Höhe bis Dach 6,8 m
        if (auge.x >= -54.2f && auge.x <= -29.8f && auge.z >= -24.2f && auge.z <= -7.8f && auge.y < 6.8f) return 0.32f;
        // Containerhof im Osten: x 28..60, z -32..10, unten zwischen Containern
        if (auge.x >= 28.0f && auge.x <= 60.0f && auge.z >= -32.0f && auge.z <= 10.0f && auge.y < 5.8f) return 0.24f;
        return 0.05f;
    }
    // Allgemeine kurze Geometrie-Probe für Testmap & Schießstand (5 Richtungen bis 10 m)
    const Vec3 richtungen[5] = {{0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}};
    int waende = 0;
    for (const Vec3& dir : richtungen) {
        for (const Block& b : bloecke) {
            if (b.art == BlockArt::Markierung || b.art == BlockArt::Boden) continue;
            const float d = strahlTrifftQuader(auge, dir, b.lage());
            if (d > 0.2f && d < 10.0f) {
                ++waende;
                break;
            }
        }
    }
    return std::clamp(0.05f + 0.055f * static_cast<float>(waende), 0.05f, 0.32f);
}

// M5c, Schritt 13: Umgebungs-Grundton je nach Zone (Wind, fernes Industrie-Brummen, Hallen-Grundton). Nie Stille.
void umgebungsZonen(Szene szene, Vec3 auge, float* wind, float* industrie, float* halle) {
    if (szene == Szene::Wellen) {
        // Große Halle im Norden
        if (auge.x >= -24.2f && auge.x <= 16.2f && auge.z >= -39.2f && auge.z <= -14.8f && auge.y < 9.2f) {
            *wind = 0.05f;
            *industrie = 0.18f;
            *halle = 0.90f;
            return;
        }
        // Bürogebäude im Westen
        if (auge.x >= -54.2f && auge.x <= -29.8f && auge.z >= -24.2f && auge.z <= -7.8f && auge.y < 6.8f) {
            *wind = 0.08f;
            *industrie = 0.22f;
            *halle = 0.65f;
            return;
        }
        // Containerhof im Osten
        if (auge.x >= 28.0f && auge.x <= 60.0f && auge.z >= -32.0f && auge.z <= 10.0f && auge.y < 5.8f) {
            *wind = 0.45f;
            *industrie = 0.80f;
            *halle = 0.10f;
            return;
        }
        *wind = 0.85f;
        *industrie = 0.55f;
        *halle = 0.0f;
        return;
    }
    *wind = 0.60f;
    *industrie = 0.20f;
    *halle = 0.0f;
}

// Macht die Ereignisse eines Takts hörbar.
// koopEigenerPlatz >= 0: Schüsse anderer Spieler werden 3D-räumlich an e.ort gespielt!
void spieleEreignisse(Ton& ton, const Welt& welt, Vec3 hoererOrt, Abwechslung& abwechslung, TonTaktZustand& tz,
                      int koopEigenerPlatz, bool allePlattenGebrochen) {
    ++tz.takt;
    const std::uint64_t weltTakt = welt.zustand().takt;
    if (weltTakt < tz.letzterWeltTakt) {
        tz.bossMerker.clear();
        tz.letzterBossRufTakt = -600;
    }
    tz.letzterWeltTakt = weltTakt;

    const std::vector<Block>& bloecke = welt.bloecke();
    auto istVerdeckt = [&](const Vec3& ort) { return schallVerdeckt(bloecke, hoererOrt, ort); };

    if (hatSpielregeln(welt.szene())) {
        const std::vector<SoldatZustand>& soldaten = welt.zustand().spiel.soldaten;
        if (tz.bossMerker.size() != soldaten.size()) tz.bossMerker.resize(soldaten.size());
        for (std::size_t i = 0; i < soldaten.size(); ++i) {
            const SoldatZustand& g = soldaten[i];
            BossStimmeMerker& m = tz.bossMerker[i];
            if (g.typ != m.typ) {
                m = BossStimmeMerker{};
                m.typ = g.typ;
            }
            if (!istBossTyp(g.typ) || g.puppe) {
                m.lebt = g.lebt;
                continue;
            }
            const Vec3 kopfOrt = g.figur.pos + Vec3{0.0f, 1.75f, 0.0f};
            if (m.lebt && !g.lebt) {
                // VEX-Tod läuft über EreignisArt::VexBesiegt; die 4 Mini-Bosse melden ihren Tod hier.
                if (g.typ == GegnerTyp::Juggernaut) {
                    ton.spiele(Klang::BossJuggernautTod, &kopfOrt, 1.0f, 1.0f, 0.02f, istVerdeckt(kopfOrt));
                } else if (g.typ == GegnerTyp::Pyromane) {
                    ton.spiele(Klang::BossPyroTod, &kopfOrt, 1.0f, 1.0f, 0.02f, istVerdeckt(kopfOrt));
                } else if (g.typ == GegnerTyp::Phantom) {
                    ton.spiele(Klang::BossPhantomTod, &kopfOrt, 1.0f, 1.0f, 0.02f, false);
                } else if (g.typ == GegnerTyp::Techniker) {
                    ton.spiele(Klang::BossTechnikerTod, &kopfOrt, 1.0f, 1.0f, 0.02f, istVerdeckt(kopfOrt));
                }
                m.lebt = false;
                m.spawnGesagt = false;
                continue;
            }
            if (g.lebt) {
                if (g.typ != GegnerTyp::KommandantVex && !m.spawnGesagt &&
                    (g.figur.anschlag > 0.25f || laenge(g.figur.pos - hoererOrt) < 30.0f)) {
                    m.spawnGesagt = true;
                    m.letzterRufTakt = tz.takt;
                    tz.letzterBossRufTakt = tz.takt;
                    if (g.typ == GegnerTyp::Juggernaut) {
                        ton.spiele(Klang::BossJuggernautSpawn, &kopfOrt, 1.0f, 1.0f, 0.25f, istVerdeckt(kopfOrt));
                    } else if (g.typ == GegnerTyp::Pyromane) {
                        ton.spiele(Klang::BossPyroSpawn, &kopfOrt, 1.0f, 1.0f, 0.05f, istVerdeckt(kopfOrt));
                    } else if (g.typ == GegnerTyp::Phantom) {
                        ton.spiele(Klang::BossPhantomSpawn, &kopfOrt, 1.0f, 1.0f, 0.05f, false);
                    } else if (g.typ == GegnerTyp::Techniker) {
                        ton.spiele(Klang::BossTechnikerSpawn, &kopfOrt, 1.0f, 1.0f, 0.05f, istVerdeckt(kopfOrt));
                    }
                } else if (g.typ == GegnerTyp::Juggernaut && g.figur.anschlag >= 0.58f && m.letzterAnschlag < 0.58f &&
                           tz.takt - m.letzterRufTakt >= 420 && tz.takt - tz.letzterBossRufTakt >= 90) {
                    ton.spiele(Klang::BossJuggernautMinigun, &kopfOrt, 1.0f, 1.0f, 0.08f, istVerdeckt(kopfOrt));
                    m.letzterRufTakt = tz.takt;
                    tz.letzterBossRufTakt = tz.takt;
                }
                m.lebt = true;
                m.letzterAnschlag = g.figur.anschlag;
            }
        }
    }

    const std::vector<Ereignis>& ereignisse = welt.ereignisse();
    // Prüfen, ob in diesem Takt ein Panzerungs-Körpertreffer vorkam (GegnerTreffer wert & 1).
    bool panzerTrefferImTakt = false;
    for (const Ereignis& e : ereignisse) {
        if (e.art == EreignisArt::GegnerTreffer && (e.wert & 1) != 0) panzerTrefferImTakt = true;
    }

    int medaillenImTakt = 0; // M5a, Schritt 6: mehrere Medaillen im selben Takt nacheinander, nicht übereinander
    for (const Ereignis& e : ereignisse) {
        const bool fremderSpieler = koopEigenerPlatz >= 0 && e.spieler >= 0 && e.spieler != koopEigenerPlatz;
        switch (e.art) {
        case EreignisArt::Testton: ton.spiele(Klang::Testton, &e.ort); break;
        case EreignisArt::Schuss: {
            const float lautVar = 0.96f + (abwechslung.tonhoehe(0.04f) - 1.0f);
            if (fremderSpieler) {
                ton.spiele(schussKlang(e.waffe, false), &e.ort, lautVar, abwechslung.tonhoehe(0.035f), e.verzoegerung,
                           istVerdeckt(e.ort));
                break;
            }
            ton.spiele(schussKlang(e.waffe, false), nullptr, lautVar, abwechslung.tonhoehe(0.035f), e.verzoegerung);
            // M5c: Die letzten Schüsse im Magazin klingen metallischer (man hört, dass es leer wird).
            if (hatSpielregeln(welt.szene())) {
                const SpielZustand& szTon = welt.zustand().spiel;
                const WaffenZustand& wz =
                    (szTon.spieler.ausgeblutet && szTon.zuschauer.aktiv) ? szTon.zuschauer.waffe : szTon.waffe;
                const int schwelle = std::max(2, wz.magazin / 5);
                if (wz.magazin >= 5 && wz.munition <= schwelle) {
                    const float fortschritt = 1.0f - static_cast<float>(std::max(wz.munition, 0)) / static_cast<float>(schwelle);
                    ton.spiele(Klang::MagazinKnapp, nullptr, 0.24f + 0.36f * fortschritt, 0.95f + 0.18f * fortschritt,
                               e.verzoegerung + 0.008f);
                }
            }
            break;
        }
        case EreignisArt::LeerKlick: ton.spiele(Klang::LeerKlick); break;
        case EreignisArt::NachladenStart: {
            const WaffenKlasse wk = static_cast<WaffenKlasse>(e.waffe);
            const bool einzeln = welt.waffe() && welt.waffe()->klasse == wk && welt.waffe()->einzelnNachladen;
            if (istPistole(wk) && !einzeln) ton.spiele(Klang::NachladenPistole);
            else if (wk != WaffenKlasse::Schrotflinte && !einzeln) ton.spiele(Klang::Nachladen);
            break;
        }
        case EreignisArt::NachladenEnde: break;
        case EreignisArt::Einschlag:
            // M5c: Einschläge werden materialabhängig (Beton, Metall, Holz + Querschläger) über Effekte ausgelöst.
            break;
        case EreignisArt::TrefferKoerper:
            ton.spiele(panzerTrefferImTakt ? Klang::HitmarkerPanzer : Klang::Hitmarker, nullptr, 1.0f,
                       abwechslung.tonhoehe(0.03f), e.verzoegerung);
            ton.spiele(Klang::TrefferKoerper, &e.ort, 0.75f, abwechslung.tonhoehe(0.10f), e.verzoegerung, istVerdeckt(e.ort));
            break;
        case EreignisArt::TrefferKopf:
            ton.spiele(Klang::Kopfschuss, nullptr, 1.0f, abwechslung.tonhoehe(0.025f), e.verzoegerung);
            break;
        case EreignisArt::Kill:
            ton.spiele(e.wert == 1 ? Klang::KopfschussKill : Klang::Kill, nullptr, 1.0f, abwechslung.tonhoehe(0.02f), e.verzoegerung);
            // M5c, Schritt 13: Steht ein anderer lebender Gegner in der Nähe, kommt kurz danach ein Funkruf ("Man down!" etc.).
            if (hatSpielregeln(welt.szene()) && tz.takt - tz.letzterKampfFunkTakt >= 330) {
                float naechste = 26.0f;
                const SoldatZustand* rufer = nullptr;
                for (const SoldatZustand& g : welt.zustand().spiel.soldaten) {
                    if (!g.lebt || g.puppe || istBossTyp(g.typ)) continue;
                    const float d = laenge(g.figur.pos - e.ort);
                    if (d > 0.8f && d < naechste) {
                        naechste = d;
                        rufer = &g;
                    }
                }
                if (rufer) {
                    const Vec3 rufOrt = rufer->figur.pos + Vec3{0.0f, 1.55f, 0.0f};
                    ton.spiele(Klang::GegnerFunkKampf, &rufOrt, 0.95f, abwechslung.tonhoehe(0.03f), 0.35f,
                               istVerdeckt(rufOrt));
                    tz.letzterKampfFunkTakt = tz.takt;
                }
            }
            break;
        case EreignisArt::GegnerSchuss:
            ton.spiele(Klang::GegnerSchuss, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f), e.verzoegerung, istVerdeckt(e.ort));
            break;
        case EreignisArt::Schritt:
            ton.spiele(Klang::Schritt, nullptr, 0.35f + 0.45f * e.staerke, abwechslung.tonhoehe(0.08f));
            if (e.staerke > 0.78f && (++tz.sprintSchrittZaehler % 2 == 0)) {
                ton.spiele(Klang::StoffSprint, nullptr, 0.55f, abwechslung.tonhoehe(0.07f));
            }
            break;
        case EreignisArt::Sprung:
            ton.spiele(Klang::Schritt, nullptr, 0.5f, 1.15f);
            ton.spiele(Klang::StoffSprint, nullptr, 0.65f, 1.08f);
            break;
        case EreignisArt::Landung:
            ton.spiele(Klang::Landung, nullptr, 0.4f + 0.6f * e.staerke, abwechslung.tonhoehe(0.06f));
            break;
        case EreignisArt::RutschenStart:
            ton.spiele(Klang::Rutschen, nullptr, 0.90f, abwechslung.tonhoehe(0.05f));
            break;
        case EreignisArt::Klettern:
            ton.spiele(Klang::Schritt, nullptr, 0.7f, 0.8f);
            ton.spiele(Klang::StoffSprint, nullptr, 0.85f, 0.92f);
            break;
        case EreignisArt::SpielerSchaden: ton.spiele(Klang::Schaden, nullptr, 1.0f, abwechslung.tonhoehe(0.08f)); break;
        case EreignisArt::SpielerTod: ton.spiele(Klang::Tod); break;
        case EreignisArt::Neustart:
            tz.bossMerker.clear();
            tz.letzterBossRufTakt = -600;
            break;
        case EreignisArt::SchussGedaempft: {
            const float lautVar = 0.96f + (abwechslung.tonhoehe(0.04f) - 1.0f);
            if (fremderSpieler) {
                ton.spiele(schussKlang(e.waffe, true), &e.ort, lautVar, abwechslung.tonhoehe(0.04f), e.verzoegerung,
                           istVerdeckt(e.ort));
                break;
            }
            ton.spiele(schussKlang(e.waffe, true), nullptr, lautVar, abwechslung.tonhoehe(0.04f), e.verzoegerung);
            if (hatSpielregeln(welt.szene())) {
                const SpielZustand& szTon = welt.zustand().spiel;
                const WaffenZustand& wz =
                    (szTon.spieler.ausgeblutet && szTon.zuschauer.aktiv) ? szTon.zuschauer.waffe : szTon.waffe;
                const int schwelle = std::max(2, wz.magazin / 5);
                if (wz.magazin >= 5 && wz.munition <= schwelle) {
                    const float fortschritt = 1.0f - static_cast<float>(std::max(wz.munition, 0)) / static_cast<float>(schwelle);
                    ton.spiele(Klang::MagazinKnapp, nullptr, 0.20f + 0.30f * fortschritt, 0.95f + 0.18f * fortschritt,
                               e.verzoegerung + 0.008f);
                }
            }
            break;
        }
        case EreignisArt::SchrotSchuss:
            ton.spiele(Klang::SchrotSchuss, fremderSpieler ? &e.ort : nullptr, 1.0f, abwechslung.tonhoehe(0.04f),
                       e.verzoegerung, fremderSpieler ? istVerdeckt(e.ort) : false);
            break;
        case EreignisArt::GranatAbschuss:
            ton.spiele(Klang::GranatAbschuss, fremderSpieler ? &e.ort : nullptr, 1.0f, abwechslung.tonhoehe(0.05f), 0.0f,
                       fremderSpieler ? istVerdeckt(e.ort) : false);
            break;
        case EreignisArt::Explosion:
            ton.spiele(Klang::Explosion, &e.ort, 1.0f, abwechslung.tonhoehe(0.08f), 0.0f, istVerdeckt(e.ort));
            break;
        case EreignisArt::FeuermodusWechsel: ton.spiele(Klang::Umschalten, nullptr, 1.0f, 1.0f); break;
        case EreignisArt::UnterlaufWechsel: ton.spiele(Klang::Umschalten, nullptr, 1.0f, 0.7f); break;
        case EreignisArt::ZweibeinAuf: ton.spiele(Klang::Umschalten, nullptr, 0.7f, 0.55f); break;
        // --- M3 ---
        case EreignisArt::SchrittMetall:
            ton.spiele(Klang::Schritt, nullptr, 0.25f + 0.35f * e.staerke, abwechslung.tonhoehe(0.08f));
            ton.spiele(Klang::MetallKlang, nullptr, 0.3f + 0.5f * e.staerke, abwechslung.tonhoehe(0.10f));
            if (e.staerke > 0.78f && (++tz.sprintSchrittZaehler % 2 == 0)) {
                ton.spiele(Klang::StoffSprint, nullptr, 0.55f, abwechslung.tonhoehe(0.07f));
            }
            break;
        case EreignisArt::GegnerSchritt:
            ton.spiele(Klang::Schritt, &e.ort, 0.35f + 0.4f * e.staerke, abwechslung.tonhoehe(0.10f), 0.0f, istVerdeckt(e.ort));
            if (++tz.gegnerSchrittZaehler % 3 == 0) {
                ton.spiele(Klang::GegnerAusruestung, &e.ort, 0.55f + 0.35f * e.staerke, abwechslung.tonhoehe(0.08f), 0.02f,
                           istVerdeckt(e.ort));
            }
            break;
        case EreignisArt::GegnerSchrot:
            ton.spiele(Klang::SchrotSchuss, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f) * 0.92f, e.verzoegerung, istVerdeckt(e.ort));
            break;
        case EreignisArt::GegnerMg:
            ton.spiele(Klang::GegnerSchuss, &e.ort, 1.0f, abwechslung.tonhoehe(0.04f) * 0.85f, e.verzoegerung, istVerdeckt(e.ort));
            break;
        // --- Neue Gegner (24.11.2026): vorhandene Klänge, vom Ort des Gegners aus ---
        case EreignisArt::GegnerLmg: // Juggernaut: das M249
            ton.spiele(Klang::SchussLmg, &e.ort, 1.0f, abwechslung.tonhoehe(0.04f) * 0.94f, e.verzoegerung, istVerdeckt(e.ort));
            break;
        case EreignisArt::GegnerMp: // Infiltrator: gedämpfte MP
            ton.spiele(Klang::SchussMpGedaempft, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f), e.verzoegerung, istVerdeckt(e.ort));
            break;
        case EreignisArt::GegnerSniper:
            ton.spiele(Klang::SchussSniper, &e.ort, 1.0f, abwechslung.tonhoehe(0.03f) * 0.96f, e.verzoegerung, istVerdeckt(e.ort));
            break;
        case EreignisArt::GegnerGranatwerfer: // Grenadier: der dumpfe Abschuss, dazu der Funkruf wie beim Granatwurf
            ton.spiele(Klang::SchussGranatwerfer, &e.ort, 1.0f, abwechslung.tonhoehe(0.04f), 0.0f, istVerdeckt(e.ort));
            if (laenge(e.ort - hoererOrt) > 1.8f) {
                ton.spiele(Klang::GegnerFunkGranate, &e.ort, 1.0f, abwechslung.tonhoehe(0.03f), 0.04f, istVerdeckt(e.ort));
                tz.letzterKampfFunkTakt = tz.takt;
            }
            break;
        case EreignisArt::GegnerMesser: // Infiltrator sticht zu (wert 1 = getroffen)
            ton.spiele(Klang::Wurf, &e.ort, 0.85f, abwechslung.tonhoehe(0.08f) * 1.25f, 0.0f, istVerdeckt(e.ort));
            if (e.wert == 1) ton.spiele(Klang::MesserTreffer, &e.ort, 0.75f, abwechslung.tonhoehe(0.06f), 0.0f, istVerdeckt(e.ort));
            break;
        case EreignisArt::GegnerSchrittSchwer: // Juggernaut: tief, schwer, mit klapperndem Gerät
            ton.spiele(Klang::Schritt, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f) * 0.62f, 0.0f, istVerdeckt(e.ort));
            ton.spiele(Klang::Landung, &e.ort, 0.9f, abwechslung.tonhoehe(0.05f) * 0.70f, 0.0f, istVerdeckt(e.ort));
            ton.spiele(Klang::GegnerAusruestung, &e.ort, 0.95f, abwechslung.tonhoehe(0.06f) * 0.78f, 0.03f, istVerdeckt(e.ort));
            break;
        case EreignisArt::GegnerNah: // Warnsignal: Ein Infiltrator ist ganz nah (zwei kurze, hohe Töne)
            ton.spiele(Klang::Entdeckt, nullptr, 1.0f, 1.45f);
            ton.spiele(Klang::Entdeckt, nullptr, 0.9f, 1.75f, 0.11f);
            break;
        case EreignisArt::GegnerSchrei: // Sprengläufer: Kampfschrei (0 = AAAAAAAA, 1 = FOR OUR LEADER, 2 = Zünder-Piep)
            if (e.wert == 2) {
                ton.spiele(Klang::BomberPiep, &e.ort, 1.0f, 1.0f, 0.0f, istVerdeckt(e.ort));
            } else if (e.wert == 1) {
                ton.spiele(Klang::BomberRuf, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f), 0.0f, istVerdeckt(e.ort));
            } else {
                ton.spiele(Klang::BomberSchrei, &e.ort, 1.0f, abwechslung.tonhoehe(0.06f), 0.0f, istVerdeckt(e.ort));
            }
            break;
        case EreignisArt::GegnerPistole: // Schildträger schießt mit der Pistole
            ton.spiele(Klang::SchussPistole, &e.ort, 0.95f, abwechslung.tonhoehe(0.05f) * 0.94f, e.verzoegerung,
                       istVerdeckt(e.ort));
            break;
        case EreignisArt::SchildTreffer: // Kugel prallt an der ballistischen Schildplatte ab
            ton.spiele(Klang::EinschlagMetall, &e.ort, 1.0f, abwechslung.tonhoehe(0.06f) * 0.92f, 0.0f, istVerdeckt(e.ort));
            ton.spiele(Klang::Querschlaeger, &e.ort, 0.55f, abwechslung.tonhoehe(0.08f), 0.01f, istVerdeckt(e.ort));
            if (!fremderSpieler) ton.spiele(Klang::HitmarkerPanzer, nullptr, 0.95f, abwechslung.tonhoehe(0.03f) * 0.85f);
            break;
        case EreignisArt::SchildFensterTreffer: // Glas-Sichtfenster im Schild getroffen (wert 1 = zerspringt)
            if (e.wert == 1) {
                ton.spiele(Klang::PlatteBruch, &e.ort, 1.0f, 1.35f, 0.0f, istVerdeckt(e.ort));
                ton.spiele(Klang::HelmTreffer, &e.ort, 0.90f, 1.25f, 0.02f, istVerdeckt(e.ort));
                if (!fremderSpieler) ton.spiele(Klang::HitmarkerPanzer, nullptr, 1.0f, 1.25f);
            } else {
                ton.spiele(Klang::HelmTreffer, &e.ort, 0.90f, abwechslung.tonhoehe(0.06f) * 1.18f, 0.0f, istVerdeckt(e.ort));
                if (!fremderSpieler) ton.spiele(Klang::HitmarkerPanzer, nullptr, 0.95f, abwechslung.tonhoehe(0.04f) * 1.12f);
            }
            break;
        case EreignisArt::MesserSchwung:
            if (fremderSpieler) {
                ton.spiele(Klang::Wurf, &e.ort, 0.45f, abwechslung.tonhoehe(0.08f) * 1.25f, 0.0f, istVerdeckt(e.ort));
            } else {
                ton.spiele(Klang::Wurf, nullptr, 0.50f, abwechslung.tonhoehe(0.08f) * 1.25f);
            }
            break;
        case EreignisArt::MesserTreffer:
            ton.spiele(Klang::MesserTreffer, &e.ort, 0.62f, abwechslung.tonhoehe(0.06f), 0.0f, istVerdeckt(e.ort));
            ton.spiele(Klang::TrefferKoerper, &e.ort, 0.48f, abwechslung.tonhoehe(0.08f), 0.0f, istVerdeckt(e.ort));
            if (!fremderSpieler) ton.spiele(Klang::Hitmarker, nullptr, 0.85f, 1.0f);
            break;
        case EreignisArt::GranateStift: ton.spiele(Klang::GranateStift, &e.ort, 1.0f, abwechslung.tonhoehe(0.04f)); break;
        case EreignisArt::GranateWurf:
            ton.spiele(Klang::Wurf, &e.ort, 1.0f, abwechslung.tonhoehe(0.08f), 0.0f, istVerdeckt(e.ort));
            if (!fremderSpieler && laenge(e.ort - hoererOrt) > 1.8f) {
                bool bossFunkGespielt = false;
                if (e.spieler < 0 && hatSpielregeln(welt.szene())) {
                    const std::vector<SoldatZustand>& soldaten = welt.zustand().spiel.soldaten;
                    const int pyroIdx = findeNaechstenBoss(soldaten, e.ort, GegnerTyp::Pyromane, 2.6f);
                    if (pyroIdx >= 0 && static_cast<std::size_t>(pyroIdx) < tz.bossMerker.size()) {
                        BossStimmeMerker& m = tz.bossMerker[static_cast<std::size_t>(pyroIdx)];
                        if (tz.takt - m.letzterRufTakt >= 240) {
                            ton.spiele(Klang::BossPyroGranate, &e.ort, 1.0f, 1.0f, 0.04f, istVerdeckt(e.ort));
                            m.letzterRufTakt = tz.takt;
                            tz.letzterBossRufTakt = tz.takt;
                        }
                        bossFunkGespielt = true;
                    } else {
                        const int techIdx = findeNaechstenBoss(soldaten, e.ort, GegnerTyp::Techniker, 2.6f);
                        if (techIdx >= 0 && static_cast<std::size_t>(techIdx) < tz.bossMerker.size()) {
                            BossStimmeMerker& m = tz.bossMerker[static_cast<std::size_t>(techIdx)];
                            if (tz.takt - m.letzterRufTakt >= 300) {
                                ton.spiele(Klang::BossTechnikerEmp, &e.ort, 1.0f, 1.0f, 0.04f, istVerdeckt(e.ort));
                                m.letzterRufTakt = tz.takt;
                                tz.letzterBossRufTakt = tz.takt;
                            }
                            bossFunkGespielt = true;
                        }
                    }
                }
                if (!bossFunkGespielt) {
                    ton.spiele(Klang::GegnerFunkGranate, &e.ort, 1.0f, abwechslung.tonhoehe(0.03f), 0.04f, istVerdeckt(e.ort));
                    tz.letzterKampfFunkTakt = tz.takt;
                }
            }
            break;
        case EreignisArt::GranateAbprall:
            ton.spiele(Klang::GranateAbprall, &e.ort, 0.4f + 0.6f * e.staerke, abwechslung.tonhoehe(0.08f), 0.0f, istVerdeckt(e.ort));
            break;
        case EreignisArt::BlendKnall:
            ton.spiele(Klang::BlendKnall, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f), 0.0f, istVerdeckt(e.ort));
            break;
        case EreignisArt::RauchStart:
            ton.spiele(Klang::RauchZischen, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f), 0.0f, istVerdeckt(e.ort));
            break;
        case EreignisArt::PlatteStart: ton.spiele(Klang::PlatteKlett, nullptr, 1.0f, abwechslung.tonhoehe(0.05f)); break;
        case EreignisArt::PlatteFertig: ton.spiele(Klang::Umschalten, nullptr, 0.8f, 0.6f); break;
        case EreignisArt::PlatteBruch:
            if (fremderSpieler) break;
            if (!allePlattenGebrochen) ton.spiele(Klang::PlatteBruch, nullptr, 1.0f, abwechslung.tonhoehe(0.06f));
            break;
        case EreignisArt::HelmTreffer:
            ton.spiele(Klang::HelmTreffer, &e.ort, 1.0f, abwechslung.tonhoehe(0.05f), 0.0f, istVerdeckt(e.ort));
            ton.spiele(Klang::HitmarkerPanzer, nullptr, 0.95f, abwechslung.tonhoehe(0.03f));
            break;
        case EreignisArt::HelmAb:
            ton.spiele(Klang::HelmTreffer, &e.ort, 1.0f, 0.75f, 0.0f, istVerdeckt(e.ort));
            if (hatSpielregeln(welt.szene())) {
                const int jugIdx = findeNaechstenBoss(welt.zustand().spiel.soldaten, e.ort, GegnerTyp::Juggernaut, 2.6f);
                if (jugIdx >= 0 && static_cast<std::size_t>(jugIdx) < tz.bossMerker.size()) {
                    ton.spiele(Klang::BossJuggernautHelm, &e.ort, 1.0f, 1.0f, 0.12f, istVerdeckt(e.ort));
                    tz.bossMerker[static_cast<std::size_t>(jugIdx)].letzterRufTakt = tz.takt;
                    tz.letzterBossRufTakt = tz.takt;
                }
            }
            break;
        case EreignisArt::Aufheben: ton.spiele(Klang::Aufheben, nullptr, 1.0f, abwechslung.tonhoehe(0.05f)); break;
        case EreignisArt::WelleStart: ton.spiele(Klang::WelleStart); break;
        case EreignisArt::WelleEnde: ton.spiele(Klang::AkzentWelle); break;
        case EreignisArt::Zwischenziel: ton.spiele(Klang::LevelAufstieg, nullptr, 0.95f, 1.05f); break;
        case EreignisArt::RundeVorbei: ton.spiele(Klang::AkzentEnde); break;
        case EreignisArt::Entdeckt:
            ton.spiele(Klang::Entdeckt);
            if (tz.takt - tz.letzterKontaktTakt >= 150 &&
                (!hatSpielregeln(welt.szene()) || !istBossInNaehe(welt.zustand().spiel.soldaten, e.ort, 2.6f))) {
                const Vec3 rufOrt = e.ort + Vec3{0.0f, 1.55f, 0.0f};
                ton.spiele(Klang::GegnerFunkKontakt, &rufOrt, 1.0f, abwechslung.tonhoehe(0.03f), 0.05f, istVerdeckt(rufOrt));
                tz.letzterKontaktTakt = tz.takt;
            }
            break;
        case EreignisArt::SpielerGeblendet: ton.spiele(Klang::Pfeifen, nullptr, e.staerke); break;
        // --- M4 ---
        case EreignisArt::Pumpen:
            if (static_cast<WaffenKlasse>(e.waffe) == WaffenKlasse::Scharfschuetze) {
                const float schussAbstand =
                    (welt.waffe() && welt.waffe()->klasse == WaffenKlasse::Scharfschuetze && welt.waffe()->feuerrate > 1.0f)
                        ? (60.0f / welt.waffe()->feuerrate)
                        : 1.0f;
                const float schliessVerz = std::clamp(0.36f * schussAbstand, 0.18f, 0.55f);
                ton.spiele(Klang::DurchladenZurueck, nullptr, 0.85f, abwechslung.tonhoehe(0.04f) * 1.10f);
                ton.spiele(Klang::DurchladenVor, nullptr, 0.95f, abwechslung.tonhoehe(0.04f) * 0.98f, schliessVerz);
                break;
            }
            ton.spiele(Klang::PumpeZurueck, nullptr, 1.0f, abwechslung.tonhoehe(0.04f) * 0.85f);
            ton.spiele(Klang::PumpeVor, nullptr, 1.0f, abwechslung.tonhoehe(0.04f) * 0.8f, 0.17f);
            break;
        case EreignisArt::PatroneRein: {
            const WaffenKlasse wk = static_cast<WaffenKlasse>(e.waffe);
            const float hoehe = wk == WaffenKlasse::Granatwerfer ? 0.78f : (wk == WaffenKlasse::Revolver ? 1.14f : 1.0f);
            ton.spiele(Klang::Patrone, nullptr, 1.0f, abwechslung.tonhoehe(0.06f) * hoehe);
            break;
        }
        case EreignisArt::Durchladen: {
            const WaffenKlasse wk = static_cast<WaffenKlasse>(e.waffe);
            const float hoehe = istPistole(wk) ? 1.18f : (wk == WaffenKlasse::Lmg ? 0.88f : 1.0f);
            if (e.wert == 0) ton.spiele(Klang::DurchladenZurueck, nullptr, 1.0f, abwechslung.tonhoehe(0.04f) * hoehe);
            else ton.spiele(Klang::DurchladenVor, nullptr, 1.0f, abwechslung.tonhoehe(0.04f) * hoehe);
            break;
        }
        case EreignisArt::WaffeZiehen:
            ton.spiele(Klang::WaffeZiehen, nullptr, 1.0f, abwechslung.tonhoehe(0.05f));
            ton.spiele(Klang::Umschalten, nullptr, 0.55f, 0.8f, 0.08f);
            break;
        case EreignisArt::Austritt: break;
        case EreignisArt::AtemAnhalten: ton.spiele(Klang::AtemEin, nullptr, 0.85f); break;
        case EreignisArt::AtemAus: ton.spiele(Klang::AtemAus, nullptr, e.wert == 1 ? 1.0f : 0.65f, e.wert == 1 ? 0.92f : 1.05f); break;
        case EreignisArt::Serie: ton.spiele(Klang::Serie, nullptr, 1.0f, serienTonhoehe(e.wert), e.verzoegerung + 0.12f); break;
        case EreignisArt::Medaille:
            ton.spiele(Klang::Medaille, nullptr, 1.0f, 1.0f, e.verzoegerung + 0.28f + 0.16f * static_cast<float>(medaillenImTakt++));
            break;
        case EreignisArt::GegnerTreffer:
            if (hatSpielregeln(welt.szene())) {
                const std::vector<SoldatZustand>& soldaten = welt.zustand().spiel.soldaten;
                if ((e.wert & 1) != 0) {
                    const int jugIdx = findeNaechstenBoss(soldaten, e.ort, GegnerTyp::Juggernaut, 2.6f);
                    if (jugIdx >= 0 && static_cast<std::size_t>(jugIdx) < tz.bossMerker.size()) {
                        BossStimmeMerker& m = tz.bossMerker[static_cast<std::size_t>(jugIdx)];
                        if (tz.takt - m.letzterRufTakt >= 660 && tz.takt - tz.letzterBossRufTakt >= 120) {
                            const Vec3 kopfOrt = soldaten[static_cast<std::size_t>(jugIdx)].figur.pos + Vec3{0.0f, 1.75f, 0.0f};
                            ton.spiele(Klang::BossJuggernautKampf, &kopfOrt, 1.0f, 1.0f, 0.03f, istVerdeckt(kopfOrt));
                            m.letzterRufTakt = tz.takt;
                            tz.letzterBossRufTakt = tz.takt;
                        }
                    }
                }
                if ((e.wert & (4 | 16)) == 0 && tz.takt - tz.letzterSchmerzTakt >= 38 &&
                    !istBossInNaehe(soldaten, e.ort, 2.6f)) {
                    ton.spiele(Klang::GegnerSchmerz, &e.ort, 0.85f + 0.25f * e.staerke, abwechslung.tonhoehe(0.05f),
                               e.verzoegerung + 0.02f, istVerdeckt(e.ort));
                    tz.letzterSchmerzTakt = tz.takt;
                }
            } else if ((e.wert & (4 | 16)) == 0 && tz.takt - tz.letzterSchmerzTakt >= 38) {
                ton.spiele(Klang::GegnerSchmerz, &e.ort, 0.85f + 0.25f * e.staerke, abwechslung.tonhoehe(0.05f),
                           e.verzoegerung + 0.02f, istVerdeckt(e.ort));
                tz.letzterSchmerzTakt = tz.takt;
            }
            break;
        case EreignisArt::SpielerAmBoden: ton.spiele(Klang::PlatteBruch, nullptr, 1.0f, 0.72f); break;
        case EreignisArt::SpielerAufgehoben: ton.spiele(Klang::Medaille, nullptr, 0.95f, 1.05f); break;
        case EreignisArt::SpielerAusgeblutet: ton.spiele(Klang::Tod, nullptr, 0.9f); break;
        case EreignisArt::FriendlyFireTreffer:
            // Deutlicher, tiefer Warnton für den Schützen (Opfer hört bereits Schaden / PlatteBruch).
            if ((e.wert & 32) == 0) {
                ton.spiele(Klang::Entdeckt, nullptr, 0.90f, (e.wert & 16) ? 0.62f : 0.78f);
                if (e.wert & 16) ton.spiele(Klang::Entdeckt, nullptr, 0.85f, 0.54f, 0.09f);
            }
            break;
        case EreignisArt::GegnerGestorben: break;
        // --- koop-wellen-dev ---
        case EreignisArt::WellenRisikoAktiv: ton.spiele(Klang::LevelAufstieg, nullptr, 0.85f, 1.08f); break;
        case EreignisArt::Vorlage: ton.spiele(Klang::Hitmarker, nullptr, 0.7f, 1.15f); break;
        case EreignisArt::Retter: ton.spiele(Klang::Medaille, nullptr, 0.9f, 1.1f); break;
        // --- Mega-Update (v9): modulare Track-Ereignis-Klänge (ton_ausruestung / ton_events / ton_koop_ping) ---
        case EreignisArt::MolotovBruch:
        case EreignisArt::C4Klebt:
        case EreignisArt::C4Zuenden:
        case EreignisArt::ClaymorePlatz:
        case EreignisArt::ClaymoreAusloesen:
        case EreignisArt::StimNutzen:
        case EreignisArt::FeldKistePlatz:
        case EreignisArt::FeldKisteNutzen:
        case EreignisArt::RaketeAbschuss:
        case EreignisArt::SpezialWelleAnkuendigung:
        case EreignisArt::AuftragStart:
        case EreignisArt::AuftragErledigt:
        case EreignisArt::AuftragGescheitert:
        case EreignisArt::BeuteSelten:
        case EreignisArt::KillstreakBereit:
        case EreignisArt::UavAktiv:
        case EreignisArt::MoerserAnflug:
        case EreignisArt::MoerserEinschlag:
        case EreignisArt::OverdriveAktiv:
        case EreignisArt::Ping:
        // --- Boss-Offensive Phase 1 (Pyromane, Phantom, Techniker) ---
        case EreignisArt::PyroFlamme:
            // Spieler-M2-Flammenwerfer spielt bereits Klang::SchussFlammenwerfer über EreignisArt::Schuss (kein Doppel-Sound).
            if (e.wert == static_cast<int>(WaffenKlasse::Flammenwerfer)) break;
            [[fallthrough]];
        case EreignisArt::PyroTankExplosion:
        case EreignisArt::GegnerDmr:
        // Welle 2 feld: neue Ereignisse → spieleTrackEreignisFeldNeu
        case EreignisArt::SanitaeterAufgestellt:
        case EreignisArt::SanitaeterHeilt:
        case EreignisArt::SanitaeterAus:
        case EreignisArt::SpezialMagazinGeladen:
        case EreignisArt::SpezialMagazinSchuss:
        case EreignisArt::SpezialMagazinLeer:
        case EreignisArt::AdrenalinAufstehen:
        case EreignisArt::AdrenalinBereit:
        case EreignisArt::PhantomTeleport:
        case EreignisArt::PhantomKatanaZiehen:
        // Welle 2 luftschlag: neue Ereignisse → spieleTrackEreignisKsLuftschlag
        case EreignisArt::StoerImpulsAnflug:
        case EreignisArt::StoerImpulsTreffer:
        case EreignisArt::NapalmZielen:
        case EreignisArt::NapalmAnforderung:
        case EreignisArt::NapalmEinschlag:
        case EreignisArt::NapalmBrennt:
        case EreignisArt::PhantomKatanaHieb:
        case EreignisArt::PhantomShurikenWurf:
        case EreignisArt::SentryAufbau:
        case EreignisArt::SentryZiel:
        case EreignisArt::SentrySchuss:
        // Welle 2 geschuetz: neue Ereignisse → spieleTrackEreignisKsGeschuetz
        case EreignisArt::SpielerSentryAufbau:
        case EreignisArt::SpielerSentryZiel:
        case EreignisArt::SpielerSentrySchuss:
        case EreignisArt::SpielerSentryKaputt:
        case EreignisArt::JaegerDrohneStart:
        case EreignisArt::JaegerDrohneZiel:
        case EreignisArt::JaegerDrohneExplosion:
        case EreignisArt::DrohneExplosion:
        case EreignisArt::EmpExplosion:
        case EreignisArt::VexAnkuendigung:
        // Welle 2 juggernaut: neue Ereignisse → spieleTrackEreignisKsJuggernaut
        case EreignisArt::AnzugAn:
        case EreignisArt::AnzugAus:
        case EreignisArt::AnzugTreffer:
        case EreignisArt::MinigunAnlauf:
        case EreignisArt::MinigunSchuss:
        case EreignisArt::MinigunAuslauf:
        case EreignisArt::MinigunLeer:
        case EreignisArt::VexLandung:
        case EreignisArt::VexPhaseWechsel:
        case EreignisArt::VexLaserWarnung:
        case EreignisArt::VexFackel:
        case EreignisArt::VexRaketenFaecher:
        case EreignisArt::VexStromausfallHack:
        case EreignisArt::VexSchildUeberladung:
        case EreignisArt::VexSchildBruch:
        case EreignisArt::VexModulZerstoert:
        case EreignisArt::VexExoSprung:
        case EreignisArt::VexLeibwaechterRuf:
        case EreignisArt::VexBesiegt: {
            const TonEreignisKontext ctx{
                ton,
                welt,
                hoererOrt,
                koopEigenerPlatz,
                [](const Welt& w, Vec3 h, Vec3 o) { return schallVerdeckt(w.bloecke(), h, o); },
                [](void* nutzer, float breite) { return static_cast<Abwechslung*>(nutzer)->tonhoehe(breite); },
                &abwechslung,
            };
            if (!spieleTrackEreignisAusruestung(e, ctx) && !spieleTrackEreignisEvents(e, ctx) &&
                !spieleTrackEreignisKoopPing(e, ctx)) {
                // Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien (je Gruppe in ihrer szene-Datei)
                (void)(spieleTrackEreignisFeldNeu(e, ctx) || spieleTrackEreignisKsLuftschlag(e, ctx) ||
                       spieleTrackEreignisKsGeschuetz(e, ctx) || spieleTrackEreignisKsJuggernaut(e, ctx));
            }
            break;
        }
        }
    }
    if (allePlattenGebrochen) {
        ton.spiele(Klang::PanzerungBruch, nullptr, 1.0f, abwechslung.tonhoehe(0.025f));
    }
}

WenigGesundheit wenigGesundheit(const SpielerZustand& s) {
    WenigGesundheit w;
    if (s.tot) return w;
    const float anteil = s.gesundheit / std::max(s.gesundheitMax, 1.0f);
    w.daempfung = std::clamp((0.40f - anteil) / 0.30f, 0.0f, 1.0f); // ab 40 % langsam dumpfer, ab 10 % am dumpfsten
    if (anteil < 0.35f) w.schlaegeProMinute = 70.0f + 50.0f * std::clamp((0.35f - anteil) / 0.25f, 0.0f, 1.0f);
    return w;
}

// Ton pro Bild (M5a/M5c/M5d): stumm im Hintergrund, Dämpfung, Raum-Hall, Umgebung und Musik.
void aktualisiereTonBild(AppZustand& a, double bildzeit) {
    Ton& ton = *a.ton;
    ton.setzeStumm(a.live && a.einstellungen.stummImHintergrund && !IsWindowFocused());
    float ziel = 0.0f;
    if (a.istSpiel && a.welt->spiel() && !a.overlayOffen()) {
        SpielerZustand gesunderDummy;
        gesunderDummy.gesundheit = 100.0f;
        gesunderDummy.gesundheitMax = 100.0f;
        const SpielZustand& szDaempf = a.welt->zustand().spiel;
        const SpielerZustand& daempfSp =
            szDaempf.spieler.ausgeblutet ? (szDaempf.zuschauer.aktiv ? szDaempf.zuschauer.spieler : gesunderDummy)
                                         : szDaempf.spieler;
        ziel = wenigGesundheit(daempfSp).daempfung;
    }
    a.daempfungJetzt += (ziel - a.daempfungJetzt) * std::min(1.0f, GetFrameTime() * 3.0f);
    ton.setzeDaempfung(a.daempfungJetzt);
    a.daempfungHoechstens = std::max(a.daempfungHoechstens, a.daempfungJetzt);

    const float zielHall =
        a.o.testHall >= 0.0f
            ? a.o.testHall
            : (a.ui.klangprobeOffen && a.ui.klangprobeHall >= 0.0f
                   ? a.ui.klangprobeHall
                   : (a.wb.offen ? 0.14f : raumHallAnteil(*a.szene, a.welt->bloecke(), a.bild.kamera.auge)));
    if (a.o.testHall >= 0.0f || (a.ui.klangprobeOffen && a.ui.klangprobeHall >= 0.0f)) {
        a.hallJetzt = zielHall;
    } else {
        a.hallJetzt += (zielHall - a.hallJetzt) * std::min(1.0f, GetFrameTime() * 4.0f);
    }
    ton.setzeHall(a.hallJetzt);
    // M5c, Schritt 13: Umgebung (nie Stille) & Menü-/Werkbank-Musik (im Gefecht immer aus).
    if (a.ui.klangprobeOffen) {
        if (a.ui.klangprobeUmgebung == 1) ton.setzeUmgebung(0.85f, 0.55f, 0.0f);
        else if (a.ui.klangprobeUmgebung == 2) ton.setzeUmgebung(0.45f, 0.80f, 0.10f);
        else if (a.ui.klangprobeUmgebung == 3) ton.setzeUmgebung(0.05f, 0.18f, 0.90f);
        else ton.setzeUmgebung(0.0f, 0.0f, 0.0f);
        ton.setzeMusik(a.ui.klangprobeMusik);
    } else {
        const bool musikAktiv = a.overlayOffen() && !a.ui.sandkastenMenueOffen; // Kandidat B in jedem Menü (Sandkasten-Panel hält Kampf-Atmosphäre)
        ton.setzeMusik(musikAktiv);
        float uWind = 0.0f, uInd = 0.0f, uHalle = 0.0f;
        umgebungsZonen(*a.szene, a.bild.kamera.auge, &uWind, &uInd, &uHalle);
        const float umgFaktor = musikAktiv ? 0.22f : 1.0f;
        ton.setzeUmgebung(uWind * umgFaktor, uInd * umgFaktor, uHalle * umgFaktor);
    }
    ton.aktualisiere(static_cast<float>(bildzeit));
}

} // namespace milly::haupt_intern
