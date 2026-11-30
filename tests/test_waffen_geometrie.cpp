// Automatischer 3D-Geometrie-Pruefer fuer alle 16 Waffenmodelle (Waffen-Bau-Pipeline, Baustein 1 & 3).
// Prueft:
//   - LEGO-Andocken, bogen(), kegel*(), kegelstumpf*() und Schwebend-Markierung
//   - Gegenproben des Geometrie-Pruefers (erkennt echte Luecken, Z-Fighting und verdeckte Innenflaechen)
//   - Alle 16 Waffen: Basismodell, jedes passende Attachment, Vollausbau, bewegliche Haltungen und Skin-Abdeckung
#include <doctest/doctest.h>

#include "darstellung/waffen/bauer.h"
#include "darstellung/waffen_pruefer.h"
#include "hilfe.h"

#include <cmath>
#include <iostream>

using namespace milly;
using namespace testhilfe;

TEST_CASE("Waffen-Bauer: LEGO-Andocken, bogen, kegel und kegelstumpf sind lueckenlos und z-fight-frei") {
    WaffenModell m;
    Bauer b{m};

    const TeilBox gehaeuse = b.stahl({0.0f, 0.0f, 0.0f}, {0.040f, 0.050f, 0.220f}, STAHL);
    const TeilBox schiene = b.aufOberkante(gehaeuse, {0.022f, 0.010f, 0.180f}, DUNKEL);
    const TeilBox griff = b.darunter(gehaeuse, {0.030f, 0.090f, 0.042f}, POLYMER, {0.0f, 0.0f, -0.060f});
    const TeilBox handschutz = b.davor(gehaeuse, {0.036f, 0.042f, 0.160f}, POLYMER);
    const TeilBox schaft = b.dahinter(gehaeuse, {0.034f, 0.044f, 0.140f}, POLYMER);
    const TeilBox klemmeL = b.linksAn(handschutz, {0.010f, 0.018f, 0.050f}, DUNKEL);
    const TeilBox hebelR = b.rechtsAn(gehaeuse, {0.008f, 0.012f, 0.030f}, STIFT);
    const TeilBox lauf = b.rohrDavor(handschutz, 0.018f, 0.140f, DUNKEL);

    // Kegelstumpf (Duese / Muendungstrichter) + Kegelspitze sauber angedockt.
    const TeilBox trichter = b.kegelstumpfZ({0.0f, 0.0f, lauf.vorn() + 0.018f}, 0.020f, 0.038f, 0.040f, STAHL);
    const TeilBox korn = b.kegelY({0.0f, schiene.oben() + 0.005f, schiene.vorn() - 0.020f}, 0.008f, 0.012f, STIFT);

    // Gebogener Abzugsbuegel zwischen Griff und Gehaeuse per bogen().
    const TeilBox buegel = b.bogen({0.0f, gehaeuse.unten() + 0.002f, 0.020f},
                                   {0.0f, gehaeuse.unten() - 0.038f, -0.010f},
                                   {0.0f, griff.oben() - 0.025f, griff.vorn() - 0.002f},
                                   0.010f, 0.0045f, 6, DUNKEL);

    // Dickes gebogenes Magazin per bogen() (prueft 0 Z-Fights auch bei grosser Seitenflaeche)
    // sowie beliebiger Kegelstumpf-Uebergang mit exakter Laenge.
    const TeilBox magazin = b.bogen({0.0f, gehaeuse.unten() + 0.004f, 0.045f},
                                    {0.0f, gehaeuse.unten() - 0.095f, 0.055f},
                                    {0.0f, gehaeuse.unten() - 0.170f, 0.095f},
                                    0.026f, 0.056f, 6, DUNKEL, InstanzArt::WaffenStahl, Form::Quader);
    const TeilBox uebergang = b.kegelstumpfZ({0.0f, 0.0f, trichter.vorn() + 0.019f}, 0.036f, 0.028f, 0.040f, STAHL);

    // Horizontaler Bogen in der X-Z-Ebene (z. B. Armbrust-Wurfarm): darf nicht mitten im Bogen um 90 Grad kippen!
    const TeilBox wurfarm = b.bogen({0.0f, 0.0f, handschutz.vorn() - 0.010f},
                                    {0.110f, 0.0f, handschutz.vorn() - 0.020f},
                                    {0.210f, 0.0f, handschutz.vorn() - 0.120f},
                                    0.014f, 0.008f, 6, POLYMER);

    CHECK(schiene.unten() == doctest::Approx(gehaeuse.oben() - ANDOCK_UEBERLAPP).epsilon(1e-4f));
    CHECK(griff.oben() == doctest::Approx(gehaeuse.unten() + ANDOCK_UEBERLAPP).epsilon(1e-4f));
    CHECK(handschutz.hinten() == doctest::Approx(gehaeuse.vorn() - ANDOCK_UEBERLAPP).epsilon(1e-4f));
    CHECK(schaft.vorn() == doctest::Approx(gehaeuse.hinten() + ANDOCK_UEBERLAPP).epsilon(1e-4f));
    CHECK(klemmeL.rechts() == doctest::Approx(handschutz.links() + ANDOCK_UEBERLAPP).epsilon(1e-4f));
    CHECK(hebelR.links() == doctest::Approx(gehaeuse.rechts() - ANDOCK_UEBERLAPP).epsilon(1e-4f));
    CHECK(trichter.vorn() > lauf.vorn());
    CHECK(uebergang.laenge() == doctest::Approx(0.040f).epsilon(1e-4f));
    CHECK(korn.oben() > schiene.oben());
    CHECK(buegel.unten() < gehaeuse.unten());
    CHECK(magazin.unten() < gehaeuse.unten() - 0.15f);
    // Wurfarm in X-Z-Ebene behaelt ueber alle Segmente konstante Hoehe ~14 mm (kein 90-Grad-Kippen).
    CHECK(wurfarm.hoehe() == doctest::Approx(0.014f).epsilon(0.001f));

    const GeometrieBefund befund = pruefeWaffenModell(m);
    CHECK(befund.ungueltigeMatrizen == 0);
    CHECK(befund.inseln.empty());
    CHECK(befund.zFightsKritisch.empty());
    CHECK(befund.zFightsGleich.empty());
}

TEST_CASE("Waffen-Geometrie-Pruefer: Gegenproben fuer schwebende Teile, Z-Fighting und Markierungen") {
    SUBCASE("Erkennt echtes schwebendes Teil mit exaktem Abstand") {
        WaffenModell m;
        Bauer b{m};
        b.stahl({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.200f}, STAHL);
        // 5 mm Luftspalt ueber dem Gehaeuse (Oberkante 0.020, Unterkante hier 0.025).
        b.stahl({0.0f, 0.030f, 0.0f}, {0.020f, 0.010f, 0.040f}, DUNKEL);

        const GeometrieBefund befund = pruefeWaffenModell(m);
        REQUIRE(befund.inseln.size() == 1);
        CHECK(befund.inseln[0].minAbstandMm == doctest::Approx(5.0f).epsilon(0.2f));
        CHECK_FALSE(befund.sauber());
    }

    SUBCASE("Explizit per b.schwebend() markierte Teile werden akzeptiert") {
        WaffenModell m;
        Bauer b{m};
        b.stahl({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.200f}, STAHL);
        {
            auto frei = b.schwebend();
            b.teil({0.0f, 0.060f, 0.0f}, {0.002f, 0.002f, 0.002f}, 0xFF2020, Mat4{}, InstanzArt::Leuchtend);
        }
        const GeometrieBefund befund = pruefeWaffenModell(m);
        CHECK(befund.inseln.empty());
        CHECK(befund.teileSchwebendMarkiert == 1);
        CHECK(befund.sauber());
    }

    SUBCASE("Erkennt koplanares Z-Fighting unterschiedlicher Farben auf Aussenflaeche") {
        WaffenModell m;
        Bauer b{m};
        // Beide Teile enden exakt bei z = +0.050 mit unterschiedlicher Farbe -> Z-Fighting!
        b.teil({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.100f}, STAHL, Mat4{}, InstanzArt::WaffenStahl, Form::Quader);
        b.teil({0.0f, 0.0f, 0.025f}, {0.020f, 0.020f, 0.050f}, 0xFFFFFF, Mat4{}, InstanzArt::Normal, Form::Quader);

        const GeometrieBefund befund = pruefeWaffenModell(m);
        CHECK(befund.inseln.empty());
        REQUIRE_FALSE(befund.zFightsKritisch.empty());
        CHECK(befund.zFightsKritisch[0].ebenenAbstandMm < 0.05f);
        CHECK(befund.zFightsKritisch[0].flaecheMm2 > 300.0f);
        CHECK_FALSE(befund.sauber());
    }

    SUBCASE("Kein Fehlalarm fuer verdeckte Innenflaechen oder gegenlaeufige Beruehrungsflaechen") {
        WaffenModell m;
        Bauer b{m};
        // Zwei direkt aneinanderliegende Quader (gegenlaeufige Normalen +Y vs -Y -> kein Z-Fighting).
        b.teil({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.100f}, STAHL, Mat4{}, InstanzArt::WaffenStahl, Form::Quader);
        b.teil({0.0f, 0.030f, 0.0f}, {0.020f, 0.020f, 0.060f}, DUNKEL, Mat4{}, InstanzArt::WaffenPolymer, Form::Quader);
        const GeometrieBefund befund = pruefeWaffenModell(m);
        CHECK(befund.zFightsKritisch.empty());
        CHECK(befund.sauber());
    }

    SUBCASE("Leeres Modell gilt nicht als sauber und Keil-Z-Fighting wird erkannt") {
        WaffenModell leer;
        CHECK_FALSE(pruefeWaffenModell(leer).sauber());

        WaffenModell m;
        Bauer b{m};
        // Quader und Keil teilen exakt die Rueckwand bei z = +0.050 mit unterschiedlichen Farben.
        b.teil({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.100f}, STAHL, Mat4{}, InstanzArt::WaffenStahl, Form::Quader);
        b.keil({0.0f, 0.0f, 0.025f}, {0.020f, 0.020f, 0.050f}, 0xFFFFFF, Mat4{}, InstanzArt::Normal);
        const GeometrieBefund befund = pruefeWaffenModell(m);
        CHECK_FALSE(befund.zFightsKritisch.empty());
        CHECK_FALSE(befund.sauber());
    }

    SUBCASE("Bauer::ton haelt abgeleitete Akzentfarben bei Skins sauber getarnt") {
        WaffenModell m;
        Bauer b{m};
        constexpr unsigned int BASIS = 0x3A80FF;
        const unsigned int dunkel = dunkler(BASIS, 0.72f);
        b.tarne(BASIS, dunkel, TarnMuster::SerienEnergie);
        b.polymer({0.0f, 0.0f, 0.0f}, {0.04f, 0.04f, 0.12f}, BASIS);
        b.polymer({0.0f, 0.025f, 0.0f}, {0.03f, 0.01f, 0.08f}, b.ton(BASIS, 0.82f));
        // Gegenprobe: ein direktes dunkler(...) ohne b.ton() wuerde nicht getarnt bleiben.
        b.polymer({0.0f, -0.025f, 0.0f}, {0.03f, 0.01f, 0.08f}, dunkler(BASIS, 0.85f));
        REQUIRE(m.quader.size() == 3);
        CHECK(m.quader[0].art == InstanzArt::SerienEnergie);
        CHECK(m.quader[1].art == InstanzArt::SerienEnergie);
        CHECK(m.quader[2].art == InstanzArt::WaffenPolymer);
    }
}

TEST_CASE("Waffen-Geometrie: Alle 16 Waffen bestehen Basis-, Attachment-, Haltungs- und Skin-Pruefung") {
    const auto werte = ladeTestWerte();
    REQUIRE(werte != nullptr);

    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(i);
        const WaffenKomplettBefund befund = pruefeWaffeKomplett(*werte, klasse);
        const std::string bericht = befund.sauber() ? std::string{} : formatiereWaffenPruefBericht(befund);
        CAPTURE(befund.kennung);
        INFO(bericht);
        CHECK(befund.basis.ungueltigeMatrizen == 0);
        CHECK(befund.basis.teileGesamt > 10);
        CHECK(befund.basis.inseln.empty());
        CHECK(befund.basis.zFightsKritisch.empty());
        CHECK(befund.attachmentFehler.empty());
        CHECK(befund.haltungsFehler.empty());
        for (const SkinPruefBefund& s : befund.skins) {
            CAPTURE(s.skinKennung);
            CHECK(s.vergesseneAkzentTeile.empty());
            CHECK(s.abdeckungProzent >= 15.0f);
        }
    }
}

// Spieler-Profil (Arme der Ich-Ansicht): Die Haende der Waffenmodelle tragen vier feste Marken-Farben, die erst beim
// Zeichnen gegen den Charakter-Skin getauscht werden (darstellung/arm_farben.h). Damit dabei nie ein Waffenteil
// mitgefaerbt wird, darf ohne Haende kein einziges Teil genau eine dieser Farben haben.
TEST_CASE("Arm-Farben: Marken kommen nur an den Haenden vor und der Standard-Skin tauscht nichts") {
    const auto werte = ladeTestWerte();
    REQUIRE(werte != nullptr);

    auto istMarke = [](unsigned int f) { return f == HANDSCHUH || f == KNOECHEL || f == AERMEL || f == MANSCHETTE; };
    auto marken = [&](const WaffenModell& m) {
        int n = 0;
        for (const WaffenQuader& q : m.quader) n += istMarke(q.farbe) ? 1 : 0;
        return n;
    };

    WaffenHaltung ohne, mit;
    ohne.haende = false;
    WaffenModell m;
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(i);
        CAPTURE(i);
        baueWaffenModell({}, ohne, m, klasse);
        CHECK(marken(m) == 0);
        for (const AttachmentWerte& a : werte->attachments) {
            if (a.klasse != klasse) continue;
            CAPTURE(a.id);
            baueWaffenModell({&a}, ohne, m, klasse);
            CHECK(marken(m) == 0);
            // Mit Haenden: Die Haende bleiben auch unter jedem Waffen-Skin ungetarnt in ihren Marken-Farben.
            baueWaffenModell({&a}, mit, m, klasse);
            for (const WaffenQuader& q : m.quader) {
                if (istMarke(q.farbe)) CHECK((q.art == InstanzArt::Normal || q.art == InstanzArt::WaffenPolymer));
            }
        }
        baueWaffenModell({}, mit, m, klasse);
        CHECK(marken(m) > 0);
    }
    baueMinigun(ohne, m);
    CHECK(marken(m) == 0);
    baueMinigun(mit, m);
    CHECK(marken(m) > 0);

    // Standard-Skin: Tausch gegen sich selbst. Ein Skin faerbt nur die vier Marken.
    setzeArmFarben(ArmFarben{});
    CHECK(armFarbe(AERMEL) == AERMEL);
    CHECK(armFarbe(MANSCHETTE) == MANSCHETTE);
    CHECK(armFarbe(HANDSCHUH) == HANDSCHUH);
    CHECK(armFarbe(KNOECHEL) == KNOECHEL);
    setzeArmFarben(ArmFarben{0xBCA57A, 0x70634A, 0x3A2F22, 0x3A2F22});
    CHECK(armFarbe(AERMEL) == 0xBCA57Au);
    CHECK(armFarbe(HANDSCHUH) == 0x3A2F22u);
    CHECK(armFarbe(STAHL) == STAHL);
    CHECK(armFarbe(POLYMER) == POLYMER);
    setzeArmFarben(ArmFarben{});
}
