// Boss-Offensive Phase 1: Spielkern-Logik für Pyromane, Phantom, Techniker/Pionier & Sentry Guns.
// Strikt deterministisch (60 Hz, nur Zufall über zufall_, keine Wanduhr).
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr std::size_t MAX_SENTRIES_WELT = 9;

Mat4 sentryLage(const SentryZustand& s) {
    return verschiebung(s.ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f}) *
           skalierung({2.0f * SENTRY_RADIUS, SENTRY_HOEHE, 2.0f * SENTRY_RADIUS});
}

} // namespace

// ---------------------------------------------------------------------------
// Test- & Sandkasten-Helfer
// ---------------------------------------------------------------------------

int Spiel::spawneSentryFuerTest(int technikerIndex, Vec3 ort, float gier) {
    if (z_.sentries.size() >= MAX_SENTRIES_WELT) return -1;
    Vec3 bodenOrt = ort;
    const StrahlTreffer boden = physik_.strahl(ort + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.0f);
    if (boden.getroffen) bodenOrt.y = boden.ort.y;

    const TechnikerWerte& tk = werte_->techniker;
    SentryZustand s;
    s.id = naechsteSentryId_++;
    if (naechsteSentryId_ == 0) naechsteSentryId_ = 1;
    s.besitzerTechniker = technikerIndex;
    s.ort = bodenOrt;
    s.gier = gier;
    s.neigung = 0.0f;
    s.gesundheit = tk.sentryHp;
    s.gesundheitMax = tk.sentryHp;
    s.aufbauAnteil = 1.0f;
    if (technikerIndex >= 0 && static_cast<std::size_t>(technikerIndex) < soldaten_.size()) {
        const int zerst = soldaten_[static_cast<std::size_t>(technikerIndex)].drohneZerstoerer;
        if (zerst >= 0) {
            s.prioSpielerId = zerst;
            s.prioAktiv = true;
        }
    }
    z_.sentries.push_back(s);
    sentryIntern_.push_back(SentryIntern{});
    aktualisiereSentryAggroStatus();
    return static_cast<int>(z_.sentries.size()) - 1;
}

void Spiel::testSetzeBossEffekte(float empRest, float betaebtRest, bool sentryZiel) {
    z_.spieler.empRest = std::max(empRest, 0.0f);
    p_.empSchockRest = z_.spieler.empRest > 0.0f ? std::min(z_.spieler.empRest, werte_->techniker.empSchockDauer) : 0.0f;
    z_.spieler.betaebtRest = std::max(betaebtRest, 0.0f);
    z_.spieler.sentryZielAktiv = sentryZiel;
    if (koopAktiv_ && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER &&
        slots_[static_cast<std::size_t>(aktiverSpieler_)].belegt) {
        SpielerSlot& sl = slots_[static_cast<std::size_t>(aktiverSpieler_)];
        sl.spieler.empRest = z_.spieler.empRest;
        sl.intern.empSchockRest = p_.empSchockRest;
        sl.spieler.betaebtRest = z_.spieler.betaebtRest;
        sl.spieler.sentryZielAktiv = z_.spieler.sentryZielAktiv;
    }
}

void Spiel::entferneAlleSentries() {
    z_.sentries.clear();
    sentryIntern_.clear();
    z_.spieler.sentryZielAktiv = false;
    if (koopAktiv_) {
        for (SpielerSlot& sl : slots_) {
            sl.spieler.sentryZielAktiv = false;
        }
    }
}

// ---------------------------------------------------------------------------
// 1. DER PYROMANE (Flammenwerfer, Feuerfelder, Brandgranaten, Rückentank)
// ---------------------------------------------------------------------------

void Spiel::denkePyromane(std::size_t nummer) {
    const SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const PyromaneWerte& py = werte_->pyromane;
    const float d = abstandWaagerecht(g.figur.pos, intern.letzterOrt);

    if (g.tankIntakt) {
        // Mit aktivem Flammenwerfer: konsequent in Brenndistanz vorrücken, aber nicht in den Spieler hineinlaufen.
        if (!intern.sieht || d > py.flammeReichweite * 0.72f) {
            setzeLaufziel(nummer, intern.letzterOrt, d > py.flammeReichweite + 2.0f);
        } else if (d < 3.6f) {
            bleibeStehen(nummer);
        } else {
            setzeLaufziel(nummer, intern.letzterOrt, false);
        }
        intern.kiUhr = 0.45f;
    } else {
        // Reserve-Verhalten nach Tank-Explosion: Abstand halten, Reserve-Pistole & Brandgranaten.
        if (d < 6.0f && weicheZurueck(nummer, 6.0f)) {
            intern.kiUhr = 0.9f;
            return;
        }
        if (!intern.sieht || d > 16.0f) {
            setzeLaufziel(nummer, intern.letzterOrt, d > 20.0f);
        } else {
            bleibeStehen(nummer);
        }
        intern.kiUhr = 0.65f;
    }
}

bool Spiel::pyromaneWirftBrandgranate(std::size_t nummer, Vec3 zielOrt) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const PyromaneWerte& py = werte_->pyromane;
    if (intern.brandGranatSperre > 0.0f || gegnerGeblendet(nummer) || intern.taumelUhr > 0.0f) return false;
    const Vec3 start = g.figur.pos + Vec3{0.0f, 1.75f, 0.0f};
    const Vec3 ziel = zielOrt + Vec3{zufall_.bereich(-1.4f, 1.4f), 0.1f, zufall_.bereich(-1.4f, 1.4f)};
    const Vec3 flach = waagerecht(ziel - start);
    const float weite = laenge(flach);
    if (weite < py.brandgranateAbstandMin || weite > py.brandgranateAbstandMax) return false;

    const float winkel = gradZuBogen(38.0f);
    const float hoehe = ziel.y - start.y;
    const float schwer = werte_->handgranate.schwerkraft;
    const float nenner = 2.0f * std::cos(winkel) * std::cos(winkel) * (weite * std::tan(winkel) - hoehe);
    if (nenner <= 0.05f) return false;
    const float tempo = std::clamp(std::sqrt(schwer * weite * weite / nenner), 8.0f, std::max(py.brandgranateTempo * 1.6f, 28.0f));

    Granate gr;
    gr.ort = start;
    gr.tempo = flach * (tempo * std::cos(winkel) / weite) + Vec3{0.0f, tempo * std::sin(winkel), 0.0f};
    gr.art = GRANATE_MOLOTOV;
    gr.vomGegner = true;
    gr.besitzer = -1;
    gr.radius = py.feuerfeldRadius;
    gr.brandDauer = py.feuerfeldDauer;
    gr.brandSchaden = py.feuerfeldSchadenSek;
    z_.granaten.push_back(gr);

    intern.brandGranatSperre = py.brandgranatePause * zufall_.bereich(0.88f, 1.15f);
    g.wurfAnteil = 1.0f;
    melde(EreignisArt::GranateWurf, start);
    ereignisse_.back().spieler = -1;
    return true;
}

void Spiel::kaempfePyromane(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const PyromaneWerte& py = werte_->pyromane;

    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f);
    intern.brandGranatSperre = std::max(intern.brandGranatSperre - DT, 0.0f);
    intern.flammeTonUhr = std::max(intern.flammeTonUhr - DT, 0.0f);

    if (intern.taumelUhr > 0.0f || gegnerGeblendet(nummer) || z_.spieler.tot || z_.spieler.amBodenLiegt ||
        z_.spieler.ausgeblutet) {
        g.flammeAktiv = false;
        intern.flammeUhr = 0.0f;
        f.anschlag = naehere(f.anschlag, 0.0f, 5.0f * DT);
        return;
    }

    // Brandgranate werfen, um Deckungen oder Laufwege auf mittlerer/weiter Distanz anzuzünden.
    const float abstandLetzter = abstandWaagerecht(f.pos, intern.letzterOrt);
    if ((intern.sieht || intern.ohneSicht <= 4.0f) && !g.flammeAktiv && intern.brandGranatSperre <= 0.0f &&
        abstandLetzter >= py.brandgranateAbstandMin && abstandLetzter <= py.brandgranateAbstandMax) {
        if (dreheGegnerZu(nummer, intern.letzterOrt, py.drehTempo)) {
            if (pyromaneWirftBrandgranate(nummer, intern.letzterOrt)) {
                return;
            }
        }
    }

    if (!g.tankIntakt) {
        // Reserve-Modus: Flammenwerfer dauerhaft deaktiviert -> Reserve-Pistole.
        g.flammeAktiv = false;
        intern.flammeUhr = 0.0f;
        f.anschlag = naehere(f.anschlag, intern.sieht ? 1.0f : 0.35f, 4.0f * DT);
        if (!intern.sieht) return;
        if (!dreheGegnerZu(nummer, z_.spieler.ort, py.drehTempo * 1.2f)) return;
        if (intern.reaktion > 0.0f) {
            intern.reaktion -= DT;
            return;
        }
        if (entfernung > py.reserveReichweite || intern.pause > 0.0f) return;
        intern.schussUhr -= DT;
        while (intern.schussUhr <= 0.0f && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet) {
            gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
            intern.schussUhr += 60.0f / std::max(py.reserveFeuerrate, 10.0f);
            if (++intern.imFeuerstoss >= std::max(py.reserveFeuerstoss, 1)) {
                intern.imFeuerstoss = 0;
                intern.pause = py.reservePause * zufall_.bereich(0.85f, 1.20f);
                intern.schussUhr = 0.0f;
                break;
            }
        }
        return;
    }

    // Aktiver Flammenwerfer:
    if (!intern.sieht || entfernung > py.flammeReichweite) {
        g.flammeAktiv = false;
        intern.flammeUhr = std::max(intern.flammeUhr - DT, 0.0f);
        f.anschlag = naehere(f.anschlag, 0.55f, 3.0f * DT);
        if (intern.sieht) dreheGegnerZu(nummer, z_.spieler.ort, py.drehTempo);
        return;
    }

    if (intern.pause > 0.0f) {
        g.flammeAktiv = false;
        f.anschlag = naehere(f.anschlag, 0.50f, 3.0f * DT);
        dreheGegnerZu(nummer, z_.spieler.ort, py.drehTempo);
        return;
    }

    if (!dreheGegnerZu(nummer, z_.spieler.ort, g.flammeAktiv ? py.drehTempo * 0.65f : py.drehTempo)) {
        g.flammeAktiv = false;
        f.anschlag = naehere(f.anschlag, 0.75f, 4.0f * DT);
        return;
    }
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        g.flammeAktiv = false;
        f.anschlag = naehere(f.anschlag, 0.80f, 4.0f * DT);
        return;
    }

    // Flammenstrahl aktiv!
    g.flammeAktiv = true;
    f.anschlag = 1.0f;
    intern.flammeUhr += DT;
    intern.flammeFeldUhr += DT;

    const FigurPose pose = berechnePose(f);
    const Vec3 muendung = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Waffe)].welt, {0.0f, 0.0f, 0.55f});
    const Vec3 zielMitte = z_.spieler.ort + Vec3{0.0f, z_.spieler.augenhoehe * 0.55f, 0.0f};
    const Vec3 strahlRichtung = normiert(zielMitte - muendung);

    if (intern.flammeTonUhr <= 0.0f) {
        intern.flammeTonUhr = 0.25f;
        melde(EreignisArt::PyroFlamme, muendung, py.flammeReichweite);
        ereignisse_.back().richtung = strahlRichtung;
        ereignisse_.back().spieler = -1;
    }

    float schadenFaktor = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                              ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                              : 1.0f;
    if (z_.wellen.hardcore) schadenFaktor *= werte_->hardcore.gegnerSchadenFaktor;
    const float cosKegel = std::cos(gradZuBogen(py.flammeWinkel));
    const float tickSchaden = py.flammeSchadenSek * DT * schadenFaktor;

    auto pruefeFlammeAufSpieler = [&](SpielerZustand& ps) {
        if (ps.tot || ps.amBodenLiegt || ps.ausgeblutet) return false;
        const Vec3 brust = ps.ort + Vec3{0.0f, ps.augenhoehe * 0.6f, 0.0f};
        const Vec3 diff = brust - muendung;
        const float d = laenge(diff);
        if (d > py.flammeReichweite || d < 0.05f) return false;
        const Vec3 dir = diff * (1.0f / d);
        if (d > 1.2f && skalar(dir, strahlRichtung) < cosKegel) return false;
        const StrahlTreffer wand = physik_.strahl(muendung, dir, d);
        if (wand.getroffen && wand.entfernung < d - 0.25f) return false;
        return true;
    };

    if (!koopAktiv_) {
        if (pruefeFlammeAufSpieler(z_.spieler)) {
            schadeSpieler(tickSchaden, f.pos);
        }
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!istSpielerZielbar(p)) continue;
            const SpielerKontextWechsel kontext(*this, p);
            if (pruefeFlammeAufSpieler(z_.spieler)) {
                schadeSpieler(tickSchaden, f.pos);
                intern.zuletztBedroht[static_cast<std::size_t>(p)] = 0.0f;
            }
        }
    }

    // Legt regelmäßig brennende Feuerfelder vor/unter dem Spieler ab (Raumkontrolle!).
    if (intern.flammeFeldUhr >= std::max(py.flammeFeldIntervall, 0.2f)) {
        intern.flammeFeldUhr = 0.0f;
        const float feldAbstand = std::clamp(entfernung * 0.85f, 2.2f, py.flammeReichweite);
        Vec3 feldOrt = muendung + waagerecht(strahlRichtung) * feldAbstand;
        const StrahlTreffer boden = physik_.strahl(feldOrt + Vec3{0.0f, 1.2f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.5f);
        if (boden.getroffen) feldOrt = boden.ort;
        else feldOrt.y = z_.spieler.ort.y;
        erzeugeFeuerfeldMitWerten(feldOrt, -1, py.feuerfeldRadius, py.feuerfeldDauer, py.feuerfeldSchadenSek);
    }

    if (intern.flammeUhr >= py.flammeDauer) {
        intern.flammeUhr = 0.0f;
        g.flammeAktiv = false;
        intern.pause = py.flammePause * zufall_.bereich(0.85f, 1.15f);
    }
}

void Spiel::treffePyroTank(std::size_t nummer, float schaden, Vec3 ort, Vec3 richtung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt || g.typ != GegnerTyp::Pyromane || !g.tankIntakt) return;

    const float hcFaktor = (z_.wellen.hardcore && !g.puppe) ? werte_->hardcore.spielerSchadenFaktor : 1.0f;
    intern.tankRest -= schaden * hcFaktor;
    intern.alarm = 3.0f;
    g.trefferBlitz = 1.0f;
    z_.anzeige.trefferMarke = 1.0f;
    z_.anzeige.trefferMarkeKopf = false;
    z_.anzeige.trefferMarkeKill = false;
    z_.anzeige.trefferMarkePanzer = true;
    if (karte_.wellen) beginneKampf(nummer, false);
    melde(EreignisArt::TrefferKoerper, ort);
    zeigeTreffer(nummer, static_cast<int>(TeilArt::Brust), ort, richtung * (KUGEL_STOSS * 0.8f), true, false);

    if (intern.tankRest <= 0.0f) {
        sprengePyroTank(nummer, ort);
    }
}

void Spiel::sprengePyroTank(std::size_t nummer, Vec3 ort) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt || !g.tankIntakt) return;

    const PyromaneWerte& py = werte_->pyromane;
    g.tankIntakt = false;
    g.flammeAktiv = false;
    intern.tankRest = 0.0f;
    intern.flammeUhr = 0.0f;
    intern.pause = 0.0f;
    intern.taumelUhr = std::max(intern.taumelUhr, py.tankTaumel);
    g.taumelt = true;
    if (karte_.wellen && intern.laeufer >= 0) navFuerSoldat(nummer).halteAn(intern.laeufer);

    z_.explosionen.push_back({ort, py.tankUmgebungRadius, 0.0f});
    melde(EreignisArt::PyroTankExplosion, ort, py.tankUmgebungRadius);
    ereignisse_.back().spieler = -1;
    melde(EreignisArt::Explosion, ort, py.tankUmgebungRadius);
    ereignisse_.back().wert = EXPLOSION_PYRO_TANK;
    ereignisse_.back().spieler = -1;
    geraeusch(ort, werte_->wahrnehmung.hoerweiteExplosion, false);

    // Brennendes Kraftstoff-Feuerfeld am Explosionsort erzeugen.
    Vec3 bodenOrt = g.figur.pos;
    const StrahlTreffer boden = physik_.strahl(g.figur.pos + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.5f);
    if (boden.getroffen) bodenOrt = boden.ort;
    erzeugeFeuerfeldMitWerten(bodenOrt, -1, py.feuerfeldRadius, py.feuerfeldDauer, py.feuerfeldSchadenSek);

    // 1. Großer Sofort-Schaden am Pyromanen selbst (unreduziert).
    schadeSoldat(nummer, py.tankExplosionSchaden, static_cast<int>(TeilArt::Brust), ort,
                 Vec3{0.0f, 1.0f, 0.0f} * (1.8f * KUGEL_STOSS), TrefferArt::Explosion, false);
    if (!koopAktiv_ || (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER)) {
        vergibMedaille(Medaille::TankKnacker);
    }

    // 2. Umgebungsschaden an nahen anderen Gegnern, Fässern, Sentries und Spielern.
    auto trifftUmgebung = [&](Vec3 punkt, float* anteil) {
        const float d = laenge(punkt - ort);
        if (d >= py.tankUmgebungRadius) return false;
        if (d > 0.35f) {
            const StrahlTreffer sicht = physik_.strahl(ort, normiert(punkt - ort), d);
            if (sicht.getroffen && sicht.entfernung < d - 0.3f) return false;
        }
        *anteil = 1.0f - d / py.tankUmgebungRadius;
        return true;
    };

    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        if (i == nummer || !z_.soldaten[i].lebt) continue;
        const bool istVex = z_.soldaten[i].typ == GegnerTyp::KommandantVex;
        const Vec3 mitte = z_.soldaten[i].figur.pos + Vec3{0.0f, istVex ? 1.15f : 0.9f, 0.0f};
        const float d = laenge(mitte - ort);
        const float maxR = py.tankUmgebungRadius + (istVex ? 0.65f : 0.0f);
        if (d >= maxR) continue;
        if (d > 0.35f) {
            const StrahlTreffer sicht = physik_.strahl(ort, normiert(mitte - ort), d);
            if (sicht.getroffen && sicht.entfernung < d - 0.3f) continue;
        }
        const float a = std::clamp(1.0f - d / maxR, 0.0f, 1.0f);
        schadeSoldat(i, py.tankUmgebungSchaden * a, static_cast<int>(TeilArt::Brust), mitte,
                     normiert(mitte - ort) * (1.5f * KUGEL_STOSS), TrefferArt::Explosion, false);
    }
    for (std::size_t si = 0; si < z_.sentries.size();) {
        const Vec3 mitte = z_.sentries[si].ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f};
        float a = 0.0f;
        if (trifftUmgebung(mitte, &a)) {
            const std::size_t vorher = z_.sentries.size();
            schadeSentry(si, py.tankUmgebungSchaden * a, mitte, normiert(mitte - ort));
            if (z_.sentries.size() < vorher) continue;
        }
        ++si;
    }
    for (Fass& fass : z_.faesser) {
        if (!fass.steht || fass.zuendung >= 0.0f) continue;
        float a = 0.0f;
        if (trifftUmgebung(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f}, &a)) {
            fass.zuendung = werte_->fass.kettenVerzoegerung;
            if (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
                fass.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
            }
        }
    }
    if (!koopAktiv_) {
        float a = 0.0f;
        if (!z_.spieler.tot && trifftUmgebung(z_.spieler.ort + Vec3{0.0f, 0.9f, 0.0f}, &a)) {
            schadeSpieler(py.tankUmgebungSchaden * a * 0.75f, ort);
        }
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!istSpielerZielbar(p)) continue;
            const SpielerKontextWechsel kontext(*this, p);
            float a = 0.0f;
            if (trifftUmgebung(z_.spieler.ort + Vec3{0.0f, 0.9f, 0.0f}, &a)) {
                schadeSpieler(py.tankUmgebungSchaden * a * 0.75f, ort);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 2. DAS PHANTOM (Zickzack-Ansturm, DMR, Teleport-Katana-Konter)
// ---------------------------------------------------------------------------

std::optional<Vec3> Spiel::findePhantomTeleportPunkt(Vec3 schuetzeOrt, float schuetzeGier) const {
    if (!nav_.bereit()) return std::nullopt;
    const PhantomWerte& ph = werte_->phantom;
    const float h = std::max(ph.teleportHinterAbstand, 1.1f);
    const Vec3 vorn{std::sin(schuetzeGier), 0.0f, std::cos(schuetzeGier)};
    const Vec3 hinten{-vorn.x, 0.0f, -vorn.z};
    const Vec3 rechts{-std::cos(schuetzeGier), 0.0f, std::sin(schuetzeGier)};

    auto pruefe = [&](Vec3 wunsch) -> std::optional<Vec3> {
        const auto p = nav_.naechsterPunkt(wunsch, 1.4f);
        if (!p) return std::nullopt;
        if (std::fabs(p->y - schuetzeOrt.y) > 1.25f) return std::nullopt;
        const float d = abstandWaagerecht(*p, schuetzeOrt);
        if (d < 0.85f || d > 4.2f) return std::nullopt;
        if (!physik_.figurPasst(*p, false)) return std::nullopt;
        // Keine Wand zwischen Landepunkt und Schützen (damit er nie hinter einer Trennwand landet).
        const Vec3 von = *p + Vec3{0.0f, 1.0f, 0.0f};
        const Vec3 nach = schuetzeOrt + Vec3{0.0f, 1.0f, 0.0f};
        const Vec3 diff = nach - von;
        const float l = laenge(diff);
        if (l > 0.1f) {
            const StrahlTreffer wand = physik_.strahl(von, diff * (1.0f / l), l);
            if (wand.getroffen && wand.entfernung < l - 0.15f) return std::nullopt;
        }
        return p;
    };

    // Priorität 1: Direkt hinter dem Schützen (leicht versetzt bei enger Ecke).
    const std::array<Vec3, 13> kandidaten = {
        schuetzeOrt + hinten * h,
        schuetzeOrt + hinten * (h + 0.55f),
        schuetzeOrt + hinten * (h * 0.8f) + rechts * 0.7f,
        schuetzeOrt + hinten * (h * 0.8f) - rechts * 0.7f,
        schuetzeOrt + hinten * (h + 0.4f) + rechts * 1.1f,
        schuetzeOrt + hinten * (h + 0.4f) - rechts * 1.1f,
        // Priorität 2: Seitlich neben dem Schützen (falls Rücken an Wand).
        schuetzeOrt + rechts * h,
        schuetzeOrt - rechts * h,
        schuetzeOrt + rechts * (h + 0.6f) + hinten * 0.4f,
        schuetzeOrt - rechts * (h + 0.6f) + hinten * 0.4f,
        // Priorität 3: Vor dem Schützen (Notfall-Fallback in Sackgasse).
        schuetzeOrt + vorn * h + rechts * 0.6f,
        schuetzeOrt + vorn * h - rechts * 0.6f,
        schuetzeOrt + vorn * (h + 0.5f),
    };
    for (const Vec3& k : kandidaten) {
        if (const auto ok = pruefe(k)) return ok;
    }
    return std::nullopt;
}

bool Spiel::loesePhantomTeleportKonterAus(std::size_t nummer, int schuetzePlatz) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const PhantomWerte& ph = werte_->phantom;

    if (!g.lebt || g.typ != GegnerTyp::Phantom || !karte_.wellen || gegnerStehen_) return false;
    if (intern.teleportSperre > 0.0f || intern.katanaUhr >= 0.0f || intern.taumelUhr > 0.0f) return false;
    if (koopAktiv_ && !istSpielerZielbar(schuetzePlatz)) return false;
    if (!koopAktiv_ && (z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet)) return false;

    const SpielerKontextWechsel kontext(*this, schuetzePlatz);
    const Vec3 schuetzeOrt = z_.spieler.ort;
    const float schuetzeGier = z_.spieler.gier;

    const auto ziel = findePhantomTeleportPunkt(schuetzeOrt, schuetzeGier);
    if (!ziel) return false;

    const Vec3 absprung = g.figur.pos;
    g.teleportVon = absprung;
    g.teleportEffekt = 1.0f;
    g.figur.pos = *ziel;
    g.figur.richtung = gierZu(*ziel, schuetzeOrt);
    g.figur.ducken = 0.0f;
    g.figur.anschlag = 1.0f;
    if (intern.laeufer >= 0) {
        Navigation& n = navFuerSoldat(nummer);
        n.versetze(intern.laeufer, *ziel);
        n.halteAn(intern.laeufer);
    }

    // 1. Teleport-Ereignis (Sound + Schatten-VFX von normale=Absprung bis ort=Landung).
    melde(EreignisArt::PhantomTeleport, *ziel, 1.0f);
    ereignisse_.back().normale = absprung;
    ereignisse_.back().richtung = normiert(waagerecht(schuetzeOrt - *ziel));
    ereignisse_.back().spieler = -1;

    // 2. Rauchwolke direkt neben dem Spieler fallen lassen (damit Mitspieler im Koop schlecht helfen können).
    Rauchwolke wolke;
    wolke.ort = schuetzeOrt + Vec3{0.0f, 0.2f, 0.0f};
    wolke.dauer = ph.rauchDauer;
    wolke.radius = ph.rauchRadius;
    wolke.alter = std::min(werte_->rauch.aufbau * 0.6f, ph.rauchDauer * 0.15f);
    z_.rauch.push_back(wolke);
    melde(EreignisArt::RauchStart, wolke.ort);
    ereignisse_.back().spieler = -1;

    // 3. Schützen für 0,5 s betäuben (im Koop pro Spieler im Kontext!).
    z_.spieler.betaebtRest = std::max(z_.spieler.betaebtRest, ph.betaebungDauer);
    z_.spieler.rutscht = false;
    z_.spieler.plattenAnteil = 0.0f;
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;
    p_.nachladeRest = 0.0f;

    // 4. Katana ziehen & sofortigen Hieb einleiten + sauberer Cooldown!
    intern.katanaUhr = 0.0f;
    intern.katanaGetroffen = false;
    g.katanaAnteil = 0.02f;
    intern.teleportSperre = ph.teleportAbklingzeit * (intern.istLeibwaechter ? 1.5f : 1.0f);
    intern.zielSpieler = schuetzePlatz >= 0 ? schuetzePlatz : 0;
    intern.letzterOrt = schuetzeOrt;
    intern.letzterSichtOrt = schuetzeOrt;
    intern.ki = Ki::Kampf;
    intern.sieht = true;
    intern.reaktion = 0.0f;
    intern.kiUhr = 0.35f;

    melde(EreignisArt::PhantomKatanaZiehen, *ziel + Vec3{0.0f, 1.25f, 0.0f});
    ereignisse_.back().spieler = -1;
    return true;
}

void Spiel::denkePhantom(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const PhantomWerte& ph = werte_->phantom;
    const Vec3 ort = z_.soldaten[nummer].figur.pos;
    if (intern.katanaUhr >= 0.0f) {
        bleibeStehen(nummer);
        intern.kiUhr = 0.15f;
        return;
    }
    const float d = abstandWaagerecht(ort, intern.letzterOrt);
    const bool andereHoehe = std::fabs(ort.y - intern.letzterOrt.y) > 1.0f;
    if (d <= ph.katanaReichweite * 0.75f && !andereHoehe && intern.sieht) {
        bleibeStehen(nummer);
        intern.kiUhr = 0.20f;
        return;
    }

    // Zickzack-Ansturm direkt auf den Spieler zu!
    if (ph.hakenWeite > 0.0f && d > 3.5f && d < 32.0f && !andereHoehe) {
        const Vec3 zuZiel = waagerecht(intern.letzterOrt - ort);
        const float strecke = laenge(zuZiel);
        if (strecke > 2.5f) {
            const Vec3 vor = zuZiel * (1.0f / strecke);
            const Vec3 quer{-vor.z, 0.0f, vor.x};
            const float schritt = std::min(strecke * 0.65f, 5.5f);
            auto versucheHaken = [&](float seite) -> std::optional<Vec3> {
                const Vec3 etappe = ort + vor * schritt + quer * (seite * ph.hakenWeite);
                const auto p = nav_.naechsterPunkt(etappe, 2.0f);
                if (p && nav_.geradeFrei(ort, *p)) return p;
                return std::nullopt;
            };
            if (const auto haken = versucheHaken(intern.hakenSeite)) {
                setzeLaufziel(nummer, *haken, true);
                intern.kiUhr = 0.25f;
                return;
            }
            if (const auto gegen = versucheHaken(-intern.hakenSeite)) {
                intern.hakenSeite = -intern.hakenSeite;
                setzeLaufziel(nummer, *gegen, true);
                intern.kiUhr = 0.25f;
                return;
            }
        }
    }

    setzeLaufziel(nummer, intern.letzterOrt, true);
    intern.kiUhr = 0.30f;
}

bool Spiel::phantomWirftShuriken(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const PhantomWerte& ph = werte_->phantom;
    const SpielerZustand& s = z_.spieler;

    if (intern.taumelUhr > 0.0f || gegnerGeblendet(nummer) || s.tot || s.amBodenLiegt || s.ausgeblutet) {
        return false;
    }

    const Figur& f = g.figur;
    const Vec3 vorn{std::sin(f.richtung), 0.0f, std::cos(f.richtung)};
    const Vec3 rechts{-vorn.z, 0.0f, vorn.x};
    const Vec3 kopfMitte = f.pos + Vec3{0.0f, 1.38f, 0.0f};
    Vec3 start = kopfMitte + vorn * 0.42f + rechts * 0.16f;
    const Vec3 handWeg = start - kopfMitte;
    const float handDist = laenge(handWeg);
    if (handDist > 1.0e-4f) {
        const StrahlTreffer wand = physik_.strahl(kopfMitte, handWeg * (1.0f / handDist), handDist + 0.08f);
        if (wand.getroffen) start = kopfMitte;
    }

    Vec3 ziel = s.ort + Vec3{0.0f, s.augenhoehe * 0.68f, 0.0f};
    if (!sichtFrei(start, ziel)) {
        const Vec3 kopfZiel = auge();
        if (!sichtFrei(start, kopfZiel)) return false;
        ziel = kopfZiel;
    }

    const float dist = laenge(ziel - start);
    if (dist < 0.25f) return false;
    const float tempo = std::max(ph.shurikenTempo, 5.0f);
    const float tFlug = dist / tempo;
    const Vec3 zielKomp = ziel + Vec3{0.0f, std::min(0.5f * ph.shurikenSchwerkraft * tFlug * tFlug, 1.4f), 0.0f};
    const Vec3 basisRichtung = normiert(zielKomp - start);

    const float yawOff = gradZuBogen(zufall_.bereich(-ph.shurikenStreuung, ph.shurikenStreuung));
    const float pitchOff = gradZuBogen(zufall_.bereich(-ph.shurikenStreuung * 0.5f, ph.shurikenStreuung * 0.5f));
    const float c = std::cos(yawOff);
    const float sn = std::sin(yawOff);
    const Vec3 dir = normiert({basisRichtung.x * c + basisRichtung.z * sn, basisRichtung.y + std::sin(pitchOff),
                               -basisRichtung.x * sn + basisRichtung.z * c});

    while (z_.granaten.size() >= 32) {
        auto it = std::find_if(z_.granaten.begin(), z_.granaten.end(),
                               [](const Granate& gr) { return gr.art == GRANATE_SHURIKEN; });
        if (it == z_.granaten.end()) break;
        z_.granaten.erase(it);
    }
    if (z_.granaten.size() >= 32) return false;

    Granate gr;
    gr.ort = start;
    gr.tempo = dir * tempo;
    gr.art = GRANATE_SHURIKEN;
    gr.zuender = 0.0f;
    gr.vomGegner = true;
    gr.liegt = false;
    gr.drehung = static_cast<float>(intern.imFeuerstoss) * 0.72f;
    gr.besitzer = -1;
    gr.schaden = ph.shurikenSchaden;
    gr.schwerkraft = ph.shurikenSchwerkraft;
    z_.granaten.push_back(gr);

    g.wurfAnteil = 1.0f;
    melde(EreignisArt::PhantomShurikenWurf, start);
    ereignisse_.back().richtung = dir;
    ereignisse_.back().wert = intern.imFeuerstoss + 1;
    ereignisse_.back().spieler = -1;
    return true;
}

void Spiel::kaempfePhantom(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const PhantomWerte& ph = werte_->phantom;
    const SpielerZustand& s = z_.spieler;

    f.ducken = naehere(f.ducken, 0.0f, 5.0f * DT);
    intern.katanaSperre = std::max(intern.katanaSperre - DT, 0.0f);
    intern.pause = std::max(intern.pause - DT, 0.0f);

    if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
        intern.katanaUhr = -1.0f;
        intern.katanaGetroffen = false;
        intern.imFeuerstoss = 0;
        intern.schussUhr = 0.0f;
        g.katanaAnteil = 0.0f;
        f.anschlag = naehere(f.anschlag, 0.0f, 3.0f * DT);
        return;
    }

    // Zickzack-Taktgeber läuft ständig im Kampf.
    intern.hakenUhr -= DT;
    if (intern.hakenUhr <= 0.0f) {
        intern.hakenSeite = -intern.hakenSeite;
        intern.hakenUhr = ph.hakenTakt * zufall_.bereich(0.85f, 1.15f);
        intern.kiUhr = std::min(intern.kiUhr, 0.05f);
    }

    const float nah = laenge(f.pos - s.ort);
    const bool gleicheHoehe = std::fabs(f.pos.y - s.ort.y) < 1.8f;

    // Laufender Katana-Angriff (nach Teleport-Konter oder regulär im Nahkampf):
    if (intern.katanaUhr >= 0.0f) {
        intern.imFeuerstoss = 0;
        intern.schussUhr = 0.0f;
        intern.katanaUhr += DT;
        const float dauer = std::max(ph.katanaDauer, 0.15f);
        g.katanaAnteil = std::clamp(intern.katanaUhr / dauer, 0.01f, 1.0f);
        f.anschlag = 1.0f;
        dreheGegnerZu(nummer, s.ort, ph.drehTempo * 2.2f);
        if (!intern.katanaGetroffen && intern.katanaUhr >= ph.katanaAusholen) {
            intern.katanaGetroffen = true;
            const bool trifft = gleicheHoehe && nah <= ph.katanaReichweite + 0.35f;
            melde(EreignisArt::PhantomKatanaHieb, f.pos + Vec3{0.0f, 1.25f, 0.0f});
            ereignisse_.back().richtung = normiert(waagerecht(s.ort - f.pos));
            ereignisse_.back().wert = trifft ? 1 : 0;
            ereignisse_.back().spieler = -1;
            if (trifft) {
                float sf = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                               ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                               : 1.0f;
                if (z_.wellen.hardcore) sf *= werte_->hardcore.gegnerSchadenFaktor;
                schadeSpieler(ph.katanaSchaden * sf, f.pos);
                if (koopAktiv_ && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
                    intern.zuletztBedroht[static_cast<std::size_t>(aktiverSpieler_)] = 0.0f;
                }
            }
        }
        if (intern.katanaUhr >= dauer) {
            intern.katanaUhr = -1.0f;
            intern.katanaGetroffen = false;
            g.katanaAnteil = 0.0f;
            intern.katanaSperre = ph.katanaPause;
        }
        return;
    }

    g.katanaAnteil = 0.0f;
    if (intern.taumelUhr > 0.0f || gegnerGeblendet(nummer)) {
        intern.imFeuerstoss = 0;
        intern.schussUhr = 0.0f;
        f.anschlag = naehere(f.anschlag, 0.0f, 5.0f * DT);
        return;
    }

    f.anschlag = naehere(f.anschlag, 1.0f, 6.0f * DT);
    if (!intern.sieht) {
        intern.imFeuerstoss = 0;
        intern.schussUhr = 0.0f;
        return;
    }
    if (!dreheGegnerZu(nummer, s.ort, ph.drehTempo)) return;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }

    // Im Nahkampf direkt Katana ziehen!
    if (gleicheHoehe && nah <= ph.katanaReichweite * 0.9f && intern.katanaSperre <= 0.0f) {
        intern.imFeuerstoss = 0;
        intern.schussUhr = 0.0f;
        intern.katanaUhr = 0.0f;
        intern.katanaGetroffen = false;
        g.katanaAnteil = 0.02f;
        melde(EreignisArt::PhantomKatanaZiehen, f.pos + Vec3{0.0f, 1.25f, 0.0f});
        ereignisse_.back().spieler = -1;
        return;
    }

    // Im Zickzack-Lauf eine schnelle 3er-Salve aus Shurikens werfen!
    if (entfernung > ph.shurikenReichweite || intern.pause > 0.0f) return;
    intern.schussUhr -= DT;
    if (intern.schussUhr <= 0.0f) {
        if (phantomWirftShuriken(nummer)) {
            const int anzahl = std::clamp(ph.shurikenAnzahl, 1, 9);
            if (++intern.imFeuerstoss >= anzahl) {
                intern.imFeuerstoss = 0;
                intern.pause = ph.shurikenPause * zufall_.bereich(0.88f, 1.14f);
                intern.schussUhr = 0.0f;
            } else {
                intern.schussUhr = std::max(ph.shurikenSalveAbstand, DT);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 3. DER TECHNIKER / PIONIER (Schutz-Drohne, Sentry Guns, EMP, Aggro-Twist)
// ---------------------------------------------------------------------------

void Spiel::denkeTechniker(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const TechnikerWerte& tk = werte_->techniker;
    const float d = abstandWaagerecht(z_.soldaten[nummer].figur.pos, intern.letzterOrt);
    if (d < 7.0f && weicheZurueck(nummer, 7.0f)) {
        intern.kiUhr = 0.9f;
        return;
    }
    if (!intern.sieht || d > tk.kampfAbstand + 3.0f) {
        setzeLaufziel(nummer, intern.letzterOrt, d > tk.kampfAbstand + 8.0f);
    } else {
        bleibeStehen(nummer);
    }
    intern.kiUhr = 0.65f;
}

bool Spiel::technikerPlatziereSentry(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const TechnikerWerte& tk = werte_->techniker;
    if (intern.sentrySperre > 0.0f || intern.taumelUhr > 0.0f || gegnerGeblendet(nummer)) return false;
    if (z_.sentries.size() >= MAX_SENTRIES_WELT) return false;

    int eigene = 0;
    for (const SentryZustand& s : z_.sentries) {
        if (s.besitzerTechniker == static_cast<int>(nummer)) ++eigene;
    }
    if (eigene >= tk.sentryMax) return false;

    const Vec3 vorn{std::sin(g.figur.richtung), 0.0f, std::cos(g.figur.richtung)};
    const Vec3 rechts{-std::cos(g.figur.richtung), 0.0f, std::sin(g.figur.richtung)};
    const std::array<Vec3, 4> versuche = {
        g.figur.pos + vorn * 1.45f + rechts * 0.55f,
        g.figur.pos + vorn * 1.45f - rechts * 0.55f,
        g.figur.pos + rechts * 1.55f,
        g.figur.pos - rechts * 1.55f,
    };

    std::optional<Vec3> platz;
    for (const Vec3& wunsch : versuche) {
        const auto p = nav_.naechsterPunkt(wunsch, 1.5f);
        if (!p || std::fabs(p->y - g.figur.pos.y) > 0.8f) continue;
        bool zuNah = false;
        for (const SentryZustand& s : z_.sentries) {
            if (abstandWaagerecht(s.ort, *p) < 1.5f) {
                zuNah = true;
                break;
            }
        }
        if (!zuNah) {
            platz = *p;
            break;
        }
    }
    if (!platz) return false;

    Vec3 bodenOrt = *platz;
    const StrahlTreffer boden = physik_.strahl(bodenOrt + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.0f);
    if (boden.getroffen) bodenOrt.y = boden.ort.y;

    SentryZustand s;
    s.id = naechsteSentryId_++;
    if (naechsteSentryId_ == 0) naechsteSentryId_ = 1;
    s.besitzerTechniker = static_cast<int>(nummer);
    s.ort = bodenOrt;
    s.gier = g.figur.richtung;
    s.gesundheit = tk.sentryHp;
    s.gesundheitMax = tk.sentryHp;
    s.aufbauAnteil = 0.0f;
    if (intern.drohneZerstoerer >= 0) {
        s.prioSpielerId = intern.drohneZerstoerer;
        s.prioAktiv = true;
    }
    z_.sentries.push_back(s);
    sentryIntern_.push_back(SentryIntern{});

    intern.sentrySperre = tk.sentryAbklingzeit * zufall_.bereich(0.88f, 1.15f);
    g.wurfAnteil = 0.85f;
    melde(EreignisArt::SentryAufbau, bodenOrt);
    ereignisse_.back().spieler = -1;
    aktualisiereSentryAggroStatus();
    return true;
}

bool Spiel::technikerWirftEmp(std::size_t nummer, Vec3 zielOrt) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const TechnikerWerte& tk = werte_->techniker;
    if (intern.empSperre > 0.0f || intern.taumelUhr > 0.0f || gegnerGeblendet(nummer)) return false;

    const Vec3 start = g.figur.pos + Vec3{0.0f, 1.7f, 0.0f};
    const Vec3 ziel = zielOrt + Vec3{zufall_.bereich(-1.2f, 1.2f), 0.1f, zufall_.bereich(-1.2f, 1.2f)};
    const Vec3 flach = waagerecht(ziel - start);
    const float weite = laenge(flach);
    if (weite < tk.empReichweiteMin || weite > tk.empReichweiteMax) return false;

    const float winkel = gradZuBogen(40.0f);
    const float hoehe = ziel.y - start.y;
    const float schwer = werte_->handgranate.schwerkraft;
    const float nenner = 2.0f * std::cos(winkel) * std::cos(winkel) * (weite * std::tan(winkel) - hoehe);
    if (nenner <= 0.05f) return false;
    const float tempo = std::clamp(std::sqrt(schwer * weite * weite / nenner), 8.0f, 26.0f);

    Granate gr;
    gr.ort = start;
    gr.tempo = flach * (tempo * std::cos(winkel) / weite) + Vec3{0.0f, tempo * std::sin(winkel), 0.0f};
    gr.art = GRANATE_EMP;
    gr.zuender = tk.empZuender;
    gr.vomGegner = true;
    gr.besitzer = -1;
    gr.radius = tk.empRadius;
    gr.schaden = tk.empSchaden;
    z_.granaten.push_back(gr);

    intern.empSperre = tk.empAbklingzeit * zufall_.bereich(0.88f, 1.15f);
    g.wurfAnteil = 1.0f;
    melde(EreignisArt::GranateWurf, start);
    ereignisse_.back().spieler = -1;
    return true;
}

void Spiel::zuendeEmpGranate(Vec3 ort) {
    const TechnikerWerte& tk = werte_->techniker;
    melde(EreignisArt::EmpExplosion, ort, tk.empRadius);
    ereignisse_.back().spieler = -1;
    geraeusch(ort, werte_->wahrnehmung.hoerweiteExplosion * 0.5f, false);

    // Liegendes C4 & Claymores im EMP-Radius kurzschließen/zerstören (ohne Explosion).
    bool c4Entfernt = false;
    for (std::size_t i = 0; i < z_.weltObjekte.size();) {
        const WeltObjekt& obj = z_.weltObjekte[i];
        if (obj.art != WeltObjektArt::C4 && obj.art != WeltObjektArt::Claymore) {
            ++i;
            continue;
        }
        const Vec3 ziel = obj.ort + Vec3{0.0f, 0.12f, 0.0f};
        const float d = laenge(ziel - ort);
        if (d > tk.empRadius) {
            ++i;
            continue;
        }
        if (d > 2.5f) {
            const StrahlTreffer wand = physik_.strahl(ort, normiert(ziel - ort), d);
            if (wand.getroffen && wand.entfernung < d - 0.25f) {
                ++i;
                continue;
            }
        }
        if (obj.art == WeltObjektArt::C4) c4Entfernt = true;
        meldeEinschlag(EreignisArt::Einschlag, ziel, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.8f, 0.0f);
        z_.weltObjekte.erase(z_.weltObjekte.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (c4Entfernt) {
        auto hatNochC4 = [&](int platz) {
            for (const WeltObjekt& o : z_.weltObjekte) {
                if (o.art == WeltObjektArt::C4 && static_cast<int>(o.besitzer) == platz) return true;
            }
            return false;
        };
        if (!koopAktiv_) {
            z_.spieler.hatC4Aktiv = hatNochC4(0);
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (slots_[static_cast<std::size_t>(p)].belegt) {
                    slots_[static_cast<std::size_t>(p)].spieler.hatC4Aktiv = hatNochC4(p);
                }
            }
            if (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
                z_.spieler.hatC4Aktiv = slots_[static_cast<std::size_t>(aktiverSpieler_)].spieler.hatC4Aktiv;
            }
        }
    }

    float schadenFaktor = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                              ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                              : 1.0f;
    if (z_.wellen.hardcore) schadenFaktor *= werte_->hardcore.gegnerSchadenFaktor;

    auto wendeEmpAn = [&]() {
        SpielerZustand& s = z_.spieler;
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) return;
        const Vec3 mitte = s.ort + Vec3{0.0f, 0.9f, 0.0f};
        const float d = laenge(mitte - ort);
        if (d > tk.empRadius) return;
        if (d > 0.35f) {
            const StrahlTreffer wand = physik_.strahl(ort, normiert(mitte - ort), d);
            if (wand.getroffen && wand.entfernung < d - 0.3f) return;
        }
        const float anteil = 1.0f - d / std::max(tk.empRadius, 0.5f);
        s.empRest = std::max(s.empRest, tk.empDauer * (0.55f + 0.45f * anteil));
        p_.empSchockRest = std::max(p_.empSchockRest, tk.empSchockDauer * (0.65f + 0.35f * anteil));
        s.plattenAnteil = 0.0f;
        s.rutscht = false;
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;

        const float skala = 0.50f + 0.50f * anteil;
        if (s.panzerung > 0.0f && tk.empPanzerSchaden > 0.0f) {
            const float panzerSchaden = tk.empPanzerSchaden * skala * schadenFaktor;
            if (panzerSchaden <= s.panzerung) {
                schadeSpieler(panzerSchaden, ort);
            } else {
                const float restAnteil = (panzerSchaden - s.panzerung) / std::max(panzerSchaden, 1.0f);
                const float hpRest = tk.empSchaden * skala * schadenFaktor * restAnteil;
                schadeSpieler(s.panzerung + hpRest, ort);
            }
        } else if (tk.empSchaden > 0.0f) {
            schadeSpieler(tk.empSchaden * skala * schadenFaktor, ort);
        }
    };

    if (!koopAktiv_) {
        wendeEmpAn();
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!istSpielerZielbar(p)) continue;
            const SpielerKontextWechsel kontext(*this, p);
            wendeEmpAn();
        }
    }
}

void Spiel::kaempfeTechniker(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const TechnikerWerte& tk = werte_->techniker;

    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f);
    intern.sentrySperre = std::max(intern.sentrySperre - DT, 0.0f);
    intern.empSperre = std::max(intern.empSperre - DT, 0.0f);

    if (intern.taumelUhr > 0.0f || gegnerGeblendet(nummer) || z_.spieler.tot || z_.spieler.amBodenLiegt ||
        z_.spieler.ausgeblutet) {
        f.anschlag = naehere(f.anschlag, 0.0f, 5.0f * DT);
        return;
    }

    // 1. Priorität: bis zu 3 Sentry Guns platzieren, sobald im Kampf & Cooldown frei.
    if (!gegnerStehen_ && intern.sentrySperre <= 0.0f && technikerPlatziereSentry(nummer)) {
        return;
    }

    // 2. Priorität: EMP-Granate werfen, um HUD & Visier des Spielers zu stören.
    const float abstandLetzter = abstandWaagerecht(f.pos, intern.letzterOrt);
    if ((intern.sieht || intern.ohneSicht <= 4.0f) && intern.empSperre <= 0.0f &&
        abstandLetzter >= tk.empReichweiteMin && abstandLetzter <= tk.empReichweiteMax) {
        if (dreheGegnerZu(nummer, intern.letzterOrt, tk.drehTempo) && technikerWirftEmp(nummer, intern.letzterOrt)) {
            return;
        }
    }

    // 3. Karabiner-Feuerstöße.
    f.anschlag = naehere(f.anschlag, intern.sieht ? 1.0f : 0.4f, 4.0f * DT);
    if (!intern.sieht) return;
    if (!dreheGegnerZu(nummer, z_.spieler.ort, tk.drehTempo)) return;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }
    if (entfernung > tk.reichweite || intern.pause > 0.0f) return;
    intern.schussUhr -= DT;
    while (intern.schussUhr <= 0.0f && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet) {
        gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
        intern.schussUhr += 60.0f / std::max(tk.feuerrate, 10.0f);
        if (++intern.imFeuerstoss >= std::max(tk.feuerstoss, 1)) {
            intern.imFeuerstoss = 0;
            intern.pause = tk.feuerstossPause * zufall_.bereich(0.85f, 1.20f);
            intern.schussUhr = 0.0f;
            break;
        }
    }
}

void Spiel::treffeTechnikerDrohne(std::size_t nummer, float schaden, Vec3 ort, Vec3 richtung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt || g.typ != GegnerTyp::Techniker || !g.drohneAktiv) return;

    const TechnikerWerte& tk = werte_->techniker;
    const float hcFaktor = (z_.wellen.hardcore && !g.puppe) ? werte_->hardcore.spielerSchadenFaktor : 1.0f;
    intern.drohneRest -= schaden * hcFaktor;
    g.drohneHpAnteil = std::clamp(intern.drohneRest / std::max(tk.drohneHp, 1.0f), 0.0f, 1.0f);
    intern.alarm = 3.0f;
    g.trefferBlitz = 0.8f;
    z_.anzeige.trefferMarke = 1.0f;
    z_.anzeige.trefferMarkeKopf = false;
    z_.anzeige.trefferMarkeKill = false;
    z_.anzeige.trefferMarkePanzer = true;
    if (karte_.wellen) beginneKampf(nummer, false);
    melde(EreignisArt::TrefferKoerper, ort);
    zeigeTreffer(nummer, static_cast<int>(TeilArt::Kopf), ort, richtung * (KUGEL_STOSS * 0.7f), true, false);

    if (intern.drohneRest <= 0.0f) {
        const int zerstoerer = aktiverSpieler_ >= 0 ? aktiverSpieler_ : 0;
        sprengeTechnikerDrohne(nummer, ort, zerstoerer);
    }
}

void Spiel::sprengeTechnikerDrohne(std::size_t nummer, Vec3 ort, int zerstoererPlatz) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt || !g.drohneAktiv) return;

    const TechnikerWerte& tk = werte_->techniker;
    g.drohneAktiv = false;
    g.schildFeldAktiv = false;
    g.drohneHpAnteil = 0.0f;
    intern.drohneRest = 0.0f;
    intern.drohneZerstoerer = std::clamp(zerstoererPlatz, 0, MAX_KOOP_SPIELER - 1);
    intern.taumelUhr = std::max(intern.taumelUhr, tk.drohneTaumel);
    g.taumelt = true;
    if (karte_.wellen && intern.laeufer >= 0) navFuerSoldat(nummer).halteAn(intern.laeufer);

    z_.explosionen.push_back({ort, tk.drohneExplosionRadius, 0.0f});
    melde(EreignisArt::DrohneExplosion, ort, tk.drohneExplosionRadius);
    ereignisse_.back().wert = intern.drohneZerstoerer;
    ereignisse_.back().spieler = -1;
    melde(EreignisArt::Explosion, ort, tk.drohneExplosionRadius);
    ereignisse_.back().wert = EXPLOSION_DROHNE;
    ereignisse_.back().spieler = -1;
    geraeusch(ort, werte_->wahrnehmung.hoerweiteExplosion * 0.65f, false);

    // Sofort-Schaden am Techniker (Schutzfeld ist jetzt AUS!).
    schadeSoldat(nummer, tk.drohneExplosionSchaden, static_cast<int>(TeilArt::Kopf), ort,
                 Vec3{0.0f, -1.0f, 0.0f} * (1.2f * KUGEL_STOSS), TrefferArt::Explosion, false);
    {
        const SpielerKontextWechsel kontext(*this, intern.drohneZerstoerer);
        vergibMedaille(Medaille::Kurzschluss);
    }

    // AGGRO-TWIST: Alle aktiven Sentry Guns schalten sofort auf den Zerstörer als Prioritätsziel!
    for (std::size_t si = 0; si < z_.sentries.size(); ++si) {
        SentryZustand& s = z_.sentries[si];
        s.prioSpielerId = intern.drohneZerstoerer;
        s.prioAktiv = true;
        s.zielSpieler = intern.drohneZerstoerer;
        if (si < sentryIntern_.size()) {
            sentryIntern_[si].zielGemeldet = true;
            sentryIntern_[si].letztesZiel = intern.drohneZerstoerer;
        }
        melde(EreignisArt::SentryZiel, s.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f});
        ereignisse_.back().wert = 1; // 1 = Aggro-Priorität aktiv!
        ereignisse_.back().spieler = static_cast<std::int8_t>(intern.drohneZerstoerer);
    }
    aktualisiereSentryAggroStatus();
}

// ---------------------------------------------------------------------------
// Sentry Guns: Steuerung, roter Ziel-Laser, Schießen, Treffer & Zerstörung
// ---------------------------------------------------------------------------

void Spiel::aktualisiereSentryAggroStatus() {
    auto istZielFuerPlatz = [&](int platz) {
        for (const SentryZustand& s : z_.sentries) {
            if (s.prioAktiv && s.prioSpielerId == platz) return true;
        }
        return false;
    };
    if (!koopAktiv_) {
        z_.spieler.sentryZielAktiv = !z_.spieler.tot && istZielFuerPlatz(0);
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt) continue;
            sl.spieler.sentryZielAktiv = istSpielerZielbar(p) && istZielFuerPlatz(p);
        }
        if (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
            z_.spieler.sentryZielAktiv = slots_[static_cast<std::size_t>(aktiverSpieler_)].spieler.sentryZielAktiv;
        }
    }
}

void Spiel::bewegeSentries() {
    if (sentryIntern_.size() != z_.sentries.size()) sentryIntern_.resize(z_.sentries.size());
    if (z_.sentries.empty()) {
        aktualisiereSentryAggroStatus();
        return;
    }

    const TechnikerWerte& tk = werte_->techniker;
    float schadenFaktor = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                              ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                              : 1.0f;
    if (z_.wellen.hardcore) schadenFaktor *= werte_->hardcore.gegnerSchadenFaktor;

    auto spielerDaten = [&](int platz, Vec3* zielBrust, bool* gueltig) {
        *gueltig = false;
        if (!koopAktiv_) {
            if (platz != 0 || z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return;
            *zielBrust = z_.spieler.ort + Vec3{0.0f, z_.spieler.augenhoehe * 0.7f, 0.0f};
            *gueltig = true;
        } else {
            if (!istSpielerZielbar(platz)) return;
            const SpielerZustand& ps = slots_[static_cast<std::size_t>(platz)].spieler;
            *zielBrust = ps.ort + Vec3{0.0f, ps.augenhoehe * 0.7f, 0.0f};
            *gueltig = true;
        }
    };

    auto spielerHatEmp = [&](int platz) -> bool {
        if (!koopAktiv_) return platz == 0 && z_.spieler.empRest > 0.01f;
        if (platz < 0 || platz >= MAX_KOOP_SPIELER || !slots_[static_cast<std::size_t>(platz)].belegt) return false;
        return slots_[static_cast<std::size_t>(platz)].spieler.empRest > 0.01f;
    };

    for (std::size_t i = 0; i < z_.sentries.size(); ++i) {
        SentryZustand& s = z_.sentries[i];
        SentryIntern& si = sentryIntern_[i];

        s.trefferBlitz = std::max(s.trefferBlitz - DT / 0.12f, 0.0f);
        s.muendungsfeuer = std::max(s.muendungsfeuer - DT / 0.06f, 0.0f);

        if (s.aufbauAnteil < 1.0f) {
            s.aufbauAnteil = std::min(s.aufbauAnteil + DT / std::max(tk.sentryAufbauDauer, 0.05f), 1.0f);
            s.laserAn = false;
            continue;
        }

        const Vec3 muendung = s.ort + Vec3{0.0f, SENTRY_MUENDUNG_HOEHE, 0.0f};

        // Ziel wählen: Prioritätsziel nach Drohnen-Abschuss hat IMMER absoluten Vorrang!
        int gewaehlt = -1;
        Vec3 gewaehltPunkt{};
        float gewaehltDist = tk.sentryReichweite + 1.0f;

        if (s.prioAktiv && s.prioSpielerId >= 0) {
            Vec3 bp{};
            bool ok = false;
            spielerDaten(s.prioSpielerId, &bp, &ok);
            if (ok) {
                const float d = laenge(bp - muendung);
                if (d <= tk.sentryReichweite && sichtFrei(muendung, bp)) {
                    gewaehlt = s.prioSpielerId;
                    gewaehltPunkt = bp;
                    gewaehltDist = d;
                }
            }
        }
        if (gewaehlt < 0) {
            const int maxP = koopAktiv_ ? MAX_KOOP_SPIELER : 1;
            bool gewaehltEmp = false;
            for (int p = 0; p < maxP; ++p) {
                Vec3 bp{};
                bool ok = false;
                spielerDaten(p, &bp, &ok);
                if (!ok) continue;
                const float d = laenge(bp - muendung);
                if (d > tk.sentryReichweite) continue;
                const bool hatEmp = spielerHatEmp(p);
                if (gewaehlt >= 0) {
                    if (gewaehltEmp && !hatEmp) continue;
                    if (gewaehltEmp == hatEmp && d >= gewaehltDist) continue;
                }
                if (!sichtFrei(muendung, bp)) continue;
                gewaehlt = p;
                gewaehltPunkt = bp;
                gewaehltDist = d;
                gewaehltEmp = hatEmp;
            }
        }

        if (gewaehlt < 0) {
            s.laserAn = false;
            s.zielSpieler = -1;
            si.anvisierUhr = 0.0f;
            si.zielGemeldet = false;
            si.letztesZiel = -1;
            s.neigung = naehere(s.neigung, 0.0f, 1.5f * DT);
            continue;
        }

        const bool istPrioLock = s.prioAktiv && gewaehlt == s.prioSpielerId;
        if (si.letztesZiel != gewaehlt || !si.zielGemeldet) {
            si.letztesZiel = gewaehlt;
            si.zielGemeldet = true;
            si.anvisierUhr = 0.0f;
            melde(EreignisArt::SentryZiel, muendung);
            ereignisse_.back().wert = istPrioLock ? 1 : 0;
            ereignisse_.back().spieler = static_cast<std::int8_t>(gewaehlt);
        }

        s.zielSpieler = gewaehlt;
        const Vec3 zuZiel = gewaehltPunkt - muendung;
        const float zielGier = std::atan2(zuZiel.x, zuZiel.z);
        const float flachL = std::max(laenge(waagerecht(zuZiel)), 0.05f);
        const float zielNeig = std::clamp(std::atan2(zuZiel.y, flachL), -0.75f, 0.75f);
        const bool zielEmp = spielerHatEmp(gewaehlt);
        const float dreh =
            gradZuBogen(tk.sentryDrehTempo * (istPrioLock ? 1.5f : (zielEmp ? 1.35f : 1.0f))) * DT;
        const float fehltGier = winkelUnterschied(s.gier, zielGier);
        s.gier += std::clamp(fehltGier, -dreh, dreh);
        s.neigung = naehere(s.neigung, zielNeig, dreh);

        // Roter Ziel-Laser zeigt entlang der aktuellen Geschützrichtung (bis Wand oder Ziel).
        const Vec3 strahlDir = blickrichtung(s.gier, s.neigung);
        const StrahlTreffer wand = physik_.strahl(muendung, strahlDir, tk.sentryReichweite);
        const float laserWeite = wand.getroffen ? std::min(wand.entfernung, gewaehltDist) : gewaehltDist;
        s.laserAn = true;
        s.laserEnde = std::fabs(fehltGier) < 0.12f ? gewaehltPunkt : (muendung + strahlDir * laserWeite);

        if (std::fabs(fehltGier) > 0.22f) continue;

        si.anvisierUhr += DT;
        float lockFaktor = 1.0f;
        if (istPrioLock) lockFaktor = std::min(lockFaktor, tk.sentryPrioFaktor);
        if (zielEmp) lockFaktor = std::min(lockFaktor, tk.empSentryFaktor);
        const float lockZeit = tk.sentryAnvisierZeit * lockFaktor;
        if (si.anvisierUhr < lockZeit) continue;

        si.schussUhr -= DT;
        if (si.schussUhr <= 0.0f) {
            si.schussUhr = 60.0f / std::max(tk.sentryFeuerrate, 30.0f);
            const SpielerKontextWechsel kontext(*this, gewaehlt);
            const SpielerZustand& ps = z_.spieler;
            if (!ps.tot && !ps.amBodenLiegt && !ps.ausgeblutet) {
                float chance = mische(tk.sentryTrefferNah, tk.sentryTrefferFern,
                                      std::clamp((gewaehltDist - 4.0f) / std::max(tk.sentryReichweite - 4.0f, 1.0f), 0.0f, 1.0f));
                if (istPrioLock) chance = std::min(chance * 1.2f, 0.85f);
                const float tempo = laenge(waagerecht(ps.bewegt));
                if (tempo > 1.15f * std::max(werte_->spieler.laufTempo, 0.1f)) chance *= 0.65f;
                const bool trifft = zufall_.einheit() < chance;
                Vec3 ende = gewaehltPunkt;
                if (trifft) {
                    schadeSpieler(tk.sentrySchaden * schadenFaktor, s.ort);
                } else {
                    const Vec3 dir = normiert(gewaehltPunkt - muendung);
                    const Vec3 seite = normiert(kreuz(dir, Vec3{0.0f, 1.0f, 0.0f}));
                    const float abw = zufall_.bereich(0.4f, 1.1f) * (zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f);
                    const Vec3 r = normiert(gewaehltPunkt + seite * abw - muendung);
                    const StrahlTreffer w = physik_.strahl(muendung, r, 120.0f);
                    ende = w.getroffen ? w.ort : muendung + r * 120.0f;
                }
                s.muendungsfeuer = 1.0f;
                z_.spuren.push_back({muendung, ende, 0.0f, false});
                melde(EreignisArt::SentrySchuss, muendung);
                ereignisse_.back().richtung = normiert(ende - muendung);
                ereignisse_.back().spieler = -1;
            }
        }
    }

    aktualisiereSentryAggroStatus();
}

float Spiel::strahlTrifftSentry(Vec3 start, Vec3 richtung, float maxEntfernung, int* nummer) const {
    float beste = -1.0f;
    *nummer = -1;
    for (std::size_t i = 0; i < z_.sentries.size(); ++i) {
        const SentryZustand& s = z_.sentries[i];
        const Vec3 mitte = s.ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f};
        const float entlang = skalar(mitte - start, richtung);
        if (entlang < -1.0f || entlang > maxEntfernung + 1.0f || laenge(mitte - (start + richtung * entlang)) > 1.2f) continue;
        const float d = strahlTrifftQuader(start, richtung, sentryLage(s));
        if (d >= 0.0f && d <= maxEntfernung && (beste < 0.0f || d < beste)) {
            beste = d;
            *nummer = static_cast<int>(i);
        }
    }
    return beste;
}

void Spiel::schadeSentry(std::size_t nummer, float schaden, Vec3 ort, Vec3 richtung) {
    if (nummer >= z_.sentries.size() || schaden <= 0.0f) return;
    SentryZustand& s = z_.sentries[nummer];
    const float hcFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerSchadenFaktor : 1.0f;
    s.gesundheit -= schaden * hcFaktor;
    s.trefferBlitz = 1.0f;

    z_.anzeige.trefferMarke = 1.0f;
    z_.anzeige.trefferMarkeKopf = false;
    z_.anzeige.trefferMarkePanzer = true;
    meldeEinschlag(EreignisArt::Einschlag, ort, {}, richtung, 0.8f, 0.0f);

    if (s.gesundheit <= 0.0f) {
        const Vec3 explOrt = s.ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f};
        z_.anzeige.trefferMarkeKill = true;
        z_.explosionen.push_back({explOrt, 2.2f, 0.0f});
        melde(EreignisArt::DrohneExplosion, explOrt, 2.2f);
        ereignisse_.back().wert = -1; // -1 = Sentry-Zerstörung (keine Drohnen-Aggro)
        ereignisse_.back().spieler = -1;
        z_.sentries.erase(z_.sentries.begin() + static_cast<std::ptrdiff_t>(nummer));
        if (nummer < sentryIntern_.size()) {
            sentryIntern_.erase(sentryIntern_.begin() + static_cast<std::ptrdiff_t>(nummer));
        }
        aktualisiereSentryAggroStatus();
    } else {
        z_.anzeige.trefferMarkeKill = false;
    }
}

// ---------------------------------------------------------------------------
// Spieler-Spezialwaffe M2 Flammenwerfer (WaffenKlasse::Flammenwerfer)
// ---------------------------------------------------------------------------

void Spiel::schiesseFlammenwerfer(Vec3 start, Vec3 richtung, float versatz) {
    const WaffenWerte& w = waffe_;
    const float maxWeite = std::max(w.reichweiteMin, 6.0f);
    const float vollWeite = std::clamp(w.reichweiteVoll, 0.5f, maxWeite);
    const StrahlTreffer wand = physik_.strahl(start, richtung, maxWeite);
    const float strahlWeite = wand.getroffen ? wand.entfernung : maxWeite;
    const Vec3 ende = start + richtung * strahlWeite;

    const float brandSek = std::max(16.0f, w.brandSchadenProSekunde);
    const float brandDauer = std::max(3.5f, w.brandDauer);

    // 1. Direkter Hitzeschaden + Nachbrennen auf alle Gegner im Flammenstrahl-Kegel.
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        const SoldatZustand& g = z_.soldaten[i];
        if (!g.lebt) continue;
        const Vec3 brust = g.figur.pos + Vec3{0.0f, 1.05f, 0.0f};
        const Vec3 diff = brust - start;
        const float entlang = skalar(diff, richtung);
        if (entlang < 0.25f || entlang > strahlWeite + 0.55f) continue;
        const float quer = laenge(diff - richtung * entlang);
        const float kegelRadius = 0.45f + 0.065f * entlang;
        if (quer > kegelRadius) continue;

        const float d = std::max(laenge(diff), 0.1f);
        const StrahlTreffer sicht = physik_.strahl(start, diff * (1.0f / d), d);
        if (sicht.getroffen && sicht.entfernung < d - 0.30f) continue;

        float abfall = 1.0f;
        if (d >= maxWeite) abfall = w.schadenMinFaktor;
        else if (d > vollWeite) {
            abfall = mische(1.0f, w.schadenMinFaktor, (d - vollWeite) / std::max(maxWeite - vollWeite, 0.1f));
        }
        const bool gepanzert = g.typ == GegnerTyp::Gepanzerter || g.typ == GegnerTyp::Juggernaut ||
                               g.typ == GegnerTyp::Schildtraeger || g.typ == GegnerTyp::Pyromane ||
                               g.typ == GegnerTyp::KommandantVex;
        const float schutz = gepanzert ? w.schadenGepanzertFaktor : w.schadenUngepanzertFaktor;
        const float schaden = w.schaden * abfall * schutz;
        if (schaden > 0.0f) {
            p_.trefferImSchuss = true;
            schadeSoldat(i, schaden, static_cast<int>(TeilArt::Brust), brust, richtung * (KUGEL_STOSS * 0.25f),
                         TrefferArt::Kugel, false);
            if (z_.soldaten[i].lebt) {
                soldaten_[i].brandRest = std::max(soldaten_[i].brandRest, brandDauer);
                soldaten_[i].brandSchaden = std::max(soldaten_[i].brandSchaden, brandSek);
                soldaten_[i].brandQuelle = quelle_;
                soldaten_[i].brandSpieler = aktiverSpieler_;
                z_.soldaten[i].brennt = soldaten_[i].brandRest;
            }
        }
    }
    // 1b. Hardcore-Koop Friendly Fire: Mitspieler im Flammenstrahl-Kegel erleiden Hitzeschaden.
    if (istFriendlyFireAktiv()) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (p == aktiverSpieler_ || !istSpielerZielbar(p)) continue;
            const Vec3 brust = slots_[static_cast<std::size_t>(p)].spieler.ort + Vec3{0.0f, 1.05f, 0.0f};
            const Vec3 diff = brust - start;
            const float entlang = skalar(diff, richtung);
            if (entlang < 0.25f || entlang > strahlWeite + 0.55f) continue;
            const float quer = laenge(diff - richtung * entlang);
            const float kegelRadius = 0.45f + 0.065f * entlang;
            if (quer > kegelRadius) continue;

            const float d = std::max(laenge(diff), 0.1f);
            const StrahlTreffer sicht = physik_.strahl(start, diff * (1.0f / d), d);
            if (sicht.getroffen && sicht.entfernung < d - 0.30f) continue;

            float abfall = 1.0f;
            if (d >= maxWeite) abfall = w.schadenMinFaktor;
            else if (d > vollWeite) {
                abfall = mische(1.0f, w.schadenMinFaktor, (d - vollWeite) / std::max(maxWeite - vollWeite, 0.1f));
            }
            const float schaden = w.schaden * abfall;
            if (schaden > 0.0f) {
                schadeMitspielerFriendlyFire(p, schaden, start, brust, false);
            }
        }
    }

    // 2. Sentry Guns & rote Fässer im Flammenstrahl erhitzen / beschädigen.
    for (std::size_t si = 0; si < z_.sentries.size();) {
        const Vec3 mitte = z_.sentries[si].ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f};
        const Vec3 diff = mitte - start;
        const float entlang = skalar(diff, richtung);
        if (entlang >= 0.25f && entlang <= strahlWeite + 0.5f &&
            laenge(diff - richtung * entlang) <= 0.50f + 0.06f * entlang) {
            const float d = std::max(laenge(diff), 0.1f);
            const StrahlTreffer sicht = physik_.strahl(start, diff * (1.0f / d), d);
            if (!sicht.getroffen || sicht.entfernung >= d - 0.25f) {
                const std::size_t vorher = z_.sentries.size();
                p_.trefferImSchuss = true;
                schadeSentry(si, w.schaden * w.schadenGepanzertFaktor, mitte, richtung);
                if (z_.sentries.size() < vorher) continue;
            }
        }
        ++si;
    }
    for (std::size_t fi = 0; fi < z_.faesser.size(); ++fi) {
        if (!z_.faesser[fi].steht) continue;
        const Vec3 mitte = z_.faesser[fi].ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f};
        const Vec3 diff = mitte - start;
        const float entlang = skalar(diff, richtung);
        if (entlang >= 0.25f && entlang <= strahlWeite + 0.5f &&
            laenge(diff - richtung * entlang) <= 0.50f + 0.06f * entlang) {
            schadeFass(fi, w.schaden);
        }
    }

    // 3. Brennendes Feuerfeld am Aufprallpunkt (gedrosselt alle ~0,35 s, nutzt bestehendes Feuerfeld-System).
    if (p_.flammenFeldSperre <= 0.0f) {
        p_.flammenFeldSperre = 0.35f;
        Vec3 feldOrt = wand.getroffen ? (ende - richtung * 0.25f) : (start + richtung * std::min(vollWeite * 0.85f, strahlWeite));
        const StrahlTreffer boden = physik_.strahl(feldOrt + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.5f);
        if (boden.getroffen) feldOrt = boden.ort;
        else feldOrt.y = z_.spieler.ort.y;
        const float radius = std::max(w.explosionsRadius, 1.4f);
        erzeugeFeuerfeldMitWerten(feldOrt, static_cast<std::int8_t>(aktiverSpieler_), radius, brandDauer, brandSek);
    }

    // 4. Flammenstrahl-Ereignis (VFX für 3rd-Person/Koop & Spieler-Strahl).
    melde(EreignisArt::PyroFlamme, start + richtung * 0.65f, strahlWeite, versatz);
    ereignisse_.back().richtung = richtung;
    ereignisse_.back().wert = static_cast<int>(WaffenKlasse::Flammenwerfer);
}

} // namespace milly
