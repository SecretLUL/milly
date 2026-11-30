#include "darstellung/waffen_pruefer.h"

#include "kern/bau.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <numeric>
#include <sstream>

namespace milly {

namespace {

struct Obb {
    Vec3 mitte{};
    Vec3 achse[3]{};
    float halb[3]{0.0f, 0.0f, 0.0f};
    Vec3 aabbMin{};
    Vec3 aabbMax{};
    float volumen = 0.0f;
    float flaeche = 0.0f;
    bool gueltig = false;
};

bool istEndlich(const Mat4& m) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m.m[i])) return false;
    }
    return true;
}

Obb extrahiereObb(const WaffenQuader& q) {
    Obb o;
    if (!istEndlich(q.lage)) return o;
    o.mitte = ortVon(q.lage);
    const Vec3 spalte[3] = {
        {q.lage.m[0], q.lage.m[1], q.lage.m[2]},
        {q.lage.m[4], q.lage.m[5], q.lage.m[6]},
        {q.lage.m[8], q.lage.m[9], q.lage.m[10]},
    };
    for (int i = 0; i < 3; ++i) {
        const float l = laenge(spalte[i]);
        if (!std::isfinite(l) || l < 1e-6f) return o;
        o.halb[i] = 0.5f * l;
        o.achse[i] = spalte[i] * (1.0f / l);
    }
    const Vec3 aabbHalb{
        std::fabs(o.achse[0].x) * o.halb[0] + std::fabs(o.achse[1].x) * o.halb[1] + std::fabs(o.achse[2].x) * o.halb[2],
        std::fabs(o.achse[0].y) * o.halb[0] + std::fabs(o.achse[1].y) * o.halb[1] + std::fabs(o.achse[2].y) * o.halb[2],
        std::fabs(o.achse[0].z) * o.halb[0] + std::fabs(o.achse[1].z) * o.halb[1] + std::fabs(o.achse[2].z) * o.halb[2],
    };
    o.aabbMin = o.mitte - aabbHalb;
    o.aabbMax = o.mitte + aabbHalb;
    o.volumen = 8.0f * o.halb[0] * o.halb[1] * o.halb[2];
    o.flaeche = 8.0f * (o.halb[0] * o.halb[1] + o.halb[1] * o.halb[2] + o.halb[2] * o.halb[0]);
    o.gueltig = true;
    return o;
}

float aabbAbstand(const Obb& a, const Obb& b) {
    const float dx = std::max({0.0f, a.aabbMin.x - b.aabbMax.x, b.aabbMin.x - a.aabbMax.x});
    const float dy = std::max({0.0f, a.aabbMin.y - b.aabbMax.y, b.aabbMin.y - a.aabbMax.y});
    const float dz = std::max({0.0f, a.aabbMin.z - b.aabbMax.z, b.aabbMin.z - a.aabbMax.z});
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// 15-Achsen-SAT zwischen zwei OBBs. Liefert <= 0 bei Überschneidung/Berührung, sonst Trennabstand in Metern.
float obbSatAbstand(const Obb& a, const Obb& b) {
    const Vec3 diff = b.mitte - a.mitte;
    float maxTrennung = -std::numeric_limits<float>::max();

    auto pruefeAchse = [&](Vec3 achse) {
        const float l2 = skalar(achse, achse);
        if (l2 < 1e-10f) return;
        const Vec3 n = achse * (1.0f / std::sqrt(l2));
        const float rA = std::fabs(skalar(n, a.achse[0])) * a.halb[0] +
                         std::fabs(skalar(n, a.achse[1])) * a.halb[1] +
                         std::fabs(skalar(n, a.achse[2])) * a.halb[2];
        const float rB = std::fabs(skalar(n, b.achse[0])) * b.halb[0] +
                         std::fabs(skalar(n, b.achse[1])) * b.halb[1] +
                         std::fabs(skalar(n, b.achse[2])) * b.halb[2];
        const float trennung = std::fabs(skalar(diff, n)) - (rA + rB);
        if (trennung > maxTrennung) maxTrennung = trennung;
    };

    for (int i = 0; i < 3; ++i) pruefeAchse(a.achse[i]);
    for (int j = 0; j < 3; ++j) pruefeAchse(b.achse[j]);
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            pruefeAchse(kreuz(a.achse[i], b.achse[j]));
        }
    }
    return maxTrennung;
}

bool punktInObb(const Obb& o, Vec3 p, float randInnen) {
    const Vec3 d = p - o.mitte;
    for (int i = 0; i < 3; ++i) {
        const float proj = std::fabs(skalar(d, o.achse[i]));
        if (proj > o.halb[i] - randInnen) return false;
    }
    return true;
}

struct UnionFind {
    std::vector<int> eltern;
    explicit UnionFind(int n) : eltern(static_cast<std::size_t>(n)) {
        std::iota(eltern.begin(), eltern.end(), 0);
    }
    int finde(int x) {
        while (eltern[static_cast<std::size_t>(x)] != x) {
            eltern[static_cast<std::size_t>(x)] = eltern[static_cast<std::size_t>(eltern[static_cast<std::size_t>(x)])];
            x = eltern[static_cast<std::size_t>(x)];
        }
        return x;
    }
    void vereine(int a, int b) {
        a = finde(a);
        b = finde(b);
        if (a != b) eltern[static_cast<std::size_t>(b)] = a;
    }
};

struct AussenFlaeche {
    int teilIndex = -1;
    Vec3 mitte{};
    Vec3 normale{};
    Vec3 u{};
    Vec3 v{};
    float halbU = 0.0f;
    float halbV = 0.0f;
    unsigned int farbe = 0;
    InstanzArt art = InstanzArt::Normal;
};

struct Vec2D {
    float x = 0.0f;
    float y = 0.0f;
};

// Schneidet ein 2D-Polygon gegen eine achsenparallele Halbebene (Sutherland-Hodgman).
std::vector<Vec2D> schneideHalbebene(const std::vector<Vec2D>& poly, int koordinate, bool groesserGleich, float grenze) {
    if (poly.empty()) return {};
    auto innen = [&](Vec2D p) {
        const float val = (koordinate == 0) ? p.x : p.y;
        return groesserGleich ? (val >= grenze) : (val <= grenze);
    };
    auto schnitt = [&](Vec2D a, Vec2D b) -> Vec2D {
        const float va = (koordinate == 0) ? a.x : a.y;
        const float vb = (koordinate == 0) ? b.x : b.y;
        const float nenner = vb - va;
        const float t = (std::fabs(nenner) < 1e-12f) ? 0.0f : std::clamp((grenze - va) / nenner, 0.0f, 1.0f);
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    };
    std::vector<Vec2D> aus;
    aus.reserve(poly.size() + 2);
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Vec2D a = poly[i];
        const Vec2D b = poly[(i + 1) % poly.size()];
        const bool inA = innen(a);
        const bool inB = innen(b);
        if (inA && inB) {
            aus.push_back(b);
        } else if (inA && !inB) {
            aus.push_back(schnitt(a, b));
        } else if (!inA && inB) {
            aus.push_back(schnitt(a, b));
            aus.push_back(b);
        }
    }
    return aus;
}

bool flaechenUeberlappung(const AussenFlaeche& a, const AussenFlaeche& b, float* flaecheAus, float* minKanteAus,
                          Vec3* schwerpunktWeltAus) {
    // 4 Ecken von b in die 2D-Ebene (a.u, a.v) von a projizieren.
    std::vector<Vec2D> poly;
    poly.reserve(4);
    const float sx[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
    const float sy[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
    for (int k = 0; k < 4; ++k) {
        const Vec3 ecke = b.mitte + b.u * (sx[k] * b.halbU) + b.v * (sy[k] * b.halbV);
        const Vec3 rel = ecke - a.mitte;
        poly.push_back({skalar(rel, a.u), skalar(rel, a.v)});
    }
    poly = schneideHalbebene(poly, 0, true, -a.halbU);
    poly = schneideHalbebene(poly, 0, false, a.halbU);
    poly = schneideHalbebene(poly, 1, true, -a.halbV);
    poly = schneideHalbebene(poly, 1, false, a.halbV);
    if (poly.size() < 3) return false;

    float flaeche = 0.0f;
    float minX = poly[0].x, maxX = poly[0].x, minY = poly[0].y, maxY = poly[0].y;
    float sumX = 0.0f, sumY = 0.0f;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Vec2D p = poly[i];
        const Vec2D q = poly[(i + 1) % poly.size()];
        flaeche += p.x * q.y - q.x * p.y;
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
        sumX += p.x;
        sumY += p.y;
    }
    flaeche = 0.5f * std::fabs(flaeche);
    const float minKante = std::min(maxX - minX, maxY - minY);
    *flaecheAus = flaeche;
    *minKanteAus = minKante;
    const float invN = 1.0f / static_cast<float>(poly.size());
    *schwerpunktWeltAus = a.mitte + a.u * (sumX * invN) + a.v * (sumY * invN);
    return true;
}

void sammleAussenFlaechen(int teilIndex, const WaffenQuader& q, const Obb& o, std::vector<AussenFlaeche>& aus) {
    if ((q.hinweis & (TEIL_DARF_SCHWEBEN | TEIL_KEIN_ZFIGHT_CHECK)) != 0) return;
    if (q.form == Form::Quader || q.form == Form::Fase) {
        // Bei Form::Fase (Fase = 0.08) ist die ebene Fläche innen 0.84x so groß wie beim Quader.
        const float k = (q.form == Form::Fase) ? 0.84f : 1.0f;
        constexpr int achsenPaare[3][2] = {{1, 2}, {0, 2}, {0, 1}};
        for (int ax = 0; ax < 3; ++ax) {
            const int uAx = achsenPaare[ax][0];
            const int vAx = achsenPaare[ax][1];
            for (float s : {-1.0f, 1.0f}) {
                AussenFlaeche f;
                f.teilIndex = teilIndex;
                f.normale = o.achse[ax] * s;
                f.mitte = o.mitte + f.normale * o.halb[ax];
                f.u = o.achse[uAx];
                f.v = o.achse[vAx];
                f.halbU = o.halb[uAx] * k;
                f.halbV = o.halb[vAx] * k;
                f.farbe = q.farbe;
                f.art = q.art;
                aus.push_back(f);
            }
        }
    } else if (q.form == Form::Zylinder || q.form == Form::Kegel || q.form == Form::Kegelstumpf) {
        // Ebene Deckel entlang lokaler Y-Achse (eingeschriebenes Quadrat mit 0.78*r als konservative Deckelfläche).
        auto fuegeDeckel = [&](float s, float radiusFaktor) {
            AussenFlaeche f;
            f.teilIndex = teilIndex;
            f.normale = o.achse[1] * s;
            f.mitte = o.mitte + f.normale * o.halb[1];
            f.u = o.achse[0];
            f.v = o.achse[2];
            f.halbU = o.halb[0] * radiusFaktor * 0.78f;
            f.halbV = o.halb[2] * radiusFaktor * 0.78f;
            f.farbe = q.farbe;
            f.art = q.art;
            aus.push_back(f);
        };
        fuegeDeckel(-1.0f, 1.0f);
        if (q.form == Form::Zylinder) fuegeDeckel(1.0f, 1.0f);
        else if (q.form == Form::Kegelstumpf) fuegeDeckel(1.0f, 0.5f);
    } else if (q.form == Form::Keil) {
        // Keil (Dreiecksprisma): ebene rechteckige Flächen sind Boden (-Y) und Rückwand (+Z).
        auto fuegeRechteck = [&](int ax, float s, int uAx, int vAx) {
            AussenFlaeche f;
            f.teilIndex = teilIndex;
            f.normale = o.achse[ax] * s;
            f.mitte = o.mitte + f.normale * o.halb[ax];
            f.u = o.achse[uAx];
            f.v = o.achse[vAx];
            f.halbU = o.halb[uAx];
            f.halbV = o.halb[vAx];
            f.farbe = q.farbe;
            f.art = q.art;
            aus.push_back(f);
        };
        fuegeRechteck(1, -1.0f, 0, 2); // Boden (-Y)
        fuegeRechteck(2, 1.0f, 0, 1);  // Rückwand (+Z)
    }
}

bool istFlaechenPunktVerdeckt(Vec3 punkt, int teilA, int teilB, const std::vector<Obb>& obbs,
                              const std::vector<WaffenQuader>& quader) {
    for (std::size_t i = 0; i < obbs.size(); ++i) {
        const int idx = static_cast<int>(i);
        if (idx == teilA || idx == teilB || !obbs[i].gueltig) continue;
        if ((quader[i].hinweis & TEIL_DARF_SCHWEBEN) != 0) continue;
        // Nur Quader/Fase/Zylinder als verdeckend betrachten (konservativ mit 0.3 mm Innenrand).
        if (punkt.x < obbs[i].aabbMin.x || punkt.x > obbs[i].aabbMax.x ||
            punkt.y < obbs[i].aabbMin.y || punkt.y > obbs[i].aabbMax.y ||
            punkt.z < obbs[i].aabbMin.z || punkt.z > obbs[i].aabbMax.z) {
            continue;
        }
        if (punktInObb(obbs[i], punkt, 0.0003f)) return true;
    }
    return false;
}

} // namespace

bool WaffenKomplettBefund::sauber() const {
    if (!basis.sauber()) return false;
    if (!attachmentFehler.empty() || !haltungsFehler.empty()) return false;
    for (const SkinPruefBefund& s : skins) {
        if (!s.vergesseneAkzentTeile.empty()) return false;
        if (s.abdeckungProzent < 15.0f) return false;
    }
    return true;
}

GeometrieBefund pruefeWaffenModell(const WaffenModell& modell, const GeometriePruefOptionen& opt) {
    GeometrieBefund befund;
    const int n = static_cast<int>(modell.quader.size());
    befund.teileGesamt = n;
    if (n == 0) return befund;

    std::vector<Obb> obbs(static_cast<std::size_t>(n));
    std::vector<int> aktiveIndizes;
    aktiveIndizes.reserve(static_cast<std::size_t>(n));

    bool hatAabb = false;
    for (int i = 0; i < n; ++i) {
        const WaffenQuader& q = modell.quader[static_cast<std::size_t>(i)];
        obbs[static_cast<std::size_t>(i)] = extrahiereObb(q);
        const Obb& o = obbs[static_cast<std::size_t>(i)];
        if (!o.gueltig) {
            ++befund.ungueltigeMatrizen;
            continue;
        }
        if ((q.hinweis & TEIL_DARF_SCHWEBEN) != 0) {
            ++befund.teileSchwebendMarkiert;
            continue;
        }
        aktiveIndizes.push_back(i);
        if (!hatAabb) {
            befund.aabbMin = o.aabbMin;
            befund.aabbMax = o.aabbMax;
            hatAabb = true;
        } else {
            befund.aabbMin.x = std::min(befund.aabbMin.x, o.aabbMin.x);
            befund.aabbMin.y = std::min(befund.aabbMin.y, o.aabbMin.y);
            befund.aabbMin.z = std::min(befund.aabbMin.z, o.aabbMin.z);
            befund.aabbMax.x = std::max(befund.aabbMax.x, o.aabbMax.x);
            befund.aabbMax.y = std::max(befund.aabbMax.y, o.aabbMax.y);
            befund.aabbMax.z = std::max(befund.aabbMax.z, o.aabbMax.z);
        }
    }

    const int m = static_cast<int>(aktiveIndizes.size());
    befund.teileGeprueft = m;
    if (m > 1) {
        // 1. Zusammenhangs-Prüfung (Connected Components über 15-Achsen-OBB-SAT).
        UnionFind uf(m);
        for (int a = 0; a < m; ++a) {
            const Obb& oa = obbs[static_cast<std::size_t>(aktiveIndizes[static_cast<std::size_t>(a)])];
            for (int b = a + 1; b < m; ++b) {
                const Obb& ob = obbs[static_cast<std::size_t>(aktiveIndizes[static_cast<std::size_t>(b)])];
                if (aabbAbstand(oa, ob) > opt.kontaktToleranz + 1e-5f) continue;
                if (obbSatAbstand(oa, ob) <= opt.kontaktToleranz) {
                    uf.vereine(a, b);
                }
            }
        }

        // Komponenten nach Gesamtvolumen gruppieren (Hauptkörper = größtes Volumen).
        struct Komponente {
            int wurzel = -1;
            float volumen = 0.0f;
            std::vector<int> lokaleIndizes;
        };
        std::vector<Komponente> komps;
        for (int a = 0; a < m; ++a) {
            const int w = uf.finde(a);
            auto it = std::find_if(komps.begin(), komps.end(), [&](const Komponente& k) { return k.wurzel == w; });
            if (it == komps.end()) {
                komps.push_back({w, 0.0f, {}});
                it = komps.end() - 1;
            }
            it->lokaleIndizes.push_back(a);
            it->volumen += obbs[static_cast<std::size_t>(aktiveIndizes[static_cast<std::size_t>(a)])].volumen;
        }
        if (komps.size() > 1) {
            auto hauptIt = std::max_element(komps.begin(), komps.end(),
                                            [](const Komponente& x, const Komponente& y) { return x.volumen < y.volumen; });
            const Komponente& haupt = *hauptIt;
            for (auto it = komps.begin(); it != komps.end(); ++it) {
                if (it == hauptIt) continue;
                SchwebendeInsel insel;
                insel.teileAnzahl = static_cast<int>(it->lokaleIndizes.size());
                insel.erstesTeil = aktiveIndizes[static_cast<std::size_t>(it->lokaleIndizes[0])];
                const WaffenQuader& erstesQ = modell.quader[static_cast<std::size_t>(insel.erstesTeil)];
                insel.farbe = erstesQ.farbe;
                insel.art = erstesQ.art;

                Vec3 bMin = obbs[static_cast<std::size_t>(insel.erstesTeil)].aabbMin;
                Vec3 bMax = obbs[static_cast<std::size_t>(insel.erstesTeil)].aabbMax;
                float minAbstand = std::numeric_limits<float>::max();
                for (int li : it->lokaleIndizes) {
                    const int gi = aktiveIndizes[static_cast<std::size_t>(li)];
                    const Obb& oi = obbs[static_cast<std::size_t>(gi)];
                    bMin.x = std::min(bMin.x, oi.aabbMin.x);
                    bMin.y = std::min(bMin.y, oi.aabbMin.y);
                    bMin.z = std::min(bMin.z, oi.aabbMin.z);
                    bMax.x = std::max(bMax.x, oi.aabbMax.x);
                    bMax.y = std::max(bMax.y, oi.aabbMax.y);
                    bMax.z = std::max(bMax.z, oi.aabbMax.z);
                    for (int lj : haupt.lokaleIndizes) {
                        const int gj = aktiveIndizes[static_cast<std::size_t>(lj)];
                        const float d = obbSatAbstand(oi, obbs[static_cast<std::size_t>(gj)]);
                        if (d < minAbstand) minAbstand = d;
                    }
                }
                insel.mitte = (bMin + bMax) * 0.5f;
                insel.groesse = bMax - bMin;
                insel.minAbstandMm = std::max(0.0f, minAbstand * 1000.0f);
                befund.inseln.push_back(insel);
            }
        }
    }

    // 2. Z-Fighting-Erkennung (koplanare überlappende Außenflächen).
    std::vector<AussenFlaeche> flaechen;
    flaechen.reserve(static_cast<std::size_t>(m * 6));
    for (int i = 0; i < n; ++i) {
        if (!obbs[static_cast<std::size_t>(i)].gueltig) continue;
        sammleAussenFlaechen(i, modell.quader[static_cast<std::size_t>(i)], obbs[static_cast<std::size_t>(i)], flaechen);
    }

    for (std::size_t i = 0; i < flaechen.size(); ++i) {
        const AussenFlaeche& fa = flaechen[i];
        const Obb& oa = obbs[static_cast<std::size_t>(fa.teilIndex)];
        for (std::size_t j = i + 1; j < flaechen.size(); ++j) {
            const AussenFlaeche& fb = flaechen[j];
            if (fa.teilIndex == fb.teilIndex) continue;
            if (skalar(fa.normale, fb.normale) < 0.9985f) continue; // gleiche Ausrichtung (< ~3 Grad)
            const Obb& ob = obbs[static_cast<std::size_t>(fb.teilIndex)];
            if (aabbAbstand(oa, ob) > opt.zFightEbenenAbstand + 0.001f) continue;

            const float ebenenAbstand = std::fabs(skalar(fb.mitte - fa.mitte, fa.normale));
            if (ebenenAbstand > opt.zFightEbenenAbstand) continue;

            float ovFlaeche = 0.0f;
            float ovMinKante = 0.0f;
            Vec3 schwerpunkt{};
            if (!flaechenUeberlappung(fa, fb, &ovFlaeche, &ovMinKante, &schwerpunkt)) continue;
            if (ovFlaeche < opt.zFightMinFlaeche || ovMinKante < opt.zFightMinKante) continue;

            // Ist der überlappende Bereich komplett im Inneren eines 3. Bauteils verdeckt?
            const Vec3 probe = schwerpunkt + fa.normale * 0.0008f;
            if (istFlaechenPunktVerdeckt(probe, fa.teilIndex, fb.teilIndex, obbs, modell.quader)) continue;

            ZFightFund fund;
            fund.teilA = fa.teilIndex;
            fund.teilB = fb.teilIndex;
            fund.ort = schwerpunkt;
            fund.normale = fa.normale;
            fund.ebenenAbstandMm = ebenenAbstand * 1000.0f;
            fund.flaecheMm2 = ovFlaeche * 1.0e6f;
            fund.farbeA = fa.farbe;
            fund.farbeB = fb.farbe;
            fund.artA = fa.art;
            fund.artB = fb.art;
            const bool shaderIgnoriertFarbe = (fa.art == fb.art) && (static_cast<int>(fa.art) >= 21);
            fund.kritisch = (fa.art != fb.art) || (!shaderIgnoriertFarbe && fa.farbe != fb.farbe);
            if (fund.kritisch) befund.zFightsKritisch.push_back(fund);
            else befund.zFightsGleich.push_back(fund);
        }
    }

    return befund;
}

SkinPruefBefund pruefeWaffenSkin(const Werte& werte, WaffenKlasse klasse, const AttachmentWerte& skin) {
    (void)werte;
    SkinPruefBefund befund;
    befund.skinKennung = skin.id;
    WaffenHaltung haltung;
    haltung.haende = false;

    WaffenModell basis;
    baueWaffenModell({}, haltung, basis, klasse);

    WaffenModell mitSkin;
    baueWaffenModell({&skin}, haltung, mitSkin, klasse);

    const InstanzArt zielArt = tarnMusterZuInstanzArt(skin.muster);
    float gesamtFlaeche = 0.0f;
    float getarnteFlaeche = 0.0f;
    for (std::size_t i = 0; i < mitSkin.quader.size(); ++i) {
        const WaffenQuader& q = mitSkin.quader[i];
        if ((q.hinweis & (TEIL_DARF_SCHWEBEN | TEIL_KEINE_SKIN_PRUEFUNG)) != 0) continue;
        const Obb o = extrahiereObb(q);
        if (!o.gueltig) continue;
        ++befund.gesamtTeile;
        gesamtFlaeche += o.flaeche;
        if (q.art == zielArt) {
            ++befund.getarnteTeile;
            getarnteFlaeche += o.flaeche;
        } else if (basis.quader.size() == mitSkin.quader.size()) {
            // Hat sich die Farbe durch das Tarnmuster geändert, ohne dass das Teil die Skin-InstanzArt bekam?
            // Bewusste dunkle Kontrastfugen (SCHWARZ / DUNKEL / GUMMI) sind erlaubt; jede abgeleitete
            // Skin-Farbe (z. B. dunkler(skinFarbe, ...) statt b.ton(...)) wird als Fehler gemeldet!
            constexpr unsigned int KONTRAST_SCHWARZ = 0x0C0D0F;
            constexpr unsigned int KONTRAST_DUNKEL = 0x1E2024;
            constexpr unsigned int KONTRAST_GUMMI = 0x191B1E;
            const bool bewussteDunkelFuge =
                q.farbe == KONTRAST_SCHWARZ || q.farbe == KONTRAST_DUNKEL || q.farbe == KONTRAST_GUMMI;
            if (q.farbe != basis.quader[i].farbe && !bewussteDunkelFuge) {
                befund.vergesseneAkzentTeile.push_back(static_cast<int>(i));
            }
        }
    }
    befund.abdeckungProzent = gesamtFlaeche > 1e-6f ? (100.0f * getarnteFlaeche / gesamtFlaeche) : 0.0f;
    return befund;
}

WaffenKomplettBefund pruefeWaffeKomplett(const Werte& werte, WaffenKlasse klasse, const GeometriePruefOptionen& opt) {
    WaffenKomplettBefund ergebnis;
    ergebnis.klasse = klasse;
    ergebnis.kennung = waffenKennung(klasse);

    WaffenHaltung ruhe;
    ruhe.haende = false;

    // 1. Nackte Basis-Waffe prüfen.
    WaffenModell modell;
    baueWaffenModell({}, ruhe, modell, klasse);
    ergebnis.basis = pruefeWaffenModell(modell, opt);
    ergebnis.gesamtZFightsKritisch += static_cast<int>(ergebnis.basis.zFightsKritisch.size());
    ergebnis.gesamtZFightsGleich += static_cast<int>(ergebnis.basis.zFightsGleich.size());

    // 2. Alle passenden Attachments einzeln prüfen (nicht-kosmetische + Anhänger + repräsentative Skins).
    const AttachmentWerte* zweibein = nullptr;
    std::vector<const AttachmentWerte*> laeufe, muendungen, unterlaeufe, seiten, optiken, schaefte, kits, munitionen;
    Bau vollbau;
    for (const AttachmentWerte& a : werte.attachments) {
        if (a.klasse != klasse) continue;
        if (a.slot == Slot::Unterlauf && a.modell == "zweibein") zweibein = &a;
        if (a.slot == Slot::Lauf) laeufe.push_back(&a);
        else if (a.slot == Slot::Muendung) muendungen.push_back(&a);
        else if (a.slot == Slot::Unterlauf) unterlaeufe.push_back(&a);
        else if (a.slot == Slot::Seitenschiene) seiten.push_back(&a);
        else if (a.slot == Slot::Optik) optiken.push_back(&a);
        else if (a.slot == Slot::Schaft) schaefte.push_back(&a);
        else if (a.slot == Slot::UmbauKit) kits.push_back(&a);
        else if (a.slot == Slot::Munition) munitionen.push_back(&a);
        if (vollbau.in(a.slot).empty() && a.slot != Slot::Kosmetik) {
            vollbau.in(a.slot) = a.id;
        }
        if (a.slot == Slot::Kosmetik) {
            // Wichtige Skins gesondert auf Abdeckung & vergessene Akzentteile prüfen.
            if (a.id == "tarn_serien_energie" || a.id == "tarn_dunkle_materie" ||
                a.id == "tarn_gold" || a.id == "tarn_leopard_pink") {
                ergebnis.skins.push_back(pruefeWaffenSkin(werte, klasse, a));
            }
            continue;
        }
        ++ergebnis.gepruefteAttachments;
        baueWaffenModell({&a}, ruhe, modell, klasse);
        const GeometrieBefund b = pruefeWaffenModell(modell, opt);
        ergebnis.gesamtZFightsKritisch += static_cast<int>(b.zFightsKritisch.size());
        ergebnis.gesamtZFightsGleich += static_cast<int>(b.zFightsGleich.size());
        if (!b.sauber()) {
            ergebnis.attachmentFehler.push_back({std::string(slotKennung(a.slot)) + "=" + a.id, b});
        }
    }

    // 2b. Interagierende Attachment-Paare prüfen (z. B. Kurzer/Langer Lauf + Mündung/Unterlauf/Seite, Umbau-Kit + Anbauten).
    auto pruefePaar = [&](const AttachmentWerte* a, const AttachmentWerte* c) {
        ++ergebnis.gepruefteAttachments;
        baueWaffenModell({a, c}, ruhe, modell, klasse);
        const GeometrieBefund b = pruefeWaffenModell(modell, opt);
        ergebnis.gesamtZFightsKritisch += static_cast<int>(b.zFightsKritisch.size());
        ergebnis.gesamtZFightsGleich += static_cast<int>(b.zFightsGleich.size());
        if (!b.sauber()) {
            ergebnis.attachmentFehler.push_back({a->id + "+" + c->id, b});
        }
    };
    for (const AttachmentWerte* l : laeufe) {
        for (const AttachmentWerte* m : muendungen) pruefePaar(l, m);
        for (const AttachmentWerte* s : seiten) pruefePaar(l, s);
        for (const AttachmentWerte* u : unterlaeufe) pruefePaar(l, u);
    }
    for (const AttachmentWerte* kit : kits) {
        for (const AttachmentWerte* m : muendungen) pruefePaar(kit, m);
        for (const AttachmentWerte* o : optiken) pruefePaar(kit, o);
        for (const AttachmentWerte* s : seiten) pruefePaar(kit, s);
        for (const AttachmentWerte* u : unterlaeufe) pruefePaar(kit, u);
        for (const AttachmentWerte* sc : schaefte) pruefePaar(kit, sc);
    }

    // 3. Voll ausgebaute Kombination prüfen.
    {
        bereinige(vollbau, werte, klasse);
        const auto vollTeile = teileVon(werte, vollbau, klasse);
        if (!vollTeile.empty()) {
            ++ergebnis.gepruefteAttachments;
            baueWaffenModell(vollTeile, ruhe, modell, klasse);
            const GeometrieBefund b = pruefeWaffenModell(modell, opt);
            ergebnis.gesamtZFightsKritisch += static_cast<int>(b.zFightsKritisch.size());
            ergebnis.gesamtZFightsGleich += static_cast<int>(b.zFightsGleich.size());
            if (!b.sauber()) {
                ergebnis.attachmentFehler.push_back({"vollbau", b});
            }
        }
    }

    // 4. Bewegliche Haltungen prüfen (Verschluss hinten, Spannhebel, Pumpen, Nachladen, Zweibein, ADS ohne Schaft,
    //    sowie kritische Haltungen mit aktiven Attachments).
    auto pruefeHaltung = [&](const std::string& name, const WaffenHaltung& h, const std::vector<const AttachmentWerte*>& teile) {
        ++ergebnis.gepruefteHaltungen;
        baueWaffenModell(teile, h, modell, klasse);
        const GeometrieBefund b = pruefeWaffenModell(modell, opt);
        ergebnis.gesamtZFightsKritisch += static_cast<int>(b.zFightsKritisch.size());
        ergebnis.gesamtZFightsGleich += static_cast<int>(b.zFightsGleich.size());
        if (!b.sauber()) {
            ergebnis.haltungsFehler.push_back({name, b});
        }
    };

    {
        WaffenHaltung h = ruhe;
        h.verschluss = 1.0f;
        pruefeHaltung("verschluss=1", h, {});
        if (!optiken.empty()) pruefeHaltung("verschluss=1+" + optiken[0]->id, h, {optiken[0]});
    }
    {
        WaffenHaltung h = ruhe;
        h.spannhebel = 1.0f;
        pruefeHaltung("spannhebel=1", h, {});
    }
    {
        WaffenHaltung h = ruhe;
        h.pumpAnteil = 1.0f;
        pruefeHaltung("pumpAnteil=1", h, {});
        if (!unterlaeufe.empty()) pruefeHaltung("pumpAnteil=1+" + unterlaeufe[0]->id, h, {unterlaeufe[0]});
    }
    {
        WaffenHaltung h = ruhe;
        h.magazinWeg = true;
        pruefeHaltung("magazinWeg=true", h, {});
        if (!munitionen.empty()) pruefeHaltung("magazinWeg=true+" + munitionen[0]->id, h, {munitionen[0]});
    }
    {
        WaffenHaltung h = ruhe;
        h.schaftSichtbar = false;
        pruefeHaltung("schaftSichtbar=false", h, {});
        for (const AttachmentWerte* sc : schaefte) {
            pruefeHaltung("schaftSichtbar=false+" + sc->id, h, {sc});
        }
    }
    if (zweibein) {
        WaffenHaltung h = ruhe;
        h.zweibeinAnteil = 1.0f;
        pruefeHaltung("zweibein=1", h, {zweibein});
    }

    return ergebnis;
}

WaffenKomplettBefund pruefeSonderwaffeKomplett(Sonderwaffe waffe, const GeometriePruefOptionen& opt) {
    WaffenKomplettBefund ergebnis;
    ergebnis.kennung = sonderwaffeKennung(waffe);
    WaffenHaltung ruhe;
    ruhe.haende = false;
    WaffenModell modell;
    baueSonderwaffe(waffe, ruhe, modell);
    ergebnis.basis = pruefeWaffenModell(modell, opt);
    ergebnis.gesamtZFightsKritisch += static_cast<int>(ergebnis.basis.zFightsKritisch.size());
    ergebnis.gesamtZFightsGleich += static_cast<int>(ergebnis.basis.zFightsGleich.size());
    // Minigun: das 6-Lauf-Bündel in mehreren Drehstellungen (bewegliche Haltung).
    if (waffe == Sonderwaffe::Minigun) {
        for (float drehung : {0.35f, 0.7f, 1.05f}) {
            WaffenModell gedreht;
            baueMinigun(ruhe, gedreht, drehung);
            const GeometrieBefund g = pruefeWaffenModell(gedreht, opt);
            ++ergebnis.gepruefteHaltungen;
            ergebnis.gesamtZFightsKritisch += static_cast<int>(g.zFightsKritisch.size());
            ergebnis.gesamtZFightsGleich += static_cast<int>(g.zFightsGleich.size());
            if (!g.sauber()) ergebnis.haltungsFehler.push_back({"Laufdrehung " + std::to_string(drehung), g});
        }
    }
    return ergebnis;
}

std::string formatiereWaffenPruefBericht(const WaffenKomplettBefund& b) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1);
    const Vec3 dim = (b.basis.aabbMax - b.basis.aabbMin) * 100.0f;
    os << "[" << b.kennung << "] " << (b.sauber() ? "OK" : "FEHLER")
       << " | Teile=" << b.basis.teileGesamt
       << " | Masse(cm)=" << dim.z << "x" << dim.y << "x" << dim.x
       << " | BasisInseln=" << b.basis.inseln.size()
       << " | BasisZFight=" << b.basis.zFightsKritisch.size() << "k/" << b.basis.zFightsGleich.size() << "g"
       << " | AttFehler=" << b.attachmentFehler.size() << "/" << b.gepruefteAttachments
       << " | HaltungFehler=" << b.haltungsFehler.size() << "/" << b.gepruefteHaltungen;
    if (!b.skins.empty()) {
        os << " | Skin(" << b.skins[0].skinKennung << ")=" << b.skins[0].abdeckungProzent << "%";
        int akzentSumme = 0;
        for (const auto& s : b.skins) akzentSumme += static_cast<int>(s.vergesseneAkzentTeile.size());
        if (akzentSumme > 0) os << " VERGESSENE_AKZENTE=" << akzentSumme;
    }
    os << "\n";

    auto listeBefund = [&](const std::string& kontext, const GeometrieBefund& g) {
        for (const SchwebendeInsel& in : g.inseln) {
            os << "  ! SCHWEBEND (" << kontext << "): " << in.teileAnzahl << " Teil(e) ab #" << in.erstesTeil
               << " bei (" << in.mitte.x * 100.0f << ", " << in.mitte.y * 100.0f << ", " << in.mitte.z * 100.0f
               << ") cm, Groesse=(" << in.groesse.x * 100.0f << ", " << in.groesse.y * 100.0f << ", "
               << in.groesse.z * 100.0f << ") cm, Abstand=" << in.minAbstandMm << " mm\n";
        }
        for (const ZFightFund& zf : g.zFightsKritisch) {
            os << "  ! Z-FIGHT (" << kontext << "): Teil #" << zf.teilA << " vs #" << zf.teilB
               << " bei (" << zf.ort.x * 100.0f << ", " << zf.ort.y * 100.0f << ", " << zf.ort.z * 100.0f
               << ") cm, d=" << zf.ebenenAbstandMm << " mm, A=" << zf.flaecheMm2 << " mm^2\n";
        }
    };

    if (!b.basis.sauber()) listeBefund("basis", b.basis);
    for (const auto& af : b.attachmentFehler) listeBefund(af.beschreibung, af.geometrie);
    for (const auto& hf : b.haltungsFehler) listeBefund(hf.beschreibung, hf.geometrie);
    for (const auto& s : b.skins) {
        if (!s.vergesseneAkzentTeile.empty() || s.abdeckungProzent < 15.0f) {
            os << "  ! SKIN (" << s.skinKennung << "): Abdeckung=" << s.abdeckungProzent << "%, vergessene Akzente="
               << s.vergesseneAkzentTeile.size() << "\n";
        }
    }
    return os.str();
}

} // namespace milly
