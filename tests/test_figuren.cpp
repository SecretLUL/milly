#include <doctest/doctest.h>

#include "kern/figuren.h"

#include <cmath>
#include <set>

using namespace milly;

namespace {

// Die acht Ecken des Einheitswuerfels, den jedes Teil verformt.
struct Ausdehnung {
    float minY = 1e9f, maxY = -1e9f;
    float maxAbstand = 0.0f; // groesster waagerechter Abstand zur Figur-Position
};

Ausdehnung messe(const FigurPose& pose, Vec3 pos) {
    Ausdehnung a;
    for (const FigurTeil& teil : pose) {
        for (int ecke = 0; ecke < 8; ++ecke) {
            const Vec3 lokal{(ecke & 1) ? 0.5f : -0.5f, (ecke & 2) ? 0.5f : -0.5f, (ecke & 4) ? 0.5f : -0.5f};
            const Vec3 p = transformierePunkt(teil.welt, lokal);
            a.minY = std::min(a.minY, p.y);
            a.maxY = std::max(a.maxY, p.y);
            const float dx = p.x - pos.x, dz = p.z - pos.z;
            a.maxAbstand = std::max(a.maxAbstand, std::sqrt(dx * dx + dz * dz));
        }
    }
    return a;
}

} // namespace

TEST_CASE("Figur: besteht aus 15 verschiedenen Teilen") {
    CHECK(TEILE_PRO_FIGUR == 15);
    const FigurPose pose = berechnePose(Figur{});
    std::set<TeilArt> arten;
    for (const FigurTeil& teil : pose) arten.insert(teil.art);
    CHECK(arten.size() == 15);
}

TEST_CASE("Figur: in jeder Laufphase menschengross, ueber dem Boden und kompakt") {
    for (int schritt = 0; schritt < 64; ++schritt) {
        Figur f;
        f.pos = {3.0f, 0.0f, -2.0f};
        f.richtung = 0.7f;
        f.laufPhase = 2.0f * PI * static_cast<float>(schritt) / 64.0f;
        const Ausdehnung a = messe(berechnePose(f), f.pos);
        CAPTURE(schritt);
        CHECK(a.maxY > 1.65f);        // mindestens 1,65 m gross
        CHECK(a.maxY < 1.95f);        // hoechstens 1,95 m
        CHECK(a.minY > -0.06f);       // kein Teil steckt tief im Boden
        CHECK(a.minY < 0.15f);        // mindestens ein Fuss ist nah am Boden
        CHECK(a.maxAbstand < 1.1f);   // nichts fliegt davon
    }
}

TEST_CASE("Figur: die Laufbewegung wiederholt sich nach einem Doppelschritt") {
    Figur a, b;
    a.laufPhase = 0.4f;
    b.laufPhase = 0.4f + 2.0f * PI;
    const FigurPose pa = berechnePose(a), pb = berechnePose(b);
    for (int i = 0; i < TEILE_PRO_FIGUR; ++i) {
        for (int k = 0; k < 16; ++k) CHECK(pa[i].welt.m[k] == doctest::Approx(pb[i].welt.m[k]).epsilon(0.001));
    }
}

TEST_CASE("Figur: die Beine bewegen sich gegenlaeufig") {
    Figur f;
    f.laufPhase = PI / 2.0f; // linkes Bein ganz vorn
    const FigurPose pose = berechnePose(f);
    float zLinks = 0.0f, zRechts = 0.0f;
    for (const FigurTeil& teil : pose) {
        if (teil.art == TeilArt::OberschenkelLinks) zLinks = transformierePunkt(teil.welt, {}).z;
        if (teil.art == TeilArt::OberschenkelRechts) zRechts = transformierePunkt(teil.welt, {}).z;
    }
    CHECK(zLinks > 0.03f);   // vorn (Figur schaut nach +Z)
    CHECK(zRechts < -0.03f); // hinten
}

TEST_CASE("Figur: Position und Richtung verschieben die ganze Figur") {
    Figur a;
    Figur b;
    b.pos = {10.0f, 0.0f, 5.0f};
    const FigurPose pa = berechnePose(a), pb = berechnePose(b);
    for (int i = 0; i < TEILE_PRO_FIGUR; ++i) {
        const Vec3 ma = transformierePunkt(pa[i].welt, {});
        const Vec3 mb = transformierePunkt(pb[i].welt, {});
        CHECK(mb.x - ma.x == doctest::Approx(10.0f));
        CHECK(mb.y - ma.y == doctest::Approx(0.0f));
        CHECK(mb.z - ma.z == doctest::Approx(5.0f));
    }

    // Um 180 Grad gedreht zeigt die Waffe in die Gegenrichtung.
    Figur c;
    c.richtung = PI;
    const Vec3 waffeA = transformierePunkt(berechnePose(a)[14].welt, {});
    const Vec3 waffeC = transformierePunkt(berechnePose(c)[14].welt, {});
    CHECK(waffeA.z > 0.2f);
    CHECK(waffeC.z < -0.2f);
}

TEST_CASE("Figur: Zwischenstand liegt zwischen zwei Takten") {
    Figur a, b;
    a.pos = {0.0f, 0.0f, 0.0f};
    b.pos = {2.0f, 0.0f, 4.0f};
    a.laufPhase = 1.0f;
    b.laufPhase = 2.0f;
    const Figur m = mische(a, b, 0.25f);
    CHECK(m.pos.x == doctest::Approx(0.5f));
    CHECK(m.pos.z == doctest::Approx(1.0f));
    CHECK(m.laufPhase == doctest::Approx(1.25f));
}
