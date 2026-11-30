// Phase 2 BIG BOSS: Kommandant VEX (Anflug, 3 eskalierende Phasen, zerstörbare Module,
// Leibwächter-Ruf & Sonderregeln, Koop-Skalierung, garantierter Nachschub & 2-Wellen-Buff).
#include "kern/spiel.h"

#include "kern/spiel_hilfe.h"
#include "kern/takt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr float VEX_RAKETEN_TEMPO = 28.0f;
constexpr float VEX_SPRUNG_HOEHE = 6.2f;
constexpr float VEX_KOERPER_RADIUS = 1.95f;
constexpr float VEX_KOERPER_HOEHE = 6.75f;
constexpr std::size_t VEX_MAX_MOERSER_ZIELE = 8;
// Höchstens so viele Mörser-Kreise pro VEX-Salve (wie bisher in Phase 3): jeder Kreis kostet 16 B im
// Snapshot, der im 10-Spieler-Boss-Fall schon knapp an 1.350 B liegt -> im Koop Rotation statt mehr Kreise.
constexpr int VEX_MAX_KREISE_PRO_SALVE = 4;

// Globale Verschnaufpause (Sekunden) zwischen zwei Spezialfähigkeiten (Slow-Paced-Koloss-Pacing).
float vexGlobalePause(std::uint8_t phase) {
    if (phase >= 3) return 5.5f;
    if (phase == 2) return 6.5f;
    return 7.5f;
}

float distanzPunktZuSegmentFlach(Vec3 p, Vec3 a, Vec3 b) {
    const Vec3 ab{b.x - a.x, 0.0f, b.z - a.z};
    const float l2 = ab.x * ab.x + ab.z * ab.z;
    if (l2 < 1.0e-5f) return abstandWaagerecht(p, a);
    const float t = std::clamp(((p.x - a.x) * ab.x + (p.z - a.z) * ab.z) / l2, 0.0f, 1.0f);
    const Vec3 proj{a.x + ab.x * t, 0.0f, a.z + ab.z * t};
    return abstandWaagerecht(p, proj);
}

float gegnerSchadenSkalar(const SpielZustand& z, const Werte& w) {
    float f = 1.0f;
    if (z.wellen.phase == WellenPhase::Kampf && z.wellen.risikoAktiv == WellenRisiko::OhneRegeneration) {
        f *= w.wellenRisiko.ohneRegenSchadenFaktor;
    }
    if (z.wellen.hardcore) {
        f *= w.hardcore.gegnerSchadenFaktor;
    }
    return f;
}

} // namespace

void Spiel::resetVexZustand() {
    z_.vex = VexZustand{};
    vexIntern_ = VexIntern{};
    z_.wellen.bossStromausfallRest = 0.0f;
    vexSchildUmgehen_ = false;
    bossFinaleAusstehend_ = false;
    bossAnkuendigungAktiv_ = false;
    bossAnkuendigungRest_ = 0.0f;
    bossLandeOrt_ = {};
}

void Spiel::initialisiereVexZustand(int soldatIdx, int phase, bool sofortGelandet) {
    if (soldatIdx < 0 || static_cast<std::size_t>(soldatIdx) >= z_.soldaten.size()) return;
    const KommandantVexWerte& kv = werte_->kommandantVex;
    const BossWelleWerte& bw = werte_->bossWelle;
    SoldatZustand& g = z_.soldaten[static_cast<std::size_t>(soldatIdx)];
    SoldatIntern& intern = soldaten_[static_cast<std::size_t>(soldatIdx)];

    z_.vex = VexZustand{};
    vexIntern_ = VexIntern{};
    z_.vex.aktiv = true;
    z_.vex.soldatIndex = static_cast<std::int16_t>(soldatIdx);
    z_.vex.phase = static_cast<std::uint8_t>(std::clamp(phase, 1, 3));
    z_.vex.modulMaske = 0x0Fu;
    z_.vex.gesundheitMax = std::max(g.maxGesundheit, g.gesundheit);

    // Koop: Spielerzahl beim Erscheinen festhalten; Beitritt/Verlassen passt sie später anteilig an.
    vexIntern_.koopSpieler = std::max(anzahlKoopSpieler(), 1);
    const float modulSkala = koopSkala(bw.koopSchildModulFaktorProSpieler, vexIntern_.koopSpieler);
    z_.vex.schildMax = kv.schildMax * modulSkala;
    z_.vex.schild = 0.0f;
    vexIntern_.modulRaketenHp = kv.modulRaketenHp * modulSkala;
    vexIntern_.modulLinksHp = kv.modulLinksHp * modulSkala;
    vexIntern_.modulRechtsHp = kv.modulRechtsHp * modulSkala;
    vexIntern_.modulPanzerungHp = kv.modulPanzerungHp * modulSkala;

    const float aggroFaktor =
        (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv)
            ? werte_->wellenRisiko.aggressivTempoFaktor
            : 1.0f;

    if (z_.vex.phase == 2) {
        g.gesundheit = std::min(g.gesundheit, z_.vex.gesundheitMax * std::max(kv.phase2Schwelle - 0.04f, 0.1f));
        z_.vex.modulMaske = static_cast<std::uint8_t>(z_.vex.modulMaske & ~0x08u);
        vexIntern_.modulPanzerungHp = 0.0f;
        vexIntern_.phase2Gewechselt = true;
        if (karte_.wellen && intern.laeufer >= 0) {
            navFuerSoldat(static_cast<std::size_t>(soldatIdx)).setzeTempo(intern.laeufer, kv.phase2Tempo * aggroFaktor);
        }
    } else if (z_.vex.phase >= 3) {
        g.gesundheit = std::min(g.gesundheit, z_.vex.gesundheitMax * std::max(kv.phase3Schwelle - 0.04f, 0.05f));
        z_.vex.modulMaske = static_cast<std::uint8_t>(z_.vex.modulMaske & ~0x08u);
        vexIntern_.modulPanzerungHp = 0.0f;
        z_.vex.ueberhitzt = true;
        vexIntern_.phase2Gewechselt = true;
        vexIntern_.phase3Gewechselt = true;
        if (karte_.wellen && intern.laeufer >= 0) {
            navFuerSoldat(static_cast<std::size_t>(soldatIdx)).setzeTempo(intern.laeufer, kv.phase3Tempo * aggroFaktor);
        }
    }
    z_.vex.gesundheit = std::max(g.gesundheit, 1.0f);

    vexIntern_.landungBodenOrt = g.figur.pos;
    if (!sofortGelandet) {
        z_.vex.landungAktiv = true;
        vexIntern_.landungUhr = 0.0f;
        g.figur.pos.y = vexIntern_.landungBodenOrt.y + kv.landungHoehe;
        if (karte_.wellen && intern.laeufer >= 0) navFuerSoldat(static_cast<std::size_t>(soldatIdx)).halteAn(intern.laeufer);
        vexIntern_.angriffWartezeit = 4.0f;
    } else {
        z_.vex.landungAktiv = false;
        vexIntern_.angriffWartezeit = 0.5f;
    }

    const float cdFaktor = z_.vex.phase >= 3 ? kv.overdriveCooldownFaktor : 1.0f;
    vexIntern_.laserCd = 3.0f * cdFaktor;
    vexIntern_.moerserCd = 5.0f * cdFaktor;
    vexIntern_.fackelCd = 9.0f * cdFaktor;
    vexIntern_.raketeCd = 4.0f * cdFaktor;
    vexIntern_.ueberladungCd = 8.0f * cdFaktor;
    vexIntern_.stromausfallCd = 10.0f * cdFaktor;
    vexIntern_.napalmCd = 4.0f;
    vexIntern_.sprungCd = 7.0f;
}

// Koop: Tritt mitten im VEX-Kampf jemand bei oder verlässt das Spiel, werden Leben, Schild und Module
// anteilig umgerechnet (der Prozentstand bleibt gleich, kein ungewollter Phasenwechsel).
// Tote/ausgeblutete Spieler bleiben mitgezählt, damit Sterben VEX nicht leichter macht.
void Spiel::passeVexAnSpielerzahlAn() {
    if (!z_.vex.aktiv || z_.vex.soldatIndex < 0 || static_cast<std::size_t>(z_.vex.soldatIndex) >= z_.soldaten.size()) {
        return;
    }
    const int alt = std::max(vexIntern_.koopSpieler, 1);
    const int neu = std::max(anzahlKoopSpieler(), 1);
    if (alt == neu) return;
    const BossWelleWerte& bw = werte_->bossWelle;
    const float hpFaktor = koopSkala(bw.koopHpFaktorProSpieler, neu) / koopSkala(bw.koopHpFaktorProSpieler, alt);
    const float modulFaktor =
        koopSkala(bw.koopSchildModulFaktorProSpieler, neu) / koopSkala(bw.koopSchildModulFaktorProSpieler, alt);
    vexIntern_.koopSpieler = neu;

    const std::size_t idx = static_cast<std::size_t>(z_.vex.soldatIndex);
    SoldatZustand& g = z_.soldaten[idx];
    SoldatIntern& intern = soldaten_[idx];
    if (g.lebt) {
        g.gesundheit = std::max(g.gesundheit * hpFaktor, 1.0f);
        g.maxGesundheit *= hpFaktor;
        intern.maxGesundheit *= hpFaktor;
        z_.vex.gesundheitMax *= hpFaktor;
        z_.vex.gesundheit = g.gesundheit;
        // Vorlagen-Schwelle hängt am Max-Leben -> bisher verursachten Schaden pro Spieler mitskalieren.
        for (float& s : intern.schadenVonSpieler) s *= hpFaktor;
    }
    z_.vex.schildMax *= modulFaktor;
    z_.vex.schild = std::min(z_.vex.schild * modulFaktor, z_.vex.schildMax);
    vexIntern_.modulRaketenHp *= modulFaktor;
    vexIntern_.modulLinksHp *= modulFaktor;
    vexIntern_.modulRechtsHp *= modulFaktor;
    vexIntern_.modulPanzerungHp *= modulFaktor;
}

std::uint8_t Spiel::vexModulMaskeFuer(std::size_t nummer) const {
    if (z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer)) return z_.vex.modulMaske;
    return 0x0Fu;
}

bool Spiel::verarbeiteVexSchildTreffer(std::size_t nummer, float& schaden, Vec3 ort) {
    if (!z_.vex.aktiv || z_.vex.soldatIndex != static_cast<int>(nummer)) return false;
    if (!z_.vex.schildAktiv || z_.vex.schild <= 0.0f || vexSchildUmgehen_) return false;

    const float abgefangen = std::min(z_.vex.schild, schaden);
    z_.vex.schild -= abgefangen;
    schaden -= abgefangen;
    if (z_.vex.schild <= 0.0f) {
        z_.vex.schild = 0.0f;
        z_.vex.schildAktiv = false;
        melde(EreignisArt::VexSchildBruch, ort, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
    }
    return schaden <= 0.0f;
}

void Spiel::treffeVexModul(std::size_t nummer, int teil, float schaden, Vec3 ort, Vec3 richtung) {
    if (nummer >= z_.soldaten.size()) return;
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt) return;

    const KommandantVexWerte& kv = werte_->kommandantVex;
    intern.alarm = 3.0f;
    g.trefferBlitz = 0.6f;
    if (karte_.wellen) beginneKampf(nummer, false);

    schadeSoldat(nummer, schaden, static_cast<int>(TeilArt::Brust), ort, richtung * (KUGEL_STOSS * 0.5f),
                 TrefferArt::Kugel, true);

    if (!g.lebt || !z_.vex.aktiv || z_.vex.soldatIndex != static_cast<int>(nummer)) return;

    std::uint8_t bit = 0;
    float* modulHp = nullptr;
    if (teil == TEIL_VEX_RAKETENWERFER) {
        bit = 0x01u;
        modulHp = &vexIntern_.modulRaketenHp;
    } else if (teil == TEIL_VEX_MODUL_LINKS) {
        bit = 0x02u;
        modulHp = &vexIntern_.modulLinksHp;
    } else if (teil == TEIL_VEX_MODUL_RECHTS) {
        bit = 0x04u;
        modulHp = &vexIntern_.modulRechtsHp;
    } else if (teil == TEIL_VEX_PANZERUNG) {
        bit = 0x08u;
        modulHp = &vexIntern_.modulPanzerungHp;
    }
    if (!modulHp || (z_.vex.modulMaske & bit) == 0u) return;

    const float hcFaktor = (z_.wellen.hardcore && !g.puppe) ? werte_->hardcore.spielerSchadenFaktor : 1.0f;
    *modulHp -= schaden * hcFaktor;
    if (*modulHp > 0.0f) return;

    *modulHp = 0.0f;
    const float modulSkala = koopSkala(werte_->bossWelle.koopSchildModulFaktorProSpieler, vexIntern_.koopSpieler);
    z_.vex.modulMaske = static_cast<std::uint8_t>(z_.vex.modulMaske & ~bit);
    intern.taumelUhr = std::max(intern.taumelUhr, kv.modulTaumel);
    g.taumelt = true;
    if (karte_.wellen && intern.laeufer >= 0) navFuerSoldat(nummer).halteAn(intern.laeufer);

    if (teil == TEIL_VEX_RAKETENWERFER) {
        z_.vex.raketenLaserAktiv = false;
        vexIntern_.raketeVorlaufRest = 0.0f;
    } else if (teil == TEIL_VEX_MODUL_LINKS || teil == TEIL_VEX_MODUL_RECHTS) {
        const float restFaktor =
            ((z_.vex.modulMaske & 0x02u) != 0u ? 0.5f : 0.0f) + ((z_.vex.modulMaske & 0x04u) != 0u ? 0.5f : 0.0f);
        z_.vex.schildMax = kv.schildMax * modulSkala * restFaktor;
        z_.vex.schild = std::min(z_.vex.schild, z_.vex.schildMax);
        if ((z_.vex.modulMaske & 0x06u) == 0u) {
            const bool warSchildAktiv = z_.vex.schildAktiv;
            z_.vex.schildAktiv = false;
            z_.vex.schild = 0.0f;
            if (warSchildAktiv) {
                melde(EreignisArt::VexSchildBruch, ort, 1.0f);
                if (koopAktiv_) ereignisse_.back().spieler = -1;
            }
        }
    }

    melde(EreignisArt::VexModulZerstoert, ort, 1.0f);
    ereignisse_.back().wert = teil;
    if (koopAktiv_) ereignisse_.back().spieler = -1;
    if (!koopAktiv_ || (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER)) {
        vergibMedaille(Medaille::Demontiert);
    }

    if (kv.modulBruchBonusSchaden > 0.0f) {
        vexSchildUmgehen_ = true;
        schadeSoldat(nummer, kv.modulBruchBonusSchaden * modulSkala, static_cast<int>(TeilArt::Brust), ort,
                     richtung * KUGEL_STOSS, TrefferArt::Kugel, false);
        vexSchildUmgehen_ = false;
    }
}

void Spiel::verarbeiteVexTod(std::size_t nummer) {
    if (!z_.vex.aktiv || z_.vex.soldatIndex < 0 || z_.vex.soldatIndex != static_cast<int>(nummer)) {
        return;
    }
    const KommandantVexWerte& kv = werte_->kommandantVex;
    const Vec3 pos = nummer < z_.soldaten.size() ? z_.soldaten[nummer].figur.pos : Vec3{};
    z_.vex.aktiv = false;
    z_.vex.soldatIndex = -1;
    z_.vex.gesundheit = 0.0f;
    z_.vex.schild = 0.0f;
    z_.vex.schildAktiv = false;
    z_.vex.landungAktiv = false;
    z_.vex.sprungAktiv = false;
    z_.vex.ueberhitzt = false;
    z_.vex.warnLaserAktiv = false;
    z_.vex.raketenLaserAktiv = false;
    z_.vex.fackelAktiv = false;
    z_.vex.napalmAktiv = false;
    z_.vex.napalmRest = 0.0f;
    z_.wellen.bossStromausfallRest = 0.0f;
    vexIntern_ = VexIntern{};
    vexSchildUmgehen_ = false;

    const VexBuffArt buffArt = static_cast<VexBuffArt>(1u + zufall_.ganzzahl(4));
    const std::uint8_t buffWellen = static_cast<std::uint8_t>(std::clamp(kv.buffWellen, 1, 255));
    const int bonusXp = std::max(kv.teamBonusXp, 0);

    if (!koopAktiv_) {
        z_.spieler.vexBuffArt = buffArt;
        z_.spieler.vexBuffWellen = buffWellen;
        if (bonusXp > 0) {
            z_.anzeige.xpGesamt += bonusXp;
            z_.anzeige.xp.push_back({XpArt::BossKill, bonusXp, 0.0f});
        }
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt) continue;
            sl.spieler.vexBuffArt = buffArt;
            sl.spieler.vexBuffWellen = buffWellen;
            if (bonusXp > 0) {
                sl.anzeige.xpGesamt += bonusXp;
                sl.anzeige.xp.push_back({XpArt::BossKill, bonusXp, 0.0f});
            }
            if (p == aktiverSpieler_) {
                z_.spieler.vexBuffArt = buffArt;
                z_.spieler.vexBuffWellen = buffWellen;
                if (bonusXp > 0) {
                    z_.anzeige.xpGesamt += bonusXp;
                    z_.anzeige.xp.push_back({XpArt::BossKill, bonusXp, 0.0f});
                }
            }
        }
    }
    if (bonusXp > 0) {
        FortschrittsEreignis fe;
        fe.art = FortschrittsEreignis::Art::TeamBonus;
        fe.xp = bonusXp;
        fe.welle = z_.wellen.welle;
        fe.spieler = koopAktiv_ ? -1 : 0;
        fortschritt_.push_back(fe);
    }
    melde(EreignisArt::VexBesiegt, pos, 1.0f);
    ereignisse_.back().wert = static_cast<int>(buffArt);
    if (koopAktiv_) ereignisse_.back().spieler = -1;
}

int Spiel::waehleVexZielSpieler(std::size_t nummer) const {
    if (!koopAktiv_) {
        if (z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return -1;
        return 0;
    }
    const SoldatZustand& g = z_.soldaten[nummer];
    const SoldatIntern& intern = soldaten_[nummer];
    int bester = -1;
    float besteWertung = 1.0e9f;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (!istSpielerZielbar(p)) continue;
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        float d = laenge(sl.spieler.ort - g.figur.pos);
        const Vec3 pAuge = sl.spieler.ort + Vec3{0.0f, sl.spieler.augenhoehe, 0.0f};
        if (sichtFrei(gegnerAuge(nummer), pAuge)) d *= 0.72f;
        if (p == intern.zielSpieler) d *= 0.85f;
        if (intern.schadenVonSpieler[static_cast<std::size_t>(p)] > 150.0f) d *= 0.88f;
        if (d < besteWertung) {
            besteWertung = d;
            bester = p;
        }
    }
    return bester;
}

Vec3 Spiel::vexZielOrtFuer(std::size_t nummer) const {
    if (!koopAktiv_) return z_.spieler.ort;
    const int ziel = soldaten_[nummer].zielSpieler;
    if (ziel >= 0 && ziel < MAX_KOOP_SPIELER && slots_[static_cast<std::size_t>(ziel)].belegt && istSpielerZielbar(ziel)) {
        return slots_[static_cast<std::size_t>(ziel)].spieler.ort;
    }
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (istSpielerZielbar(p)) return slots_[static_cast<std::size_t>(p)].spieler.ort;
    }
    return karte_.spielerStart;
}

void Spiel::wendeVexSchockwelleAn(Vec3 ort, float radius, float schaden, float ruckStaerke, bool alleRuck) {
    const float sf = gegnerSchadenSkalar(z_, *werte_);
    auto wendeAufAktivenSpieler = [&]() {
        if (z_.spieler.tot || z_.spieler.ausgeblutet) return;
        const float d = laenge(z_.spieler.ort - ort);
        if (alleRuck) {
            const float anteil = radius > 0.1f ? std::clamp(1.0f - d / (radius * 3.0f), 0.55f, 1.0f) : 0.65f;
            z_.ansicht.kameraRuck = std::max(z_.ansicht.kameraRuck, ruckStaerke * anteil);
            z_.ansicht.landung = std::max(z_.ansicht.landung, 0.85f * anteil);
        }
        if (z_.spieler.amBodenLiegt || d >= radius || radius <= 0.1f) return;
        const float anteil = 1.0f - d / radius;
        if (!alleRuck) {
            z_.ansicht.kameraRuck = std::max(z_.ansicht.kameraRuck, ruckStaerke * anteil);
        }
        if (schaden > 0.0f) {
            schadeSpieler(schaden * anteil * sf, ort);
        }
    };

    if (!koopAktiv_) {
        wendeAufAktivenSpieler();
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt || sl.spieler.tot || sl.spieler.ausgeblutet) continue;
            const SpielerKontextWechsel kontext(*this, p);
            wendeAufAktivenSpieler();
        }
    }
}

bool Spiel::vexKoerperKollidiert(Vec3 bodenOrt, float radius, float hoehe, float minBlockHoehe) const {
    const float zy0 = bodenOrt.y + 0.15f;
    const float zy1 = bodenOrt.y + hoehe;
    const float r2 = radius * radius;
    for (const Block& b : karte_.bloecke) {
        if (b.art == BlockArt::Boden || b.art == BlockArt::Markierung || b.art == BlockArt::Gelaender) continue;
        const float hx = 0.5f * b.groesse.x;
        const float hy = 0.5f * b.groesse.y;
        const float hz = 0.5f * b.groesse.z;
        if (std::fabs(b.kippen) < 1.0e-4f) {
            const float by0 = b.mitte.y - hy;
            const float by1 = b.mitte.y + hy;
            if (by1 <= minBlockHoehe) continue;
            if (by1 <= zy0 || by0 >= zy1) continue;
            const float dx = bodenOrt.x - b.mitte.x;
            const float dz = bodenOrt.z - b.mitte.z;
            const float c = std::cos(b.drehen);
            const float s = std::sin(b.drehen);
            // Weltversatz in den lokalen Raum des um Y gedrehten Quaders drehen (Transponierte von drehungY).
            const float lx = c * dx - s * dz;
            const float lz = s * dx + c * dz;
            const float nx = std::clamp(lx, -hx, hx);
            const float nz = std::clamp(lz, -hz, hz);
            const float ex = lx - nx;
            const float ez = lz - nz;
            if (ex * ex + ez * ez < r2) return true;
        } else {
            const float cY = std::cos(b.drehen), sY = std::sin(b.drehen);
            const float cX = std::cos(b.kippen), sX = std::sin(b.kippen);
            const float maxWeltY = b.mitte.y + std::fabs(cX) * hy + std::fabs(sX) * hz;
            if (maxWeltY <= minBlockHoehe) continue;
            const float minWeltY = b.mitte.y - std::fabs(cX) * hy - std::fabs(sX) * hz;
            if (maxWeltY <= zy0 || minWeltY >= zy1) continue;
            const int schritteY = std::max(2, static_cast<int>(std::ceil((zy1 - zy0) / 0.5f)));
            for (int k = 0; k <= schritteY; ++k) {
                const float wy = mische(zy0, zy1, static_cast<float>(k) / static_cast<float>(schritteY));
                const float dx = bodenOrt.x - b.mitte.x;
                const float dy = wy - b.mitte.y;
                const float dz = bodenOrt.z - b.mitte.z;
                // Erst drehungY(-drehen), dann drehungX(-kippen).
                const float yx = cY * dx - sY * dz;
                const float yz = sY * dx + cY * dz;
                const float ly = cX * dy + sX * yz;
                const float lz = -sX * dy + cX * yz;
                const float nx = std::clamp(yx, -hx, hx);
                const float ny = std::clamp(ly, -hy, hy);
                const float nz = std::clamp(lz, -hz, hz);
                const float ex = yx - nx;
                const float ey = ly - ny;
                const float ez = lz - nz;
                if (ex * ex + ez * ez < r2 && std::fabs(ey) < 0.25f) return true;
            }
        }
    }
    return false;
}

bool Spiel::vexSprungWegFrei(Vec3 start, Vec3 ziel) const {
    if (imGebaeudeMitRand(start, VEX_KOERPER_RADIUS) || imGebaeudeMitRand(ziel, VEX_KOERPER_RADIUS)) {
        return false;
    }
    if (vexKoerperKollidiert(ziel, VEX_KOERPER_RADIUS, VEX_KOERPER_HOEHE, 0.0f)) {
        return false;
    }
    const float flachDist = abstandWaagerecht(start, ziel);
    const int schritte = std::max(16, static_cast<int>(std::ceil(flachDist / 0.5f)));
    const float bodenMinY = std::min(start.y, ziel.y);
    for (int i = 0; i <= schritte; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(schritte);
        Vec3 p = mische(start, ziel, t);
        if (imGebaeudeMitRand(p, VEX_KOERPER_RADIUS)) return false;
        if (vexKoerperKollidiert({p.x, bodenMinY, p.z}, VEX_KOERPER_RADIUS, VEX_KOERPER_HOEHE, 1.6f)) {
            return false;
        }
        p.y += VEX_SPRUNG_HOEHE * 4.0f * t * (1.0f - t);
        if (vexKoerperKollidiert(p, VEX_KOERPER_RADIUS, VEX_KOERPER_HOEHE, 0.0f)) {
            return false;
        }
    }
    const Vec3 von = start + Vec3{0.0f, 2.5f, 0.0f};
    const Vec3 nach = ziel + Vec3{0.0f, 2.5f, 0.0f};
    const float dist = laenge(nach - von);
    if (dist > 0.2f) {
        const StrahlTreffer wand = physik_.strahl(von, (nach - von) * (1.0f / dist), dist);
        if (wand.getroffen && wand.entfernung < dist - 0.5f) return false;
    }
    return true;
}

void Spiel::rufeVexVerstaerkung(Vec3 fokusOrt, int anzahl, bool mitLeibwaechter, int erzwungenePhase) {
    if (!karte_.wellen || !nav_.bereit()) return;
    const KommandantVexWerte& kv = werte_->kommandantVex;
    const int phase = erzwungenePhase > 0 ? erzwungenePhase : std::clamp<int>(z_.vex.phase, 1, 3);

    auto spawneEinzel = [&](GegnerTyp typ) -> int {
        Vec3 spawnOrt = fokusOrt;
        if (!karte_.eingaenge.empty()) {
            const std::size_t eIdx = zufall_.ganzzahl(static_cast<std::uint32_t>(karte_.eingaenge.size()));
            const Vec3 tor = karte_.eingaenge[eIdx];
            spawnOrt = tor;
            if (const auto p = nav_.zufallsPunkt(tor, 2.2f, zufall_)) spawnOrt = *p;
        } else if (const auto p = nav_.zufallsPunkt(fokusOrt, 14.0f, zufall_)) {
            spawnOrt = *p;
        }
        const int idx = belegePlatz(typ, spawnOrt, gierZu(spawnOrt, fokusOrt));
        if (idx >= 0) {
            SoldatIntern& si = soldaten_[static_cast<std::size_t>(idx)];
            si.garantierteBeute = true;
            if (z_.wellen.phase == WellenPhase::Kampf) {
                ++z_.wellen.uebrig;
                ++z_.wellen.gesamt;
            }
            beginneKampf(static_cast<std::size_t>(idx), false);
        }
        return idx;
    };

    if (mitLeibwaechter) {
        std::array<GegnerTyp, 4> kandidaten{};
        int anzKand = 0;
        kandidaten[anzKand++] = GegnerTyp::Pyromane;
        kandidaten[anzKand++] = GegnerTyp::Techniker;
        if (!istStromausfallAktiv(z_)) {
            kandidaten[anzKand++] = GegnerTyp::Phantom;
        }
        if (z_.wellen.welle >= 20 || (koopAktiv_ && vexIntern_.koopSpieler >= 2)) {
            kandidaten[anzKand++] = GegnerTyp::Juggernaut;
        }
        const GegnerTyp guardTyp = kandidaten[zufall_.ganzzahl(static_cast<std::uint32_t>(anzKand))];
        const int guardIdx = spawneEinzel(guardTyp);
        if (guardIdx >= 0) {
            SoldatZustand& gz = z_.soldaten[static_cast<std::size_t>(guardIdx)];
            SoldatIntern& gi = soldaten_[static_cast<std::size_t>(guardIdx)];
            const float basisGuardHp = std::max(gz.maxGesundheit, 100.0f);
            const float modulSkala =
                koopSkala(werte_->bossWelle.koopSchildModulFaktorProSpieler, vexIntern_.koopSpieler);
            const float guardHp = std::max(basisGuardHp * kv.leibwaechterHpFaktor * modulSkala, 100.0f);
            gz.gesundheit = guardHp;
            gz.maxGesundheit = guardHp;
            gi.maxGesundheit = guardHp;
            gi.istLeibwaechter = true;
            gi.garantierteBeute = true;
            if (guardTyp == GegnerTyp::Techniker) gi.sentrySperre = 0.5f;
            melde(EreignisArt::VexLeibwaechterRuf, gz.figur.pos, 1.0f);
            ereignisse_.back().wert = static_cast<int>(guardTyp);
            if (koopAktiv_) ereignisse_.back().spieler = -1;
        }
    }

    const int freiLimit = std::max(gleichzeitigErlaubt() + 4 - lebendeSoldaten(), 0);
    const int spawnZahl = std::min(std::max(anzahl, 0), freiLimit);
    for (int k = 0; k < spawnZahl; ++k) {
        GegnerTyp t = GegnerTyp::Soldat;
        if (phase <= 1) {
            t = (k % 2 == 0) ? GegnerTyp::Stuermer : GegnerTyp::Soldat;
        } else if (phase == 2) {
            if (k % 3 == 0) t = GegnerTyp::Infiltrator;
            else if (k % 3 == 1) t = GegnerTyp::Bomber;
            else t = GegnerTyp::Stuermer;
        } else {
            if (k % 2 == 0) t = GegnerTyp::Schildtraeger;
            else t = GegnerTyp::Stuermer;
        }
        spawneEinzel(t);
    }
}

void Spiel::loeseVexPhase2UebergangAus(std::size_t nummer) {
    if (vexIntern_.phase2Gewechselt || nummer >= z_.soldaten.size()) return;
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const KommandantVexWerte& kv = werte_->kommandantVex;

    vexIntern_.phase2Gewechselt = true;
    z_.vex.phase = 2;
    z_.vex.modulMaske = static_cast<std::uint8_t>(z_.vex.modulMaske & ~0x08u);
    vexIntern_.modulPanzerungHp = 0.0f;

    const float aggroFaktor =
        (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv)
            ? werte_->wellenRisiko.aggressivTempoFaktor
            : 1.0f;
    if (karte_.wellen && intern.laeufer >= 0) {
        navFuerSoldat(nummer).setzeTempo(intern.laeufer, kv.phase2Tempo * aggroFaktor);
    }

    // Rauch- und Blend-Salve beim Übergang (ohne VEX selbst zu blenden).
    const Vec3 rauchOrte[2] = {
        g.figur.pos + Vec3{1.4f, 0.2f, 0.0f},
        g.figur.pos + Vec3{-1.4f, 0.2f, 0.0f},
    };
    for (const Vec3& ro : rauchOrte) {
        Rauchwolke rw;
        rw.ort = ro;
        rw.dauer = werte_->rauch.dauer;
        rw.radius = werte_->rauch.radius;
        z_.rauch.push_back(rw);
        melde(EreignisArt::RauchStart, ro);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
    }

    const float vexSkala = std::max(1.0f, g.figur.fuelle);
    const Vec3 blendOrt = g.figur.pos + Vec3{0.0f, 1.35f * vexSkala, 0.0f};
    melde(EreignisArt::BlendKnall, blendOrt);
    if (koopAktiv_) ereignisse_.back().spieler = -1;
    const BlendWerte& bw = werte_->blend;
    auto blendeAktivenSpieler = [&]() {
        const SpielerZustand& s = z_.spieler;
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) return;
        const float d = laenge(auge() - blendOrt);
        if (d > 1.5f * bw.radius || !sichtFrei(blendOrt, auge())) return;
        const Vec3 blick = blickrichtung(s.gier, s.neigung);
        const float hin = d < 0.5f ? 1.0f : skalar(blick, (blendOrt - auge()) * (1.0f / d));
        const float staerke =
            std::clamp((hin + 0.25f) / 1.25f, 0.25f, 1.0f) * std::clamp(1.4f - d / (bw.radius * 1.25f), 0.35f, 1.0f);
        z_.anzeige.blendung = std::max(z_.anzeige.blendung, bw.spielerDauer * staerke);
        z_.anzeige.pfeifen = std::max(z_.anzeige.pfeifen, bw.spielerDauer * 0.75f);
        melde(EreignisArt::SpielerGeblendet, auge(), staerke);
    };
    if (!koopAktiv_) {
        blendeAktivenSpieler();
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!istSpielerZielbar(p)) continue;
            const SpielerKontextWechsel kontext(*this, p);
            blendeAktivenSpieler();
        }
    }

    // Schild-Überladung aktivieren, sofern VEX in Phase 2 steht (nicht bei direktem Durchbruch in Phase 3)
    // und noch mindestens 1 Energie-Modul lebt.
    const float hpAnteil = g.gesundheit / std::max(z_.vex.gesundheitMax, 1.0f);
    if (hpAnteil > kv.phase3Schwelle && (z_.vex.modulMaske & 0x06u) != 0u && z_.vex.schildMax > 0.0f) {
        z_.vex.schildAktiv = true;
        z_.vex.schild = z_.vex.schildMax;
        vexIntern_.ueberladungCd = kv.ueberladungAbklingzeit;
        melde(EreignisArt::VexSchildUeberladung, g.figur.pos, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
    }
    vexIntern_.angriffWartezeit = std::max(vexIntern_.angriffWartezeit, 5.0f);
    vexIntern_.raketeCd = 6.0f;
    vexIntern_.stromausfallCd = 15.0f;

    melde(EreignisArt::VexPhaseWechsel, g.figur.pos, 1.0f);
    ereignisse_.back().wert = 2;
    if (koopAktiv_) ereignisse_.back().spieler = -1;

    // Ab Welle 20+ im Koop (ab 2 Spielern) auch bei Phase 2 ein Leibwächter.
    if (z_.wellen.welle >= 20 && koopAktiv_ && vexIntern_.koopSpieler >= 2 && !vexIntern_.leibwaechterP2Gerufen) {
        vexIntern_.leibwaechterP2Gerufen = true;
        const Vec3 ort = g.figur.pos; // vor Vector-Reallokation in rufeVexVerstaerkung kopieren
        rufeVexVerstaerkung(ort, 0, true, 2);
    }
}

void Spiel::loeseVexPhase3UebergangAus(std::size_t nummer) {
    if (vexIntern_.phase3Gewechselt || nummer >= z_.soldaten.size()) return;
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const KommandantVexWerte& kv = werte_->kommandantVex;

    vexIntern_.phase3Gewechselt = true;
    z_.vex.phase = 3;
    z_.vex.ueberhitzt = true;
    z_.vex.modulMaske = static_cast<std::uint8_t>(z_.vex.modulMaske & ~0x08u);
    vexIntern_.modulPanzerungHp = 0.0f;

    const float aggroFaktor =
        (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv)
            ? werte_->wellenRisiko.aggressivTempoFaktor
            : 1.0f;
    if (karte_.wellen && intern.laeufer >= 0) {
        navFuerSoldat(nummer).setzeTempo(intern.laeufer, kv.phase3Tempo * aggroFaktor);
    }

    const float cdF = std::clamp(kv.overdriveCooldownFaktor, 0.25f, 1.0f);
    vexIntern_.laserCd *= cdF;
    vexIntern_.moerserCd *= cdF;
    vexIntern_.fackelCd *= cdF;
    vexIntern_.raketeCd *= cdF;
    vexIntern_.ueberladungCd *= cdF;
    vexIntern_.stromausfallCd *= cdF;
    vexIntern_.angriffWartezeit = std::max(vexIntern_.angriffWartezeit, 4.5f);
    vexIntern_.napalmCd = 6.0f;
    vexIntern_.sprungCd = 11.0f;

    melde(EreignisArt::VexPhaseWechsel, g.figur.pos, 1.0f);
    ereignisse_.back().wert = 3;
    if (koopAktiv_) ereignisse_.back().spieler = -1;

    const int spielerZahl = std::max(vexIntern_.koopSpieler, 1);
    const bool istWelle10Solo = (z_.wellen.welle > 0 && z_.wellen.welle < 20 && (!koopAktiv_ || spielerZahl <= 1));
    bool mitBodyguard = false;
    if (!istWelle10Solo && !vexIntern_.leibwaechterP3Gerufen) {
        vexIntern_.leibwaechterP3Gerufen = true;
        mitBodyguard = true;
    }
    const Vec3 ort = g.figur.pos; // vor Vector-Reallokation in rufeVexVerstaerkung kopieren
    rufeVexVerstaerkung(ort, 2 + werte_->bossWelle.koopVerstaerkungProSpieler * (spielerZahl - 1), mitBodyguard, 3);
}

void Spiel::aktualisiereVexWelt() {
    if (!z_.vex.aktiv) return;
    const KommandantVexWerte& kv = werte_->kommandantVex;

    // 1. Brennenden Napalm-Teppich weltweit aktualisieren (Solo & alle Koop-Spieler).
    if (z_.vex.napalmAktiv && z_.vex.napalmRest > 0.0f) {
        z_.vex.napalmRest = std::max(z_.vex.napalmRest - DT, 0.0f);
        const float halbBreite = std::max(kv.napalmBreite * 0.5f, 0.6f);
        const float lineY = 0.5f * (z_.vex.napalmStart.y + z_.vex.napalmEnde.y);
        const float tickSchaden = kv.napalmDps * gegnerSchadenSkalar(z_, *werte_) * DT;
        auto brenneAktiven = [&]() {
            if (z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return;
            if (std::fabs(z_.spieler.ort.y - lineY) > 1.8f) return;
            if (distanzPunktZuSegmentFlach(z_.spieler.ort, z_.vex.napalmStart, z_.vex.napalmEnde) <= halbBreite) {
                schadeSpieler(tickSchaden, z_.vex.napalmStart);
            }
        };
        if (!koopAktiv_) {
            brenneAktiven();
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (!istSpielerZielbar(p)) continue;
                const SpielerKontextWechsel kontext(*this, p);
                brenneAktiven();
            }
        }
        if (z_.vex.napalmRest <= 0.0f) {
            z_.vex.napalmAktiv = false;
        }
    }

    if (z_.vex.soldatIndex < 0 || static_cast<std::size_t>(z_.vex.soldatIndex) >= z_.soldaten.size()) {
        return;
    }
    const std::size_t idx = static_cast<std::size_t>(z_.vex.soldatIndex);
    float hpAnteil = 1.0f;
    {
        SoldatZustand& g = z_.soldaten[idx];
        SoldatIntern& intern = soldaten_[idx];
        if (!g.lebt) return;

        z_.vex.gesundheit = std::max(g.gesundheit, 0.0f);

        // 2. Fackel-Timer abbauen.
        if (z_.vex.fackelAktiv) {
            vexIntern_.fackelRest -= DT;
            if (vexIntern_.fackelRest <= 0.0f) {
                z_.vex.fackelAktiv = false;
                vexIntern_.fackelRest = 0.0f;
            }
        }

        // 3. Raketendüsen-Landung mitten in der Arena (unabhängig vom Kampf-Status).
        if (z_.vex.landungAktiv) {
            vexIntern_.landungUhr += DT;
            const float dauer = std::max(kv.landungDauer, 0.1f);
            const float t = std::clamp(vexIntern_.landungUhr / dauer, 0.0f, 1.0f);
            g.figur.pos = vexIntern_.landungBodenOrt;
            g.figur.pos.y = vexIntern_.landungBodenOrt.y + kv.landungHoehe * (1.0f - t * t);
            g.figur.schrittWeite = 0.0f;
            g.lauf = {};
            if (t >= 1.0f) {
                z_.vex.landungAktiv = false;
                g.figur.pos = vexIntern_.landungBodenOrt;
                if (karte_.wellen && intern.laeufer >= 0) {
                    navFuerSoldat(idx).versetze(intern.laeufer, vexIntern_.landungBodenOrt);
                }
                wendeVexSchockwelleAn(vexIntern_.landungBodenOrt, kv.landungRadius, kv.landungSchaden, 2.2f, true);
                melde(EreignisArt::VexLandung, vexIntern_.landungBodenOrt, 1.0f);
                if (koopAktiv_) ereignisse_.back().spieler = -1;
                vexIntern_.angriffWartezeit = std::max(vexIntern_.angriffWartezeit, 4.0f);
                if (karte_.wellen) beginneKampf(idx, true);
            }
            return;
        }

        // 4. Phase-3 Exo-Sprung-Flugbahn.
        if (z_.vex.sprungAktiv) {
            vexIntern_.sprungUhr += DT;
            const float dauer = std::max(kv.sprungDauer, 0.2f);
            const float t = std::clamp(vexIntern_.sprungUhr / dauer, 0.0f, 1.0f);
            Vec3 p = mische(vexIntern_.sprungStart, vexIntern_.sprungZiel, t);
            p.y += VEX_SPRUNG_HOEHE * 4.0f * t * (1.0f - t);
            g.figur.pos = p;
            g.figur.richtung = gierZu(vexIntern_.sprungStart, vexIntern_.sprungZiel);
            g.figur.schrittWeite = 0.0f;
            g.lauf = {};
            if (t >= 1.0f) {
                z_.vex.sprungAktiv = false;
                g.figur.pos = vexIntern_.sprungZiel;
                if (karte_.wellen && intern.laeufer >= 0) {
                    navFuerSoldat(idx).versetze(intern.laeufer, vexIntern_.sprungZiel);
                }
                wendeVexSchockwelleAn(vexIntern_.sprungZiel, kv.sprungRadius, kv.sprungSchaden, 1.8f, true);
                melde(EreignisArt::VexExoSprung, vexIntern_.sprungZiel, 1.0f);
                if (koopAktiv_) ereignisse_.back().spieler = -1;
                vexIntern_.sprungCd = kv.sprungAbklingzeit * kv.overdriveCooldownFaktor;
                vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
            }
            return;
        }

        hpAnteil = g.gesundheit / std::max(z_.vex.gesundheitMax, 1.0f);
    }

    // 5. Phasen-Übergänge (66 % und 33 % HP).
    // Wichtig: rufeVexVerstaerkung() in den Übergängen kann z_.soldaten / soldaten_ reallozieren,
    // deshalb g & intern erst nach den Übergängen neu aus dem Vektor holen.
    if (z_.vex.phase < 2 && !vexIntern_.phase2Gewechselt && hpAnteil <= kv.phase2Schwelle) {
        loeseVexPhase2UebergangAus(idx);
    }
    if (z_.vex.phase < 3 && !vexIntern_.phase3Gewechselt && hpAnteil <= kv.phase3Schwelle) {
        loeseVexPhase3UebergangAus(idx);
    }

    SoldatZustand& g = z_.soldaten[idx];
    SoldatIntern& intern = soldaten_[idx];

    // 6. Schild-Modul-Überwachung in Phase 2/3: aktiver Schild regeneriert NICHT (dafür höhere Schild-HP);
    //    fallen beide Energie-Module aus, bricht der Schild sofort.
    if (z_.vex.schildAktiv && (z_.vex.modulMaske & 0x06u) == 0u) {
        z_.vex.schildAktiv = false;
        z_.vex.schild = 0.0f;
        z_.vex.schildMax = 0.0f;
        melde(EreignisArt::VexSchildBruch, g.figur.pos, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
    }

    // 7. Cooldowns & globale Verschnaufpause herunterzählen (laufende Telegraphen 8 & 9 bleiben immer aktiv!).
    vexIntern_.angriffWartezeit = std::max(vexIntern_.angriffWartezeit - DT, 0.0f);
    vexIntern_.laserCd = std::max(vexIntern_.laserCd - DT, 0.0f);
    vexIntern_.moerserCd = std::max(vexIntern_.moerserCd - DT, 0.0f);
    vexIntern_.fackelCd = std::max(vexIntern_.fackelCd - DT, 0.0f);
    if (z_.vex.phase >= 2) {
        vexIntern_.raketeCd = std::max(vexIntern_.raketeCd - DT, 0.0f);
        if (!z_.vex.schildAktiv) {
            vexIntern_.ueberladungCd = std::max(vexIntern_.ueberladungCd - DT, 0.0f);
        }
        vexIntern_.stromausfallCd = std::max(vexIntern_.stromausfallCd - DT, 0.0f);
    }
    if (z_.vex.phase >= 3) {
        vexIntern_.napalmCd = std::max(vexIntern_.napalmCd - DT, 0.0f);
        vexIntern_.sprungCd = std::max(vexIntern_.sprungCd - DT, 0.0f);
    }

    const float cdFaktor = z_.vex.phase >= 3 ? std::clamp(kv.overdriveCooldownFaktor, 0.25f, 1.0f) : 1.0f;
    const float sf = gegnerSchadenSkalar(z_, *werte_);
    const bool blockiert = intern.taumelUhr > 0.0f || gegnerGeblendet(idx);
    const Vec3 zielOrt = vexZielOrtFuer(idx);
    const bool hatLebendenSpieler = (!koopAktiv_ && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet) ||
                                    (koopAktiv_ && !alleKoopSpielerBesiegt());

    // 8. Laufender Durchschuss-Warnlaser (Phase 1+).
    const float vexSkala = std::max(1.0f, g.figur.fuelle);
    if (z_.vex.warnLaserAktiv) {
        vexIntern_.laserVorlaufRest -= DT;
        z_.vex.warnLaserVon = g.figur.pos + Vec3{0.0f, 1.42f * vexSkala, 0.0f};
        if (vexIntern_.laserVorlaufRest > kv.laserVorlauf * 0.35f && hatLebendenSpieler) {
            z_.vex.warnLaserNach = zielOrt + Vec3{0.0f, 1.35f, 0.0f};
        }
        if (blockiert) {
            z_.vex.warnLaserAktiv = false;
            vexIntern_.laserVorlaufRest = 0.0f;
            vexIntern_.laserCd = kv.laserAbklingzeit * cdFaktor * 0.5f;
        } else if (vexIntern_.laserVorlaufRest <= 0.0f) {
            const Vec3 von = z_.vex.warnLaserVon;
            const Vec3 diff = z_.vex.warnLaserNach - von;
            const float dl = laenge(diff);
            const Vec3 dir = dl > 1.0e-4f ? diff * (1.0f / dl) : Vec3{std::sin(g.figur.richtung), 0.0f, std::cos(g.figur.richtung)};
            const StrahlTreffer wand = physik_.strahl(von, dir, kv.laserReichweite);
            const float strahlLen = wand.getroffen ? std::min(wand.entfernung + 0.8f, kv.laserReichweite) : kv.laserReichweite;
            const Vec3 ende = von + dir * strahlLen;

            auto pruefeLaserTreffer = [&]() {
                if (z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return;
                const Vec3 m = z_.spieler.ort + Vec3{0.0f, 1.0f, 0.0f};
                const float entlang = std::clamp(skalar(m - von, dir), 0.0f, strahlLen);
                const Vec3 punkt = von + dir * entlang;
                if (laenge(m - punkt) <= 0.65f) {
                    schadeSpieler(kv.laserSchaden * sf, von);
                }
            };
            if (!koopAktiv_) {
                pruefeLaserTreffer();
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (!istSpielerZielbar(p)) continue;
                    const SpielerKontextWechsel kontext(*this, p);
                    pruefeLaserTreffer();
                }
            }
            z_.spuren.push_back({von, ende, 0.0f, false});
            melde(EreignisArt::GegnerSniper, von, 1.0f);
            if (koopAktiv_) ereignisse_.back().spieler = -1;
            z_.vex.warnLaserAktiv = false;
            vexIntern_.laserVorlaufRest = 0.0f;
            vexIntern_.laserCd = kv.laserAbklingzeit * cdFaktor;
            vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        }
    }

    // 9. Laufender 3-Ziel-Laser-Raketenfächer (Phase 2+, erfordert intaktes Raketenmodul).
    if (z_.vex.raketenLaserAktiv) {
        vexIntern_.raketeVorlaufRest -= DT;
        if ((z_.vex.modulMaske & 0x01u) == 0u || blockiert) {
            z_.vex.raketenLaserAktiv = false;
            vexIntern_.raketeVorlaufRest = 0.0f;
        } else if (vexIntern_.raketeVorlaufRest <= 0.0f) {
            const VexModulGeometrie rw = berechneVexRaketenwerfer(g.figur);
            const Vec3 start = rw.mitte + Vec3{0.0f, 0.15f * vexSkala, 0.0f};
            const int anz = std::clamp(kv.raketeAnzahl, 1, 3);
            for (int r = 0; r < anz; ++r) {
                const Vec3 zPunkt = z_.vex.raketenZiele[static_cast<std::size_t>(r)];
                const Vec3 diff = zPunkt - start;
                const float l = laenge(diff);
                const Vec3 dir = l > 0.1f ? diff * (1.0f / l) : Vec3{std::sin(g.figur.richtung), 0.0f, std::cos(g.figur.richtung)};
                Granate gr;
                gr.art = GRANATE_RAKETE;
                gr.ort = start + dir * (0.45f * vexSkala);
                gr.tempo = dir * VEX_RAKETEN_TEMPO;
                gr.vomGegner = true;
                gr.besitzer = -1;
                gr.schaden = kv.raketeSchaden * sf;
                gr.radius = kv.raketeRadius;
                gr.schwerkraft = 0.01f;
                gr.eigenschadenFaktor = 1.0f;
                z_.granaten.push_back(gr);
            }
            melde(EreignisArt::RaketeAbschuss, start, 1.0f);
            if (koopAktiv_) ereignisse_.back().spieler = -1;
            z_.vex.raketenLaserAktiv = false;
            vexIntern_.raketeVorlaufRest = 0.0f;
            vexIntern_.raketeCd = kv.raketeAbklingzeit * cdFaktor;
            vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        }
    }

    if (blockiert || !hatLebendenSpieler || intern.ki != Ki::Kampf || vexIntern_.angriffWartezeit > 0.0f ||
        z_.vex.warnLaserAktiv || z_.vex.raketenLaserAktiv) {
        return;
    }

    // 10. Fähigkeiten auslösen (eine nach Priorität pro Takt, danach globale Slow-Paced-Pause).
    const float abstand = laenge(zielOrt - g.figur.pos);

    const Navigation& vNav = navFuerSoldat(idx);
    if (z_.vex.phase >= 3 && vexIntern_.sprungCd <= 0.0f && !z_.vex.warnLaserAktiv && !z_.vex.raketenLaserAktiv &&
        !gegnerStehen_ && !imGebaeude(zielOrt) && abstand >= 4.0f && abstand <= 32.0f && vNav.bereit()) {
        Vec3 wunsch = zielOrt;
        const Vec3 dir = waagerecht(g.figur.pos - zielOrt);
        if (laenge(dir) > 0.1f) wunsch = zielOrt + normiert(dir) * 3.0f;
        std::optional<Vec3> gelandet = vNav.naechsterPunkt(wunsch, 3.0f, false, true);
        if (!gelandet) gelandet = vNav.naechsterPunkt(zielOrt, 3.5f, false, true);
        if (gelandet && abstandWaagerecht(g.figur.pos, *gelandet) >= 3.0f &&
            vexSprungWegFrei(g.figur.pos, *gelandet)) {
            z_.vex.sprungAktiv = true;
            vexIntern_.sprungUhr = 0.0f;
            vexIntern_.sprungStart = g.figur.pos;
            vexIntern_.sprungZiel = *gelandet;
            vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
            if (intern.laeufer >= 0) navFuerSoldat(idx).halteAn(intern.laeufer);
            return;
        }
    }

    if (z_.vex.phase >= 3 && vexIntern_.napalmCd <= 0.0f && !z_.vex.napalmAktiv) {
        const Vec3 dir = laenge(waagerecht(zielOrt - g.figur.pos)) > 0.1f
                             ? normiert(waagerecht(zielOrt - g.figur.pos))
                             : Vec3{std::sin(g.figur.richtung), 0.0f, std::cos(g.figur.richtung)};
        Vec3 nStart = g.figur.pos + dir * 1.2f;
        Vec3 nEnde = nStart + dir * kv.napalmLaenge;
        const StrahlTreffer bStart = physik_.strahl(nStart + Vec3{0.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 8.0f);
        if (bStart.getroffen) nStart.y = bStart.ort.y;
        const StrahlTreffer bEnde = physik_.strahl(nEnde + Vec3{0.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 8.0f);
        if (bEnde.getroffen) nEnde.y = bEnde.ort.y;
        z_.vex.napalmAktiv = true;
        z_.vex.napalmStart = nStart;
        z_.vex.napalmEnde = nEnde;
        z_.vex.napalmRest = kv.napalmDauer;
        vexIntern_.napalmCd = kv.napalmAbklingzeit * cdFaktor;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        return;
    }

    if (z_.vex.phase >= 2 && vexIntern_.stromausfallCd <= 0.0f) {
        z_.wellen.bossStromausfallRest = std::max(z_.wellen.bossStromausfallRest, kv.stromausfallDauer);
        vexIntern_.stromausfallCd = kv.stromausfallAbklingzeit * cdFaktor;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        const Vec3 ort = g.figur.pos; // vor Vector-Reallokation in rufeVexVerstaerkung kopieren
        melde(EreignisArt::VexStromausfallHack, ort, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        const int extra = werte_->bossWelle.koopVerstaerkungProSpieler * (std::max(vexIntern_.koopSpieler, 1) - 1);
        rufeVexVerstaerkung(ort, 2 + extra, false, 2);
        return;
    }

    if (z_.vex.phase >= 2 && !z_.vex.schildAktiv && vexIntern_.ueberladungCd <= 0.0f &&
        (z_.vex.modulMaske & 0x06u) != 0u && z_.vex.schildMax > 0.0f) {
        z_.vex.schildAktiv = true;
        z_.vex.schild = z_.vex.schildMax;
        vexIntern_.ueberladungCd = kv.ueberladungAbklingzeit * cdFaktor;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        wendeVexSchockwelleAn(g.figur.pos, kv.ueberladungRadius, kv.ueberladungSchockSchaden, 1.6f, false);
        melde(EreignisArt::VexSchildUeberladung, g.figur.pos, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        return;
    }

    if (z_.vex.phase >= 2 && (z_.vex.modulMaske & 0x01u) != 0u && vexIntern_.raketeCd <= 0.0f &&
        !z_.vex.raketenLaserAktiv && !z_.vex.warnLaserAktiv && abstand <= kv.laserReichweite) {
        const Vec3 dir = laenge(waagerecht(zielOrt - g.figur.pos)) > 0.1f
                             ? normiert(waagerecht(zielOrt - g.figur.pos))
                             : Vec3{std::sin(g.figur.richtung), 0.0f, std::cos(g.figur.richtung)};
        const Vec3 quer{-dir.z, 0.0f, dir.x};
        const std::array<float, 3> versatz = {0.0f, -2.5f, 2.5f};
        std::array<Vec3, 3> rohZiele{};
        for (std::size_t r = 0; r < 3; ++r) rohZiele[r] = zielOrt + quer * versatz[r];
        // Koop: Die mittlere Rakete bleibt beim Hauptziel, die anderen beiden gehen auf bis zu 2 weitere
        // Spieler in Reichweite (nächste zuerst). Fehlen Mitspieler, bleibt der Fächer ±2,5 m ums Hauptziel.
        if (koopAktiv_) {
            int haupt = intern.zielSpieler;
            if (haupt < 0 || haupt >= MAX_KOOP_SPIELER || !istSpielerZielbar(haupt)) {
                haupt = -1;
                for (int p = 0; p < MAX_KOOP_SPIELER && haupt < 0; ++p) {
                    if (istSpielerZielbar(p)) haupt = p;
                }
            }
            std::array<int, MAX_KOOP_SPIELER> weitere{};
            std::array<float, MAX_KOOP_SPIELER> weiteDist{};
            int nWeitere = 0;
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (p == haupt || !istSpielerZielbar(p)) continue;
                const float d = laenge(slots_[static_cast<std::size_t>(p)].spieler.ort - g.figur.pos);
                if (d > kv.laserReichweite) continue;
                weiteDist[static_cast<std::size_t>(p)] = d;
                weitere[static_cast<std::size_t>(nWeitere++)] = p;
            }
            std::sort(weitere.begin(), weitere.begin() + nWeitere, [&](int a, int b) {
                const float da = weiteDist[static_cast<std::size_t>(a)];
                const float db = weiteDist[static_cast<std::size_t>(b)];
                return da < db || (da == db && a < b);
            });
            for (int k = 0; k < nWeitere && k < 2; ++k) {
                rohZiele[static_cast<std::size_t>(k + 1)] =
                    slots_[static_cast<std::size_t>(weitere[static_cast<std::size_t>(k)])].spieler.ort;
            }
        }
        for (int r = 0; r < 3; ++r) {
            Vec3 zp = rohZiele[static_cast<std::size_t>(r)];
            const StrahlTreffer boden = physik_.strahl(zp + Vec3{0.0f, 6.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 12.0f);
            if (boden.getroffen) zp.y = boden.ort.y + 0.35f;
            z_.vex.raketenZiele[static_cast<std::size_t>(r)] = zp;
        }
        z_.vex.raketenLaserAktiv = true;
        vexIntern_.raketeVorlaufRest = kv.raketeVorlauf;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        melde(EreignisArt::VexRaketenFaecher, berechneVexRaketenwerfer(g.figur).mitte, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        return;
    }

    if (vexIntern_.laserCd <= 0.0f && !z_.vex.warnLaserAktiv && !z_.vex.raketenLaserAktiv &&
        abstand <= kv.laserReichweite && sichtFrei(gegnerAuge(idx), zielOrt + Vec3{0.0f, 1.35f, 0.0f})) {
        z_.vex.warnLaserAktiv = true;
        vexIntern_.laserVorlaufRest = kv.laserVorlauf;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        z_.vex.warnLaserVon = g.figur.pos + Vec3{0.0f, 1.42f * vexSkala, 0.0f};
        z_.vex.warnLaserNach = zielOrt + Vec3{0.0f, 1.35f, 0.0f};
        melde(EreignisArt::VexLaserWarnung, z_.vex.warnLaserVon, 1.0f);
        ereignisse_.back().richtung = normiert(z_.vex.warnLaserNach - z_.vex.warnLaserVon);
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        return;
    }

    if (vexIntern_.moerserCd <= 0.0f && z_.moerserZiele.size() < VEX_MAX_MOERSER_ZIELE) {
        std::array<int, MAX_KOOP_SPIELER> lebende{};
        int nLeb = 0;
        if (koopAktiv_) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (istSpielerZielbar(p)) lebende[static_cast<std::size_t>(nLeb++)] = p;
            }
        }
        // Koop: mindestens ein Kreis pro lebendem Spieler, aber nie mehr als VEX_MAX_KREISE_PRO_SALVE
        // (Snapshot-Budget < 1.350 B). Bei mehr Spielern rotiert der Start-Spieler von Salve zu Salve.
        const int basisKreise =
            std::clamp(kv.moerserAnzahl + (z_.vex.phase >= 3 ? 1 : 0), 1, VEX_MAX_KREISE_PRO_SALVE);
        const int anzahlKreise = std::clamp(std::max(basisKreise, nLeb), 1, VEX_MAX_KREISE_PRO_SALVE);
        const int startSpieler = nLeb > 0 ? vexIntern_.moerserVersatz % nLeb : 0;
        Vec3 ersterOrt = zielOrt;
        bool gesetzt = false;
        for (int m = 0; m < anzahlKreise && z_.moerserZiele.size() < VEX_MAX_MOERSER_ZIELE; ++m) {
            Vec3 fokus = zielOrt;
            bool direkt = (m == 0);
            if (nLeb > 0) {
                const int platz = lebende[static_cast<std::size_t>((startSpieler + m) % nLeb)];
                fokus = slots_[static_cast<std::size_t>(platz)].spieler.ort;
                direkt = m < nLeb; // erster Kreis je Spieler landet direkt bei ihm
            }
            const float wink = zufall_.bereich(0.0f, 2.0f * PI);
            const float rad = direkt ? zufall_.bereich(0.0f, 1.2f) : zufall_.bereich(1.5f, 4.2f);
            Vec3 punkt{fokus.x + std::cos(wink) * rad, fokus.y, fokus.z + std::sin(wink) * rad};
            const StrahlTreffer boden = physik_.strahl(punkt + Vec3{0.0f, 32.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 64.0f);
            if (boden.getroffen) punkt.y = boden.ort.y;
            MoerserZiel mz;
            mz.ort = punkt;
            mz.rest = kv.moerserVorlauf + static_cast<float>(m) * 0.2f;
            mz.dauer = mz.rest;
            mz.radius = kv.moerserRadius;
            mz.besitzer = -1;
            z_.moerserZiele.push_back(mz);
            if (!gesetzt) {
                ersterOrt = punkt;
                gesetzt = true;
            }
        }
        if (gesetzt) {
            melde(EreignisArt::MoerserAnflug, ersterOrt, 1.0f);
            if (koopAktiv_) ereignisse_.back().spieler = -1;
        }
        // 2520 = kgV(1..10): Modulo bleibt für jede Spielerzahl bis 10 gleichmäßig.
        vexIntern_.moerserVersatz = (vexIntern_.moerserVersatz + anzahlKreise) % 2520;
        vexIntern_.moerserCd = kv.moerserAbklingzeit * cdFaktor;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        return;
    }

    if (vexIntern_.fackelCd <= 0.0f) {
        Vec3 fackel = g.figur.pos;
        if (nav_.bereit()) {
            if (const auto p = nav_.zufallsPunkt(g.figur.pos, 5.0f, zufall_)) fackel = *p;
        }
        z_.vex.fackelAktiv = true;
        z_.vex.fackelOrt = fackel;
        vexIntern_.fackelRest = 3.0f;
        vexIntern_.fackelCd = kv.fackelAbklingzeit * cdFaktor;
        vexIntern_.angriffWartezeit = vexGlobalePause(z_.vex.phase);
        melde(EreignisArt::VexFackel, fackel, 1.0f);
        if (koopAktiv_) ereignisse_.back().spieler = -1;

        const BossWelleWerte& bw = werte_->bossWelle;
        const int squadSize =
            bw.verstaerkungProSquad + bw.koopVerstaerkungProSpieler * (std::max(vexIntern_.koopSpieler, 1) - 1);
        rufeVexVerstaerkung(fackel, squadSize, false, z_.vex.phase);
    }
}

void Spiel::denkeVex(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const KommandantVexWerte& kv = werte_->kommandantVex;
    const bool istAktiverVex = z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer);
    Navigation& vNav = navFuerSoldat(nummer);

    if (istAktiverVex && (z_.vex.landungAktiv || z_.vex.sprungAktiv)) {
        if (intern.laeufer >= 0) vNav.halteAn(intern.laeufer);
        intern.kiUhr = 0.1f;
        return;
    }

    if (gegnerStehen_) {
        if (intern.laeufer >= 0) vNav.halteAn(intern.laeufer);
        intern.kiUhr = 0.25f;
        return;
    }

    const Vec3 zielOrt = istAktiverVex ? vexZielOrtFuer(nummer) : z_.spieler.ort;
    if (istAktiverVex && koopAktiv_) {
        const int neuZiel = waehleVexZielSpieler(nummer);
        if (neuZiel >= 0) intern.zielSpieler = neuZiel;
    }
    const float abstand = abstandWaagerecht(g.figur.pos, zielOrt);
    const float wunschAbstand = z_.vex.phase >= 3 ? kv.kampfAbstand * 0.7f : kv.kampfAbstand;
    if (abstand > wunschAbstand || !intern.sieht) {
        setzeLaufziel(nummer, zielOrt, z_.vex.phase >= 2);
    } else {
        vNav.halteAn(intern.laeufer);
    }
    intern.kiUhr = 0.3f;
}

void Spiel::bewegeVex(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const KommandantVexWerte& kv = werte_->kommandantVex;
    Figur& f = g.figur;
    const bool istAktiverVex = z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer);

    if (istAktiverVex && (z_.vex.landungAktiv || z_.vex.sprungAktiv)) {
        f.anschlag = naehere(f.anschlag, 0.0f, 4.0f * DT);
        return;
    }

    if (gegnerGeblendet(nummer) || intern.taumelUhr > 0.0f) {
        f.anschlag = naehere(f.anschlag, 0.0f, 4.0f * DT);
        if (intern.laeufer >= 0) navFuerSoldat(nummer).halteAn(intern.laeufer);
        return;
    }

    f.anschlag = naehere(f.anschlag, 1.0f, 5.0f * DT);
    const Vec3 zielOrt = intern.sieht ? z_.spieler.ort : intern.letzterOrt;
    dreheGegnerZu(nummer, zielOrt, kv.drehTempo);

    if (istAktiverVex && z_.vex.warnLaserAktiv) return;
    if (!intern.sieht || z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return;

    const float pauseFaktor = (istAktiverVex && z_.vex.phase >= 3) ? kv.overdriveCooldownFaktor : 1.0f;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
    } else if (intern.pause > 0.0f) {
        intern.pause -= DT;
    } else {
        intern.schussUhr -= DT;
        while (intern.schussUhr <= 0.0f && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet &&
               intern.taumelUhr <= 0.0f) {
            gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
            intern.schussUhr += 60.0f / std::max(kv.feuerrate, 10.0f);
            if (++intern.imFeuerstoss >= kv.feuerstoss) {
                intern.imFeuerstoss = 0;
                intern.pause = kv.feuerstossPause * pauseFaktor;
                intern.schussUhr = 0.0f;
                break;
            }
        }
    }
}

} // namespace milly
