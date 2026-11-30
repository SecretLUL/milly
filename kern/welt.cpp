#include "kern/welt.h"

#include "kern/pruefsumme.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/zufall.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace milly {

namespace {

// Startwerte der Probe (M0.5).
constexpr float LAUF_TEMPO = 4.5f;      // Meter pro Sekunde
constexpr float SPRINT_FAKTOR = 1.5f;
constexpr float MAX_NEIGUNG = 1.5f;     // knapp unter senkrecht
constexpr float WUERFEL_DREHUNG = 0.6f; // Bogenmaß pro Sekunde

// Belastungstest: Figuren joggen im Kreis.
constexpr double FIGUR_TEMPO = 2.4;          // Meter pro Sekunde
constexpr double SCHRITT_ZYKLUS_METER = 1.6; // Strecke eines Doppelschritts
constexpr double ZWEI_PI = 2.0 * 3.14159265358979323846;

constexpr std::uint32_t FARBE_BODEN = 0x6F7B62;
constexpr std::uint32_t FARBE_PFOSTEN[4] = {0xC0392B, 0x2E86C1, 0xD4AC0D, 0x27AE60};

Block macheBlock(Vec3 mitte, Vec3 groesse, std::uint32_t farbe, BlockArt art) {
    Block b;
    b.mitte = mitte;
    b.groesse = groesse;
    b.farbe = farbe;
    b.art = art;
    return b;
}

} // namespace

std::optional<Szene> szeneAusName(const std::string& name) {
    if (name == "probe") return Szene::Probe;
    if (name == "belastung") return Szene::Belastung;
    if (name == "spiel") return Szene::Spiel;
    if (name == "schiessstand") return Szene::Schiessstand;
    if (name == "wellen") return Szene::Wellen;
    return std::nullopt;
}

const char* nameVon(Szene szene) {
    switch (szene) {
    case Szene::Probe: return "probe";
    case Szene::Belastung: return "belastung";
    case Szene::Spiel: return "spiel";
    case Szene::Schiessstand: return "schiessstand";
    case Szene::Wellen: return "wellen";
    }
    return "probe";
}

Welt::Welt(Szene szene, std::uint64_t saat, std::shared_ptr<const Werte> werte, const Bau& bau)
    : Welt(szene, saat, std::move(werte), loadoutMit(bau)) {}

Welt::Welt(Szene szene, std::uint64_t saat, std::shared_ptr<const Werte> werte, const Loadout& loadout)
    : szene_(szene), saat_(saat) {
    if (hatSpielregeln(szene_)) {
        if (!werte) throw std::invalid_argument("Diese Szene braucht Werte (Ordner werte).");
        spiel_ = std::make_unique<Spiel>(baueKarte(nameVon(szene_)), std::move(werte), saat_, loadout);
        bloecke_ = spiel_->karte().bloecke;
        zustand_.spiel = spiel_->zustand();
        return;
    }

    // Ebene Bodenfläche, 100 x 100 m. Oberkante genau auf Höhe 0.
    bloecke_.push_back(macheBlock({0.0f, -0.25f, 0.0f}, {BODEN_GROESSE, 0.5f, BODEN_GROESSE}, FARBE_BODEN,
                                  BlockArt::Boden));

    if (szene_ == Szene::Probe) {
        // Vier farbige Pfosten zur Orientierung beim Umsehen.
        const Vec3 orte[4] = {{0.0f, 0.0f, 16.0f}, {-16.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -16.0f}, {16.0f, 0.0f, 0.0f}};
        for (int i = 0; i < 4; ++i) {
            bloecke_.push_back(macheBlock({orte[i].x, 1.5f, orte[i].z}, {0.6f, 3.0f, 0.6f}, FARBE_PFOSTEN[i],
                                          BlockArt::Markierung));
        }
        zustand_.spieler.pos = {0.0f, 0.0f, 0.0f};
    } else {
        // Kamera in Augenhöhe außerhalb des Kreises, Blick über die Figuren zur Mitte.
        zustand_.spieler.pos = {0.0f, 0.0f, -2.0f * BELASTUNG_KREIS_RADIUS};
        zustand_.spieler.gier = 0.0f;
        zustand_.spieler.neigung = -0.03f;

        Zufall zufall(saat_);
        phasenVersatz_.resize(BELASTUNG_FIGUREN);
        for (float& versatz : phasenVersatz_) versatz = zufall.bereich(0.0f, 2.0f * PI);
        zustand_.figuren.resize(BELASTUNG_FIGUREN);
        setzeFiguren();
    }
}

Welt::~Welt() = default;

const Werte* Welt::werte() const {
    return spiel_ ? &spiel_->werte() : nullptr;
}

void Welt::setzeWerte(std::shared_ptr<const Werte> werte) {
    if (spiel_ && werte) {
        spiel_->setzeWerte(std::move(werte));
        zustand_.spiel = spiel_->zustand();
    }
}

void Welt::setzeBau(const Bau& bau) {
    if (!spiel_) return;
    spiel_->setzeBau(bau);
    zustand_.spiel = spiel_->zustand();
}

void Welt::setzeLoadout(const Loadout& loadout) {
    if (!spiel_) return;
    spiel_->setzeLoadout(loadout);
    zustand_.spiel = spiel_->zustand();
}

const Loadout* Welt::loadout() const {
    return spiel_ ? &spiel_->loadout() : nullptr;
}

void Welt::aktualisiereZustand() {
    if (spiel_) zustand_.spiel = spiel_->zustand();
}

void Welt::schrittKoopClientAbschluss(std::vector<Ereignis> ereignisse) {
    ++zustand_.takt;
    if (spiel_) zustand_.spiel = spiel_->zustand();
    ereignisse_ = std::move(ereignisse);
}

const Bau* Welt::bau() const {
    return spiel_ ? &spiel_->bau() : nullptr;
}

const WaffenWerte* Welt::waffe() const {
    return spiel_ ? &spiel_->waffe() : nullptr;
}

bool Welt::schadenszahlen() const {
    return spiel_ && spiel_->karte().schadenszahlen;
}

// Die Figuren hängen nur von der Taktnummer ab, nie von der echten Uhrzeit.
void Welt::setzeFiguren() {
    const double zeit = static_cast<double>(zustand_.takt) * TAKT_DAUER;
    const double winkelTempo = FIGUR_TEMPO / BELASTUNG_KREIS_RADIUS;
    const double phasenTempo = ZWEI_PI * FIGUR_TEMPO / SCHRITT_ZYKLUS_METER;

    for (int i = 0; i < BELASTUNG_FIGUREN; ++i) {
        const double start = ZWEI_PI * i / BELASTUNG_FIGUREN;
        const double winkel = start + winkelTempo * zeit;
        Figur& f = zustand_.figuren[static_cast<std::size_t>(i)];
        f.pos = {static_cast<float>(BELASTUNG_KREIS_RADIUS * std::cos(winkel)), 0.0f,
                 static_cast<float>(BELASTUNG_KREIS_RADIUS * std::sin(winkel))};
        // Laufrichtung = Tangente an den Kreis.
        f.richtung = static_cast<float>(-winkel);
        f.laufPhase = static_cast<float>(phasenVersatz_[static_cast<std::size_t>(i)] + phasenTempo * zeit);
    }
}

void Welt::schrittProbe(const Eingabe& eingabe) {
    Spieler& s = zustand_.spieler;

    // Laufen relativ zur Blickrichtung, nur in der Ebene.
    float vor = 0.0f, seitlich = 0.0f;
    if (eingabe.tasten & TASTE_VOR) vor += 1.0f;
    if (eingabe.tasten & TASTE_ZURUECK) vor -= 1.0f;
    if (eingabe.tasten & TASTE_RECHTS) seitlich += 1.0f;
    if (eingabe.tasten & TASTE_LINKS) seitlich -= 1.0f;

    const float betrag = std::sqrt(vor * vor + seitlich * seitlich);
    if (betrag > 0.0f) {
        float tempo = LAUF_TEMPO;
        if ((eingabe.tasten & TASTE_SPRINTEN) && vor > 0.0f) tempo *= SPRINT_FAKTOR;
        const float strecke = tempo * static_cast<float>(TAKT_DAUER) / betrag;
        const float sg = std::sin(s.gier), cg = std::cos(s.gier);
        // vorn = (sin, 0, cos); rechts = (-cos, 0, sin)
        s.pos.x += (sg * vor - cg * seitlich) * strecke;
        s.pos.z += (cg * vor + sg * seitlich) * strecke;
        const float rand = BODEN_GROESSE * 0.5f - 1.0f;
        s.pos.x = std::clamp(s.pos.x, -rand, rand);
        s.pos.z = std::clamp(s.pos.z, -rand, rand);
    }

    // Testton: einmal automatisch kurz nach dem Start, danach per Taste.
    const bool tasteNeu = (eingabe.tasten & TASTE_TESTTON) && !(tastenVorher_ & TASTE_TESTTON);
    if (tasteNeu || zustand_.takt == 30) {
        ereignisse_.push_back({EreignisArt::Testton, wuerfelMitte()});
    }
}

void Welt::schritt(const Eingabe& eingabe) {
    ereignisse_.clear();
    ++zustand_.takt;

    if (spiel_) {
        spiel_->schritt(eingabe);
        zustand_.spiel = spiel_->zustand();
        ereignisse_ = spiel_->ereignisse();
    } else if (szene_ == Szene::Probe) {
        zustand_.spieler.gier = eingabe.gier;
        zustand_.spieler.neigung = std::clamp(eingabe.neigung, -MAX_NEIGUNG, MAX_NEIGUNG);
        schrittProbe(eingabe);
        zustand_.wuerfelWinkel =
            static_cast<float>(static_cast<double>(zustand_.takt) * TAKT_DAUER * WUERFEL_DREHUNG);
    } else {
        setzeFiguren();
    }
    tastenVorher_ = eingabe.tasten;
}

std::uint64_t Welt::pruefsumme() const {
    // FNV-1a über alle Zahlen des Zustands.
    Fnv1a fnv;
    auto mische64 = [&fnv](const void* daten, std::size_t bytes) { fnv.bytes(daten, bytes); };
    auto zahl = [&](float wert) { mische64(&wert, sizeof wert); };

    mische64(&zustand_.takt, sizeof zustand_.takt);
    zahl(zustand_.spieler.pos.x);
    zahl(zustand_.spieler.pos.y);
    zahl(zustand_.spieler.pos.z);
    zahl(zustand_.spieler.gier);
    zahl(zustand_.spieler.neigung);
    zahl(zustand_.wuerfelWinkel);
    for (const Figur& f : zustand_.figuren) {
        zahl(f.pos.x);
        zahl(f.pos.y);
        zahl(f.pos.z);
        zahl(f.richtung);
        zahl(f.laufPhase);
    }
    if (spiel_) {
        const std::uint64_t spiel = spiel_->pruefsumme();
        mische64(&spiel, sizeof spiel);
    }
    return fnv.h;
}

WeltZustand mische(const WeltZustand& a, const WeltZustand& b, float t) {
    if (t >= 1.0f) return b; // exakt der neue Takt, ohne Rundungsreste
    if (t <= 0.0f) return a;
    WeltZustand z;
    z.takt = b.takt;
    z.spieler.pos = mische(a.spieler.pos, b.spieler.pos, t);
    z.spieler.gier = mische(a.spieler.gier, b.spieler.gier, t);
    z.spieler.neigung = mische(a.spieler.neigung, b.spieler.neigung, t);
    z.wuerfelWinkel = mische(a.wuerfelWinkel, b.wuerfelWinkel, t);
    const std::size_t anzahl = std::min(a.figuren.size(), b.figuren.size());
    z.figuren.resize(anzahl);
    for (std::size_t i = 0; i < anzahl; ++i) z.figuren[i] = mische(a.figuren[i], b.figuren[i], t);
    z.spiel = mische(a.spiel, b.spiel, t);
    return z;
}

} // namespace milly
