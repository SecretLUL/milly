// Automated 3D geometry checker for all 16 weapon models (Weapon Build Pipeline, step 1 & 3).
// Checks:
//   - LEGO docking, arc(), cone*(), frustum*(), and floating-part flags
//   - Counter-tests of the geometry checker (detects real gaps, Z-fighting, and occluded inner faces)
//   - All 16 weapons: base model, every matching attachment, full build, movable poses, and skin coverage
#include <doctest/doctest.h>

#include "client/weapons/builder.h"
#include "client/weapons_checker.h"
#include "helpers.h"

#include <cmath>
#include <iostream>

using namespace milly;
using namespace test_helpers;

TEST_CASE("WeaponBuilder: LEGO docking, arc, cone, and frustum are gap-free and z-fight-free") {
    WeaponModel m;
    WeaponBuilder b{m};

    const PartBox receiver = b.steel({0.0f, 0.0f, 0.0f}, {0.040f, 0.050f, 0.220f}, STEEL);
    const PartBox rail = b.onTop(receiver, {0.022f, 0.010f, 0.180f}, DARK);
    const PartBox grip = b.below(receiver, {0.030f, 0.090f, 0.042f}, POLYMER, {0.0f, 0.0f, -0.060f});
    const PartBox handguard = b.inFrontOf(receiver, {0.036f, 0.042f, 0.160f}, POLYMER);
    const PartBox stock = b.behind(receiver, {0.034f, 0.044f, 0.140f}, POLYMER);
    const PartBox clampL = b.leftOf(handguard, {0.010f, 0.018f, 0.050f}, DARK);
    const PartBox leverR = b.rightOf(receiver, {0.008f, 0.012f, 0.030f}, PIN);
    const PartBox barrel = b.tubeInFrontOf(handguard, 0.018f, 0.140f, DARK);

    // Frustum (nozzle / muzzle brake) + cone front sight cleanly docked.
    const PartBox brake = b.frustumZ({0.0f, 0.0f, barrel.front() + 0.018f}, 0.020f, 0.038f, 0.040f, STEEL);
    const PartBox frontSight = b.coneY({0.0f, rail.top() + 0.005f, rail.front() - 0.020f}, 0.008f, 0.012f, PIN);

    // Curved trigger guard between grip and receiver via arc().
    const PartBox guard = b.arc({0.0f, receiver.bottom() + 0.002f, 0.020f},
                                {0.0f, receiver.bottom() - 0.038f, -0.010f},
                                {0.0f, grip.top() - 0.025f, grip.front() - 0.002f},
                                0.010f, 0.0045f, 6, DARK);

    // Thick curved magazine via arc() (checks 0 Z-fights even on large side faces)
    // as well as arbitrary frustum transition with exact length.
    const PartBox magazine = b.arc({0.0f, receiver.bottom() + 0.004f, 0.045f},
                                   {0.0f, receiver.bottom() - 0.095f, 0.055f},
                                   {0.0f, receiver.bottom() - 0.170f, 0.095f},
                                   0.026f, 0.056f, 6, DARK, InstanceKind::WeaponSteel, Shape::Box);
    const PartBox transition = b.frustumZ({0.0f, 0.0f, brake.front() + 0.019f}, 0.036f, 0.028f, 0.040f, STEEL);

    // Horizontal arc in the X-Z plane (e.g. crossbow limb): must not twist 90 degrees mid-arc!
    const PartBox limb = b.arc({0.0f, 0.0f, handguard.front() - 0.010f},
                               {0.110f, 0.0f, handguard.front() - 0.020f},
                               {0.210f, 0.0f, handguard.front() - 0.120f},
                               0.014f, 0.008f, 6, POLYMER);

    CHECK(rail.bottom() == doctest::Approx(receiver.top() - DOCK_OVERLAP).epsilon(1e-4f));
    CHECK(grip.top() == doctest::Approx(receiver.bottom() + DOCK_OVERLAP).epsilon(1e-4f));
    CHECK(handguard.back() == doctest::Approx(receiver.front() - DOCK_OVERLAP).epsilon(1e-4f));
    CHECK(stock.front() == doctest::Approx(receiver.back() + DOCK_OVERLAP).epsilon(1e-4f));
    CHECK(clampL.right() == doctest::Approx(handguard.left() + DOCK_OVERLAP).epsilon(1e-4f));
    CHECK(leverR.left() == doctest::Approx(receiver.right() - DOCK_OVERLAP).epsilon(1e-4f));
    CHECK(brake.front() > barrel.front());
    CHECK(transition.length() == doctest::Approx(0.040f).epsilon(1e-4f));
    CHECK(frontSight.top() > rail.top());
    CHECK(guard.bottom() < receiver.bottom());
    CHECK(magazine.bottom() < receiver.bottom() - 0.15f);
    // Limb in X-Z plane keeps constant height ~14 mm across all segments (no 90-degree twist).
    CHECK(limb.height() == doctest::Approx(0.014f).epsilon(0.001f));

    const GeometryReport report = checkWeaponModel(m);
    CHECK(report.invalidMatrices == 0);
    CHECK(report.islands.empty());
    CHECK(report.criticalZFights.empty());
    CHECK(report.sameMaterialZFights.empty());
}

TEST_CASE("Weapon geometry checker: counter-tests for floating parts, Z-fighting, and flags") {
    SUBCASE("Detects real floating part with exact gap") {
        WeaponModel m;
        WeaponBuilder b{m};
        b.steel({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.200f}, STEEL);
        // 5 mm air gap above the receiver (top 0.020, bottom here 0.025).
        b.steel({0.0f, 0.030f, 0.0f}, {0.020f, 0.010f, 0.040f}, DARK);

        const GeometryReport report = checkWeaponModel(m);
        REQUIRE(report.islands.size() == 1);
        CHECK(report.islands[0].minGapMm == doctest::Approx(5.0f).epsilon(0.2f));
        CHECK_FALSE(report.isClean());
    }

    SUBCASE("Parts explicitly marked with b.floating() are accepted") {
        WeaponModel m;
        WeaponBuilder b{m};
        b.steel({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.200f}, STEEL);
        {
            auto scope = b.floating();
            b.part({0.0f, 0.060f, 0.0f}, {0.002f, 0.002f, 0.002f}, 0xFF2020, Mat4{}, InstanceKind::Emissive);
        }
        const GeometryReport report = checkWeaponModel(m);
        CHECK(report.islands.empty());
        CHECK(report.markedFloatingParts == 1);
        CHECK(report.isClean());
    }

    SUBCASE("Detects coplanar Z-fighting of different colors on outer surface") {
        WeaponModel m;
        WeaponBuilder b{m};
        // Both parts end exactly at z = +0.050 with different colors -> Z-fighting!
        b.part({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.100f}, STEEL, Mat4{}, InstanceKind::WeaponSteel, Shape::Box);
        b.part({0.0f, 0.0f, 0.025f}, {0.020f, 0.020f, 0.050f}, 0xFFFFFF, Mat4{}, InstanceKind::Normal, Shape::Box);

        const GeometryReport report = checkWeaponModel(m);
        CHECK(report.islands.empty());
        REQUIRE_FALSE(report.criticalZFights.empty());
        CHECK(report.criticalZFights[0].planeDistMm < 0.05f);
        CHECK(report.criticalZFights[0].areaMm2 > 300.0f);
        CHECK_FALSE(report.isClean());
    }

    SUBCASE("No false positive for occluded inner faces or opposite touching faces") {
        WeaponModel m;
        WeaponBuilder b{m};
        // Two directly adjacent boxes (opposing normals +Y vs -Y -> no Z-fighting).
        b.part({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.100f}, STEEL, Mat4{}, InstanceKind::WeaponSteel, Shape::Box);
        b.part({0.0f, 0.030f, 0.0f}, {0.020f, 0.020f, 0.060f}, DARK, Mat4{}, InstanceKind::WeaponPolymer, Shape::Box);
        const GeometryReport report = checkWeaponModel(m);
        CHECK(report.criticalZFights.empty());
        CHECK(report.isClean());
    }

    SUBCASE("Empty model is not clean and wedge Z-fighting is detected") {
        WeaponModel empty;
        CHECK_FALSE(checkWeaponModel(empty).isClean());

        WeaponModel m;
        WeaponBuilder b{m};
        // Box and wedge share the exact back face at z = +0.050 with different colors.
        b.part({0.0f, 0.0f, 0.0f}, {0.040f, 0.040f, 0.100f}, STEEL, Mat4{}, InstanceKind::WeaponSteel, Shape::Box);
        b.wedge({0.0f, 0.0f, 0.025f}, {0.020f, 0.020f, 0.050f}, 0xFFFFFF, Mat4{}, InstanceKind::Normal);
        const GeometryReport report = checkWeaponModel(m);
        CHECK_FALSE(report.criticalZFights.empty());
        CHECK_FALSE(report.isClean());
    }

    SUBCASE("WeaponBuilder::tone keeps derived accent colors cleanly camoed") {
        WeaponModel m;
        WeaponBuilder b{m};
        constexpr unsigned int BASE = 0x3A80FF;
        const unsigned int dark = darken(BASE, 0.72f);
        b.applyCamo(BASE, dark, CamoPattern::StreakEnergy);
        b.polymer({0.0f, 0.0f, 0.0f}, {0.04f, 0.04f, 0.12f}, BASE);
        b.polymer({0.0f, 0.025f, 0.0f}, {0.03f, 0.01f, 0.08f}, b.tone(BASE, 0.82f));
        // Counter-check: a direct darken(...) without b.tone() would not stay camoed.
        b.polymer({0.0f, -0.025f, 0.0f}, {0.03f, 0.01f, 0.08f}, darken(BASE, 0.85f));
        REQUIRE(m.parts.size() == 3);
        CHECK(m.parts[0].kind == InstanceKind::StreakEnergy);
        CHECK(m.parts[1].kind == InstanceKind::StreakEnergy);
        CHECK(m.parts[2].kind == InstanceKind::WeaponPolymer);
    }
}

TEST_CASE("Weapon geometry: all 16 weapons pass base, attachment, pose, and skin checks") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass weaponClass = static_cast<WeaponClass>(i);
        const WeaponFullReport report = checkWeaponFull(*values, weaponClass);
        const std::string text = report.isClean() ? std::string{} : formatWeaponCheckReport(report);
        CAPTURE(report.id);
        INFO(text);
        CHECK(report.base.invalidMatrices == 0);
        CHECK(report.base.totalParts > 10);
        CHECK(report.base.islands.empty());
        CHECK(report.base.criticalZFights.empty());
        CHECK(report.attachmentErrors.empty());
        CHECK(report.poseErrors.empty());
        for (const SkinCheckReport& s : report.skins) {
            CAPTURE(s.skinId);
            CHECK(s.missedAccentParts.empty());
            CHECK(s.coveragePercent >= 15.0f);
        }
    }
}

TEST_CASE("Weapon camos: all 12 new camos apply cleanly across all 18 weapons") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    const char* newCamoIds[] = {
        "camo_multicam_arid", "camo_night_ops", "camo_sakura",      "camo_synthwave",
        "camo_crimson_carbon", "camo_sapphire", "camo_platinum",    "camo_cobalt",
        "camo_aurora",        "camo_void_rift", "camo_frostbite",   "camo_bloodlust",
    };

    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        CAPTURE(weaponId(wc));
        for (const char* camoId : newCamoIds) {
            CAPTURE(camoId);
            const AttachmentValues* skin = findAttachment(*values, camoId, wc);
            REQUIRE(skin != nullptr);
            CHECK(skin->pattern != CamoPattern::None);
            CHECK(camoPatternToInstanceKind(skin->pattern) != InstanceKind::Normal);
            const SkinCheckReport r = checkWeaponSkin(*values, wc, *skin);
            CHECK(r.missedAccentParts.empty());
            CHECK(r.coveragePercent >= 15.0f);
        }
    }
}

// Player profile (first-person arms): the hands of weapon models carry four fixed marker colors
// that are swapped for the character skin only when drawing (client/arm_colors.h). So no weapon
// part ever gets tinted, not a single part without hands may have any of these colors.
TEST_CASE("Arm colors: markers only appear on hands and default skin swaps nothing") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto isMarker = [](unsigned int c) { return c == GLOVE || c == KNUCKLE || c == SLEEVE || c == CUFF; };
    auto countMarkers = [&](const WeaponModel& m) {
        int n = 0;
        for (const WeaponPart& q : m.parts) n += isMarker(q.color) ? 1 : 0;
        return n;
    };

    WeaponPose without, with;
    without.hands = false;
    WeaponModel m;
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass weaponClass = static_cast<WeaponClass>(i);
        CAPTURE(i);
        buildWeaponModel({}, without, m, weaponClass);
        CHECK(countMarkers(m) == 0);
        for (const AttachmentValues& a : values->attachments) {
            if (a.weaponClass != weaponClass) continue;
            CAPTURE(a.id);
            buildWeaponModel({&a}, without, m, weaponClass);
            CHECK(countMarkers(m) == 0);
            // With hands: hands stay uncamoed in their marker colors under every weapon skin.
            buildWeaponModel({&a}, with, m, weaponClass);
            for (const WeaponPart& q : m.parts) {
                if (isMarker(q.color)) CHECK((q.kind == InstanceKind::Normal || q.kind == InstanceKind::WeaponPolymer));
            }
        }
        buildWeaponModel({}, with, m, weaponClass);
        CHECK(countMarkers(m) > 0);
    }
    buildMinigun(without, m);
    CHECK(countMarkers(m) == 0);
    buildMinigun(with, m);
    CHECK(countMarkers(m) > 0);

    // Default skin: swaps to itself. A skin only tints the four markers.
    setArmColors(ArmColors{});
    CHECK(armColor(SLEEVE) == SLEEVE);
    CHECK(armColor(CUFF) == CUFF);
    CHECK(armColor(GLOVE) == GLOVE);
    CHECK(armColor(KNUCKLE) == KNUCKLE);
    setArmColors(ArmColors{0xBCA57A, 0x70634A, 0x3A2F22, 0x3A2F22});
    CHECK(armColor(SLEEVE) == 0xBCA57Au);
    CHECK(armColor(GLOVE) == 0x3A2F22u);
    CHECK(armColor(STEEL) == STEEL);
    CHECK(armColor(POLYMER) == POLYMER);
    setArmColors(ArmColors{});
}

TEST_CASE("Weapon geometry: all 10 new attachments visibly alter 3D geometry and meet design constraints") {
    const auto values = loadTestValues();
    REQUIRE(values != nullptr);

    auto modelsDiffer = [](const WeaponModel& a, const WeaponModel& b) {
        if (a.parts.size() != b.parts.size()) return true;
        for (std::size_t i = 0; i < a.parts.size(); ++i) {
            if (a.parts[i].color != b.parts[i].color || a.parts[i].kind != b.parts[i].kind ||
                a.parts[i].shape != b.parts[i].shape) {
                return true;
            }
            for (int k = 0; k < 16; ++k) {
                if (std::fabs(a.parts[i].transform.m[k] - b.parts[i].transform.m[k]) > 1e-4f) return true;
            }
        }
        return false;
    };
    auto countEmissive = [](const WeaponModel& m) {
        int n = 0;
        for (const WeaponPart& p : m.parts) {
            if (p.kind == InstanceKind::Emissive) ++n;
        }
        return n;
    };

    const char* newAttIds[] = {
        "silencer_heavy", "heavy_brake", "grip_control", "hipfire_grip", "stubby_grip",
        "mag_fast",       "overpressure", "match_ammo",  "stock_precision", "counterweight",
    };

    WeaponPose rest;
    rest.hands = false;

    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        const std::string wName = weaponId(wc);
        CAPTURE(wName);
        WeaponModel base;
        buildWeaponModel({}, rest, base, wc);

        for (const char* id : newAttIds) {
            const AttachmentValues* att = findAttachment(*values, id, wc);
            if (!att) continue;
            const std::string attId = id;
            CAPTURE(attId);
            WeaponModel withAtt;
            buildWeaponModel({att}, rest, withAtt, wc);
            CHECK(modelsDiffer(base, withAtt));

            if (std::string(id) == "counterweight") {
                // Counterweight must deliberately NOT add any emissive laser/flashlight lens.
                CHECK(countEmissive(withAtt) == countEmissive(base));
            }
            if (std::string(id) == "silencer_heavy") {
                if (const AttachmentValues* stdSil = findAttachment(*values, "silencer", wc)) {
                    WeaponModel withStd;
                    buildWeaponModel({stdSil}, rest, withStd, wc);
                    CHECK(modelsDiffer(withStd, withAtt));
                }
                if (wc == WeaponClass::Shotgun || wc == WeaponClass::Aa12 || wc == WeaponClass::Browning725) {
                    // Salvo-12 heavy 12ga suppressor: matte gray block below sight line.
                    bool hasSalvoBody = false;
                    float salvoMaxY = -10.0f;
                    for (const WeaponPart& p : withAtt.parts) {
                        if (p.color == 0x585D64u) {
                            hasSalvoBody = true;
                            const PartBox box = computePartBox(p.transform);
                            salvoMaxY = std::max(salvoMaxY, box.max.y);
                        }
                    }
                    CHECK(hasSalvoBody);
                    CHECK(salvoMaxY < withAtt.sightHeight);
                }
            }
            if (std::string(id) == "heavy_brake") {
                if (const AttachmentValues* stdBrake = findAttachment(*values, "muzzle_brake", wc)) {
                    WeaponModel withStd;
                    buildWeaponModel({stdBrake}, rest, withStd, wc);
                    CHECK(modelsDiffer(withStd, withAtt));
                }
            }
            if (std::string(id) == "stock_precision") {
                if (const AttachmentValues* stdHeavy = findAttachment(*values, "stock_heavy", wc)) {
                    WeaponModel withHeavy;
                    buildWeaponModel({stdHeavy}, rest, withHeavy, wc);
                    CHECK(modelsDiffer(withHeavy, withAtt));
                }
            }
        }
    }
}
