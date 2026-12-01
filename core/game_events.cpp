// Track B (Mega-Update v9): Spezial-Wellen, Mid-Wave Mini-Aufträge (HVT & Nachschub-Kiste),
// seltene Beute-Drops / Leih-Waffen und Killstreak-Belohnungen (UAV, Mörserschlag, Kampf-Overdrive).
// Vollständig deterministisch über Spiel-Saat und Taktzähler (kein std::chrono, kein std::random_device).
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr std::uint8_t BUFF_BIT_SCHADEN = 1u << 0;
constexpr std::uint8_t BUFF_BIT_TEMPO = 1u << 1;
constexpr std::uint8_t BUFF_BIT_OVERDRIVE = 1u << 2;

constexpr float NACHSCHUB_REICHWEITE = 2.8f;
constexpr float BEUTE_INTERAKT_REICHWEITE = 2.4f;
constexpr float BEUTE_LAUF_REICHWEITE = 1.35f;
constexpr std::size_t MAX_WELT_OBJEKTE = 16;
constexpr std::size_t MAX_MOERSER_ZIELE = 8;

// Deterministischer Event-Zufallsgenerator aus dem Spielzustand (lässt Spiel::zufall_ für KI/Spawns unberührt).
Zufall eventZufall(const SpielZustand& z, Vec3 ort, std::uint64_t salz) {
    auto quant = [](float v) -> std::uint64_t {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::llround(v * 100.0f)));
    };
    std::uint64_t h = 0x9E3779B97F4A7C15ull ^ salz;
    auto mische = [&](std::uint64_t v) {
        h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    };
    mische(static_cast<std::uint64_t>(z.wellen.welle));
    mische(quant(z.wellen.zeit));
    mische(static_cast<std::uint64_t>(z.anzeige.kills));
    mische(static_cast<std::uint64_t>(z.beute.size()));
    mische(quant(ort.x));
    mische(quant(ort.y));
    mische(quant(ort.z));
    return Zufall(h != 0ull ? h : 1ull);
}

} // namespace

// ---------------------------------------------------------------------------
// 1. Spezial-Wellen (Stromausfall, Überfall, Juggernaut-Einsatz)
// ---------------------------------------------------------------------------

void Spiel::waehleSpezialWelleVorschau(int naechsteWelle) {
    if (!karte_.wellen || istBossWelle(naechsteWelle)) {
        z_.wellen.spezialVorschau = SpezialWelle::Keine;
        return;
    }
    const SpezialWellenWerte& sw = werte_->spezialWellen;
    if (sw.abWelle <= 0 || naechsteWelle < sw.abWelle ||
        (naechsteWelle - sw.abWelle) % std::max(sw.alleWellen, 1) != 0) {
        z_.wellen.spezialVorschau = SpezialWelle::Keine;
        return;
    }

    // Deterministische Auswahl unter Ausschluss der vorherigen Spezial-Welle für Abwechslung.
    static constexpr SpezialWelle ALLE[3] = {
        SpezialWelle::Stromausfall,
        SpezialWelle::Ueberfall,
        SpezialWelle::JuggernautEinsatz,
    };
    SpezialWelle kandidaten[3];
    std::uint32_t anzahl = 0;
    for (SpezialWelle art : ALLE) {
        if (art != letzteSpezialWelle_) kandidaten[anzahl++] = art;
    }
    if (anzahl == 0) {
        for (SpezialWelle art : ALLE) kandidaten[anzahl++] = art;
    }
    const SpezialWelle wahl = kandidaten[zufall_.ganzzahl(anzahl)];
    z_.wellen.spezialVorschau = wahl;
    melde(EreignisArt::SpezialWelleAnkuendigung, z_.spieler.ort, 0.0f);
    ereignisse_.back().wert = static_cast<int>(wahl);
    if (koopAktiv_) ereignisse_.back().spieler = -1;
}

void Spiel::wendeSpezialWelleAn(int nummer) {
    if (!karte_.wellen || istBossWelle(nummer)) {
        z_.wellen.spezialAktiv = SpezialWelle::Keine;
        z_.wellen.spezialVorschau = SpezialWelle::Keine;
        return;
    }
    if (z_.wellen.spezialVorschau != SpezialWelle::Keine) {
        z_.wellen.spezialAktiv = z_.wellen.spezialVorschau;
        z_.wellen.spezialVorschau = SpezialWelle::Keine;
        letzteSpezialWelle_ = z_.wellen.spezialAktiv;
        melde(EreignisArt::SpezialWelleAnkuendigung, z_.spieler.ort, 1.0f);
        ereignisse_.back().wert = static_cast<int>(z_.wellen.spezialAktiv);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
    } else {
        z_.wellen.spezialAktiv = SpezialWelle::Keine;
    }
}

float Spiel::spezialWelleXpBonus() const {
    if (!karte_.wellen || z_.wellen.phase != WellenPhase::Kampf) return 0.0f;
    const SpezialWellenWerte& sw = werte_->spezialWellen;
    switch (z_.wellen.spezialAktiv) {
    case SpezialWelle::Stromausfall: return std::max(sw.stromausfallXpBonus, 0.0f);
    case SpezialWelle::Ueberfall: return std::max(sw.ueberfallXpBonus, 0.0f);
    case SpezialWelle::JuggernautEinsatz: return std::max(sw.juggernautXpBonus, 0.0f);
    case SpezialWelle::Keine: break;
    }
    return 0.0f;
}

// ---------------------------------------------------------------------------
// 2. Mid-Wave Mini-Aufträge (HVT & Nachschub-Kiste) + Welt-Takt-Events
// ---------------------------------------------------------------------------

void Spiel::aktualisiereMiniAuftrag() {
    if (!karte_.wellen) return;
    WellenZustand& wz = z_.wellen;

    // Aufklärungsdrohne (UAV) läuft weltweit herunter.
    if (wz.uavRest > 0.0f) {
        wz.uavRest = std::max(wz.uavRest - DT, 0.0f);
        if (wz.uavRest <= 0.0f) wz.uavBesitzer = -1;
    } else if (wz.uavBesitzer >= 0) {
        wz.uavBesitzer = -1;
    }

    // Stromausfall: verkürzt die Gegner-Sichtweite um stromausfallSichtFaktor (ohne game_enemies.cpp zu ändern).
    if (istStromausfallAktiv(z_)) {
        const float sichtFaktor = std::clamp(werte_->spezialWellen.stromausfallSichtFaktor, 0.2f, 1.0f);
        for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
            const SoldatZustand& g = z_.soldaten[i];
            SoldatIntern& intern = soldaten_[i];
            if (!g.lebt || intern.frei || g.puppe) continue;
            if (intern.ki != Ki::Suchen || intern.alarm > 0.0f) continue;

            float minDist = 1.0e9f;
            if (!koopAktiv_) {
                minDist = laenge(auge() - gegnerAuge(i));
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (!istSpielerZielbar(p)) continue;
                    const SpielerZustand& ps = slots_[static_cast<std::size_t>(p)].spieler;
                    minDist = std::min(minDist, laenge((ps.ort + Vec3{0.0f, ps.augenhoehe, 0.0f}) - gegnerAuge(i)));
                }
            }
            const float maxSicht = gegnerSichtweite(g.typ) * sichtFaktor;
            if (minDist > maxSicht) {
                intern.entdeckung = 0.0f;
                intern.sieht = false;
            }
        }
    }

    if (wz.phase != WellenPhase::Kampf || wellenPausiert_) return;
    const MiniAuftragWerte& ma = werte_->miniAuftrag;

    // 1) Neuen Mini-Auftrag starten, sobald Zeit und Welle passen (nie während einer Boss-Welle).
    if (!auftragFuerWelleGestartet_ && !wz.auftragAktiv && !istBossWelle(wz.welle) && ma.abWelle > 0 &&
        wz.welle >= ma.abWelle && (wz.welle - ma.abWelle) % std::max(ma.alleWellen, 1) == 0) {
        auftragWarteUhr_ += DT;
        if (auftragWarteUhr_ >= ma.startNachSek && wz.uebrig > 0) {
            const int zyklus = (wz.welle - ma.abWelle) / std::max(ma.alleWellen, 1);
            const MiniAuftragArt gewuenscht = (zyklus % 2 == 0) ? MiniAuftragArt::Hvt : MiniAuftragArt::Nachschub;

            if (gewuenscht == MiniAuftragArt::Hvt) {
                int bestIdx = -1;
                float bestScore = -1.0f;
                for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
                    const SoldatZustand& g = z_.soldaten[i];
                    if (!g.lebt || soldaten_[i].frei || g.puppe) continue;
                    // Bevorzugt zähere Gegner, bleibt aber rein deterministisch.
                    const float score = g.gesundheit + (istSpezialistGegner(g.typ) ? 120.0f : 0.0f);
                    if (score > bestScore) {
                        bestScore = score;
                        bestIdx = static_cast<int>(i);
                    }
                }
                if (bestIdx >= 0) {
                    SoldatZustand& hvt = z_.soldaten[static_cast<std::size_t>(bestIdx)];
                    SoldatIntern& hvtIntern = soldaten_[static_cast<std::size_t>(bestIdx)];
                    const float faktor = std::max(ma.hvtHpFaktor, 1.0f);
                    hvt.gesundheit *= faktor;
                    hvtIntern.maxGesundheit = std::max(hvtIntern.maxGesundheit * faktor, hvt.gesundheit);
                    hvt.maxGesundheit = hvtIntern.maxGesundheit;
                    hvt.helm = true;
                    hvtIntern.helmRest = std::max(hvtIntern.helmRest, werte_->gepanzerter.helm);

                    wz.auftragArt = MiniAuftragArt::Hvt;
                    wz.auftragAktiv = true;
                    wz.auftragErledigt = false;
                    wz.auftragZielIndex = bestIdx;
                    wz.auftragOrt = hvt.figur.pos;
                    wz.auftragDauer = std::max(ma.dauer, 5.0f);
                    wz.auftragRest = wz.auftragDauer;
                    wz.auftragFortschritt = 0.0f;
                    auftragFuerWelleGestartet_ = true;

                    melde(EreignisArt::AuftragStart, wz.auftragOrt, 1.0f);
                    ereignisse_.back().wert = static_cast<int>(MiniAuftragArt::Hvt);
                    if (koopAktiv_) ereignisse_.back().spieler = -1;
                }
            } else {
                // Nachschub-Kiste an einem erreichbaren Navmesh-Punkt auf der Karte abwerfen.
                Vec3 kisteOrt = karte_.spielerStart + Vec3{5.0f, 0.0f, 5.0f};
                if (nav_.bereit()) {
                    Zufall kisteRng = eventZufall(z_, z_.spieler.ort, 0x4E414348ull);
                    bool gefunden = false;
                    for (int versuch = 0; versuch < 12 && !gefunden; ++versuch) {
                        if (const auto p = nav_.zufallsPunkt(karte_.spielerStart, 26.0f, kisteRng)) {
                            if (!imSpawn(*p) && abstandWaagerecht(*p, z_.spieler.ort) >= 6.0f &&
                                abstandWaagerecht(*p, z_.spieler.ort) <= 38.0f) {
                                kisteOrt = *p;
                                gefunden = true;
                            }
                        }
                    }
                    if (!gefunden) {
                        if (const auto p = nav_.zufallsPunkt(karte_.spielerStart, 22.0f, kisteRng)) {
                            kisteOrt = *p;
                        } else if (const auto p2 = nav_.naechsterPunkt(kisteOrt, 4.0f)) {
                            kisteOrt = *p2;
                        }
                    }
                }
                std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });
                if (z_.weltObjekte.size() < MAX_WELT_OBJEKTE) {
                    WeltObjekt kiste;
                    kiste.art = WeltObjektArt::NachschubKiste;
                    kiste.besitzer = -1;
                    kiste.ort = kisteOrt;
                    kiste.gier = 0.0f;
                    kiste.alter = 0.0f;
                    kiste.dauer = std::max(ma.dauer, 5.0f);
                    kiste.ladungen = 1;
                    z_.weltObjekte.push_back(kiste);
                }

                wz.auftragArt = MiniAuftragArt::Nachschub;
                wz.auftragAktiv = true;
                wz.auftragErledigt = false;
                wz.auftragZielIndex = -1;
                wz.auftragOrt = kisteOrt;
                wz.auftragDauer = std::max(ma.dauer, 5.0f);
                wz.auftragRest = wz.auftragDauer;
                wz.auftragFortschritt = 0.0f;
                auftragFuerWelleGestartet_ = true;

                melde(EreignisArt::AuftragStart, wz.auftragOrt, 1.0f);
                ereignisse_.back().wert = static_cast<int>(MiniAuftragArt::Nachschub);
                if (koopAktiv_) ereignisse_.back().spieler = -1;
            }
        }
    }

    // 2) Laufenden Mini-Auftrag prüfen & herunterzählen.
    if (!wz.auftragAktiv) return;

    if (wz.auftragArt == MiniAuftragArt::Hvt) {
        if (wz.auftragZielIndex >= 0 && static_cast<std::size_t>(wz.auftragZielIndex) < z_.soldaten.size()) {
            const SoldatZustand& hvt = z_.soldaten[static_cast<std::size_t>(wz.auftragZielIndex)];
            if (!hvt.lebt) {
                pruefeHvtKill(static_cast<std::size_t>(wz.auftragZielIndex));
                return;
            }
            wz.auftragOrt = hvt.figur.pos;
        }
    } else if (wz.auftragArt == MiniAuftragArt::Nachschub) {
        // Sicherstellen, dass die Kiste in z_.weltObjekte vorhanden ist (Alterung erfolgt zentral in bewegeWeltObjekte).
        bool kisteDa = false;
        for (WeltObjekt& obj : z_.weltObjekte) {
            if (obj.art == WeltObjektArt::NachschubKiste) {
                obj.ort = wz.auftragOrt;
                kisteDa = true;
                break;
            }
        }
        if (!kisteDa && z_.weltObjekte.size() < MAX_WELT_OBJEKTE) {
            WeltObjekt kiste;
            kiste.art = WeltObjektArt::NachschubKiste;
            kiste.besitzer = -1;
            kiste.ort = wz.auftragOrt;
            kiste.dauer = std::max(wz.auftragDauer, 5.0f);
            kiste.ladungen = 1;
            z_.weltObjekte.push_back(kiste);
        }
        // Fortschritt fällt sanft zurück, wenn niemand in Reichweite [E] hält.
        bool jemandSichert = false;
        if (!koopAktiv_) {
            if (!z_.spieler.tot && !z_.spieler.amBodenLiegt &&
                abstandWaagerecht(z_.spieler.ort, wz.auftragOrt) <= NACHSCHUB_REICHWEITE &&
                std::fabs(z_.spieler.ort.y - wz.auftragOrt.y) <= 2.2f &&
                (p_.tastenVorher & TASTE_PLATTE) != 0) {
                jemandSichert = true;
            }
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
                if (!sl.belegt || sl.spieler.tot || sl.spieler.amBodenLiegt || sl.spieler.ausgeblutet) continue;
                if (abstandWaagerecht(sl.spieler.ort, wz.auftragOrt) <= NACHSCHUB_REICHWEITE &&
                    std::fabs(sl.spieler.ort.y - wz.auftragOrt.y) <= 2.2f &&
                    (sl.intern.tastenVorher & TASTE_PLATTE) != 0) {
                    jemandSichert = true;
                    break;
                }
            }
        }
        if (!jemandSichert && wz.auftragFortschritt > 0.0f) {
            wz.auftragFortschritt = std::max(wz.auftragFortschritt - DT * 0.45f, 0.0f);
        }
    }

    wz.auftragRest = std::max(wz.auftragRest - DT, 0.0f);
    if (wz.auftragRest <= 0.0f) {
        const MiniAuftragArt gescheiterteArt = wz.auftragArt;
        wz.auftragAktiv = false;
        wz.auftragErledigt = false;
        wz.auftragZielIndex = -1;
        wz.auftragFortschritt = 0.0f;
        std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });
        melde(EreignisArt::AuftragGescheitert, wz.auftragOrt, 1.0f);
        ereignisse_.back().wert = static_cast<int>(gescheiterteArt);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
    }
}

void Spiel::pruefeHvtKill(std::size_t nummer) {
    WellenZustand& wz = z_.wellen;
    if (!wz.auftragAktiv || wz.auftragArt != MiniAuftragArt::Hvt) return;
    if (wz.auftragZielIndex != static_cast<int>(nummer)) return;

    const Vec3 ort = nummer < z_.soldaten.size() ? z_.soldaten[nummer].figur.pos : wz.auftragOrt;
    wz.auftragOrt = ort;
    wz.auftragAktiv = false;
    wz.auftragErledigt = true;
    wz.auftragZielIndex = -1;
    wz.auftragFortschritt = 1.0f;

    const int xp = std::max(werte_->miniAuftrag.hvtXp, 0);
    auto belohne = [&](SpielerZustand& s, AnzeigeZustand& anz) {
        if (!s.tot && !s.ausgeblutet) {
            s.panzerung = s.panzerungMax;
            s.ersatzPlatten = std::min(s.ersatzPlatten + 1, std::max(s.ersatzPlatten, werte_->panzer.ersatzMax));
        }
        if (xp > 0) {
            anz.xpGesamt += xp;
            anz.xp.push_back({XpArt::Auftrag, xp, 0.0f});
        }
    };
    if (!koopAktiv_) {
        belohne(z_.spieler, z_.anzeige);
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt) continue;
            belohne(sl.spieler, sl.anzeige);
        }
    }
    if (xp > 0) {
        FortschrittsEreignis fe;
        fe.art = FortschrittsEreignis::Art::TeamBonus;
        fe.xp = xp;
        fe.welle = wz.welle;
        fe.spieler = koopAktiv_ ? -1 : 0;
        fortschritt_.push_back(fe);
    }
    melde(EreignisArt::AuftragErledigt, ort, static_cast<float>(xp));
    ereignisse_.back().wert = static_cast<int>(MiniAuftragArt::Hvt);
    if (koopAktiv_) ereignisse_.back().spieler = -1;
}

// ---------------------------------------------------------------------------
// 3. Seltene Beute-Drops, Leih-Waffen & Spieler-Buffs
// ---------------------------------------------------------------------------

void Spiel::erzeugeSelteneBeute(Vec3 ort, bool garantiert) {
    if (!karte_.wellen) return;
    const BeuteWerte& bw = werte_->beute;
    const float faktor = std::max(perk_.beuteFaktor, 0.5f);
    Zufall beuteRng = eventZufall(z_, ort, garantiert ? 0xB307E111ull : 0xB307E000ull);

    BeuteSeltenheit stufe = BeuteSeltenheit::Normal;
    if (garantiert) {
        // Garantierter Episch/Legendär-Drop (z. B. aus gesicherter Nachschub-Kiste).
        stufe = (beuteRng.einheit() < 0.35f) ? BeuteSeltenheit::Legendaer : BeuteSeltenheit::Episch;
    } else {
        const float pLeg = std::max(bw.legendaerChance * faktor, 0.0f);
        const float pEpi = std::max(bw.epischChance * faktor, 0.0f);
        const float pSel = std::max(bw.seltenChance * faktor, 0.0f);
        const float wurf = beuteRng.einheit();
        if (wurf < pLeg) stufe = BeuteSeltenheit::Legendaer;
        else if (wurf < pLeg + pEpi) stufe = BeuteSeltenheit::Episch;
        else if (wurf < pLeg + pEpi + pSel) stufe = BeuteSeltenheit::Selten;
        else return;
    }

    Beute item;
    item.ort = ort;
    item.alter = 0.0f;
    item.seltenheit = stufe;
    // Leicht versetzen, damit Drops nicht exakt übereinander liegen, und sauber gegen Wände & Boden projizieren.
    const float winkel = beuteRng.bereich(0.0f, 2.0f * PI);
    const float versatz = garantiert ? 0.9f : 0.55f;
    const Vec3 richtung{std::cos(winkel), 0.0f, std::sin(winkel)};
    Vec3 ziel = ort + richtung * versatz;
    const StrahlTreffer wand = physik_.strahl(ort + Vec3{0.0f, 0.45f, 0.0f}, richtung, versatz + 0.35f);
    if (wand.getroffen) {
        const float sicher = std::max(wand.entfernung - 0.35f, 0.0f);
        ziel = ort + richtung * sicher;
    }
    const StrahlTreffer boden = physik_.strahl(ziel + Vec3{0.0f, 1.2f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 4.5f);
    if (boden.getroffen) {
        ziel.y = boden.ort.y;
    } else {
        const StrahlTreffer bodenFallback = physik_.strahl(ort + Vec3{0.0f, 1.2f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 4.5f);
        ziel = ort;
        if (bodenFallback.getroffen) ziel.y = bodenFallback.ort.y;
    }
    item.ort = ziel;

    switch (stufe) {
    case BeuteSeltenheit::Selten:
        item.art = BEUTE_BUFF_PANZER;
        break;
    case BeuteSeltenheit::Episch:
        item.art = (beuteRng.ganzzahl(2) == 0) ? BEUTE_BUFF_TEMPO : BEUTE_BUFF_SCHADEN;
        break;
    case BeuteSeltenheit::Legendaer: {
        static constexpr WaffenKlasse LEIH_POOL[] = {
            WaffenKlasse::Sturmgewehr,
            WaffenKlasse::Mp,
            WaffenKlasse::Schrotflinte,
            WaffenKlasse::Scharfschuetze,
            WaffenKlasse::Lmg,
            WaffenKlasse::Granatwerfer,
            WaffenKlasse::Dmr,
            WaffenKlasse::SturmgewehrLeise,
            WaffenKlasse::Deagle,
            WaffenKlasse::Aa12,
            WaffenKlasse::P90,
            WaffenKlasse::Vector,
            WaffenKlasse::Armbrust,
            WaffenKlasse::Rpg,
        };
        const WaffenKlasse kl = LEIH_POOL[beuteRng.ganzzahl(static_cast<std::uint32_t>(std::size(LEIH_POOL)))];
        item.art = BEUTE_LEIHWAFFE;
        item.waffe = static_cast<int>(kl);
        item.saat = beuteRng.ganzzahl(0x7FFFFFFEu) + 1u;
        break;
    }
    case BeuteSeltenheit::Normal:
        return;
    }

    z_.beute.push_back(item);
    melde(EreignisArt::BeuteSelten, item.ort, 0.0f);
    ereignisse_.back().wert = static_cast<int>(item.seltenheit);
    if (koopAktiv_) ereignisse_.back().spieler = -1;
}

bool Spiel::nimmBeuteItem(std::size_t index) {
    if (index >= z_.beute.size()) return false;
    SpielerZustand& s = z_.spieler;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) return false;

    const Beute item = z_.beute[index];
    const BeuteWerte& bw = werte_->beute;
    int bonusXp = 0;

    switch (item.art) {
    case BEUTE_BUFF_PANZER: {
        // Selten (Blau) — Titan-Platten: volle Weste + +2 Ersatzplatten.
        s.panzerung = s.panzerungMax;
        s.ersatzPlatten = std::min(s.ersatzPlatten + 2, werte_->panzer.ersatzMax + 2);
        bonusXp = 25;
        break;
    }
    case BEUTE_BUFF_TEMPO: {
        // Episch (Lila) — Adrenalin: 45 s +20 % Lauftempo & schnelleres Nachladen.
        s.buffTempoRest = std::max(s.buffTempoRest, bw.buffDauer);
        s.buffMaske = static_cast<std::uint8_t>(s.buffMaske | BUFF_BIT_TEMPO);
        bonusXp = 40;
        break;
    }
    case BEUTE_BUFF_SCHADEN: {
        // Episch (Lila) — Überladung: 45 s +25 % Waffenschaden.
        s.buffSchadenRest = std::max(s.buffSchadenRest, bw.buffDauer);
        s.buffMaske = static_cast<std::uint8_t>(s.buffMaske | BUFF_BIT_SCHADEN);
        bonusXp = 40;
        break;
    }
    case BEUTE_LEIHWAFFE: {
        // Legendär (Gold) — Leih-Waffe: voll gemoddete High-Tier-Waffe für diese Welle (Original wird gesichert!).
        const int klIdx = std::clamp(item.waffe, 0, WAFFEN_ANZAHL - 1);
        const WaffenKlasse kl = static_cast<WaffenKlasse>(klIdx);
        const int n = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
        const int aktVorher = std::clamp(z_.aktiveWaffe, 0, n - 1);
        const int alteSchussNummer = z_.waffe.schussNummer;
        syncWaffenZustand();

        int zielPlatz = aktVorher;
        if (!p_.leihwaffeAktiv) {
            // Beim ersten Aufnehmen die echte Original-Waffe inkl. Bau & Zustand sichern.
            p_.gesicherteLeihWaffe = waffen_[static_cast<std::size_t>(aktVorher)];
            p_.gesicherterLeihZustand = z_.waffenPlaetze[static_cast<std::size_t>(aktVorher)];
            p_.gesicherteLeihKlasse = waffen_[static_cast<std::size_t>(aktVorher)].klasse;
            p_.gesicherterLeihBau = loadout_.bauVon(p_.gesicherteLeihKlasse);
            p_.leihwaffeAktiv = true;
            p_.leihwaffePlatz = aktVorher;
        } else {
            // Zweite Leih-Waffe überschreibt stets denselben Leih-Platz (nie eine zweite eigene Loadout-Waffe!).
            zielPlatz = std::clamp(p_.leihwaffePlatz, 0, n - 1);
            if (p_.hatLeihZielBau) {
                loadout_.bauVon(p_.leihZielKlasse) = p_.gesicherterLeihZielBau;
                p_.hatLeihZielBau = false;
            }
            if (z_.aktiveWaffe != zielPlatz) {
                z_.aktiveWaffe = zielPlatz;
            }
        }
        if (kl != p_.gesicherteLeihKlasse) {
            p_.hatLeihZielBau = true;
            p_.leihZielKlasse = kl;
            p_.gesicherterLeihZielBau = loadout_.bauVon(kl);
        }
        p_.leihwaffeLeerUhr = 0.0f;
        p_.leihwaffeWelle = (z_.wellen.phase == WellenPhase::Pause || z_.wellen.phase == WellenPhase::Vorbereitung)
                              ? (z_.wellen.welle + 1)
                              : z_.wellen.welle;

        const Bau leihBau = generiereLeihWaffeBau(*werte_, kl, item.saat);
        WaffenWerte leihWaffe = berechneWaffe(*werte_, leihBau, kl);
        leihWaffe.nachladezeit *= perk_.nachladeFaktor;
        leihWaffe.nachladenLeer *= perk_.nachladeFaktor;
        leihWaffe.sprintZuSchuss *= perk_.sprintZuSchussFaktor;

        // Nur das In-Match-Loadout-Abbild aktualisieren (gespeicherte builds.toml bleiben unberührt).
        loadout_.bauVon(kl) = leihBau;
        waffen_[static_cast<std::size_t>(zielPlatz)] = leihWaffe;
        waffe_ = leihWaffe;
        z_.waffenPlaetze[static_cast<std::size_t>(zielPlatz)] = volleWaffe(zielPlatz);
        z_.waffenPlaetze[static_cast<std::size_t>(zielPlatz)].schussNummer = alteSchussNummer;
        z_.waffe = z_.waffenPlaetze[static_cast<std::size_t>(zielPlatz)];
        p_.nachladeRest = 0.0f;
        z_.waffe.laedtNach = false;
        z_.waffe.nachladeAnteil = 0.0f;
        z_.waffe.unterlaufAktiv = false;
        p_.wechselZiel = -1;
        p_.wechselZeit = 0.0f;
        p_.wechselDauer = 0.0f;
        p_.wechselGetauscht = false;
        s.wechselAnteil = 0.0f;
        p_.pumpUhr = -1.0f;
        p_.pumpGemeldet = false;
        z_.waffe.pumpAnteil = 0.0f;
        p_.schussUhr = 0.0f;
        p_.schussWunsch = 0;
        p_.schussImFeuerstoss = 0;
        s.zielAnteil = 0.0f;
        s.messerAusgeruestet = false;
        s.messerStichArt = 0;
        s.leihwaffePlatz = static_cast<std::uint8_t>(zielPlatz);
        s.leihwaffeSaat = item.saat;
        s.hatLeihwaffe = true;
        p_.ePlattenSperre = true;
        aktualisiereSpielerBuffs();
        syncWaffenZustand();
        bonusXp = 60;
        break;
    }
    default:
        return false;
    }

    z_.beute.erase(z_.beute.begin() + static_cast<std::ptrdiff_t>(index));
    if (bonusXp > 0) {
        z_.anzeige.xpGesamt += bonusXp;
        z_.anzeige.xp.push_back({XpArt::Beute, bonusXp, 0.0f});
        FortschrittsEreignis fe;
        fe.art = FortschrittsEreignis::Art::TeamBonus;
        fe.xp = bonusXp;
        fe.welle = z_.wellen.welle;
        fe.spieler = static_cast<std::int8_t>(aktiverSpieler_);
        fortschritt_.push_back(fe);
    }
    melde(EreignisArt::BeuteSelten, item.ort, 1.0f);
    ereignisse_.back().wert = static_cast<int>(item.seltenheit);
    return true;
}

void Spiel::gibLeihwaffeZurueck() {
    if (!p_.leihwaffeAktiv) {
        z_.spieler.hatLeihwaffe = false;
        z_.spieler.leihwaffePlatz = 255;
        z_.spieler.leihwaffeSaat = 0;
        p_.leihwaffeLeerUhr = 0.0f;
        return;
    }

    const int n = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
    const int platz = std::clamp(p_.leihwaffePlatz, 0, n - 1);
    const int alteSchussNummer = z_.waffe.schussNummer;

    // 1. Ursprüngliche Bau-Daten in loadout_ exakt wiederherstellen (inkl. Fremdklassen-Leihwaffe).
    if (p_.hatLeihZielBau) {
        loadout_.bauVon(p_.leihZielKlasse) = p_.gesicherterLeihZielBau;
        p_.hatLeihZielBau = false;
    }
    loadout_.bauVon(p_.gesicherteLeihKlasse) = p_.gesicherterLeihBau;

    // 2. Original-Waffenwerte neu berechnen (damit Live-Reloads & Perks konsistent bleiben).
    WaffenWerte origWaffe = berechneWaffe(*werte_, p_.gesicherterLeihBau, p_.gesicherteLeihKlasse);
    origWaffe.nachladezeit *= perk_.nachladeFaktor;
    origWaffe.nachladenLeer *= perk_.nachladeFaktor;
    origWaffe.sprintZuSchuss *= perk_.sprintZuSchussFaktor;

    // 3. Original-Waffenzustand wiederherstellen (gesicherte Munition, mindestens ein volles Magazin).
    WaffenZustand origZ = p_.gesicherterLeihZustand;
    if (origZ.klasse != static_cast<int>(p_.gesicherteLeihKlasse) || origZ.magazin <= 0) {
        waffen_[static_cast<std::size_t>(platz)] = origWaffe;
        origZ = volleWaffe(platz);
    } else {
        origZ.munition = std::max(origZ.munition, origZ.magazin);
        origZ.laedtNach = false;
        origZ.nachladeAnteil = 0.0f;
        origZ.unterlaufAktiv = false;
        origZ.pumpAnteil = 0.0f;
    }
    origZ.schussNummer = alteSchussNummer;

    // Sonderfall Koop Downed-Ersatzpistole auf Platz 1: gesicherte Sekundärwaffe aktualisieren, damit
    // beendeBodenPistole() danach die echte Original-Waffe (nicht die Leih-Waffe!) wiederherstellt.
    if (p_.downedErsatzPistoleAktiv && platz == 1) {
        p_.gesicherteSekundaerWaffe = origWaffe;
        p_.gesicherterSekundaerZustand = origZ;
    } else {
        waffen_[static_cast<std::size_t>(platz)] = origWaffe;
        z_.waffenPlaetze[static_cast<std::size_t>(platz)] = origZ;
        if (z_.aktiveWaffe == platz) {
            waffe_ = origWaffe;
            z_.waffe = origZ;
            p_.nachladeRest = 0.0f;
            z_.waffe.laedtNach = false;
            z_.waffe.nachladeAnteil = 0.0f;
            z_.waffe.unterlaufAktiv = false;
            p_.wechselZiel = -1;
            p_.wechselZeit = 0.0f;
            p_.wechselDauer = 0.0f;
            p_.wechselGetauscht = false;
            z_.spieler.wechselAnteil = 0.0f;
            p_.pumpUhr = -1.0f;
            p_.pumpGemeldet = false;
            z_.waffe.pumpAnteil = 0.0f;
            p_.schussUhr = 0.0f;
            p_.schussWunsch = 0;
            p_.schussImFeuerstoss = 0;
            z_.spieler.zielAnteil = 0.0f;
        }
    }

    p_.leihwaffeAktiv = false;
    p_.leihwaffePlatz = 0;
    p_.leihwaffeLeerUhr = 0.0f;
    p_.leihwaffeWelle = 0;
    z_.spieler.hatLeihwaffe = false;
    z_.spieler.leihwaffePlatz = 255;
    z_.spieler.leihwaffeSaat = 0;

    aktualisiereSpielerBuffs();
    syncWaffenZustand();
    melde(EreignisArt::WaffeZiehen, auge());
}

void Spiel::aktualisiereSpielerBuffs() {
    SpielerZustand& s = z_.spieler;

    // Tod oder Am-Boden setzt laufenden Killstreak zurück.
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
        if (s.killstreak > 0) {
            setzeKillstreakZurueck();
        }
        if (s.tot) {
            s.buffSchadenRest = 0.0f;
            s.buffTempoRest = 0.0f;
            s.overdriveRest = 0.0f;
            s.buffMaske = 0;
        }
    }

    s.buffSchadenRest = std::max(s.buffSchadenRest - DT, 0.0f);
    s.buffTempoRest = std::max(s.buffTempoRest - DT, 0.0f);
    s.overdriveRest = std::max(s.overdriveRest - DT, 0.0f);

    if (s.buffSchadenRest <= 0.0f) s.buffMaske = static_cast<std::uint8_t>(s.buffMaske & ~BUFF_BIT_SCHADEN);
    else s.buffMaske = static_cast<std::uint8_t>(s.buffMaske | BUFF_BIT_SCHADEN);

    if (s.buffTempoRest <= 0.0f) s.buffMaske = static_cast<std::uint8_t>(s.buffMaske & ~BUFF_BIT_TEMPO);
    else s.buffMaske = static_cast<std::uint8_t>(s.buffMaske | BUFF_BIT_TEMPO);

    if (s.overdriveRest <= 0.0f) s.buffMaske = static_cast<std::uint8_t>(s.buffMaske & ~BUFF_BIT_OVERDRIVE);
    else s.buffMaske = static_cast<std::uint8_t>(s.buffMaske | BUFF_BIT_OVERDRIVE);

    // Aktive Buff-Multiplikatoren sauber aus den unveränderten Basis-Waffenwerten ableiten.
    const int akt = std::clamp(z_.aktiveWaffe, 0, MAX_WAFFEN_PLAETZE - 1);
    const WaffenWerte& basis = waffen_[static_cast<std::size_t>(akt)];
    float schadenMult = 1.0f;
    float tempoMult = 1.0f;
    float feuerrateMult = 1.0f;
    if (s.overdriveRest > 0.0f) {
        schadenMult = std::max(schadenMult, werte_->killstreaks.overdriveSchadenFaktor);
        tempoMult = std::max(tempoMult, werte_->killstreaks.overdriveTempoFaktor);
        feuerrateMult = std::max(feuerrateMult, werte_->killstreaks.overdriveFeuerrateFaktor);
    }
    if (s.buffSchadenRest > 0.0f) {
        schadenMult = std::max(schadenMult, werte_->beute.schadenBuffFaktor);
    }
    if (s.buffTempoRest > 0.0f) {
        tempoMult = std::max(tempoMult, werte_->beute.tempoBuffFaktor);
    }
    const KommandantVexWerte& kv = werte_->kommandantVex;
    if (s.vexBuffWellen > 0 && s.vexBuffArt != VexBuffArt::Keiner) {
        if (s.vexBuffArt == VexBuffArt::Schaden) schadenMult *= std::max(kv.buffSchadenFaktor, 1.0f);
        else if (s.vexBuffArt == VexBuffArt::Tempo) tempoMult *= std::max(kv.buffTempoFaktor, 1.0f);
        else if (s.vexBuffArt == VexBuffArt::Feuerrate) feuerrateMult *= std::max(kv.buffFeuerrateFaktor, 1.0f);
    }
    waffe_.schaden = basis.schaden * schadenMult;
    waffe_.laufTempoFaktor = basis.laufTempoFaktor * tempoMult;
    waffe_.feuerrate = basis.feuerrate * feuerrateMult;

    // Adrenalin / Kampf-Overdrive / VEX-Nachlade-Buff beschleunigen auch das Nachladen.
    if (z_.waffe.laedtNach && p_.nachladeRest > 0.0f) {
        float nachladeFaktor = 1.0f;
        if ((s.buffMaske & (BUFF_BIT_TEMPO | BUFF_BIT_OVERDRIVE)) != 0) {
            nachladeFaktor *= std::clamp(werte_->beute.nachladeBuffFaktor, 0.45f, 1.0f);
        }
        if (s.vexBuffWellen > 0 && s.vexBuffArt == VexBuffArt::Nachladen) {
            nachladeFaktor *= std::clamp(kv.buffNachladeFaktor, 0.45f, 1.0f);
        }
        if (nachladeFaktor < 0.999f) {
            const float extraDt = DT * (1.0f / nachladeFaktor - 1.0f);
            p_.nachladeRest = std::max(p_.nachladeRest - extraDt, 0.0f);
        }
    }
}

// ---------------------------------------------------------------------------
// 4. Killstreak-Belohnungen (UAV, Mörserschlag, Kampf-Overdrive) + [E]-Events
// ---------------------------------------------------------------------------

void Spiel::bucheKillstreakKill() {
    if (!karte_.wellen) return;
    SpielerZustand& s = z_.spieler;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) return;

    ++s.killstreak;
    const KillstreakWerte& ks = werte_->killstreaks;

    // Bugfix 29.11.2026 (Ammar: „Obwohl die Kills erreicht sind, kann man sie nicht nutzen“): Früher ließ sich jede
    // Killserie nur einmal pro Leben verdienen; im Solo also nur einmal pro Runde, danach stand der Platz für immer
    // auf „5/5“. Jetzt wird ein Platz bei jedem Vielfachen seiner Kill-Zahl wieder bereit (UAV bei 5, 10, 15 …),
    // solange man ihn nicht schon bereit hält. Die Anzeige rechnet dasselbe mit killstreakFortschritt().
    for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
        const KillstreakArt art = loadout_.killstreaks[static_cast<std::size_t>(platz)];
        const int benoetigt = killstreakKills(ks, art);
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << platz);
        if (benoetigt > 0 && s.killstreak % benoetigt == 0 && (s.streakBereitMaske & bit) == 0) {
            s.streakBereitMaske = static_cast<std::uint8_t>(s.streakBereitMaske | bit);
            melde(EreignisArt::KillstreakBereit, s.ort, 1.0f);
            ereignisse_.back().wert = static_cast<int>(art) + 1;
        }
    }
}

void Spiel::setzeKillstreakZurueck() {
    z_.spieler.killstreak = 0;
}

void Spiel::aktualisiereMoerserZiel() {
    SpielerZustand& s = z_.spieler;
    if (!s.moerserZielt) {
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        return;
    }
    const Vec3 blick = blickrichtung(s.gier, s.neigung);
    const StrahlTreffer treffer = physik_.strahl(auge(), blick, 120.0f);
    if (!treffer.getroffen || treffer.entfernung < 2.0f) {
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        return;
    }
    Vec3 ziel = treffer.ort;
    // Bei steiler Wand/Container-Seite auf den Boden direkt davor projizieren.
    if (treffer.normale.y < 0.45f) {
        const Vec3 vorWand = treffer.ort + treffer.normale * 0.25f + Vec3{0.0f, 0.45f, 0.0f};
        const StrahlTreffer boden = physik_.strahl(vorWand, Vec3{0.0f, -1.0f, 0.0f}, 24.0f);
        if (boden.getroffen) ziel = boden.ort;
    }
    s.moerserZielOrt = ziel;
    s.moerserZielGueltig = true;
    // Freier Himmel? Strahl gerade nach oben (50 m) prüft Hallen-/Bürodach & Überhänge.
    const StrahlTreffer himmel = physik_.strahl(ziel + Vec3{0.0f, 0.35f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}, 50.0f);
    s.moerserDachBlockiert = himmel.getroffen;
}

void Spiel::bedieneKillstreaks(const Eingabe& e) {
    if (!karte_.wellen) return;
    SpielerZustand& s = z_.spieler;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        s.ksGeschuetz.sentryVorschau = false;
        s.ksGeschuetz.vorschauFrei = false;
        return;
    }

    WellenZustand& wz = z_.wellen;

    // Leih-Waffe automatisch zurückgeben, sobald sie komplett leergeschossen ist (inkl. Unterlauf) —
    // nach kurzem 0,4 s Übergang oder sofort bei leerem Abzug/Nachladeversuch.
    if (p_.leihwaffeAktiv) {
        const int n = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
        const int lp = std::clamp(p_.leihwaffePlatz, 0, n - 1);
        const WaffenZustand& lw = (z_.aktiveWaffe == lp) ? z_.waffe : z_.waffenPlaetze[static_cast<std::size_t>(lp)];
        const bool hauptLeer = (lw.munition <= 0) && (lw.reserve == 0);
        const bool unterlaufLeer =
            (lw.unterlaufArt == 0) || (lw.unterlaufMunition <= 0 && lw.unterlaufReserve == 0);
        if (hauptLeer && unterlaufLeer && !lw.laedtNach) {
            p_.leihwaffeLeerUhr += DT;
            const bool trockenVersuch =
                (z_.aktiveWaffe == lp) && !s.messerAusgeruestet &&
                (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERN) ||
                 neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_NACHLADEN));
            if (p_.leihwaffeLeerUhr >= 0.40f || trockenVersuch) {
                gibLeihwaffeZurueck();
            }
        } else {
            p_.leihwaffeLeerUhr = 0.0f;
        }
    }

    // --- Event-Interaktionen ([E] für Nachschub-Kiste & seltene Beute / Leih-Waffen) ---
    // 1) Nachschub-Kiste sichern ([E] gedrückt halten; hinter Koop-Aufheben).
    bool hatEventInteraktion = false;
    if (!s.kannAufheben && s.hebeAufZiel < 0 && wz.auftragAktiv && wz.auftragArt == MiniAuftragArt::Nachschub &&
        abstandWaagerecht(s.ort, wz.auftragOrt) <= NACHSCHUB_REICHWEITE &&
        std::fabs(s.ort.y - wz.auftragOrt.y) <= 2.2f) {
        s.kannInteragieren = true;
        s.interaktionArt = 3; // Nachschub-Kiste
        hatEventInteraktion = true;
        if ((e.tasten & TASTE_PLATTE) != 0) {
            s.plattenAnteil = 0.0f; // kein Platten-Einsetzen während des Sicherns
            p_.ePlattenSperre = true;
            const float dauer = std::max(werte_->miniAuftrag.nachschubHalteDauer, 0.25f);
            wz.auftragFortschritt = std::min(wz.auftragFortschritt + DT / dauer, 1.0f);
            if (wz.auftragFortschritt >= 1.0f) {
                const Vec3 kisteOrt = wz.auftragOrt;
                wz.auftragAktiv = false;
                wz.auftragErledigt = true;
                wz.auftragFortschritt = 1.0f;
                s.kannInteragieren = false;
                s.interaktionArt = 0;
                std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });

                const int xp = std::max(werte_->miniAuftrag.nachschubXp, 0);
                // Team-Belohnung: Munition & Panzerung auffüllen + Team-XP + garantierter Episch/Legendär-Drop!
                auto fuelleSpielerNachschub = [&](SpielerZustand& ps, WaffenZustand& aktivW,
                                                  std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE>& plaetze,
                                                  WaffenZustand& ruhend, int aktivIdx, int waffenAnz,
                                                  AnzeigeZustand& anz) {
                    if (!ps.tot && !ps.ausgeblutet) {
                        ps.panzerung = ps.panzerungMax;
                        ps.ersatzPlatten =
                            std::min(ps.ersatzPlatten + 2, std::max(ps.ersatzPlatten, werte_->panzer.ersatzMax));
                        const int n = std::clamp(waffenAnz, 2, ZUSTAND_WAFFEN_PLAETZE);
                        const int akt = std::clamp(aktivIdx, 0, n - 1);
                        plaetze[static_cast<std::size_t>(akt)] = aktivW;
                        for (int k = 0; k < n; ++k) {
                            WaffenZustand& wzk = plaetze[static_cast<std::size_t>(k)];
                            wzk.munition = wzk.magazin;
                            wzk.reserve = wzk.reserveMax;
                            wzk.unterlaufMunition = wzk.unterlaufMagazin;
                            wzk.unterlaufReserve = wzk.unterlaufReserveMax;
                        }
                        aktivW = plaetze[static_cast<std::size_t>(akt)];
                        ruhend = plaetze[static_cast<std::size_t>((akt + 1) % n)];
                    }
                    if (xp > 0) {
                        anz.xpGesamt += xp;
                        anz.xp.push_back({XpArt::Auftrag, xp, 0.0f});
                    }
                };
                if (!koopAktiv_) {
                    fuelleSpielerNachschub(z_.spieler, z_.waffe, z_.waffenPlaetze, z_.ruhendeWaffe, z_.aktiveWaffe,
                                           z_.waffenAnzahl, z_.anzeige);
                } else {
                    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                        SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
                        if (!sl.belegt) continue;
                        if (p == aktiverSpieler_) {
                            fuelleSpielerNachschub(z_.spieler, z_.waffe, z_.waffenPlaetze, z_.ruhendeWaffe,
                                                   z_.aktiveWaffe, z_.waffenAnzahl, z_.anzeige);
                        } else {
                            fuelleSpielerNachschub(sl.spieler, sl.waffeZustand, sl.waffenPlaetze, sl.ruhendeWaffe,
                                                   sl.aktiveWaffe, sl.waffenAnzahl, sl.anzeige);
                        }
                    }
                }
                if (xp > 0) {
                    FortschrittsEreignis fe;
                    fe.art = FortschrittsEreignis::Art::TeamBonus;
                    fe.xp = xp;
                    fe.welle = wz.welle;
                    fe.spieler = koopAktiv_ ? -1 : 0;
                    fortschritt_.push_back(fe);
                }
                melde(EreignisArt::AuftragErledigt, kisteOrt, static_cast<float>(xp));
                ereignisse_.back().wert = static_cast<int>(MiniAuftragArt::Nachschub);
                if (koopAktiv_) ereignisse_.back().spieler = -1;
                erzeugeSelteneBeute(kisteOrt, true);
            }
        }
    }

    // 2) Seltene Beute-Drops & Legendäre Leih-Waffe in Reichweite:
    // Buff-Module per Drüberlaufen sofort aufnehmen; für [E] hat BEUTE_LEIHWAFFE stets Vorrang vor Buff-Drops.
    if (!hatEventInteraktion && !s.kannAufheben && s.hebeAufZiel < 0 && !z_.beute.empty()) {
        // Zuerst automatisches Aufheben von Buff-Drops beim Drüberlaufen.
        for (std::size_t i = 0; i < z_.beute.size();) {
            const Beute& b = z_.beute[i];
            if (b.art >= BEUTE_BUFF_SCHADEN && b.art != BEUTE_LEIHWAFFE &&
                std::fabs(b.ort.y - s.ort.y) <= 1.8f &&
                abstandWaagerecht(b.ort, s.ort) <= BEUTE_LAUF_REICHWEITE) {
                if (nimmBeuteItem(i)) continue;
            }
            ++i;
        }

        // Danach [E]-Ziel suchen: Leih-Waffe wird immer bevorzugt, auch wenn ein Buff-Drop näher liegt.
        int besteLeih = -1;
        float besteLeihDist = BEUTE_INTERAKT_REICHWEITE;
        int besterBuff = -1;
        float besteBuffDist = BEUTE_INTERAKT_REICHWEITE;
        for (std::size_t i = 0; i < z_.beute.size(); ++i) {
            const Beute& b = z_.beute[i];
            if (b.art < BEUTE_BUFF_SCHADEN) continue;
            if (std::fabs(b.ort.y - s.ort.y) > 1.8f) continue;
            const float d = abstandWaagerecht(b.ort, s.ort);
            if (b.art == BEUTE_LEIHWAFFE) {
                if (d < besteLeihDist) {
                    besteLeihDist = d;
                    besteLeih = static_cast<int>(i);
                }
            } else if (d < besteBuffDist) {
                besteBuffDist = d;
                besterBuff = static_cast<int>(i);
            }
        }
        const int zielIdx = (besteLeih >= 0) ? besteLeih : besterBuff;
        if (zielIdx >= 0) {
            if (!s.kannInteragieren) {
                s.kannInteragieren = true;
                s.interaktionArt = 4;
            }
            if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_PLATTE)) {
                s.plattenAnteil = 0.0f;
                p_.ePlattenSperre = true;
                if (nimmBeuteItem(static_cast<std::size_t>(zielIdx))) {
                    s.kannInteragieren = false;
                    s.interaktionArt = 0;
                }
            }
        }
    }

    // --- Killstreak-Aktivierung (Tasten 4 / 5 / 6, liest konfigurierte Plätze aus loadout_.killstreaks) ---
    const KillstreakWerte& ks = werte_->killstreaks;

    auto aktiviereKillstreak = [&](KillstreakArt art) {
        switch (art) {
        case KillstreakArt::Uav: {
            wz.uavRest = std::max(wz.uavRest, ks.uavDauer);
            wz.uavBesitzer = static_cast<std::int8_t>(aktiverSpieler_);
            // Kein XP fürs Auslösen (Ammar, 29.11.2026, Board #32); Kills geben Punkte und XP wie bisher.
            // spieler = aktiverSpieler_ behalten (koop_server verteilt UavAktiv an alle Clients zur klaren Zuordnung).
            melde(EreignisArt::UavAktiv, s.ort, ks.uavDauer);
            break;
        }
        case KillstreakArt::Moerserschlag: {
            const Vec3 ziel = s.moerserZielGueltig ? s.moerserZielOrt : [&]() {
                const Vec3 blick = blickrichtung(s.gier, s.neigung);
                const StrahlTreffer treffer = physik_.strahl(auge(), blick, 120.0f);
                if (treffer.getroffen && treffer.entfernung >= 2.0f && blick.y < 0.45f) return treffer.ort;
                return s.ort + normiert(waagerecht(blick)) * 18.0f;
            }();

            const int salven = std::clamp(ks.moerserSalven, 1, static_cast<int>(MAX_MOERSER_ZIELE));
            const float vorwarn = std::max(ks.moerserVorwarnung, 0.25f);
            const float spreiz = salven > 1 ? std::max(ks.moerserDauer, 0.4f) / static_cast<float>(salven - 1) : 0.0f;
            Zufall moerserRng = eventZufall(z_, ziel, 0xA4711E00ull);
            for (int i = 0; i < salven && z_.moerserZiele.size() < MAX_MOERSER_ZIELE; ++i) {
                Vec3 einschlag = ziel;
                if (i > 0 && ks.moerserStreuung > 0.0f) {
                    const float w = moerserRng.bereich(0.0f, 2.0f * PI);
                    const float r = ks.moerserStreuung * std::sqrt(moerserRng.einheit());
                    einschlag.x += std::cos(w) * r;
                    einschlag.z += std::sin(w) * r;
                }
                // Von oben nach unten projizieren (fällt auf Dach oder Boden).
                const StrahlTreffer boden = physik_.strahl(Vec3{einschlag.x, einschlag.y + 32.0f, einschlag.z},
                                                           Vec3{0.0f, -1.0f, 0.0f}, 64.0f);
                if (boden.getroffen) einschlag.y = boden.ort.y;

                MoerserZiel mz;
                mz.ort = einschlag;
                mz.rest = vorwarn + static_cast<float>(i) * spreiz;
                mz.dauer = mz.rest;
                mz.radius = std::max(ks.moerserRadius, 2.0f);
                mz.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
                z_.moerserZiele.push_back(mz);
            }

            // Kein XP fürs Auslösen (Ammar, 29.11.2026, Board #32); Kills geben Punkte und XP wie bisher.
            // spieler = aktiverSpieler_ behalten (koop_server verteilt MoerserAnflug an alle Clients).
            melde(EreignisArt::MoerserAnflug, ziel, 1.0f);
            break;
        }
        case KillstreakArt::Overdrive: {
            // Kampf-Overdrive gilt strikt persönlich für den auslösenden Spieler (kein Überschreiben von Mitspielern im Koop).
            const float dauer = std::max(ks.overdriveDauer, 5.0f);
            if (!s.tot && !s.ausgeblutet && !s.amBodenLiegt) {
                s.buffMaske = static_cast<std::uint8_t>(s.buffMaske | BUFF_BIT_OVERDRIVE);
                s.overdriveRest = std::max(s.overdriveRest, dauer);
                z_.waffe.munition = std::max(z_.waffe.munition, z_.waffe.magazin);
                z_.waffe.laedtNach = false;
                z_.waffe.nachladeAnteil = 0.0f;
                p_.nachladeRest = 0.0f;
                syncWaffenZustand();
            }
            // Kein XP fürs Auslösen (Ammar, 29.11.2026, Board #32); Kills geben Punkte und XP wie bisher.
            // spieler = aktiverSpieler_ behalten (Auslöser hört 2D-Aktivierung, Mitspieler nur gedämpft räumlich).
            melde(EreignisArt::OverdriveAktiv, s.ort, dauer);
            break;
        }
        default:
            break; // neue Killserien laufen über aktiviereNeueKillserie (Grundgerüst 29.11.2026)
        }
    };

    static constexpr std::array<Taste, KILLSTREAK_PLAETZE> STREAK_TASTEN = {
        TASTE_STREAK_1,
        TASTE_STREAK_2,
        TASTE_STREAK_3,
    };
    auto findeMoerserPlatz = [&]() -> int {
        for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
            if (loadout_.killstreaks[static_cast<std::size_t>(platz)] == KillstreakArt::Moerserschlag &&
                (s.streakBereitMaske & static_cast<std::uint8_t>(1u << platz)) != 0) {
                return platz;
            }
        }
        return -1;
    };
    auto beendeMoerserZielen = [&](float sperre) {
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        if (sperre > 0.0f) p_.ausruestungSperre = std::max(p_.ausruestungSperre, sperre);
    };

    if (s.empRest > 0.0f) {
        if (s.moerserZielt) beendeMoerserZielen(0.0f);
        s.ksGeschuetz.sentryVorschau = false;
        s.ksGeschuetz.vorschauFrei = false;
        return;
    }

    // Grundgerüst 29.11.2026: Napalm-Zielgerät (Gruppe „luftschlag“) & Sentry-Aufstell-Modus (Gruppe „geschuetz“)
    // haben Vorrang vor neuen Tasten (wie der Mörser).
    if (!s.moerserZielt && ksLuftschlagZielen(e)) return;
    if (!s.moerserZielt && !s.ksLuftschlag.napalmZielt && ksGeschuetzZielen(e)) return;

    if (s.moerserZielt) {
        const int moerserPlatz = findeMoerserPlatz();
        const bool beschaeftigt = s.klettert || p_.messerZeit >= 0.0f || s.granateInHand != 0 || s.plattenAnteil > 0.0f ||
                                  s.stimAnteil > 0.0f || s.hebeAufAnteil > 0.0f;
        if (moerserPlatz < 0 || beschaeftigt) {
            beendeMoerserZielen(0.0f);
            return;
        }
        aktualisiereMoerserZiel();

        const bool abbrechen =
            neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_ZIELEN) ||
            neuGedrueckt(e.tasten, p_.tastenVorher, STREAK_TASTEN[static_cast<std::size_t>(moerserPlatz)]) ||
            neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_1) ||
            neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_2) ||
            neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_3) ||
            neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_WECHSEL) ||
            neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_MESSER);
        if (abbrechen) {
            beendeMoerserZielen(0.18f);
            melde(EreignisArt::WaffeZiehen, auge());
            return;
        }

        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERN) && s.moerserZielGueltig) {
            s.streakBereitMaske = static_cast<std::uint8_t>(s.streakBereitMaske & ~(1u << moerserPlatz));
            aktiviereKillstreak(KillstreakArt::Moerserschlag);
            beendeMoerserZielen(0.25f);
        }
        return;
    }

    for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << platz);
        if (neuGedrueckt(e.tasten, p_.tastenVorher, STREAK_TASTEN[static_cast<std::size_t>(platz)]) &&
            (s.streakBereitMaske & bit) != 0) {
            const KillstreakArt art = loadout_.killstreaks[static_cast<std::size_t>(platz)];
            if (art == KillstreakArt::Moerserschlag) {
                const bool frei = !s.klettert && p_.messerZeit < 0.0f && s.granateInHand == 0 &&
                                  s.plattenAnteil <= 0.0f && s.stimAnteil <= 0.0f && s.hebeAufAnteil <= 0.0f;
                if (frei) {
                    s.moerserZielt = true;
                    s.zielAnteil = 0.0f;
                    z_.waffe.laedtNach = false;
                    z_.waffe.nachladeAnteil = 0.0f;
                    p_.wechselZiel = -1;
                    s.wechselAnteil = 0.0f;
                    aktualisiereMoerserZiel();
                    melde(EreignisArt::WaffeZiehen, auge());
                }
                break;
            }
            // Grundgerüst 29.11.2026: die fünf neuen Killserien gehören den Feature-Gruppen.
            if (static_cast<int>(art) >= static_cast<int>(KillstreakArt::StoerImpuls)) {
                if (aktiviereNeueKillserie(art, platz)) {
                    s.streakBereitMaske = static_cast<std::uint8_t>(s.streakBereitMaske & ~bit);
                }
                break;
            }
            s.streakBereitMaske = static_cast<std::uint8_t>(s.streakBereitMaske & ~bit);
            aktiviereKillstreak(art);
        }
    }
}

bool Spiel::aktiviereNeueKillserie(KillstreakArt art, int platz) {
    switch (art) {
    case KillstreakArt::StoerImpuls:
    case KillstreakArt::Napalm:
        return ksLuftschlagAktiviere(art, platz);
    case KillstreakArt::SpielerSentry:
    case KillstreakArt::JaegerDrohnen:
        return ksGeschuetzAktiviere(art, platz);
    case KillstreakArt::JuggernautAnzug:
        return ksJuggernautAktiviere(art, platz);
    default:
        return false;
    }
}

void Spiel::bewegeMoerser() {
    if (!z_.moerserZiele.empty()) {
        const KillstreakWerte& ks = werte_->killstreaks;
        const float vorwarn = std::max(ks.moerserVorwarnung, 0.25f);

        for (std::size_t i = 0; i < z_.moerserZiele.size();) {
            MoerserZiel& mz = z_.moerserZiele[i];
            const float vorher = mz.rest;
            mz.rest -= DT;

            // Pfeifton kurz vor Einschlag melden (Besitzer behalten: 0..9 = Spieler, -1 = Kommandant VEX).
            if (vorher > vorwarn && mz.rest <= vorwarn) {
                melde(EreignisArt::MoerserAnflug, mz.ort, 0.85f);
                ereignisse_.back().spieler = mz.besitzer;
            }

            if (mz.rest > 0.0f) {
                ++i;
                continue;
            }

            const MoerserZiel treffer = mz;
            z_.moerserZiele.erase(z_.moerserZiele.begin() + static_cast<std::ptrdiff_t>(i));

            // Einschlag dem auslösenden Spieler (oder Kommandant VEX bei besitzer < 0) zuordnen.
            if (treffer.besitzer < 0) {
                const KommandantVexWerte& kv = werte_->kommandantVex;
                float sf = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                               ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                               : 1.0f;
                if (z_.wellen.hardcore) sf *= werte_->hardcore.gegnerSchadenFaktor;
                const float rad = treffer.radius > 0.0f ? treffer.radius : kv.moerserRadius;
                const std::size_t evStart = ereignisse_.size();
                {
                    const QuellenWahl quelle(quelle_, {KillQuelle::Sonstiges, -1});
                    explodiere(treffer.ort + Vec3{0.0f, 0.25f, 0.0f}, rad, kv.moerserSchaden * sf, 1.0f, true);
                }
                for (std::size_t k = evStart; k < ereignisse_.size(); ++k) {
                    if (ereignisse_[k].art == EreignisArt::Explosion) {
                        ereignisse_[k].wert = EXPLOSION_MOERSER;
                        if (koopAktiv_) ereignisse_[k].spieler = -1;
                        break;
                    }
                }
                melde(EreignisArt::MoerserEinschlag, treffer.ort, rad);
                if (koopAktiv_) ereignisse_.back().spieler = -1;
            } else {
                const SpielerKontextWechsel kontext(*this, treffer.besitzer);

                const std::size_t evStart = ereignisse_.size();
                {
                    const QuellenWahl quelle(quelle_, {KillQuelle::Killstreak, static_cast<int>(KillstreakArt::Moerserschlag)});
                    explodiere(treffer.ort + Vec3{0.0f, 0.25f, 0.0f}, treffer.radius, ks.moerserSchaden, 0.15f, false);
                }
                // Explosions-Quelle sauber auf EXPLOSION_MOERSER markieren.
                for (std::size_t k = evStart; k < ereignisse_.size(); ++k) {
                    if (ereignisse_[k].art == EreignisArt::Explosion) {
                        ereignisse_[k].wert = EXPLOSION_MOERSER;
                        break;
                    }
                }
                melde(EreignisArt::MoerserEinschlag, treffer.ort, treffer.radius);
                ereignisse_.back().spieler = treffer.besitzer;
            }
        }
    }

    // Alle Kills dieses Takts (Waffe, Messer, Granaten, Fässer, Mörser) VOR steuereWellen() auswerten,
    // damit auch der allerletzte Kill einer Welle Spezial-Wellen-XP, HVT-Erfolg, Killstreak & Beute sauber auslöst!
    if (!karte_.wellen) return;
    if (z_.wellen.auftragAktiv && z_.wellen.auftragArt == MiniAuftragArt::Hvt &&
        z_.wellen.auftragZielIndex >= 0 &&
        static_cast<std::size_t>(z_.wellen.auftragZielIndex) < z_.soldaten.size() &&
        !z_.soldaten[static_cast<std::size_t>(z_.wellen.auftragZielIndex)].lebt) {
        pruefeHvtKill(static_cast<std::size_t>(z_.wellen.auftragZielIndex));
    }

    struct KillInfo {
        Vec3 ort;
        std::int8_t spieler = 0;
        bool zaehltFuerSerie = true;
    };
    std::vector<KillInfo> taktKills;
    for (const Ereignis& ev : ereignisse_) {
        if (ev.art == EreignisArt::Kill) {
            taktKills.push_back({ev.ort, ev.spieler, true});
        }
    }
    if (taktKills.empty()) return;
    // Kills durch Killserien selbst (Mörserschlag; später Geschütz, Drohnen, Napalm …) zählen nicht für die Serie,
    // seit Killserien wiederkehren (Bugfix 29.11.2026): sonst lädt sich z. B. ein Mörserschlag selbst wieder auf.
    // Jedes Kill-Ereignis hat genau ein Fortschritts-Ereignis „Kill“ in derselben Reihenfolge (Spiel::schadeSoldat).
    {
        std::size_t k = 0;
        for (const FortschrittsEreignis& fe : fortschritt_) {
            if (fe.art != FortschrittsEreignis::Art::Kill) continue;
            if (k < taktKills.size() && fe.quelle == KillQuelle::Killstreak) taktKills[k].zaehltFuerSerie = false;
            ++k;
        }
    }

    for (const KillInfo& ki : taktKills) {
        if (!ki.zaehltFuerSerie) {
            // keine Serie, aber Beute wie jeder andere Kill
        } else if (!koopAktiv_) {
            bucheKillstreakKill();
        } else if (ki.spieler >= 0 && ki.spieler < MAX_KOOP_SPIELER &&
                   slots_[static_cast<std::size_t>(ki.spieler)].belegt) {
            const SpielerKontextWechsel kontext(*this, ki.spieler);
            bucheKillstreakKill();
        }
        erzeugeSelteneBeute(ki.ort, false);
    }

    const float spBonus = spezialWelleXpBonus();
    if (spBonus > 0.0f) {
        for (FortschrittsEreignis& fe : fortschritt_) {
            if (fe.art != FortschrittsEreignis::Art::Kill || fe.xp <= 0) continue;
            const int extra = static_cast<int>(std::lround(static_cast<float>(fe.xp) * spBonus));
            if (extra <= 0) continue;
            fe.xp += extra;
            if (!koopAktiv_) {
                z_.anzeige.xpGesamt += extra;
                z_.anzeige.xp.push_back({XpArt::Auftrag, extra, 0.0f});
            } else if (fe.spieler >= 0 && fe.spieler < MAX_KOOP_SPIELER &&
                       slots_[static_cast<std::size_t>(fe.spieler)].belegt) {
                SpielerSlot& sl = slots_[static_cast<std::size_t>(fe.spieler)];
                sl.anzeige.xpGesamt += extra;
                sl.anzeige.xp.push_back({XpArt::Auftrag, extra, 0.0f});
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 5. Deterministische Test-Setter für Tests & Prüfbilder
// ---------------------------------------------------------------------------

void Spiel::testSetzeSpezialWelle(SpezialWelle vorschau, SpezialWelle aktiv) {
    z_.wellen.spezialVorschau = vorschau;
    z_.wellen.spezialAktiv = aktiv;
    if (aktiv != SpezialWelle::Keine) {
        letzteSpezialWelle_ = aktiv;
        if (z_.wellen.seitWellenStart < 2.0f) z_.wellen.seitWellenStart = 2.0f;
    }
}

void Spiel::testSetzeMiniAuftrag(MiniAuftragArt art, Vec3 ort, int zielIndex, float rest) {
    WellenZustand& wz = z_.wellen;
    wz.auftragArt = art;
    wz.auftragAktiv = (art != MiniAuftragArt::Keiner);
    wz.auftragErledigt = false;
    wz.auftragOrt = ort;
    wz.auftragZielIndex = zielIndex;
    wz.auftragRest = std::max(rest, 0.0f);
    wz.auftragDauer = std::max(rest, 1.0f);
    wz.auftragFortschritt = 0.0f;
    auftragFuerWelleGestartet_ = (art != MiniAuftragArt::Keiner);

    std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });
    if (art == MiniAuftragArt::Hvt && zielIndex >= 0 && static_cast<std::size_t>(zielIndex) < z_.soldaten.size()) {
        SoldatZustand& hvt = z_.soldaten[static_cast<std::size_t>(zielIndex)];
        if (hvt.lebt) {
            const float faktor = std::max(werte_->miniAuftrag.hvtHpFaktor, 1.0f);
            hvt.gesundheit *= faktor;
            soldaten_[static_cast<std::size_t>(zielIndex)].maxGesundheit =
                std::max(soldaten_[static_cast<std::size_t>(zielIndex)].maxGesundheit * faktor, hvt.gesundheit);
            hvt.maxGesundheit = soldaten_[static_cast<std::size_t>(zielIndex)].maxGesundheit;
            hvt.helm = true;
            soldaten_[static_cast<std::size_t>(zielIndex)].helmRest =
                std::max(soldaten_[static_cast<std::size_t>(zielIndex)].helmRest, werte_->gepanzerter.helm);
            wz.auftragOrt = hvt.figur.pos;
        }
    } else if (art == MiniAuftragArt::Nachschub && z_.weltObjekte.size() < MAX_WELT_OBJEKTE) {
        WeltObjekt kiste;
        kiste.art = WeltObjektArt::NachschubKiste;
        kiste.besitzer = -1;
        kiste.ort = ort;
        kiste.alter = 3.0f; // gelandet für saubere Screenshots
        kiste.dauer = wz.auftragDauer;
        kiste.ladungen = 1;
        z_.weltObjekte.push_back(kiste);
    }
}

void Spiel::testAktiviereMoerserZiel(float feldLadung) {
    int moerserPlatz = 1;
    for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
        if (loadout_.killstreaks[static_cast<std::size_t>(platz)] == KillstreakArt::Moerserschlag) {
            moerserPlatz = platz;
            break;
        }
    }
    z_.spieler.streakBereitMaske = static_cast<std::uint8_t>(z_.spieler.streakBereitMaske | (1u << moerserPlatz));
    z_.spieler.moerserZielt = true;
    aktualisiereMoerserZiel();
    if (feldLadung >= 0.0f) {
        z_.spieler.feldLadung = std::clamp(feldLadung, 0.0f, 1.0f);
    }
}

} // namespace milly
