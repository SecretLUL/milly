// Tests für das Spieler-Profil (30.11.2026): Katalog in progress.toml ([profil.<id>]), Freischaltung aus
// Level, Statistik und den neuen Zählern (Boss-Siege, Hardcore-Welle, Wiederbelebungen), die gespeicherte
// Auswahl („Aussehen“) und die Marke „NEU“.
// Die Tests prüfen bewusst kaum feste Schwellen, damit Feintunen in config\ sie nicht rot macht.
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace milly;
using namespace testhilfe;

namespace {

Karte offeneKarte() {
    Karte k = baueLeereKarte();
    k.wellen = true;
    k.eingaenge = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return k;
}

// Erstes Teil im Katalog mit dieser Bedingung (nullptr, wenn es nach dem Feintunen keins mehr gibt).
const ProfilTeilWerte* erstesMit(const Werte& w, ProfilBedingung bedingung) {
    for (const ProfilTeilWerte& p : w.fortschritt.profilTeile) {
        if (p.bedingung == bedingung) return &p;
    }
    return nullptr;
}

int xpFuerSpielerlevel(const Werte& w, int level) {
    return level <= 1 ? 0 : w.fortschritt.spielerXp[static_cast<std::size_t>(level - 2)];
}

// Bringt den Spielstand genau auf das Ziel dieser Bedingung (oder mit abzug > 0 knapp darunter).
void erfuelle(Fortschritt& f, const Werte& w, const ProfilTeilWerte& p, int abzug = 0) {
    const int ziel = std::max(p.anzahl - abzug, 0);
    switch (p.bedingung) {
    case ProfilBedingung::Frei: break;
    case ProfilBedingung::Spielerlevel: f.spielerXp = xpFuerSpielerlevel(w, ziel); break;
    case ProfilBedingung::Kills: f.statistik.kills = ziel; break;
    case ProfilBedingung::Kopfschuesse: f.statistik.kopfschuesse = ziel; break;
    case ProfilBedingung::BesteWelle: f.statistik.besteWelle = ziel; break;
    case ProfilBedingung::Runden: f.statistik.runden = ziel; break;
    case ProfilBedingung::SpielzeitStunden: f.statistik.spielzeit = 3600.0 * ziel; break;
    case ProfilBedingung::Medaille: f.statistik.medaillen[static_cast<std::size_t>(p.medaille)] = ziel; break;
    case ProfilBedingung::BossSieg: f.statistik.bossSiege[static_cast<std::size_t>(p.gegner)] = ziel; break;
    case ProfilBedingung::WellenBossSiege:
        f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::Pyromane)] = ziel;
        break;
    case ProfilBedingung::HardcoreWelle: f.statistik.besteHardcoreWelle = ziel; break;
    case ProfilBedingung::Wiederbelebungen: f.statistik.wiederbelebungen = ziel; break;
    }
}

// Tötet diesen Gegner mit dem Messer von hinten (solo) und sammelt dabei alle Fortschritts-Ereignisse ein.
std::vector<FortschrittsEreignis> toeteMitMesser(Spiel& spiel, const Werte& werte, int idx) {
    std::vector<FortschrittsEreignis> alle;
    auto sammle = [&] {
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) alle.push_back(fe);
    };
    const std::size_t i = static_cast<std::size_t>(idx);
    for (int versuch = 0; versuch < 6 && spiel.zustand().soldaten[i].lebt; ++versuch) {
        spiel.zustandVeraenderbar().soldaten[i].gesundheit = 1.0f;
        const float r = spiel.zustand().soldaten[i].figur.richtung;
        const Vec3 hinter = spiel.zustand().soldaten[i].figur.pos - Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
        spiel.versetzeSpieler(hinter, r);
        spiel.schritt({0, r, 0.0f});
        sammle();
        spiel.schritt({TASTE_MESSER, r, 0.0f});
        sammle();
        for (int t = 0; t < sekunden(werte.messer.dauer) + 3; ++t) {
            spiel.schritt({0, r, 0.0f});
            sammle();
        }
    }
    return alle;
}

int zaehleArt(const std::vector<FortschrittsEreignis>& liste, FortschrittsEreignis::Art art) {
    return static_cast<int>(std::count_if(liste.begin(), liste.end(), [&](const FortschrittsEreignis& e) { return e.art == art; }));
}

} // namespace

// ---------------------------------------------------------------------------
// Katalog
// ---------------------------------------------------------------------------

TEST_CASE("Profil-Katalog: progress.toml hat Skins, Accessoires, Bilder und Banner mit eindeutigen Nummern") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    const std::vector<ProfilTeilWerte>& teile = w.fortschritt.profilTeile;
    REQUIRE_FALSE(teile.empty());

    std::array<int, PROFIL_ARTEN> jeArt{};
    std::array<int, PROFIL_SLOTS> jeSlot{};
    std::set<std::string> ids;
    std::set<std::pair<int, int>> nummern;
    for (const ProfilTeilWerte& p : teile) {
        CAPTURE(p.id);
        ++jeArt[static_cast<std::size_t>(p.art)];
        if (p.art == ProfilArt::Accessoire) ++jeSlot[static_cast<std::size_t>(p.slot)];
        CHECK(ids.insert(p.id).second);
        CHECK(nummern.insert({static_cast<int>(p.art), p.nr}).second);
        CHECK(p.nr >= 1);
        CHECK(p.nr <= 255);
        CHECK_FALSE(p.name.empty());
        // Hin und zurück über Kennung und Nummer.
        CHECK(findeProfilTeil(w, p.id) == &p);
        CHECK(findeProfilTeilNr(w, p.art, p.nr) == &p);
        if (p.bedingung != ProfilBedingung::Frei) CHECK(p.anzahl >= 1);
        if (p.art == ProfilArt::Bild) CHECK(p.symbol.empty() != p.datei.empty());
        if (p.art == ProfilArt::Skin) CHECK(p.palette.size() == 11);
        if (p.ersetztHelm) CHECK((p.art == ProfilArt::Accessoire && p.slot == ProfilSlot::Kopf));
    }
    // Von jeder Art gibt es etwas, und in jedem Accessoire-Platz steckt mindestens ein Teil.
    for (int a = 0; a < PROFIL_ARTEN; ++a) {
        CAPTURE(a);
        CHECK(jeArt[static_cast<std::size_t>(a)] >= 3);
    }
    for (int s = 0; s < PROFIL_SLOTS; ++s) {
        CAPTURE(s);
        CHECK(jeSlot[static_cast<std::size_t>(s)] >= 1);
    }
    // Die leere Kennung ist das Standard-Teil: kein Katalog-Eintrag, aber immer frei.
    CHECK(findeProfilTeil(w, "") == nullptr);
    CHECK(findeProfilTeilNr(w, ProfilArt::Skin, 0) == nullptr);
    CHECK(profilTeilFrei(w, Fortschritt{}, ""));
    // Kennungen der Aufzählungen hin und zurück.
    for (int a = 0; a < PROFIL_ARTEN; ++a) {
        CHECK(profilArtAusKennung(profilArtKennung(static_cast<ProfilArt>(a))) == static_cast<ProfilArt>(a));
    }
    for (int b = 0; b < PROFIL_BEDINGUNGEN; ++b) {
        const ProfilBedingung bed = static_cast<ProfilBedingung>(b);
        CHECK(profilBedingungAusKennung(profilBedingungKennung(bed)) == bed);
    }
    int bosse = 0;
    for (int g = 0; g < GEGNER_TYPEN; ++g) {
        const char* k = bossKennung(g);
        CHECK((k != nullptr) == istBossGegner(static_cast<GegnerTyp>(g)));
        if (k) {
            CHECK(bossAusKennung(k) == g);
            ++bosse;
        }
    }
    CHECK(bosse == 5);
    CHECK(bossAusKennung("soldier") == -1);
}

TEST_CASE("Profil-Katalog: Fehler in [profil] werden beim Laden abgewiesen, ohne [profil] gibt es nur das Standard-Aussehen") {
    const std::string sp = liesDatei("player.toml"), wa = liesDatei("weapons.toml"), ge = liesDatei("enemies.toml");
    const std::string at = liesDatei("attachments.toml"), we = liesDatei("waves.toml"), pe = liesDatei("perks.toml");
    const std::string fo = liesDatei("progress.toml");
    auto lade = [&](const std::string& fortschritt, std::string* fehler) {
        return ladeWerteAusText(sp, wa, ge, at, fehler, &we, &pe, &fortschritt);
    };
    std::string fehler;
    REQUIRE_MESSAGE(lade(fo, &fehler).has_value(), fehler);

    const char* const SCHLECHT[] = {
        "[profile.test_a]\ntype = \"hut\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                        // Art unbekannt
        "[profile.test_a]\ntype = \"banner\"\nname = \"X\"\ncondition = \"free\"\n",                               // nr fehlt
        "[profile.test_a]\ntype = \"banner\"\norder = 1\nname = \"X\"\ncondition = \"free\"\n",                       // nr doppelt
        "[profile.test_a]\ntype = \"banner\"\norder = 200\ncondition = \"free\"\n",                                   // name fehlt
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"kills\"\n",                    // anzahl fehlt
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"zauberei\"\n",                 // Bedingung unbekannt
        "[profile.test_a]\ntype = \"accessory\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                 // slot fehlt
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nslot = \"head\"\n",    // slot nur bei Accessoires
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\npattern = \"nix\"\n",   // Muster unbekannt
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"boss_kill\"\ncount = 1\nenemy = \"soldier\"\n", // kein Boss
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"medal\"\ncount = 1\n",     // Medaille fehlt
        "[profile.test_a]\ntype = \"picture\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                       // weder Symbol noch Datei
        "[profile.test_a]\ntype = \"picture\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nicon = \"xp\"\ncolor = \"red\"\n", // Farbe unlesbar
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nunsinn = 1\n",         // unbekannter Name
        "[profile.Test-A]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\n",                     // Kennung mit falschen Zeichen
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nreplaces_helmet = true\n", // nur Kopf-Accessoires
    };
    for (const char* zusatz : SCHLECHT) {
        CAPTURE(zusatz);
        fehler.clear();
        CHECK_FALSE(lade(fo + "\n" + zusatz, &fehler).has_value());
        CHECK(fehler.find("profile") != std::string::npos);
    }
    // Ein gültiges zusätzliches Teil wird übernommen.
    fehler.clear();
    const auto mehr = lade(fo + "\n[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"Test\"\ncondition = \"kills\"\ncount = 7\n", &fehler);
    REQUIRE_MESSAGE(mehr.has_value(), fehler);
    const ProfilTeilWerte* neu = findeProfilTeil(*mehr, "test_a");
    REQUIRE(neu != nullptr);
    CHECK(neu->anzahl == 7);
    CHECK(findeProfilTeilNr(*mehr, ProfilArt::Banner, 200) == neu);

    // Ohne progress.toml: kein Katalog, das Standard-Aussehen bleibt frei, jede Auswahl fällt weg.
    fehler.clear();
    const auto ohne = ladeWerteAusText(sp, wa, ge, at, &fehler, &we, &pe, nullptr);
    REQUIRE_MESSAGE(ohne.has_value(), fehler);
    CHECK(ohne->fortschritt.profilTeile.empty());
    CHECK(profilTeilFrei(*ohne, Fortschritt{}, ""));
    Aussehen wunsch;
    wunsch.skin = "skin_desert";
    CHECK(wirksamesAussehen(wunsch, *ohne, nullptr).leer());
}

TEST_CASE("Profil-Katalog: gleich viele weibliche wie männliche Skins, mindestens einer in Rosa; figur und haar werden geprüft") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    // Rosa: kräftiges Rot, deutlich Blau, wenig Grün (z. B. #FF6FB5) – bewusst eine Eigenschaft der Farbe, kein Name.
    auto istRosa = [](std::uint32_t rgb) {
        const int r = static_cast<int>((rgb >> 16) & 0xFF), g = static_cast<int>((rgb >> 8) & 0xFF), b = static_cast<int>(rgb & 0xFF);
        return r >= 200 && b >= 120 && r > b && b > g && r - g >= 60 && 4 * g <= 3 * r;
    };
    int maennlich = 1; // der Standard-Skin „Spezialeinheit“ steht nicht im Katalog und zählt mit
    int weiblich = 0, rosa = 0;
    for (const ProfilTeilWerte& p : w.fortschritt.profilTeile) {
        CAPTURE(p.id);
        if (p.art != ProfilArt::Skin) {
            CHECK_FALSE(p.weiblich); // die Figur gehört zum Skin
            continue;
        }
        if (!p.weiblich) {
            ++maennlich;
            continue;
        }
        ++weiblich;
        // Als Rosa gilt ein Skin, dessen Akzent und mehr als die Hälfte seiner Farben rosa sind.
        const auto rosaTeile = std::count_if(p.palette.begin(), p.palette.end(), istRosa);
        if (istRosa(p.farbe) && 2 * static_cast<std::size_t>(rosaTeile) > p.palette.size()) ++rosa;
    }
    CHECK(weiblich >= 1);
    CHECK(weiblich == maennlich);
    CHECK(rosa >= 1);

    // Das Merkmal im Katalog: nur bei Skins, nur bekannte Werte; haar nur bei weiblichen Skins.
    const std::string sp = liesDatei("player.toml"), wa = liesDatei("weapons.toml"), ge = liesDatei("enemies.toml");
    const std::string at = liesDatei("attachments.toml"), we = liesDatei("waves.toml"), pe = liesDatei("perks.toml");
    const std::string fo = liesDatei("progress.toml");
    auto lade = [&](const std::string& fortschritt, std::string* fehler) {
        return ladeWerteAusText(sp, wa, ge, at, fehler, &we, &pe, &fortschritt);
    };
    const char* const SCHLECHT[] = {
        "[profile.test_a]\ntype = \"banner\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nbody = \"female\"\n",       // nur bei Skins
        "[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nbody = \"giant\"\n",            // Figur unbekannt
        "[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nhair = \"#FF00FF\"\n",           // haar ohne weiblich
        "[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"X\"\ncondition = \"free\"\nbody = \"female\"\nhair = \"purple\"\n", // Farbe unlesbar
    };
    std::string fehler;
    for (const char* zusatz : SCHLECHT) {
        CAPTURE(zusatz);
        fehler.clear();
        CHECK_FALSE(lade(fo + "\n" + zusatz, &fehler).has_value());
        CHECK(fehler.find("profile") != std::string::npos);
    }
    fehler.clear();
    const auto mehr = lade(fo + "\n[profile.test_a]\ntype = \"skin\"\norder = 200\nname = \"Test\"\ncondition = \"free\"\nbody = \"female\"\n"
                                "hair = \"#12AB34\"\n[profile.test_b]\ntype = \"skin\"\norder = 201\nname = \"Test2\"\ncondition = \"free\"\n"
                                "body = \"male\"\n",
                           &fehler);
    REQUIRE_MESSAGE(mehr.has_value(), fehler);
    const ProfilTeilWerte* frau = findeProfilTeil(*mehr, "test_a");
    const ProfilTeilWerte* mann = findeProfilTeil(*mehr, "test_b");
    REQUIRE(frau != nullptr);
    REQUIRE(mann != nullptr);
    CHECK(frau->weiblich);
    CHECK(frau->haar == 0x12AB34u);
    CHECK_FALSE(mann->weiblich);
}

// ---------------------------------------------------------------------------
// Freischaltung
// ---------------------------------------------------------------------------

TEST_CASE("Profil-Freischaltung: jede Bedingung sperrt knapp darunter und ist am Ziel frei (rückwirkend aus dem Spielstand)") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    int geprueft = 0;
    for (const ProfilTeilWerte& p : w.fortschritt.profilTeile) {
        CAPTURE(p.id);
        if (p.bedingung == ProfilBedingung::Frei) {
            CHECK(profilTeilFrei(w, Fortschritt{}, p.id));
            CHECK(profilSperrGrund(w, Fortschritt{}, p.id).empty());
            continue;
        }
        if (p.bedingung == ProfilBedingung::Spielerlevel && p.anzahl > hoechstesSpielerLevel(w.fortschritt)) continue;
        // Frischer Spielstand: gesperrt, mit lesbarem Grund und Fortschritt 0 von Ziel.
        const Fortschritt frisch;
        const ProfilSperre s0 = profilTeilStand(w, frisch, p.id);
        if (!(p.bedingung == ProfilBedingung::Spielerlevel && p.anzahl <= 1)) {
            CHECK_FALSE(s0.frei);
            CHECK(s0.ziel == p.anzahl);
            CHECK_FALSE(profilSperrGrund(w, frisch, p.id).empty());
            CHECK(profilSperrGrund(w, frisch, p.id).find(" / " + std::to_string(p.anzahl)) != std::string::npos);
        }
        // Knapp darunter: noch gesperrt.
        Fortschritt fast;
        erfuelle(fast, w, p, 1);
        if (p.bedingung == ProfilBedingung::Spielerlevel) fast.spielerXp = std::max(xpFuerSpielerlevel(w, p.anzahl) - 1, 0);
        CHECK_FALSE(profilTeilFrei(w, fast, p.id));
        // Genau am Ziel: frei – allein aus dem (alten) Spielstand, ohne dass etwas gebucht wurde.
        Fortschritt da;
        erfuelle(da, w, p);
        const ProfilSperre s1 = profilTeilStand(w, da, p.id);
        CHECK(s1.frei);
        CHECK(s1.stand == s1.ziel);
        CHECK(profilSperrGrund(w, da, p.id).empty());
        // Der Stand übersteht Speichern und Laden (auch die neuen Zähler).
        Fortschritt zurueck;
        std::string fehler;
        REQUIRE_MESSAGE(fortschrittAusText(alsText(da), &zurueck, &fehler), fehler);
        CHECK(profilTeilFrei(w, zurueck, p.id));
        ++geprueft;
    }
    CHECK(geprueft >= 20);
    // Unbekannte Teile sind nie frei.
    CHECK_FALSE(profilTeilFrei(w, Fortschritt{}, "gibts_nicht"));
    CHECK_FALSE(profilSperrGrund(w, Fortschritt{}, "gibts_nicht").empty());
    // Die Wellen-Boss-Summe zählt die vier Wellen-Bosse, aber nicht VEX.
    if (const ProfilTeilWerte* wb = erstesMit(w, ProfilBedingung::WellenBossSiege)) {
        Fortschritt f;
        f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::KommandantVex)] = wb->anzahl + 5;
        CHECK_FALSE(profilTeilFrei(w, f, wb->id));
        f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::Juggernaut)] = wb->anzahl - 1;
        CHECK_FALSE(profilTeilFrei(w, f, wb->id));
        f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::Techniker)] = 1;
        CHECK(profilTeilFrei(w, f, wb->id));
    }
}

TEST_CASE("Profil-Zähler: Boss-Sieg, Hardcore-Welle und Wiederbelebung werden gebucht, gespeichert und alte Spielstände bleiben lesbar") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    Fortschritt f;
    const std::string leerText = alsText(f);
    // Ein Spielstand ohne die neuen Zähler sieht genauso aus wie vor der Einführung (keine neuen Schlüssel).
    CHECK(leerText.find("boss_siege") == std::string::npos);
    CHECK(leerText.find("beste_hardcore_welle") == std::string::npos);
    CHECK(leerText.find("revives") == std::string::npos);

    FortschrittsEreignis boss;
    boss.art = FortschrittsEreignis::Art::BossSieg;
    boss.gegner = GegnerTyp::KommandantVex;
    boss.spieler = -1;
    const int xpVorher = f.spielerXp;
    bucheEreignis(f, w, boss);
    bucheEreignis(f, w, boss);
    boss.gegner = GegnerTyp::Phantom;
    bucheEreignis(f, w, boss);
    boss.gegner = GegnerTyp::Soldat; // kein Boss: zählt nicht
    bucheEreignis(f, w, boss);
    CHECK(f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::KommandantVex)] == 2);
    CHECK(f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::Phantom)] == 1);
    CHECK(f.statistik.bossSiege[static_cast<std::size_t>(GegnerTyp::Soldat)] == 0);
    CHECK(f.spielerXp == xpVorher); // ohne XP
    CHECK(f.statistik.kills == 0);  // und kein Kill

    FortschrittsEreignis welle;
    welle.art = FortschrittsEreignis::Art::Welle;
    welle.welle = 7;
    bucheEreignis(f, w, welle);
    CHECK(f.statistik.besteWelle == 7);
    CHECK(f.statistik.besteHardcoreWelle == 0); // normale Welle zählt nicht als Hardcore
    welle.hardcore = true;
    welle.welle = 4;
    bucheEreignis(f, w, welle);
    CHECK(f.statistik.besteHardcoreWelle == 4);
    CHECK(f.statistik.besteWelle == 7);

    FortschrittsEreignis heb;
    heb.art = FortschrittsEreignis::Art::Wiederbelebung;
    for (int i = 0; i < 3; ++i) bucheEreignis(f, w, heb);
    CHECK(f.statistik.wiederbelebungen == 3);

    Fortschritt zurueck;
    std::string fehler;
    REQUIRE_MESSAGE(fortschrittAusText(alsText(f), &zurueck, &fehler), fehler);
    CHECK(alsText(zurueck) == alsText(f));
    CHECK(zurueck.statistik.bossSiege == f.statistik.bossSiege);
    CHECK(zurueck.statistik.besteHardcoreWelle == 4);
    CHECK(zurueck.statistik.wiederbelebungen == 3);

    // Alter Spielstand (ohne die Zähler): lädt, die Zähler beginnen bei 0.
    Fortschritt alt;
    REQUIRE_MESSAGE(fortschrittAusText(leerText, &alt, &fehler), fehler);
    for (const int n : alt.statistik.bossSiege) CHECK(n == 0);
    CHECK(alt.statistik.besteHardcoreWelle == 0);
    CHECK(alt.statistik.wiederbelebungen == 0);
}

TEST_CASE("Profil-NEU: frisch Freigeschaltetes bekommt die Marke und eine Meldung, schon Erreichtes nicht") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    const ProfilTeilWerte* p = erstesMit(w, ProfilBedingung::Kills);
    REQUIRE(p != nullptr);
    FortschrittsEreignis kill;
    kill.art = FortschrittsEreignis::Art::Kill;
    kill.quelle = KillQuelle::Messer;
    kill.xp = 0;

    Fortschritt f;
    f.statistik.kills = p->anzahl - 2;
    auto m1 = bucheEreignis(f, w, kill); // noch einer zu wenig
    CHECK_FALSE(istNeu(f, neuSchluesselProfil(p->id)));
    CHECK(std::none_of(m1.begin(), m1.end(), [](const FortschrittsMeldung& m) { return m.art == FortschrittsMeldung::Art::Profil; }));
    auto m2 = bucheEreignis(f, w, kill); // jetzt am Ziel
    CHECK(profilTeilFrei(w, f, p->id));
    CHECK(istNeu(f, neuSchluesselProfil(p->id)));
    const auto meldung = std::find_if(m2.begin(), m2.end(), [](const FortschrittsMeldung& m) { return m.art == FortschrittsMeldung::Art::Profil; });
    REQUIRE(meldung != m2.end());
    CHECK(meldung->text.find(p->name) != std::string::npos);
    auto m3 = bucheEreignis(f, w, kill); // nicht noch einmal
    CHECK(std::none_of(m3.begin(), m3.end(), [](const FortschrittsMeldung& m) { return m.art == FortschrittsMeldung::Art::Profil; }));
    CHECK(std::count(f.neu.begin(), f.neu.end(), neuSchluesselProfil(p->id)) == 1);
    CHECK(nimmNeu(f, neuSchluesselProfil(p->id)));
    CHECK_FALSE(istNeu(f, neuSchluesselProfil(p->id)));

    // Was beim Laden schon erreicht war, gilt nicht als neu.
    Fortschritt alt;
    alt.statistik.kills = p->anzahl + 100;
    bucheEreignis(alt, w, kill);
    CHECK_FALSE(istNeu(alt, neuSchluesselProfil(p->id)));

    // Rundenende: Runden-Bedingungen setzen die Marke ebenfalls (ohne Meldung).
    if (const ProfilTeilWerte* r = erstesMit(w, ProfilBedingung::Runden)) {
        Fortschritt g;
        g.statistik.runden = r->anzahl - 1;
        bucheRundenEnde(g, w, 1, 10.0f, AnzeigeZustand{});
        CHECK(g.statistik.runden == r->anzahl);
        CHECK(istNeu(g, neuSchluesselProfil(r->id)));
    }
}

// ---------------------------------------------------------------------------
// Auswahl („Aussehen“)
// ---------------------------------------------------------------------------

TEST_CASE("Profil-Aussehen: Text hin und zurück, in builds.toml gespeichert, alte Dateien bleiben lesbar") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    Aussehen a;
    CHECK(a.leer());
    CHECK(alsText(a) == "-");
    CHECK(aussehenAusText("-").leer());
    CHECK(aussehenAusText("").leer());
    a.skin = "skin_desert";
    a.kopf = "head_bear_ears";
    a.gesicht = "face_sunglasses";
    a.ruecken = "back_teddy";
    a.bild = "picture_vex";
    a.banner = "banner_gold";
    CHECK_FALSE(a.leer());
    CHECK(aussehenAusText(alsText(a)) == a);
    CHECK(alsText(a).find(' ') == std::string::npos);
    // Unlesbares, unbekannte Namen und Kennungen mit fremden Zeichen fallen weg.
    const Aussehen wirr = aussehenAusText("skin=skin_forest,quatsch=1,head=Böse\"Zeichen,picture,banner=banner_gold#x,back=back_teddy");
    CHECK(wirr.skin == "skin_forest");
    CHECK(wirr.kopf.empty());
    CHECK(wirr.bild.empty());
    CHECK(wirr.banner.empty());
    CHECK(wirr.ruecken == "back_teddy");

    // In builds.toml: eine eigene Zeile, die Loadouts bleiben unberührt.
    BauSpeicher speicher;
    speicher.aktuell.primaer = WaffenKlasse::Mp;
    const std::string ohneAussehen = alsText(speicher);
    CHECK(ohneAussehen.find("appearance") == std::string::npos); // Standard-Aussehen: Datei wie vor der Einführung
    speicher.aussehen = a;
    const std::string mitAussehen = alsText(speicher);
    CHECK(mitAussehen.find("appearance = \"") != std::string::npos);
    const BauSpeicher gelesen = bauSpeicherAusText(mitAussehen, w);
    CHECK(gelesen.aussehen == a);
    CHECK(gelesen.aktuell == speicher.aktuell);
    // Alte Datei ohne die Zeile: Standard-Aussehen.
    CHECK(bauSpeicherAusText(ohneAussehen, w).aussehen.leer());
    CHECK(bauSpeicherAusText(ohneAussehen, w).aktuell == speicher.aktuell);
}

TEST_CASE("Profil-Aussehen: wirksamesAussehen entfernt Gesperrtes, Unbekanntes und falsch Einsortiertes") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;
    const ProfilTeilWerte* freiesBild = nullptr;
    const ProfilTeilWerte* gesperrterSkin = nullptr;
    const ProfilTeilWerte* gesicht = nullptr;
    for (const ProfilTeilWerte& p : w.fortschritt.profilTeile) {
        if (!freiesBild && p.art == ProfilArt::Bild && p.bedingung == ProfilBedingung::Frei) freiesBild = &p;
        if (!gesperrterSkin && p.art == ProfilArt::Skin && p.bedingung != ProfilBedingung::Frei) gesperrterSkin = &p;
        if (!gesicht && p.art == ProfilArt::Accessoire && p.slot == ProfilSlot::Gesicht) gesicht = &p;
    }
    REQUIRE(freiesBild != nullptr);
    REQUIRE(gesperrterSkin != nullptr);
    REQUIRE(gesicht != nullptr);

    Aussehen wunsch;
    wunsch.skin = gesperrterSkin->id;
    wunsch.kopf = gesicht->id;      // falscher Platz
    wunsch.gesicht = gesicht->id;   // richtiger Platz, aber (frischer Spielstand) evtl. gesperrt
    wunsch.ruecken = "gibts_nicht"; // unbekannt
    wunsch.bild = freiesBild->id;
    wunsch.banner = freiesBild->id; // ein Bild ist kein Banner

    // Sandkasten / „alles frei“ (kein Spielstand): nur Unbekanntes und falsch Einsortiertes fällt weg.
    const Aussehen offen = wirksamesAussehen(wunsch, w, nullptr);
    CHECK(offen.skin == gesperrterSkin->id);
    CHECK(offen.kopf.empty());
    CHECK(offen.gesicht == gesicht->id);
    CHECK(offen.ruecken.empty());
    CHECK(offen.bild == freiesBild->id);
    CHECK(offen.banner.empty());

    // Mit frischem Spielstand: Gesperrtes fällt zusätzlich weg, Freies bleibt.
    const Fortschritt frisch;
    const Aussehen streng = wirksamesAussehen(wunsch, w, &frisch);
    CHECK(streng.skin.empty());
    CHECK(streng.bild == freiesBild->id);
    CHECK(streng.gesicht == (profilTeilFrei(w, frisch, gesicht->id) ? gesicht->id : std::string()));

    // Nach dem Freischalten bleibt der Skin.
    Fortschritt weit;
    erfuelle(weit, w, *gesperrterSkin);
    CHECK(wirksamesAussehen(wunsch, w, &weit).skin == gesperrterSkin->id);
    // Zweimal angewandt ändert nichts mehr.
    CHECK(wirksamesAussehen(streng, w, &frisch) == streng);
}

// ---------------------------------------------------------------------------
// Netz (Protokoll v15)
// ---------------------------------------------------------------------------

TEST_CASE("Profil-Netz v15: Aussehen im Hallo, im LobbyZustand und als AussehenUpdate; abgeschnittene Pakete werden abgelehnt") {
    const auto wertePtr = ladeTestWerte();
    const Werte& w = *wertePtr;

    // Kennungen <-> Nummern: jedes Katalog-Teil kommt genau so zurück; unbekannte Nummern werden zum Standard.
    for (const ProfilTeilWerte& p : w.fortschritt.profilTeile) {
        CAPTURE(p.id);
        Aussehen a;
        if (p.art == ProfilArt::Skin) a.skin = p.id;
        else if (p.art == ProfilArt::Bild) a.bild = p.id;
        else if (p.art == ProfilArt::Banner) a.banner = p.id;
        else if (p.slot == ProfilSlot::Kopf) a.kopf = p.id;
        else if (p.slot == ProfilSlot::Gesicht) a.gesicht = p.id;
        else a.ruecken = p.id;
        const AussehenNetz n = aussehenZuNetz(w, a, 17);
        CHECK(n.level == 17);
        CHECK(aussehenAusNetz(w, n) == a);
    }
    AussehenNetz unsinn;
    unsinn.skin = unsinn.kopf = unsinn.gesicht = unsinn.ruecken = unsinn.bild = unsinn.banner = 250;
    CHECK(aussehenAusNetz(w, unsinn).leer());
    CHECK(aussehenZuNetz(w, Aussehen{}, 300).level == 255);
    // Ein Kopf-Accessoire im Gesichts-Platz kommt nicht durch.
    const ProfilTeilWerte* kopfTeil = nullptr;
    for (const ProfilTeilWerte& p : w.fortschritt.profilTeile) {
        if (!kopfTeil && p.art == ProfilArt::Accessoire && p.slot == ProfilSlot::Kopf) kopfTeil = &p;
    }
    REQUIRE(kopfTeil != nullptr);
    AussehenNetz falsch;
    falsch.gesicht = static_cast<std::uint8_t>(kopfTeil->nr);
    CHECK(aussehenAusNetz(w, falsch).gesicht.empty());

    const AussehenNetz muster{12, 3, 4, 9, 11, 15, 7};

    // Hallo mit Aussehen-Block.
    PaketHallo h;
    h.name = "Ammar";
    h.loadoutText = "primary=assault_rifle";
    h.ticket = std::string(64, 'a');
    h.hatAussehen = true;
    h.aussehen = muster;
    const auto bh = packeHallo(h);
    PaketHallo h2;
    REQUIRE(entpackeHallo(bh.data(), bh.size(), h2));
    CHECK(h2.hatAussehen);
    CHECK(h2.aussehen == muster);
    CHECK(h2.ticket == h.ticket);
    // Abgeschnittener Block (3 von 7 Bytes): abgelehnt.
    CHECK_FALSE(entpackeHallo(bh.data(), bh.size() - 4, h2));
    // Hallo ohne Block (so schickt es ein älterer Client): lesbar, damit er die Meldung „Falsche Spielversion“ bekommt.
    h.hatAussehen = false;
    const auto bhAlt = packeHallo(h);
    CHECK(bhAlt.size() + 7 == bh.size());
    REQUIRE(entpackeHallo(bhAlt.data(), bhAlt.size(), h2));
    CHECK_FALSE(h2.hatAussehen);
    CHECK(h2.aussehen == AussehenNetz{});

    // LobbyZustand mit 10 Spielern und lauter verschiedenen Werten.
    PaketLobbyZustand lz;
    lz.raumCode = "ABCD";
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        LobbySpielerInfo& s = lz.spieler[static_cast<std::size_t>(p)];
        s.belegt = true;
        s.name = "Spieler" + std::to_string(p);
        s.loadoutText = "primary=mp";
        const std::uint8_t b = static_cast<std::uint8_t>(10 * p);
        s.aussehen = AussehenNetz{static_cast<std::uint8_t>(b + 1), static_cast<std::uint8_t>(b + 2), static_cast<std::uint8_t>(b + 3),
                                  static_cast<std::uint8_t>(b + 4), static_cast<std::uint8_t>(b + 5), static_cast<std::uint8_t>(b + 6),
                                  static_cast<std::uint8_t>(b + 7)};
    }
    const auto bl = packeLobbyZustand(lz);
    PaketLobbyZustand lz2;
    REQUIRE(entpackeLobbyZustand(bl.data(), bl.size(), lz2));
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        CAPTURE(p);
        CHECK(lz2.spieler[static_cast<std::size_t>(p)].aussehen == lz.spieler[static_cast<std::size_t>(p)].aussehen);
        CHECK(lz2.spieler[static_cast<std::size_t>(p)].name == lz.spieler[static_cast<std::size_t>(p)].name);
    }
    CHECK(lz2.raumCode == "ABCD");
    // Jede abgeschnittene Länge wird abgelehnt oder sauber gelesen, nie über das Ende hinaus.
    for (std::size_t n = 0; n + 1 < bl.size(); n += 7) {
        PaketLobbyZustand kaputt;
        (void)entpackeLobbyZustand(bl.data(), n, kaputt);
    }
    CHECK_FALSE(entpackeLobbyZustand(bl.data(), bl.size() / 2, lz2));

    // AussehenUpdate.
    const auto bu = packeAussehenUpdate(muster);
    CHECK(bu.size() == 8); // Paketart + 7 Bytes
    AussehenNetz zurueck;
    REQUIRE(entpackeAussehenUpdate(bu.data(), bu.size(), zurueck));
    CHECK(zurueck == muster);
    CHECK_FALSE(entpackeAussehenUpdate(bu.data(), bu.size() - 1, zurueck));
}

// ---------------------------------------------------------------------------
// Im echten Spiel-Takt
// ---------------------------------------------------------------------------

TEST_CASE("Profil im Spiel (Solo): jeder der fünf Bosse meldet genau einen Boss-Sieg – VEX auch ohne Team-Bonus-XP") {
    Werte geaendert = *ladeTestWerte();
    geaendert.kommandantVex.teamBonusXp = 0; // früher hing das einzige Team-Ereignis des VEX-Siegs an diesen XP
    const auto werte = std::make_shared<const Werte>(geaendert);
    Spiel spiel(offeneKarte(), werte, 33);
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();

    Fortschritt f;
    const GegnerTyp bosse[] = {GegnerTyp::Juggernaut, GegnerTyp::Pyromane, GegnerTyp::Phantom, GegnerTyp::Techniker,
                               GegnerTyp::KommandantVex};
    for (const GegnerTyp typ : bosse) {
        CAPTURE(static_cast<int>(typ));
        spiel.entferneAlleGegner();
        const int idx = spiel.setzeGegner(typ, {6.0f, 0.0f, 8.0f}, PI);
        REQUIRE(idx >= 0);
        const std::vector<FortschrittsEreignis> ereignisse = toeteMitMesser(spiel, *werte, idx);
        REQUIRE_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(idx)].lebt);
        int siege = 0;
        for (const FortschrittsEreignis& fe : ereignisse) {
            if (fe.art != FortschrittsEreignis::Art::BossSieg) continue;
            ++siege;
            CHECK(fe.gegner == typ);
            CHECK(fe.xp == 0);
            CHECK(fe.spieler == 0); // solo: der eine Spieler
        }
        CHECK(siege == 1);
        for (const FortschrittsEreignis& fe : ereignisse) bucheEreignis(f, *werte, fe);
        CHECK(f.statistik.bossSiege[static_cast<std::size_t>(typ)] == 1);
    }
    // Ein normaler Gegner meldet keinen Boss-Sieg.
    spiel.entferneAlleGegner();
    const int soldat = spiel.setzeGegner(GegnerTyp::Soldat, {6.0f, 0.0f, 8.0f}, PI);
    REQUIRE(soldat >= 0);
    const std::vector<FortschrittsEreignis> normal = toeteMitMesser(spiel, *werte, soldat);
    REQUIRE_FALSE(spiel.zustand().soldaten[static_cast<std::size_t>(soldat)].lebt);
    CHECK(zaehleArt(normal, FortschrittsEreignis::Art::BossSieg) == 0);
    CHECK(zaehleArt(normal, FortschrittsEreignis::Art::Kill) == 1);
}

TEST_CASE("Profil im Spiel (Koop): der Boss-Sieg zählt für alle im Team, der Kill nur für den Schützen") {
    const auto werte = ladeTestWerte();
    Loadout lo;
    Spiel spiel(offeneKarte(), werte, 57, lo);
    spiel.aktiviereKoop(true);
    REQUIRE(spiel.fuegeKoopSpielerHinzu(0, "Ammar", lo));
    REQUIRE(spiel.fuegeKoopSpielerHinzu(1, "Freund", lo));
    spiel.setzeUnverwundbar(true);
    spiel.setzeGegnerStehen(true);
    spiel.stoppeWellen();

    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    aktiv[0] = true;
    aktiv[1] = true;
    std::array<Eingabe, MAX_KOOP_SPIELER> e{};
    // Der Boss steht direkt vor Spieler 0 und kehrt ihm den Rücken zu.
    const Vec3 ort0 = spiel.zustandFuerSpieler(0).spieler.ort;
    const int idx = spiel.setzeGegner(GegnerTyp::Pyromane, ort0 + Vec3{0.0f, 0.0f, 1.1f}, 0.0f);
    REQUIRE(idx >= 0);
    const std::size_t i = static_cast<std::size_t>(idx);

    // Wie der Server bucht: jedes Ereignis für den, den es betrifft (spieler < 0 = alle).
    std::array<Fortschritt, 2> f;
    int siege = 0;
    auto schritt = [&] {
        spiel.schrittKoop(e, aktiv);
        for (const FortschrittsEreignis& fe : spiel.fortschrittsEreignisse()) {
            if (fe.art == FortschrittsEreignis::Art::BossSieg) {
                ++siege;
                CHECK(fe.spieler == -1);
                CHECK(fe.gegner == GegnerTyp::Pyromane);
            }
            for (int p = 0; p < 2; ++p) {
                if (fe.spieler < 0 || fe.spieler == p) bucheEreignis(f[static_cast<std::size_t>(p)], *werte, fe);
            }
        }
    };
    for (int versuch = 0; versuch < 6 && spiel.zustand().soldaten[i].lebt; ++versuch) {
        spiel.zustandVeraenderbar().soldaten[i].gesundheit = 1.0f;
        const Vec3 a = spiel.zustandFuerSpieler(0).spieler.ort;
        const Vec3 b = spiel.zustand().soldaten[i].figur.pos;
        e[0] = {};
        e[0].gier = std::atan2(b.x - a.x, b.z - a.z);
        schritt();
        e[0].tasten = TASTE_MESSER;
        schritt();
        e[0].tasten = 0;
        for (int t = 0; t < sekunden(werte->messer.dauer) + 3; ++t) schritt();
    }
    REQUIRE_FALSE(spiel.zustand().soldaten[i].lebt);
    CHECK(siege == 1);
    const std::size_t pyro = static_cast<std::size_t>(GegnerTyp::Pyromane);
    CHECK(f[0].statistik.bossSiege[pyro] == 1);
    CHECK(f[1].statistik.bossSiege[pyro] == 1); // auch der Mitspieler, der nicht geschossen hat
    CHECK(f[0].statistik.kills == 1);
    CHECK(f[1].statistik.kills == 0);
}
