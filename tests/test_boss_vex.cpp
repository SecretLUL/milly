// Deterministic core tests for Milestone M1 of Phase 2 ("Commander VEX"):
// Configuration, ~2.30 m geometry, 4 virtual module OBBs, ballistic hits,
// final boss wave schedule (10/20/30), blackout helper, guaranteed loot & victor buff (duration from config/enemies.toml).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/figures.h"
#include "core/net.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

void runCoop(Game& game, const std::array<Input, MAX_COOP_PLAYERS>& inp,
             const std::array<bool, MAX_COOP_PLAYERS>& active, int ticks) {
    for (int i = 0; i < ticks; ++i) game.stepCoop(inp, active);
}

Map openVexMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}, {-35.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -35.0f}};
    return m;
}

template <typename Change>
std::shared_ptr<const Values> valuesWith(Change change) {
    Values v = *loadTestValues();
    change(v);
    return std::make_shared<const Values>(v);
}

std::string removeSection(const std::string& toml, const std::string& header) {
    const std::size_t pos = toml.find(header);
    if (pos == std::string::npos) return toml;
    const std::size_t next = toml.find("\n[", pos + header.size());
    if (next == std::string::npos) return toml.substr(0, pos);
    return toml.substr(0, pos) + toml.substr(next + 1);
}

bool hasEvent(const Game& game, EventKind kind) {
    for (const Event& e : game.events()) {
        if (e.kind == kind) return true;
    }
    return false;
}

void measurePoseHeight(const FigurePose& pose, float* minY, float* maxY) {
    *minY = 1.0e9f;
    *maxY = -1.0e9f;
    for (const FigurePart& part : pose) {
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 local{(corner & 1) ? 0.5f : -0.5f, (corner & 2) ? 0.5f : -0.5f, (corner & 4) ? 0.5f : -0.5f};
            const Vec3 p = transformPoint(part.world, local);
            *minY = std::min(*minY, p.y);
            *maxY = std::max(*maxY, p.y);
        }
    }
}

struct ObbData {
    Vec3 center;
    Vec3 axes[3];
    float half[3];
};

ObbData obbFromMatrix(const Mat4& m) {
    ObbData o{};
    o.center = positionOf(m);
    for (int i = 0; i < 3; ++i) {
        const Vec3 v{m.m[i * 4 + 0], m.m[i * 4 + 1], m.m[i * 4 + 2]};
        const float l = length(v);
        o.axes[i] = l > 1.0e-6f ? v * (1.0f / l) : Vec3{i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f};
        o.half[i] = 0.5f * l;
    }
    return o;
}

bool boxesOverlap(const Mat4& aMat, const Mat4& bMat) {
    const ObbData a = obbFromMatrix(aMat);
    const ObbData b = obbFromMatrix(bMat);
    const Vec3 t = b.center - a.center;
    auto sepAxis = [&](Vec3 axis) {
        const float l = length(axis);
        if (l < 1.0e-6f) return false;
        const Vec3 n = axis * (1.0f / l);
        float ra = 0.0f, rb = 0.0f;
        for (int i = 0; i < 3; ++i) {
            ra += a.half[i] * std::fabs(dot(a.axes[i], n));
            rb += b.half[i] * std::fabs(dot(b.axes[i], n));
        }
        return std::fabs(dot(t, n)) > ra + rb + 1.0e-4f;
    };
    for (int i = 0; i < 3; ++i) {
        if (sepAxis(a.axes[i]) || sepAxis(b.axes[i])) return false;
    }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (sepAxis(cross(a.axes[i], b.axes[j]))) return false;
        }
    }
    return true;
}

Mat4 posePart(const FigurePose& pose, BodyPartKind kind) {
    for (const FigurePart& t : pose) {
        if (t.kind == kind) return t.world;
    }
    return {};
}

void clearWaveByKnife(Game& game, const Values& values, bool* sawBossXp = nullptr,
                      bool* sawVexAnnouncement = nullptr) {
    for (int w = 0; w < 60 && game.livingSoldiers() == 0 && game.state().waves.left > 0; ++w) {
        game.step({});
        if (sawVexAnnouncement && hasEvent(game, EventKind::VexAnnounce)) *sawVexAnnouncement = true;
    }
    auto checkEvents = [&]() {
        if (sawBossXp) {
            for (const XpPopup& x : game.state().hud.xp) {
                if (x.kind == XpKind::BossKill) *sawBossXp = true;
            }
        }
        if (sawVexAnnouncement && hasEvent(game, EventKind::VexAnnounce)) {
            *sawVexAnnouncement = true;
        }
    };
    while (game.livingSoldiers() > 0) {
        std::size_t target = game.state().soldiers.size();
        for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
            if (game.state().soldiers[i].alive) {
                target = i;
                break;
            }
        }
        if (target >= game.state().soldiers.size()) break;
        const float r = game.state().soldiers[target].figure.yaw;
        const Vec3 behind = game.state().soldiers[target].figure.pos - Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
        game.teleportPlayer(behind, r);
        while (game.state().soldiers[target].alive) {
            game.step({0, r, 0.0f});
            checkEvents();
            game.step({BTN_KNIFE, r, 0.0f});
            checkEvents();
            for (int t = 0; t < seconds(values.knife.duration) + 3; ++t) {
                game.step({0, r, 0.0f});
                checkEvents();
            }
        }
    }
}

// Variant A: clears regular enemies of a boss wave and runs through the real boss announcement + startDelay.
bool spawnBossFinaleSolo(Game& game, const Values& values, bool* sawAnnouncement = nullptr) {
    game.testClearRegularWave();
    bool announced = false;
    const int maxTicks = seconds(values.bossWave.startDelay + 0.6f);
    for (int t = 0; t < maxTicks; ++t) {
        game.step({});
        if (hasEvent(game, EventKind::VexAnnounce)) announced = true;
        if (game.state().vex.active) {
            if (sawAnnouncement) *sawAnnouncement = announced;
            return true;
        }
    }
    if (sawAnnouncement) *sawAnnouncement = announced;
    return game.state().vex.active;
}

bool spawnBossFinaleCoop(Game& game, const Values& values, const std::array<bool, MAX_COOP_PLAYERS>& active,
                         bool* sawAnnouncement = nullptr) {
    game.testClearRegularWave();
    const std::array<Input, MAX_COOP_PLAYERS> inp{};
    bool announced = false;
    const int maxTicks = seconds(values.bossWave.startDelay + 0.6f);
    for (int t = 0; t < maxTicks; ++t) {
        game.stepCoop(inp, active);
        if (hasEvent(game, EventKind::VexAnnounce)) announced = true;
        if (game.state().vex.active) {
            if (sawAnnouncement) *sawAnnouncement = announced;
            return true;
        }
    }
    if (sawAnnouncement) *sawAnnouncement = announced;
    return game.state().vex.active;
}

} // namespace

TEST_CASE("VEX M1 Config: load values, checksum, backward compatibility & unknown keys") {
    const auto values = loadTestValues();
    CHECK(values->commanderVex.health >= 10000.0f);
    CHECK(values->commanderVex.shieldMax >= 3000.0f);
    CHECK(values->commanderVex.shieldRegenPerSec == doctest::Approx(0.0f));
    CHECK(values->commanderVex.phase2Threshold == doctest::Approx(0.66f));
    CHECK(values->commanderVex.phase3Threshold == doctest::Approx(0.33f));
    CHECK(values->commanderVex.bodyguardHpFactor >= 0.50f);
    CHECK(values->commanderVex.bodyguardHpFactor <= 0.60f);
    CHECK(values->commanderVex.buffWaves == 5);
    CHECK(values->bossWave.fromWave == 10);
    CHECK(values->bossWave.everyWaves == 10);
    CHECK(NET_PROTOCOL_VERSION == 28); // v27: Operation Fortress (v4.0)

    const std::string sp = readConfigFile("player.toml");
    const std::string wa = readConfigFile("weapons.toml");
    const std::string ge = readConfigFile("enemies.toml");
    const std::string at = readConfigFile("attachments.toml");
    const std::string we = readConfigFile("waves.toml");
    const std::string pe = readConfigFile("perks.toml");

    // Minimal TOML files without [commander_vex] and [boss_wave] remain loadable.
    const std::string geNoVex = removeSection(ge, "[commander_vex]");
    const std::string weNoBoss = removeSection(we, "[boss_wave]");
    std::string error;
    const auto without = loadValuesFromText(sp, wa, geNoVex, at, &error, &weNoBoss, &pe, nullptr);
    REQUIRE_MESSAGE(without.has_value(), error);
    CHECK(without->checksum != values->checksum);

    // Unknown keys in [commander_vex] and [boss_wave] are rejected.
    error.clear();
    const auto badVex = loadValuesFromText(sp, wa, ge + "\nunsinn_vex = 1\n", at, &error, &we, &pe, nullptr);
    CHECK_FALSE(badVex.has_value());
    CHECK_FALSE(error.empty());

    error.clear();
    const std::string weBad = we + "\nunsinn_boss = 1\n";
    const auto badBoss = loadValuesFromText(sp, wa, ge, at, &error, &weBad, &pe, nullptr);
    CHECK_FALSE(badBoss.has_value());
    CHECK_FALSE(error.empty());
}

TEST_CASE("VEX M1 Type & Geometry: ~6.52 m giant body height without affecting existing enemies & 4 module OBBs") {
    CHECK(static_cast<int>(EnemyType::CommanderVex) == 12);
    CHECK(ENEMY_TYPE_COUNT == 14);
    CHECK(isBossEnemy(EnemyType::CommanderVex));
    CHECK(isFinalBoss(EnemyType::CommanderVex));
    CHECK(isSpecialistEnemy(EnemyType::CommanderVex));
    CHECK_FALSE(isHeavyArmored(EnemyType::CommanderVex));
    CHECK(enemyBulk(EnemyType::CommanderVex) == doctest::Approx(3.15f));

    Figure soldier{}, jug{}, vex{};
    soldier.bulk = enemyBulk(EnemyType::Soldier);
    jug.bulk = enemyBulk(EnemyType::Juggernaut);
    vex.bulk = enemyBulk(EnemyType::CommanderVex);

    float minS = 0, maxS = 0, minJ = 0, maxJ = 0, minV = 0, maxV = 0;
    const FigurePose poseVex = computePose(vex);
    measurePoseHeight(computePose(soldier), &minS, &maxS);
    measurePoseHeight(computePose(jug), &minJ, &maxJ);
    measurePoseHeight(poseVex, &minV, &maxV);

    CHECK(maxS > 1.65f);
    CHECK(maxS < 1.95f);
    CHECK(maxJ > 2.00f);
    CHECK(maxJ < 2.12f);
    CHECK(maxV >= 6.20f);
    CHECK(maxV <= 6.90f);
    CHECK(minV > -0.10f);
    CHECK(minV < 0.15f);

    const Mat4 chestVex = posePart(poseVex, BodyPartKind::Chest);
    const float chestWidth = length({chestVex.m[0], chestVex.m[1], chestVex.m[2]});
    CHECK(chestWidth > 2.1f);

    const VexModuleGeometry rw = computeVexRocketPod(vex);
    const VexModuleGeometry ml = computeVexEnergyModule(vex, true);
    const VexModuleGeometry mr = computeVexEnergyModule(vex, false);
    const VexModuleGeometry pz = computeVexArmor(vex);

    // All 4 module centers are cleanly separated and frame axes have unit length.
    CHECK(length(rw.center - ml.center) > 0.5f);
    CHECK(length(rw.center - mr.center) > 0.25f);
    CHECK(length(ml.center - mr.center) > 4.2f);
    CHECK(length(pz.center - ml.center) > 0.4f);
    CHECK(length({rw.frame.m[0], rw.frame.m[1], rw.frame.m[2]}) == doctest::Approx(1.0f).epsilon(0.01f));
    CHECK(length({pz.frame.m[4], pz.frame.m[5], pz.frame.m[6]}) == doctest::Approx(1.0f).epsilon(0.01f));

    // No OBB overlap between the 4 modules themselves or with helmet, chest (incl. hit tolerance)
    // and shoulder/arm zones across aim = 0.0 / 0.5 / 1.0 and walk phases.
    for (float aim : {0.0f, 0.5f, 1.0f}) {
        for (float phase : {0.0f, 1.5f, 3.0f}) {
            Figure f = vex;
            f.aim = aim;
            f.walkPhase = phase;
            f.stride = phase > 0.0f ? 1.0f : 0.0f;
            const FigurePose p = computePose(f);
            const Mat4 helmet = posePart(p, BodyPartKind::Helmet);
            const Mat4 chest = posePart(p, BodyPartKind::Chest) * scaling({1.12f, 1.08f, 1.12f});
            const Mat4 arms[4] = {
                posePart(p, BodyPartKind::UpperArmLeft) * scaling({1.14f, 1.06f, 1.14f}),
                posePart(p, BodyPartKind::LowerArmLeft) * scaling({1.14f, 1.06f, 1.14f}),
                posePart(p, BodyPartKind::UpperArmRight) * scaling({1.14f, 1.06f, 1.14f}),
                posePart(p, BodyPartKind::LowerArmRight) * scaling({1.14f, 1.06f, 1.14f}),
            };
            const Mat4 mods[4] = {
                computeVexRocketPod(f).box,
                computeVexEnergyModule(f, true).box,
                computeVexEnergyModule(f, false).box,
                computeVexArmor(f).box,
            };
            for (int i = 0; i < 4; ++i) {
                CHECK_FALSE(boxesOverlap(mods[i], helmet));
                CHECK_FALSE(boxesOverlap(mods[i], chest));
                for (int j = i + 1; j < 4; ++j) {
                    CHECK_FALSE(boxesOverlap(mods[i], mods[j]));
                }
                if (i < 3) {
                    for (int a = 0; a < 4; ++a) {
                        CHECK_FALSE(boxesOverlap(mods[i], arms[a]));
                    }
                }
            }
        }
    }
}

TEST_CASE("VEX M1 Ballistics: broadphase >= 2.8 m, all 4 module OBBs across aim 0/0.5/1, head factor & GRENADE_LAUNCHER") {
    const auto values = valuesWith([](Values& v) {
        v.assaultRifle.adsSpread = 0.0f;
        v.assaultRifle.rangeFull = 60.0f;
    });
    Game game(openVexMap(), values, 7);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.stopWaves();

    const Vec3 vexPos{0.0f, 0.0f, 10.0f};
    const int idx = game.spawnEnemy(EnemyType::CommanderVex, vexPos, PI);
    REQUIRE(idx >= 0);

    const float expectedModuleDmg = values->assaultRifle.damage * values->assaultRifle.armoredDamageFactor;
    const float expectedArmDmg = values->assaultRifle.damage * values->assaultRifle.limbFactor *
                                 values->commanderVex.limbFactor * values->assaultRifle.armoredDamageFactor;
    REQUIRE(std::fabs(expectedModuleDmg - expectedArmDmg) > 2.0f);

    // Frontal shots directly at all 4 module centers hit hitVexModule (NOT upper/lower arms)
    // across aim = 0.0, 0.5, and 1.0.
    for (float aim : {0.0f, 0.5f, 1.0f}) {
        INFO("aim = " << aim);
        Figure f = game.state().soldiers[static_cast<std::size_t>(idx)].figure;
        f.pos = vexPos;
        f.yaw = PI;
        f.aim = aim;

        const VexModuleGeometry mod[4] = {
            computeVexRocketPod(f),
            computeVexEnergyModule(f, true),
            computeVexEnergyModule(f, false),
            computeVexArmor(f),
        };
        for (int m = 0; m < 4; ++m) {
            INFO("module = " << m);
            game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
            const AimAngles b = aimAt(game, mod[m].center);
            runTicks(game, BTN_AIM, 90, b.yaw, b.pitch);
            SoldierState& vexMut = game.mutableState().soldiers[static_cast<std::size_t>(idx)];
            vexMut.figure.pos = vexPos;
            vexMut.figure.yaw = PI;
            vexMut.figure.aim = aim;
            const float hpBefore = vexMut.health;
            game.step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
            const float delta = hpBefore - game.state().soldiers[static_cast<std::size_t>(idx)].health;
            CHECK(delta == doctest::Approx(expectedModuleDmg).epsilon(0.01f));
            runTicks(game, BTN_AIM, 12, b.yaw, b.pitch); // wait for fire interval
        }
    }

    // If chest armor bit (0x08) is cleared, shots at armor center pass straight through to the chest.
    game.mutableState().vex.moduleMask = 0x07u;
    {
        SoldierState& vexMut = game.mutableState().soldiers[static_cast<std::size_t>(idx)];
        vexMut.figure.pos = vexPos;
        vexMut.figure.yaw = PI;
        vexMut.figure.aim = 1.0f;
        const VexModuleGeometry pz = computeVexArmor(vexMut.figure);
        const AimAngles bChest = aimAt(game, pz.center);
        runTicks(game, BTN_AIM, 90, bChest.yaw, bChest.pitch);
        game.mutableState().soldiers[static_cast<std::size_t>(idx)].figure.aim = 1.0f;
        const float hpBefore = game.state().soldiers[static_cast<std::size_t>(idx)].health;
        game.step({BTN_AIM | BTN_FIRE, bChest.yaw, bChest.pitch});
        const float delta = hpBefore - game.state().soldiers[static_cast<std::size_t>(idx)].health;
        const float expectedChestDmg = values->assaultRifle.damage * values->assaultRifle.bodyFactor *
                                       values->commanderVex.armorFactor *
                                       values->assaultRifle.armoredDamageFactor;
        CHECK(delta == doctest::Approx(expectedChestDmg).epsilon(0.01f));
        runTicks(game, BTN_AIM, 12, bChest.yaw, bChest.pitch);
    }

    // ADS headshot uses commanderVex.headFactor (from realistic combat distance 14 m).
    {
        game.teleportPlayer({0.0f, 0.0f, -4.0f}, 0.0f);
        runTicks(game, 0, 180, 0.0f, 0.0f); // let recoil decay completely
        SoldierState& vexMut = game.mutableState().soldiers[static_cast<std::size_t>(idx)];
        vexMut.figure.yaw = PI;
        vexMut.figure.aim = 1.0f;
        const Vec3 helmetCenter = positionOf(posePart(computePose(vexMut.figure), BodyPartKind::Helmet)) + Vec3{0.0f, 0.12f, 0.0f};
        const AimAngles bHead = aimAt(game, helmetCenter);
        runTicks(game, BTN_AIM, 90, bHead.yaw, bHead.pitch);
        const float hpBefore = game.state().soldiers[static_cast<std::size_t>(idx)].health;
        game.step({BTN_AIM | BTN_FIRE, bHead.yaw, bHead.pitch});
        const float delta = hpBefore - game.state().soldiers[static_cast<std::size_t>(idx)].health;
        const float expectedHeadDmg = values->assaultRifle.damage * values->assaultRifle.headFactor *
                                      values->commanderVex.headFactor *
                                      values->assaultRifle.unarmoredDamageFactor;
        CHECK(delta == doctest::Approx(expectedHeadDmg).epsilon(0.01f));
    }

    // GRENADE_LAUNCHER hits VEX module OBBs directly in flight and ignores disabled modules (moduleMask).
    {
        Game glGame(openVexMap(), values, 11, loadoutWithWeapon(WeaponClass::GrenadeLauncher));
        glGame.setInvulnerable(true);
        glGame.setEnemiesStandStill(true);
        glGame.stopWaves();
        const int glVex = glGame.spawnEnemy(EnemyType::CommanderVex, vexPos, PI);
        REQUIRE(glVex >= 0);
        REQUIRE(equipWeapon(glGame, WeaponClass::GrenadeLauncher));
        glGame.teleportPlayer({0.0f, 0.0f, 6.0f}, 0.0f);
        runTicks(glGame, BTN_AIM, 30, 0.0f, 0.0f);
        const Figure vf = glGame.state().soldiers[static_cast<std::size_t>(glVex)].figure;
        const VexModuleGeometry ml = computeVexEnergyModule(vf, true);
        const AimAngles bGl = aimAt(glGame, ml.center);
        runTicks(glGame, BTN_AIM, 10, bGl.yaw, bGl.pitch);
        const float hpBefore = glGame.state().soldiers[static_cast<std::size_t>(glVex)].health;
        glGame.step({BTN_AIM | BTN_FIRE, bGl.yaw, bGl.pitch});
        REQUIRE(glGame.state().grenades.size() == 1);
        CHECK(glGame.state().grenades[0].kind == GRENADE_LAUNCHER);
        runTicks(glGame, 0, 16, bGl.yaw, bGl.pitch);
        CHECK(glGame.state().grenades.empty());
        CHECK(glGame.state().soldiers[static_cast<std::size_t>(glVex)].health < hpBefore);

        // If bit 0x02 (left energy module) is cleared, the grenade flies past the module spot without detonating immediately.
        glGame.mutableState().vex.moduleMask = 0x0Du;
        runTicks(glGame, BTN_AIM, 60, bGl.yaw, bGl.pitch);
        glGame.step({BTN_AIM | BTN_FIRE, bGl.yaw, bGl.pitch});
        REQUIRE(glGame.state().grenades.size() == 1);
        runTicks(glGame, 0, 8, bGl.yaw, bGl.pitch);
        CHECK(glGame.state().grenades.size() == 1);
    }

    // Crossbow bolt (GRENADE_BOLT) helmet headshot also uses commanderVex.headFactor (145 * 2.4 * 1.45 * 1.0 = 504.6).
    {
        const auto cbValues = valuesWith([](Values& v) {
            v.crossbow.adsSpread = 0.0f;
            v.crossbow.rangeFull = 60.0f;
        });
        Game boltGame(openVexMap(), cbValues, 13, loadoutWithWeapon(WeaponClass::Crossbow));
        boltGame.setInvulnerable(true);
        boltGame.setEnemiesStandStill(true);
        boltGame.stopWaves();
        const int bVex = boltGame.spawnEnemy(EnemyType::CommanderVex, vexPos, PI);
        REQUIRE(bVex >= 0);
        REQUIRE(equipWeapon(boltGame, WeaponClass::Crossbow));
        // Shoot from realistic combat distance (14 m) so the protruding chest armor of the 5.5 m giant
        // does not block the line of sight to the helmet from steeply below.
        boltGame.teleportPlayer({0.0f, 0.0f, -4.0f}, 0.0f);
        runTicks(boltGame, BTN_AIM, 90, 0.0f, 0.0f);
        SoldierState& vexMut = boltGame.mutableState().soldiers[static_cast<std::size_t>(bVex)];
        vexMut.figure.yaw = PI;
        vexMut.figure.aim = 1.0f;
        const Vec3 helmetCenter = positionOf(posePart(computePose(vexMut.figure), BodyPartKind::Helmet)) + Vec3{0.0f, 0.12f, 0.0f};
        const AimAngles bCb = aimAt(boltGame, helmetCenter);
        runTicks(boltGame, BTN_AIM, 20, bCb.yaw, bCb.pitch);
        const float hpBefore = boltGame.state().soldiers[static_cast<std::size_t>(bVex)].health;
        boltGame.step({BTN_AIM | BTN_FIRE, bCb.yaw, bCb.pitch});
        REQUIRE(boltGame.state().grenades.size() == 1);
        CHECK(boltGame.state().grenades[0].kind == GRENADE_BOLT);
        runTicks(boltGame, 0, 20, bCb.yaw, bCb.pitch);
        CHECK(boltGame.state().grenades.empty());
        const float delta = hpBefore - boltGame.state().soldiers[static_cast<std::size_t>(bVex)].health;
        const float expectedBoltDmg = cbValues->crossbow.damage * cbValues->crossbow.headFactor *
                                      cbValues->commanderVex.headFactor *
                                      cbValues->crossbow.unarmoredDamageFactor;
        CHECK(expectedBoltDmg == doctest::Approx(504.6f).epsilon(0.01f));
        CHECK(delta == doctest::Approx(expectedBoltDmg).epsilon(0.01f));
    }
}

TEST_CASE("VEX M1 Wave Schedule: Variant A (regular wave -> 4.5s announcement -> VEX), scaling & special suppression") {
    const auto values = loadTestValues();
    Game game(buildIndustrialMap(), values, 19);
    game.setInvulnerable(true);

    CHECK_FALSE(game.isBossWave(9));
    CHECK(game.isBossWave(10));
    CHECK(game.isBossWave(20));
    CHECK(game.isBossWave(30));
    CHECK(values->bossWave.startDelay == doctest::Approx(4.5f));

    // (a) Variant A: Wave 10 starts first as a regular wave with normal enemies (!z.vex.active, no mini-contract).
    game.startWave(10);
    CHECK(game.state().waves.total > 1);
    CHECK_FALSE(game.state().vex.active);
    CHECK_FALSE(hasEvent(game, EventKind::VexAnnounce));

    // Even after 15 seconds, no mini-contract during boss wave.
    runTicks(game, 0, seconds(15.0f));
    CHECK_FALSE(game.state().waves.contractActive);
    CHECK_FALSE(game.state().vex.active);

    // (b) Real unabbreviated Variant A run (clear 2 regular enemies by knife -> VexAnnouncement -> 4.5 s -> VEX):
    {
        const auto smallValues = valuesWith([](Values& v) {
            v.waves.startEnemies = 2;
            v.waves.enemiesPerWave = 0;
            v.waves.spawnInterval = 0.0f;
            v.waves.rusherFromWave = 1000;
            v.waves.armoredFromWave = 1000;
            v.waves.pyroFromWave = 1000;
            v.waves.phantomFromWave = 1000;
            v.waves.technicianFromWave = 1000;
            v.waves.juggernautFromWave = 1000;
            v.waves.infiltratorFromWave = 1000;
            v.waves.grenadierFromWave = 1000;
            v.waves.sniperFromWave = 1000;
            v.waves.bomberFromWave = 1000;
            v.waves.shieldbearerFromWave = 1000;
        });
        Game varA(openVexMap(), smallValues, 21);
        varA.setInvulnerable(true);
        varA.startWave(10);
        CHECK(varA.state().waves.total == 2);
        CHECK_FALSE(varA.state().vex.active);
        runTicks(varA, 0, 5);
        CHECK(varA.livingSoldiers() == 2);
        bool sawAnnounce = false;
        clearWaveByKnife(varA, *smallValues, nullptr, &sawAnnounce);

        // After the last regular enemy, the wave does NOT end; VexAnnouncement fires and runs ~4.5 s lead-in!
        if (hasEvent(varA, EventKind::VexAnnounce)) sawAnnounce = true;
        for (int t = 0; t < seconds(smallValues->bossWave.startDelay * 0.45f); ++t) {
            varA.step({});
            if (hasEvent(varA, EventKind::VexAnnounce)) sawAnnounce = true;
        }
        CHECK(sawAnnounce);
        CHECK(varA.state().waves.phase == WavePhase::Combat);
        CHECK(varA.state().waves.left == 1);
        CHECK_FALSE(varA.state().vex.active); // Not spawned yet during the 4.5 s announcement!

        // After the 4.5 s elapse, VEX's rocket-thruster descent starts with full base HP.
        runTicks(varA, 0, seconds(smallValues->bossWave.startDelay * 0.65f + 0.2f));
        CHECK(varA.state().vex.active);
        CHECK(varA.state().vex.phase == 1);
        CHECK(varA.state().vex.landingActive);
        CHECK(varA.state().vex.healthMax == doctest::Approx(smallValues->commanderVex.health));
    }

    // Wave 30 theoretically collides with specialWaves (every 3) & miniContract (every 2): both suppressed!
    game.testSetSpecialWave(SpecialWave::Blackout, SpecialWave::None);
    game.startWave(30);
    CHECK(game.state().waves.specialActive == SpecialWave::None);
    CHECK(game.state().waves.specialPreview == SpecialWave::None);
    CHECK_FALSE(game.state().vex.active);
    bool sawW30Announce = false;
    REQUIRE(spawnBossFinaleSolo(game, *values, &sawW30Announce));
    CHECK(sawW30Announce);
    const float hpW30 = game.state().vex.healthMax;
    CHECK(hpW30 == doctest::Approx(values->commanderVex.health * (1.0f + 2.0f * values->bossWave.hpGrowthPerBoss)));

    // Co-op with 2 players scales boss HP according to coopHpFactorPerPlayer.
    Loadout lo;
    Game coop(buildIndustrialMap(), values, 19, lo);
    coop.enableCoop(true);
    REQUIRE(coop.addCoopPlayer(0, "Ammar", lo));
    REQUIRE(coop.addCoopPlayer(1, "Buddy", lo));
    coop.setInvulnerable(true);
    coop.startWave(10);
    CHECK_FALSE(coop.state().vex.active);
    bool sawCoopAnnounce = false;
    REQUIRE(spawnBossFinaleCoop(coop, *values, {true, true, false, false}, &sawCoopAnnounce));
    CHECK(sawCoopAnnounce);
    CHECK(coop.state().vex.healthMax ==
          doctest::Approx(values->commanderVex.health * (1.0f + values->bossWave.coopHpFactorPerPlayer)));
}

TEST_CASE("VEX M1 Rewards & Status: blackout helper, guaranteed loot, BossKill XP, victor buff & sandbox") {
    const auto values = valuesWith([](Values& v) {
        v.waves.startEnemies = 1;
        v.waves.enemiesPerWave = 0;
        v.waves.intermission = 4.0f;
        v.fortress.tacticalBreakSec = 4.0f;
        v.waves.spawnInterval = 0.0f;
    });
    Game game(openVexMap(), values, 33);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);

    // 1. Sandbox spawn hook in Phase 2 + isBlackoutActive
    const int sbIdx = game.spawnVexInSandbox(2, false);
    REQUIRE(sbIdx >= 0);
    CHECK(game.state().vex.active);
    CHECK(game.state().vex.phase == 2);
    CHECK(game.state().vex.landingActive);
    CHECK((game.state().vex.moduleMask & 0x08u) == 0);
    CHECK(hasEvent(game, EventKind::VexAnnounce));

    game.mutableState().waves.bossBlackoutRemaining = 3.0f;
    CHECK(isBlackoutActive(game.state()));
    game.stopWaves();
    CHECK_FALSE(isBlackoutActive(game.state()));
    CHECK_FALSE(game.state().vex.active);

    // 1b. Multi-VEX protection: if a second untracked CommanderVex dies, vex.active stays active for the living boss.
    game.removeAllEnemies();
    const int trackedVex = game.spawnVexInSandbox(1, true);
    const int untrackedVex = game.spawnEnemy(EnemyType::CommanderVex, {6.0f, 0.0f, 8.0f}, PI);
    REQUIRE(trackedVex >= 0);
    REQUIRE(untrackedVex >= 0);
    REQUIRE(untrackedVex != trackedVex);
    REQUIRE(game.state().vex.active);
    REQUIRE(game.state().vex.soldierIndex == trackedVex);
    game.mutableState().soldiers[static_cast<std::size_t>(untrackedVex)].health = 1.0f;
    {
        const float r = game.state().soldiers[static_cast<std::size_t>(untrackedVex)].figure.yaw;
        const Vec3 behind = game.state().soldiers[static_cast<std::size_t>(untrackedVex)].figure.pos -
                            Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
        game.teleportPlayer(behind, r);
        game.step({0, r, 0.0f});
        game.step({BTN_KNIFE, r, 0.0f});
        runTicks(game, 0, seconds(values->knife.duration) + 3, r, 0.0f);
    }
    CHECK_FALSE(game.state().soldiers[static_cast<std::size_t>(untrackedVex)].alive);
    CHECK(game.state().soldiers[static_cast<std::size_t>(trackedVex)].alive);
    CHECK(game.state().vex.active);
    CHECK(game.state().vex.soldierIndex == trackedVex);
    CHECK(game.state().player.vexBuffKind == VexBuffKind::None);
    game.removeAllEnemies();

    // 1c. Multi-VEX death order & double-spawn protection:
    //     Double spawnVexInSandbox / spawnEnemyInSandbox(CommanderVex) creates no orphaned VEX instances;
    //     if v1 dies FIRST, a subsequent kill on v2 must not trigger a second jackpot/buff/VexDefeated.
    {
        auto killByKnifeCountDefeated = [&](int idx) {
            int defeated = 0;
            game.mutableState().soldiers[static_cast<std::size_t>(idx)].health = 1.0f;
            const float r = game.state().soldiers[static_cast<std::size_t>(idx)].figure.yaw;
            const Vec3 behind = game.state().soldiers[static_cast<std::size_t>(idx)].figure.pos -
                                Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
            game.teleportPlayer(behind, r);
            game.step({0, r, 0.0f});
            defeated += countEvents(game, EventKind::VexDefeated);
            game.step({BTN_KNIFE, r, 0.0f});
            defeated += countEvents(game, EventKind::VexDefeated);
            const int ticks = seconds(values->knife.duration) + 3;
            for (int t = 0; t < ticks; ++t) {
                game.step({0, r, 0.0f});
                defeated += countEvents(game, EventKind::VexDefeated);
            }
            return defeated;
        };

        const int v1 = game.spawnVexInSandbox(1, true);
        REQUIRE(v1 >= 0);
        const int remBefore = game.state().waves.left;
        CHECK(game.spawnVexInSandbox(2, false) == -1);
        CHECK(game.spawnEnemyInSandbox(EnemyType::CommanderVex) == -1);
        CHECK(game.livingSoldiers() == 1);
        CHECK(game.state().waves.left == remBefore);
        CHECK(game.state().vex.active);
        CHECK(game.state().vex.soldierIndex == v1);
        CHECK(game.state().vex.phase == 1);

        const int v2 = game.spawnEnemy(EnemyType::CommanderVex, {6.0f, 0.0f, 8.0f}, PI);
        REQUIRE(v2 >= 0);
        REQUIRE(v2 != v1);
        CHECK(game.state().vex.soldierIndex == v1);

        game.mutableState().hud.xpTotal = 0;
        game.mutableState().hud.xp.clear();
        const int defeatedV1 = killByKnifeCountDefeated(v1);
        CHECK(defeatedV1 == 1);
        CHECK_FALSE(game.state().vex.active);
        CHECK(game.state().vex.soldierIndex == -1);
        CHECK(game.state().player.vexBuffKind != VexBuffKind::None);
        CHECK(game.state().player.vexBuffWaves == values->commanderVex.buffWaves);
        const int xpAfterV1 = game.state().hud.xpTotal;
        CHECK(xpAfterV1 >= values->commanderVex.teamBonusXp);
        bool sawBossXpV1 = false;
        for (const XpPopup& x : game.state().hud.xp) {
            if (x.kind == XpKind::BossKill) sawBossXpV1 = true;
        }
        CHECK(sawBossXpV1);

        // Set marker to verify that v2 kill does not trigger buff reroll / TeamBonus / VexDefeated.
        game.mutableState().player.vexBuffKind = VexBuffKind::Damage;
        game.mutableState().player.vexBuffWaves = 1;
        game.mutableState().hud.xp.clear();
        const int defeatedV2 = killByKnifeCountDefeated(v2);
        CHECK(defeatedV2 == 0);
        CHECK_FALSE(game.state().vex.active);
        CHECK(game.state().player.vexBuffKind == VexBuffKind::Damage);
        CHECK(game.state().player.vexBuffWaves == 1);
        CHECK(game.state().hud.xpTotal < xpAfterV1 + values->commanderVex.xpKill + values->commanderVex.teamBonusXp);
        int countBossXpV2 = 0;
        bool sawTeamBonusXpV2 = false;
        for (const XpPopup& x : game.state().hud.xp) {
            if (x.kind == XpKind::BossKill) {
                ++countBossXpV2;
                if (x.points == values->commanderVex.teamBonusXp) sawTeamBonusXpV2 = true;
            }
        }
        CHECK(countBossXpV2 == 1);
        CHECK_FALSE(sawTeamBonusXpV2);
        game.removeAllEnemies();

        // Single spawnEnemy(CommanderVex) activates tracking via occupySlot.
        const int singleVex = game.spawnEnemy(EnemyType::CommanderVex, {6.0f, 0.0f, 8.0f}, PI);
        REQUIRE(singleVex >= 0);
        CHECK(game.state().vex.active);
        CHECK(game.state().vex.soldierIndex == singleVex);
        game.mutableState().player.vexBuffKind = VexBuffKind::None;
        game.mutableState().player.vexBuffWaves = 0;
        game.removeAllEnemies();
    }

    // 2. Kill Wave 10 Boss -> Plate + Mag guaranteed, BossKill XP + TeamBonus, victor buff survives Wave 10 end,
    //    applies for the next buffWaves full waves (11, 12, ...), and expires at the end of the last one!
    game.removeAllEnemies();
    game.healAndArmorFull();
    game.refillAmmoAndGrenades();
    game.startWave(10);
    REQUIRE(spawnBossFinaleSolo(game, *values));
    REQUIRE(game.livingSoldiers() == 1);
    runTicks(game, 0, seconds(values->commanderVex.landingDuration + 0.2f));
    const int w10VexIdx = game.state().vex.soldierIndex;
    REQUIRE(w10VexIdx >= 0);
    game.mutableState().soldiers[static_cast<std::size_t>(w10VexIdx)].health = 1.0f;
    game.mutableState().loot.clear();
    bool sawBossXp = false;
    clearWaveByKnife(game, *values, &sawBossXp);

    // Guaranteed double drop (Plate + Mag) & BossKill / TeamBonus XP
    bool hasPlate = false, hasMag = false;
    for (const LootDrop& b : game.state().loot) {
        if (b.kind == LOOT_PLATE) hasPlate = true;
        if (b.kind == LOOT_MAG) hasMag = true;
    }
    CHECK(hasPlate);
    CHECK(hasMag);

    for (const XpPopup& x : game.state().hud.xp) {
        if (x.kind == XpKind::BossKill) sawBossXp = true;
    }
    CHECK(sawBossXp);

    CHECK(game.state().player.vexBuffKind != VexBuffKind::None);
    const int buffWaves = values->commanderVex.buffWaves;
    REQUIRE(buffWaves >= 1);
    CHECK(game.state().player.vexBuffWaves == buffWaves);

    // Intermission after Wave 10: boss wave itself must NOT count down the victor buff!
    runTicks(game, 0, 5);
    CHECK(game.state().waves.phase == WavePhase::Break);
    CHECK(game.state().player.vexBuffWaves == buffWaves);

    // Each full buff wave (11, 12, ...) counts down one wave during the intermission afterwards;
    // after the last buff wave the buff expires. Wave 10 opens the 20s Evacuate/Overdrive vote
    // (which defaults to Overdrive on timeout), so step through Break until Combat begins.
    for (int i = 1; i <= buffWaves; ++i) {
        CAPTURE(i);
        const int maxBreakTicks = seconds(values->overdrive.voteDuration + values->overdrive.upgradePickDuration +
                                          values->waves.intermission + 8.0f);
        for (int t = 0; t < maxBreakTicks && game.state().waves.phase == WavePhase::Break; ++t) {
            runTicks(game, 0, 1);
        }
        REQUIRE(game.state().waves.wave == 10 + i);
        REQUIRE(game.state().waves.phase == WavePhase::Combat);
        CHECK(game.state().player.vexBuffWaves == buffWaves - i + 1);
        clearWaveByKnife(game, *values);
        runTicks(game, 0, 5);
        REQUIRE(game.state().waves.phase == WavePhase::Break);
        CHECK(game.state().player.vexBuffWaves == buffWaves - i);
        if (i < buffWaves) {
            CHECK(game.state().player.vexBuffKind != VexBuffKind::None);
        } else {
            CHECK(game.state().player.vexBuffKind == VexBuffKind::None);
        }
    }
}

TEST_CASE("VEX M2 Landing & Start Delay: map-center descent, no gate spawn & camera shake for all co-op players") {
    const auto values = loadTestValues();
    Loadout lo;
    Game coop(buildIndustrialMap(), values, 101, lo);
    coop.enableCoop(true);
    REQUIRE(coop.addCoopPlayer(0, "Alpha", lo));
    REQUIRE(coop.addCoopPlayer(1, "Bravo", lo));

    coop.startWave(10);
    const std::array<Input, MAX_COOP_PLAYERS> inp{};
    const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
    bool sawAnnounce = false;
    REQUIRE(spawnBossFinaleCoop(coop, *values, active, &sawAnnounce));
    CHECK(sawAnnounce);
    REQUIRE(coop.state().vex.active);
    REQUIRE(coop.state().vex.landingActive);
    const int vexIdx = coop.state().vex.soldierIndex;
    REQUIRE(vexIdx >= 0);

    // Spawns in the middle of the map (far from gates) at landingHeight (~24 m).
    const Vec3 startPos = coop.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.pos;
    CHECK(horizontalDistance(startPos, {0.0f, 0.0f, 0.0f}) < 6.0f);
    CHECK(startPos.y >= values->commanderVex.landingHeight - 0.5f);
    for (const Vec3& gate : coop.map().entrances) {
        CHECK(horizontalDistance(startPos, gate) > 10.0f);
    }

    // Player 0 stands inside landing radius (2.5 m), Player 1 stands 25 m away.
    coop.mutableState();
    float prevY = startPos.y;
    bool landingSeen = false;
    float shakeP0 = 0.0f, shakeP1 = 0.0f;
    for (int t = 0; t < seconds(values->commanderVex.landingDuration + 0.5f); ++t) {
        coop.stepCoop(inp, active);
        const float yNow = coop.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.pos.y;
        if (coop.state().vex.landingActive) {
            CHECK(yNow <= prevY + 0.001f); // moveEnemyFigure does not reset Y!
        }
        prevY = yNow;
        if (hasEvent(coop, EventKind::VexLanding)) {
            landingSeen = true;
            shakeP0 = std::max(shakeP0, coop.stateForPlayer(0).view.cameraKick);
            shakeP1 = std::max(shakeP1, coop.stateForPlayer(1).view.cameraKick);
            break;
        }
    }
    CHECK(landingSeen);
    CHECK_FALSE(coop.state().vex.landingActive);
    CHECK(coop.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.pos.y < 1.0f);
    CHECK(shakeP0 > 0.5f);
    CHECK(shakeP1 > 0.5f); // All co-op players receive strong landing shake!

    // During startDelay (1.5 s) no special ability starts (no warn laser / mortar / flare).
    bool tooEarlySpecial = false;
    for (int t = 0; t < seconds(values->bossWave.startDelay * 0.75f); ++t) {
        coop.stepCoop(inp, active);
        if (coop.state().vex.warnLaserActive || !coop.state().mortarTargets.empty() || coop.state().vex.flareActive) {
            tooEarlySpecial = true;
        }
    }
    CHECK_FALSE(tooEarlySpecial);
}

TEST_CASE("VEX M2 Phase 1 Abilities: burst rifle, warn-laser penetration, mortar & reinforcement flare") {
    const auto values = loadTestValues();
    Game game(openVexMap(), values, 202);
    game.setWavesPaused(true);
    game.healAndArmorFull();
    game.teleportPlayer({0.0f, 0.0f, 16.0f}, PI);
    const int vexIdx = game.spawnVexInSandbox(1, true);
    REQUIRE(vexIdx >= 0);

    bool sawLaserWarn = false, sawLaserShot = false, sawMortar = false, sawFlare = false, sawMg = false;
    bool playerTookDamage = false;
    int mortarCircleCount = 0;
    int lastSpecialTick = -10000;
    int minSpecialGapTicks = 100000;
    int specialStarts = 0;
    float hpBefore = game.state().player.health + game.state().player.armor;
    for (int t = 0; t < seconds(30.0f); ++t) {
        const bool wasMortarEmpty = game.state().mortarTargets.empty();
        game.step({0, PI, 0.0f});
        const float hpNow = game.state().player.health + game.state().player.armor;
        if (hpNow < hpBefore) {
            playerTookDamage = true;
            hpBefore = hpNow;
        }
        if (game.state().player.health < 75.0f) { // Stay above single-hit mortar/laser damage (55)
            game.healAndArmorFull();
            hpBefore = game.state().player.health + game.state().player.armor;
        }
        const bool startLaser = hasEvent(game, EventKind::VexLaserWarn);
        // Count only the start of a new mortar salvo (not the 3 individual incoming whistle events of the same salvo).
        const bool startMortar = wasMortarEmpty && !game.state().mortarTargets.empty();
        const bool startFlare = hasEvent(game, EventKind::VexFlare);
        const int startsInTick = (startLaser ? 1 : 0) + (startMortar ? 1 : 0) + (startFlare ? 1 : 0);
        CHECK(startsInTick <= 1); // Slow-paced: never multiple special events on the same tick!
        if (startsInTick > 0) {
            if (lastSpecialTick >= 0) {
                minSpecialGapTicks = std::min(minSpecialGapTicks, t - lastSpecialTick);
            }
            lastSpecialTick = t;
            ++specialStarts;
        }
        if (game.state().vex.warnLaserActive || startLaser) sawLaserWarn = true;
        if (hasEvent(game, EventKind::EnemySniper)) sawLaserShot = true;
        if (hasEvent(game, EventKind::EnemyMg)) sawMg = true;
        if (!game.state().mortarTargets.empty()) {
            sawMortar = true;
            mortarCircleCount = std::max(mortarCircleCount, static_cast<int>(game.state().mortarTargets.size()));
            for (const MortarTarget& mt : game.state().mortarTargets) {
                CHECK(mt.owner < 0);
            }
        }
        if (game.state().vex.flareActive || startFlare) sawFlare = true;
    }
    CHECK(sawMg);
    CHECK(sawLaserWarn);
    CHECK(sawLaserShot);
    CHECK(sawMortar);
    CHECK(mortarCircleCount >= 3);
    CHECK(sawFlare);
    CHECK(specialStarts >= 3);
    CHECK(minSpecialGapTicks >= seconds(5.5f)); // Slow-paced breather between boss events!
    CHECK(game.livingSoldiers() > 1); // Flare called mercenaries/rushers
    CHECK(playerTookDamage);         // Player took damage in combat

    // Reinforcement enemy drops guaranteed ammo + plate.
    game.mutableState().loot.clear();
    int reinforceIdx = -1;
    for (std::size_t i = 0; i < game.state().soldiers.size(); ++i) {
        if (static_cast<int>(i) != vexIdx && game.state().soldiers[i].alive) {
            reinforceIdx = static_cast<int>(i);
            break;
        }
    }
    REQUIRE(reinforceIdx >= 0);
    game.mutableState().soldiers[static_cast<std::size_t>(reinforceIdx)].health = 1.0f;
    const float r = game.state().soldiers[static_cast<std::size_t>(reinforceIdx)].figure.yaw;
    game.teleportPlayer(game.state().soldiers[static_cast<std::size_t>(reinforceIdx)].figure.pos -
                            Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f,
                        r);
    game.step({0, r, 0.0f});
    game.step({BTN_KNIFE, r, 0.0f});
    runTicks(game, 0, seconds(values->knife.duration) + 3, r, 0.0f);
    bool dropPlate = false, dropMag = false;
    for (const LootDrop& b : game.state().loot) {
        if (b.kind == LOOT_PLATE) dropPlate = true;
        if (b.kind == LOOT_MAG) dropMag = true;
    }
    CHECK(dropPlate);
    CHECK(dropMag);
}

TEST_CASE("VEX M2 Phase 2 & 3: transitions, smoke/flash, shield, rocket fan, blackout, napalm & exo-jump") {
    const auto values = loadTestValues();
    Game game(openVexMap(), values, 303);
    game.setInvulnerable(true);
    game.setWavesPaused(true);
    game.teleportPlayer({0.0f, 0.0f, 16.0f}, PI);
    const int vexIdx = game.spawnVexInSandbox(1, true);
    REQUIRE(vexIdx >= 0);

    // Phase 1 -> Phase 2 (< 66% HP): smoke + flash + armor shed + shield active + higher speed.
    SoldierState& vx = game.mutableState().soldiers[static_cast<std::size_t>(vexIdx)];
    vx.health = vx.maxHealth * 0.64f;
    bool sawP2Change = false, sawSmoke = false, sawFlash = false;
    for (int t = 0; t < 10; ++t) {
        game.step({0, PI, 0.0f});
        if (hasEvent(game, EventKind::VexPhaseChange)) sawP2Change = true;
        if (hasEvent(game, EventKind::SmokeStart) || !game.state().smoke.empty()) sawSmoke = true;
        if (hasEvent(game, EventKind::FlashBang)) sawFlash = true;
    }
    CHECK(sawP2Change);
    CHECK(sawSmoke);
    CHECK(sawFlash);
    CHECK(game.state().vex.phase == 2);
    CHECK((game.state().vex.moduleMask & 0x08u) == 0u); // Outer armor shed
    CHECK(game.state().vex.shieldActive);
    CHECK(game.state().vex.shield > 0.0f);

    // Shield absorbs gunfire & does NOT regenerate while active (Bug #10).
    game.setEnemiesStandStill(true);
    const float shieldBefore = game.state().vex.shield;
    const float hpBefore = game.state().soldiers[static_cast<std::size_t>(vexIdx)].health;
    const Vec3 vexChest = positionOf(posePart(computePose(game.state().soldiers[static_cast<std::size_t>(vexIdx)].figure),
                                           BodyPartKind::Chest));
    const AimAngles bChest = aimAt(game, vexChest);
    runTicks(game, BTN_AIM, 30, bChest.yaw, bChest.pitch);
    game.step({BTN_AIM | BTN_FIRE, bChest.yaw, bChest.pitch});
    CHECK(game.state().vex.shield < shieldBefore);
    CHECK(game.state().soldiers[static_cast<std::size_t>(vexIdx)].health == doctest::Approx(hpBefore));
    const float shieldAfterHit = game.state().vex.shield;
    runTicks(game, 0, seconds(2.0f), bChest.yaw, bChest.pitch);
    CHECK(game.state().vex.shieldActive);
    CHECK(game.state().vex.shield == doctest::Approx(shieldAfterHit)); // No shield regen while active!
    game.setEnemiesStandStill(false);

    // Let it keep running: 3-rocket fan & blackout hack (~15 s) + Infiltrator/Bomber (slow-paced window).
    bool sawRocketLaser = false, sawRocketFlight = false, sawBlackout = false;
    bool sawInfiltrator = false, sawBomber = false;
    for (int t = 0; t < seconds(28.0f); ++t) {
        game.step({0, PI, 0.0f});
        if (game.state().vex.rocketLaserActive || hasEvent(game, EventKind::VexRocketSalvo)) sawRocketLaser = true;
        int rockets = 0;
        for (const Grenade& gr : game.state().grenades) {
            if (gr.kind == GRENADE_ROCKET && gr.fromEnemy) ++rockets;
        }
        if (rockets >= 3) sawRocketFlight = true;
        if (isBlackoutActive(game.state()) && hasEvent(game, EventKind::VexBlackoutHack)) sawBlackout = true;
        for (const SoldierState& s : game.state().soldiers) {
            if (!s.alive) continue;
            if (s.type == EnemyType::Infiltrator) sawInfiltrator = true;
            if (s.type == EnemyType::Bomber) sawBomber = true;
        }
    }
    CHECK(sawRocketLaser);
    CHECK(sawRocketFlight);
    CHECK(sawBlackout);
    CHECK(game.state().waves.bossBlackoutRemaining > 1.0f);
    CHECK(sawInfiltrator);
    CHECK(sawBomber);

    // Direct rocket hit on player (GRENADE_ROCKET fromEnemy).
    {
        Game rakGame(openVexMap(), values, 304);
        rakGame.teleportPlayer({0.0f, 0.0f, 10.0f}, PI);
        const int rIdx = rakGame.spawnVexInSandbox(2, true);
        REQUIRE(rIdx >= 0);
        rakGame.mutableState().soldiers[static_cast<std::size_t>(rIdx)].figure.pos = {0.0f, 0.0f, 0.0f};
        // Fire an enemy rocket directly at player:
        Grenade r;
        r.kind = GRENADE_ROCKET;
        r.pos = {0.0f, 1.0f, 6.0f};
        r.vel = {0.0f, 0.0f, 28.0f};
        r.fromEnemy = true;
        r.owner = -1;
        r.damage = 48.0f;
        r.radius = 4.5f;
        r.gravity = 0.01f;
        rakGame.mutableState().grenades.push_back(r);
        const float pHp0 = rakGame.state().player.health + rakGame.state().player.armor;
        runTicks(rakGame, 0, 20, PI, 0.0f);
        CHECK(rakGame.state().grenades.empty());
        CHECK(rakGame.state().player.health + rakGame.state().player.armor < pHp0);
    }

    // Phase 2 -> Phase 3 (< 33% HP): Overdrive, napalm carpet, exo-jump & elite reinforcement.
    game.mutableState().soldiers[static_cast<std::size_t>(vexIdx)].health =
        game.state().vex.healthMax * 0.30f;
    bool sawP3Change = false, sawNapalm = false, sawJumpAir = false, sawJumpSlam = false, sawShieldBearer = false;
    float maxJumpY = 0.0f;
    game.teleportPlayer({0.0f, 0.0f, 20.0f}, PI);
    for (int t = 0; t < seconds(26.0f); ++t) {
        game.step({0, PI, 0.0f});
        if (hasEvent(game, EventKind::VexPhaseChange)) sawP3Change = true;
        if (game.state().vex.napalmActive && game.state().vex.napalmRem > 0.0f) sawNapalm = true;
        if (game.state().vex.jumpActive) {
            sawJumpAir = true;
            maxJumpY = std::max(maxJumpY, game.state().soldiers[static_cast<std::size_t>(vexIdx)].figure.pos.y);
        }
        if (hasEvent(game, EventKind::VexExoJump)) sawJumpSlam = true;
        for (const SoldierState& s : game.state().soldiers) {
            if (s.alive && s.type == EnemyType::Shieldbearer) sawShieldBearer = true;
        }
    }
    CHECK(sawP3Change);
    CHECK(game.state().vex.phase == 3);
    CHECK(game.state().vex.overheated);
    CHECK(sawNapalm);
    CHECK(sawJumpAir);
    CHECK(maxJumpY > 2.0f); // moveEnemyFigure does not reset exo-jump!
    CHECK(sawJumpSlam);
    CHECK(sawShieldBearer);

    // Napalm carpet deals damage to stationary player.
    {
        Game napGame(openVexMap(), values, 305);
        napGame.spawnVexInSandbox(3, true);
        napGame.mutableState().vex.napalmActive = true;
        napGame.mutableState().vex.napalmStart = {0.0f, 0.0f, 0.0f};
        napGame.mutableState().vex.napalmEnd = {0.0f, 0.0f, 12.0f};
        napGame.mutableState().vex.napalmRem = 4.0f;
        napGame.teleportPlayer({0.0f, 0.0f, 6.0f}, PI);
        const float startHp = napGame.state().player.health + napGame.state().player.armor;
        runTicks(napGame, 0, 30, PI, 0.0f);
        CHECK(napGame.state().player.health + napGame.state().player.armor < startHp);
    }
}

TEST_CASE("VEX M2 Destructible Modules, Molotov Broadphase & Pyromaniac Tank Explosion") {
    const auto values = valuesWith([](Values& v) {
        v.assaultRifle.adsSpread = 0.0f;
        v.assaultRifle.rangeFull = 60.0f;
        v.assaultRifle.damage = 400.0f; // Fast module break in test (modules 1100..1800 HP)
        v.commanderVex.health = 24000.0f;
    });
    Game game(openVexMap(), values, 404);
    game.setInvulnerable(true);
    game.setEnemiesStandStill(true);
    game.setWavesPaused(true);
    const int idx = game.spawnVexInSandbox(2, true);
    REQUIRE(idx >= 0);

    // 1. Destroy rocket launcher -> bit 0x01u off, VexModuleDestroyed, stagger & rocket fan permanently off.
    auto shootModule = [&](int moduleIdx, EventKind* breakEv) {
        SoldierState& vx = game.mutableState().soldiers[static_cast<std::size_t>(idx)];
        vx.figure.pos = {0.0f, 0.0f, 10.0f};
        vx.figure.yaw = PI;
        vx.figure.aim = 1.0f;
        Vec3 target{};
        if (moduleIdx == 0) target = computeVexRocketPod(vx.figure).center;
        else if (moduleIdx == 1) target = computeVexEnergyModule(vx.figure, true).center;
        else if (moduleIdx == 2) target = computeVexEnergyModule(vx.figure, false).center;
        else target = computeVexArmor(vx.figure).center;
        game.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const AimAngles b = aimAt(game, target);
        runTicks(game, BTN_AIM, 90, b.yaw, b.pitch);
        for (int s = 0; s < 8; ++s) {
            game.mutableState().soldiers[static_cast<std::size_t>(idx)].figure.pos = {0.0f, 0.0f, 10.0f};
            game.mutableState().soldiers[static_cast<std::size_t>(idx)].figure.yaw = PI;
            game.mutableState().soldiers[static_cast<std::size_t>(idx)].figure.aim = 1.0f;
            game.step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
            if (hasEvent(game, EventKind::VexModuleDestroyed)) {
                if (breakEv) *breakEv = EventKind::VexModuleDestroyed;
                return true;
            }
            runTicks(game, BTN_AIM, 90, b.yaw, b.pitch);
        }
        return false;
    };

    CHECK(shootModule(0, nullptr));
    CHECK((game.state().vex.moduleMask & 0x01u) == 0u);
    CHECK(game.state().soldiers[static_cast<std::size_t>(idx)].staggered);

    // Destroy both energy modules -> shield breaks permanently and can no longer restart!
    game.mutableState().vex.shieldActive = true;
    game.mutableState().vex.shield = 500.0f;
    CHECK(shootModule(1, nullptr));
    CHECK((game.state().vex.moduleMask & 0x02u) == 0u);
    CHECK(shootModule(2, nullptr));
    CHECK((game.state().vex.moduleMask & 0x04u) == 0u);
    CHECK_FALSE(game.state().vex.shieldActive);
    CHECK(game.state().vex.shield == 0.0f);

    // Destroy outer armor separately in Phase 1 -> bit 0x08u off + bonus damage + stagger.
    {
        Game pzGame(openVexMap(), values, 405);
        pzGame.setInvulnerable(true);
        pzGame.setEnemiesStandStill(true);
        pzGame.setWavesPaused(true);
        const int pIdx = pzGame.spawnVexInSandbox(1, true);
        REQUIRE(pIdx >= 0);
        pzGame.mutableState().soldiers[static_cast<std::size_t>(pIdx)].figure.pos = {0.0f, 0.0f, 10.0f};
        pzGame.mutableState().soldiers[static_cast<std::size_t>(pIdx)].figure.yaw = PI;
        const Vec3 pzCenter = computeVexArmor(pzGame.state().soldiers[static_cast<std::size_t>(pIdx)].figure).center;
        pzGame.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const AimAngles b = aimAt(pzGame, pzCenter);
        runTicks(pzGame, BTN_AIM, 90, b.yaw, b.pitch);
        bool broken = false;
        for (int s = 0; s < 10; ++s) {
            pzGame.mutableState().soldiers[static_cast<std::size_t>(pIdx)].figure.pos = {0.0f, 0.0f, 10.0f};
            pzGame.mutableState().soldiers[static_cast<std::size_t>(pIdx)].figure.yaw = PI;
            pzGame.mutableState().soldiers[static_cast<std::size_t>(pIdx)].figure.aim = 1.0f;
            pzGame.step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
            if (hasEvent(pzGame, EventKind::VexModuleDestroyed)) {
                broken = true;
                break;
            }
            runTicks(pzGame, BTN_AIM, 90, b.yaw, b.pitch);
        }
        CHECK(broken);
        CHECK((pzGame.state().vex.moduleMask & 0x08u) == 0u);
        CHECK(pzGame.state().soldiers[static_cast<std::size_t>(pIdx)].staggered);
    }

    // Molotov hits VEX on upper torso too (broadphase 2.8 m).
    {
        Loadout molLo;
        molLo.lethal = LethalKind::Molotov;
        Game molGame(openVexMap(), values, 406, molLo);
        molGame.setInvulnerable(true);
        molGame.setEnemiesStandStill(true);
        const int mIdx = molGame.spawnVexInSandbox(1, true);
        REQUIRE(mIdx >= 0);
        molGame.mutableState().soldiers[static_cast<std::size_t>(mIdx)].figure.pos = {0.0f, 0.0f, 8.0f};
        molGame.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const float hp0 = molGame.state().soldiers[static_cast<std::size_t>(mIdx)].health;
        const AimAngles b = aimAt(molGame, {0.0f, 1.85f, 8.0f});
        runTicks(molGame, 0, 5, b.yaw, b.pitch);
        molGame.step({BTN_GRENADE, b.yaw, b.pitch});
        runTicks(molGame, 0, 45, b.yaw, b.pitch);
        const bool molotovHit = hasEvent(molGame, EventKind::MolotovBreak) ||
                                molGame.state().soldiers[static_cast<std::size_t>(mIdx)].health < hp0;
        CHECK(molotovHit);
        CHECK(molGame.state().soldiers[static_cast<std::size_t>(mIdx)].health < hp0);
    }

    // Pyromaniac back-tank explosion hits and damages VEX!
    {
        Game pyGame(openVexMap(), values, 407);
        pyGame.setInvulnerable(true);
        pyGame.setEnemiesStandStill(true);
        const int vIdx = pyGame.spawnVexInSandbox(1, true);
        const int pIdx = pyGame.spawnEnemy(EnemyType::Pyro, {0.0f, 0.0f, 7.2f}, 0.0f);
        REQUIRE(vIdx >= 0);
        REQUIRE(pIdx >= 0);
        pyGame.mutableState().soldiers[static_cast<std::size_t>(vIdx)].figure.pos = {0.0f, 0.0f, 10.0f};
        const PyroTankGeometry tg = computePyroTank(pyGame.state().soldiers[static_cast<std::size_t>(pIdx)].figure);
        pyGame.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
        const AimAngles b = aimAt(pyGame, tg.center);
        runTicks(pyGame, BTN_AIM, 40, b.yaw, b.pitch);
        const float vexHp0 = pyGame.state().soldiers[static_cast<std::size_t>(vIdx)].health;
        bool tankExploded = false;
        for (int s = 0; s < 5; ++s) {
            pyGame.step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
            if (hasEvent(pyGame, EventKind::PyroTankExplosion)) {
                tankExploded = true;
                break;
            }
            runTicks(pyGame, BTN_AIM, 12, b.yaw, b.pitch);
        }
        CHECK(tankExploded);
        CHECK(pyGame.state().soldiers[static_cast<std::size_t>(vIdx)].health < vexHp0);
    }
}

TEST_CASE("VEX M2 Bodyguard Scaling (W10/W20 Solo vs Co-op), Phantom Blackout Protection & Determinism") {
    const auto values = loadTestValues();

    // 1. Wave 10 Solo: no mini-boss bodyguard (only normal elite reinforcement).
    {
        Game w10Solo(buildIndustrialMap(), values, 501);
        w10Solo.setInvulnerable(true);
        w10Solo.startWave(10);
        REQUIRE(spawnBossFinaleSolo(w10Solo, *values));
        const int vIdx = w10Solo.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        w10Solo.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            w10Solo.state().vex.healthMax * 0.30f;
        bool calledBodyguard = false;
        for (int t = 0; t < seconds(values->commanderVex.landingDuration + 1.0f); ++t) {
            w10Solo.step({});
            if (hasEvent(w10Solo, EventKind::VexBodyguardCall)) calledBodyguard = true;
        }
        CHECK_FALSE(calledBodyguard);
    }

    // 2. Wave 10 Co-op (2 players): 1 bodyguard at Phase 3 (~55% boss HP).
    {
        Loadout lo;
        Game w10Coop(buildIndustrialMap(), values, 502, lo);
        w10Coop.enableCoop(true);
        REQUIRE(w10Coop.addCoopPlayer(0, "Alpha", lo));
        REQUIRE(w10Coop.addCoopPlayer(1, "Bravo", lo));
        w10Coop.setInvulnerable(true);
        w10Coop.startWave(10);
        const std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        REQUIRE(spawnBossFinaleCoop(w10Coop, *values, active));
        const int vIdx = w10Coop.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runCoop(w10Coop, inp, active, seconds(values->commanderVex.landingDuration + 0.3f));
        w10Coop.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            w10Coop.state().vex.healthMax * 0.30f;
        int calls = 0;
        for (int t = 0; t < 20; ++t) {
            w10Coop.stepCoop(inp, active);
            calls += countEvents(w10Coop, EventKind::VexBodyguardCall);
        }
        CHECK(calls == 1);
    }

    // 3. Wave 20 Solo (1 bodyguard at P3) vs Wave 20 Co-op (1 at P2 AND 1 at P3).
    {
        Game w20Solo(buildIndustrialMap(), values, 503);
        w20Solo.setInvulnerable(true);
        w20Solo.startWave(20);
        REQUIRE(spawnBossFinaleSolo(w20Solo, *values));
        const int vIdx = w20Solo.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runTicks(w20Solo, 0, seconds(values->commanderVex.landingDuration + 0.3f));
        w20Solo.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            w20Solo.state().vex.healthMax * 0.60f;
        int callsP2 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Solo.step({});
            callsP2 += countEvents(w20Solo, EventKind::VexBodyguardCall);
        }
        CHECK(callsP2 == 0);
        w20Solo.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            w20Solo.state().vex.healthMax * 0.30f;
        int callsP3 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Solo.step({});
            callsP3 += countEvents(w20Solo, EventKind::VexBodyguardCall);
        }
        CHECK(callsP3 == 1);
    }

    {
        Loadout lo;
        Game w20Coop(buildIndustrialMap(), values, 504, lo);
        w20Coop.enableCoop(true);
        REQUIRE(w20Coop.addCoopPlayer(0, "Alpha", lo));
        REQUIRE(w20Coop.addCoopPlayer(1, "Bravo", lo));
        w20Coop.setInvulnerable(true);
        w20Coop.startWave(20);
        const std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        REQUIRE(spawnBossFinaleCoop(w20Coop, *values, active));
        const int vIdx = w20Coop.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runCoop(w20Coop, inp, active, seconds(values->commanderVex.landingDuration + 0.3f));
        w20Coop.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            w20Coop.state().vex.healthMax * 0.60f;
        int callsP2 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Coop.stepCoop(inp, active);
            callsP2 += countEvents(w20Coop, EventKind::VexBodyguardCall);
        }
        CHECK(callsP2 == 1);
        CHECK(w20Coop.vexBodyguardCap(2) == 1);
        CHECK(w20Coop.livingVexBodyguards() == 1);
        // Clear the living P2 bodyguard before Phase 3 so the 2-player concurrent cap (1) allows the P3 bodyguard call.
        for (SoldierState& s : w20Coop.mutableState().soldiers) {
            if (s.alive && isBossEnemy(s.type) && s.type != EnemyType::CommanderVex) {
                s.alive = false;
                s.health = 0.0f;
            }
        }
        CHECK(w20Coop.livingVexBodyguards() == 0);
        w20Coop.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            w20Coop.state().vex.healthMax * 0.30f;
        int callsP3 = 0;
        for (int t = 0; t < 15; ++t) {
            w20Coop.stepCoop(inp, active);
            callsP3 += countEvents(w20Coop, EventKind::VexBodyguardCall);
        }
        CHECK(callsP3 == 1);
        CHECK(w20Coop.livingVexBodyguards() == 1);
        // Bodyguard has ~55% of regular mini-boss HP * co-op factor (NOT 55% of VEX's 20,000+ HP, Bug #7!).
        const float coopMod2 = 1.0f + values->bossWave.coopShieldModuleFactorPerPlayer;
        int guardIdx = -1;
        for (std::size_t i = 0; i < w20Coop.state().soldiers.size(); ++i) {
            const SoldierState& s = w20Coop.state().soldiers[i];
            if (s.alive && isBossEnemy(s.type) && s.type != EnemyType::CommanderVex) {
                guardIdx = static_cast<int>(i);
                break;
            }
        }
        REQUIRE(guardIdx >= 0);
        const SoldierState& guard = w20Coop.state().soldiers[static_cast<std::size_t>(guardIdx)];
        float baseMiniBossHp = values->soldier.health;
        if (guard.type == EnemyType::Pyro) baseMiniBossHp = values->pyro.health;
        else if (guard.type == EnemyType::Phantom) baseMiniBossHp = values->phantom.health;
        else if (guard.type == EnemyType::Technician) baseMiniBossHp = values->technician.health;
        else if (guard.type == EnemyType::Juggernaut) baseMiniBossHp = values->juggernaut.health;
        CHECK(guard.maxHealth ==
              doctest::Approx(baseMiniBossHp * values->commanderVex.bodyguardHpFactor * coopMod2).epsilon(0.01f));
        CHECK(guard.maxHealth <= 1500.0f * coopMod2);
    }

    // 4. Phantom blackout protection & longer teleport cooldown as bodyguard:
    //    During active blackout, Phantom is NEVER called across many seeds.
    bool phantomAsBodyguardSeen = false;
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        Game s(buildIndustrialMap(), values, seed);
        s.setInvulnerable(true);
        s.startWave(20);
        REQUIRE(spawnBossFinaleSolo(s, *values));
        s.mutableState().waves.bossBlackoutRemaining = 12.0f;
        const int vIdx = s.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runTicks(s, 0, seconds(values->commanderVex.landingDuration + 0.3f));
        s.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health = s.state().vex.healthMax * 0.30f;
        for (int t = 0; t < 15; ++t) {
            s.step({});
            for (const Event& ev : s.events()) {
                if (ev.kind == EventKind::VexBodyguardCall) {
                    CHECK(ev.value != static_cast<int>(EnemyType::Phantom));
                }
            }
        }
    }
    // Without blackout, Phantom may be chosen as bodyguard and then has a longer teleport cooldown (1.5x).
    for (std::uint64_t seed = 1; seed <= 30 && !phantomAsBodyguardSeen; ++seed) {
        Game s(buildIndustrialMap(), values, seed);
        s.setInvulnerable(true);
        s.startWave(20);
        REQUIRE(spawnBossFinaleSolo(s, *values));
        const int vIdx = s.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runTicks(s, 0, seconds(values->commanderVex.landingDuration + 0.3f));
        s.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health = s.state().vex.healthMax * 0.30f;
        int phIdx = -1;
        for (int t = 0; t < 15; ++t) {
            s.step({});
            for (const Event& ev : s.events()) {
                if (ev.kind == EventKind::VexBodyguardCall && ev.value == static_cast<int>(EnemyType::Phantom)) {
                    phantomAsBodyguardSeen = true;
                }
            }
        }
        if (phantomAsBodyguardSeen) {
            for (std::size_t i = 0; i < s.state().soldiers.size(); ++i) {
                if (s.state().soldiers[i].alive && s.state().soldiers[i].type == EnemyType::Phantom) {
                    phIdx = static_cast<int>(i);
                    break;
                }
            }
            REQUIRE(phIdx >= 0);
            s.mutableState().soldiers[static_cast<std::size_t>(phIdx)].figure.pos = {0.0f, 0.0f, 10.0f};
            s.teleportPlayer({0.0f, 0.0f, 0.0f}, 0.0f);
            const AimAngles bPh = aimAt(s, s.state().soldiers[static_cast<std::size_t>(phIdx)].figure.pos + Vec3{0.0f, 1.3f, 0.0f});
            runTicks(s, BTN_AIM, 30, bPh.yaw, bPh.pitch);
            bool teleported = false;
            for (int k = 0; k < 5; ++k) {
                s.step({BTN_AIM | BTN_FIRE, bPh.yaw, bPh.pitch});
                if (hasEvent(s, EventKind::PhantomTeleport)) {
                    teleported = true;
                    break;
                }
                runTicks(s, BTN_AIM, 8, bPh.yaw, bPh.pitch);
            }
            if (teleported) {
                // After normal teleport cooldown (1.0x) it must NOT teleport again yet as bodyguard!
                runTicks(s, 0, seconds(values->phantom.teleportCooldown + 0.1f), bPh.yaw, bPh.pitch);
                const Vec3 pPos = s.state().soldiers[static_cast<std::size_t>(phIdx)].figure.pos;
                s.teleportPlayer(pPos + Vec3{0.0f, 0.0f, -6.0f}, 0.0f);
                const AimAngles bPh2 = aimAt(s, pPos + Vec3{0.0f, 1.3f, 0.0f});
                runTicks(s, BTN_AIM, 25, bPh2.yaw, bPh2.pitch);
                s.step({BTN_AIM | BTN_FIRE, bPh2.yaw, bPh2.pitch});
                CHECK_FALSE(hasEvent(s, EventKind::PhantomTeleport));
            }
        }
    }
    CHECK(phantomAsBodyguardSeen);

    // 5. Determinism checksum: two runs with identical seed & inputs produce the exact same checksum.
    auto simulateRun = [&]() -> std::uint64_t {
        Game s(buildIndustrialMap(), values, 777);
        s.setInvulnerable(true);
        s.startWave(10);
        (void)spawnBossFinaleSolo(s, *values);
        for (int t = 0; t < 180; ++t) {
            s.step({BTN_FORWARD | BTN_AIM, 0.2f * std::sin(static_cast<float>(t) * 0.05f), 0.0f});
        }
        const int vIdx = s.state().vex.soldierIndex;
        if (vIdx >= 0) {
            s.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health *= 0.5f;
        }
        for (int t = 0; t < 120; ++t) {
            s.step({BTN_RIGHT, 0.0f, 0.0f});
        }
        return s.checksum();
    };
    CHECK(simulateRun() == simulateRun());
}

TEST_CASE("VEX M2 Co-op Scaling (1-4 Players), dynamic target switch & Snapshot v11 Sync") {
    const auto values = loadTestValues();

    // 1. 1-4 players HP scaling in Wave 10 (Variant A)
    for (int players = 1; players <= 4; ++players) {
        Loadout lo;
        Game k(buildIndustrialMap(), values, 600 + static_cast<std::uint64_t>(players), lo);
        k.enableCoop(true);
        std::array<bool, MAX_COOP_PLAYERS> activeN{};
        for (int p = 0; p < players; ++p) {
            REQUIRE(k.addCoopPlayer(p, "P" + std::to_string(p), lo));
            activeN[static_cast<std::size_t>(p)] = true;
        }
        k.setInvulnerable(true);
        k.startWave(10);
        REQUIRE(spawnBossFinaleCoop(k, *values, activeN));
        const float expected = values->commanderVex.health *
                               (1.0f + static_cast<float>(players - 1) * values->bossWave.coopHpFactorPerPlayer);
        CHECK(k.state().vex.healthMax == doctest::Approx(expected));
    }

    // 2. Snapshot v11 roundtrip via Game -> PacketSnapshot (> 40000 HP, telegraphs, blackout, 2-wave buff).
    Loadout lo;
    Game w30(buildIndustrialMap(), values, 610, lo);
    w30.enableCoop(true);
    for (int p = 0; p < 4; ++p) REQUIRE(w30.addCoopPlayer(p, "S" + std::to_string(p), lo));
    w30.setInvulnerable(true);
    w30.startWave(30);
    REQUIRE(spawnBossFinaleCoop(w30, *values, {true, true, true, true}));
    const float w30Hp = w30.state().vex.healthMax;
    CHECK(w30Hp > 40000.0f); // 4p Wave 30 = base * 1.5 * co-op factor (> SoldierCompact 6500 clamp, full float in VexState!)

    w30.mutableState().vex.phase = 3;
    w30.mutableState().vex.overheated = true;
    w30.mutableState().vex.shieldActive = true;
    w30.mutableState().vex.shield = 4150.0f;
    w30.mutableState().vex.moduleMask = 0x05u;
    w30.mutableState().vex.warnLaserActive = true;
    w30.mutableState().vex.warnLaserFrom = {1.0f, 2.0f, 3.0f};
    w30.mutableState().vex.warnLaserTo = {-4.0f, 1.5f, 12.0f};
    w30.mutableState().vex.rocketLaserActive = true;
    w30.mutableState().vex.rocketTargets = {Vec3{1, 0, 5}, Vec3{0, 0, 5}, Vec3{-1, 0, 5}};
    w30.mutableState().vex.flareActive = true;
    w30.mutableState().vex.flarePos = {6.0f, 0.0f, -4.0f};
    w30.mutableState().vex.napalmActive = true;
    w30.mutableState().vex.napalmStart = {0.0f, 0.0f, 0.0f};
    w30.mutableState().vex.napalmEnd = {0.0f, 0.0f, 12.0f};
    w30.mutableState().vex.napalmRem = 5.4f;
    w30.mutableState().waves.bossBlackoutRemaining = 14.3f;

    const GameState zp = w30.stateForPlayer(0);
    PacketSnapshot snap;
    snap.waves = zp.waves;
    snap.player = zp.player;
    snap.player.vexBuffKind = VexBuffKind::FireRate;
    snap.player.vexBuffWaves = 2;
    snap.vex = zp.vex;
    const auto raw = packSnapshot(snap);
    PacketSnapshot ent;
    REQUIRE(unpackSnapshot(raw.data(), raw.size(), ent));
    CHECK(ent.vex.active);
    CHECK(ent.vex.healthMax == doctest::Approx(w30Hp));
    CHECK(ent.vex.health == doctest::Approx(w30Hp));
    CHECK(ent.vex.phase == 3);
    CHECK(ent.vex.overheated);
    CHECK(ent.vex.shieldActive);
    CHECK(ent.vex.shield == doctest::Approx(4150.0f).epsilon(0.01f));
    const float moduleFactor = values->bossWave.coopShieldModuleFactorPerPlayer;
    CHECK(ent.vex.shieldMax == doctest::Approx(values->commanderVex.shieldMax * (1.0f + 3.0f * moduleFactor)).epsilon(0.01f));
    CHECK(ent.vex.moduleMask == 0x05u);
    // 10-player co-op VEX shield (base * (1 + 9 * co-op factor), e.g. 5000 * 5.5 = 27,500 HP) is preserved thanks to v13
    // 1-HP-uint16 without 6500 clamp!
    {
        const float shield10 = values->commanderVex.shieldMax * (1.0f + 9.0f * moduleFactor);
        CHECK(shield10 < 65535.0f);
        PacketSnapshot snap10 = snap;
        snap10.vex.shieldMax = shield10;
        snap10.vex.shield = 9850.0f;
        const auto raw10 = packSnapshot(snap10);
        PacketSnapshot ent10;
        REQUIRE(unpackSnapshot(raw10.data(), raw10.size(), ent10));
        CHECK(ent10.vex.shieldMax == doctest::Approx(shield10).epsilon(0.01f));
        CHECK(ent10.vex.shield == doctest::Approx(9850.0f).epsilon(0.01f));
    }
    CHECK(ent.vex.warnLaserActive);
    CHECK(ent.vex.warnLaserTo.z == doctest::Approx(12.0f).epsilon(0.05f));
    CHECK(ent.vex.rocketLaserActive);
    CHECK(ent.vex.rocketTargets[0].x == doctest::Approx(1.0f).epsilon(0.05f));
    CHECK(ent.vex.flareActive);
    CHECK(ent.vex.napalmActive);
    CHECK(ent.vex.napalmRem == doctest::Approx(5.4f).epsilon(0.15f));
    CHECK(ent.waves.bossBlackoutRemaining == doctest::Approx(14.3f).epsilon(0.15f));
    CHECK(ent.player.vexBuffKind == VexBuffKind::FireRate);
    CHECK(ent.player.vexBuffWaves == 2);

    // 3. Dynamic target switch in co-op: when Player 0 goes downed, VEX pivots to Player 1 and fires at them.
    {
        const auto valuesSwitch = valuesWith([](Values& v) {
            v.frag.damage = 800.0f;
            v.frag.selfDamageFactor = 1.0f;
            v.commanderVex.damage = 3.0f;
            v.commanderVex.laserDamage = 6.0f;
            v.commanderVex.landingDamage = 0.0f;
            v.commanderVex.mortarCooldown = 99.0f;
            v.commanderVex.flareCooldown = 99.0f;
        });
        Loadout lo2;
        Game kSwitch(openVexMap(), valuesSwitch, 620, lo2);
        kSwitch.enableCoop(true);
        REQUIRE(kSwitch.addCoopPlayer(0, "Alpha", lo2));
        REQUIRE(kSwitch.addCoopPlayer(1, "Bravo", lo2));
        kSwitch.startWave(10);
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        REQUIRE(spawnBossFinaleCoop(kSwitch, *valuesSwitch, active));

        // While VEX lands, both players run apart (Player 0 toward -X, Player 1 far toward +X).
        std::array<Input, MAX_COOP_PLAYERS> split{};
        split[0].buttons = BTN_LEFT;
        split[1].buttons = BTN_RIGHT | BTN_SPRINT;
        runCoop(kSwitch, split, active, seconds(valuesSwitch->commanderVex.landingDuration + 0.3f));
        const int vIdx = kSwitch.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);

        // Player 0 cooks a frag grenade in hand until downed (no friendly fire on Player 1).
        std::array<Input, MAX_COOP_PLAYERS> cook{};
        cook[0].buttons = BTN_GRENADE;
        for (int t = 0; t < seconds(6.0f); ++t) {
            kSwitch.stepCoop(cook, active);
            if (kSwitch.stateForPlayer(0).player.downed) break;
        }
        REQUIRE(kSwitch.stateForPlayer(0).player.downed);
        REQUIRE_FALSE(kSwitch.stateForPlayer(1).player.downed);

        // Player 1 stands still: VEX must pivot hard to Player 1 after Player 0 goes down and fire at them.
        const GameState z1Before = kSwitch.stateForPlayer(1);
        const float hp1Before = z1Before.player.health + z1Before.player.armor;
        const std::array<Input, MAX_COOP_PLAYERS> steady{};
        bool vexFired = false;
        float maxAlignToP1 = -1.0f;
        float alignToP0AtPeak = 1.0f;

        for (int t = 0; t < seconds(6.5f); ++t) {
            kSwitch.stepCoop(steady, active);
            for (const Event& ev : kSwitch.events()) {
                if (ev.kind == EventKind::EnemyLmg || ev.kind == EventKind::EnemyShot ||
                    ev.kind == EventKind::EnemySniper || ev.kind == EventKind::VexLaserWarn) {
                    vexFired = true;
                }
            }
            const SoldierState& vex = kSwitch.state().soldiers[static_cast<std::size_t>(vIdx)];
            const Vec3 look{std::sin(vex.figure.yaw), 0.0f, std::cos(vex.figure.yaw)};
            const Vec3 p0 = kSwitch.stateForPlayer(0).player.pos;
            const Vec3 p1 = kSwitch.stateForPlayer(1).player.pos;
            const Vec3 d0{p0.x - vex.figure.pos.x, 0.0f, p0.z - vex.figure.pos.z};
            const Vec3 d1{p1.x - vex.figure.pos.x, 0.0f, p1.z - vex.figure.pos.z};
            const float l0 = length(d0);
            const float l1 = length(d1);
            if (l0 > 0.5f && l1 > 0.5f) {
                const float dot1 = dot(look, d1 * (1.0f / l1));
                const float dot0 = dot(look, d0 * (1.0f / l0));
                if (dot1 > maxAlignToP1) {
                    maxAlignToP1 = dot1;
                    alignToP0AtPeak = dot0;
                }
            }
        }

        const GameState z1After = kSwitch.stateForPlayer(1);
        const float hp1After = z1After.player.health + z1After.player.armor;
        CHECK(kSwitch.state().vex.active);
        CHECK(kSwitch.stateForPlayer(0).player.downed);
        CHECK(vexFired);
        CHECK(maxAlignToP1 > 0.90f);
        CHECK(maxAlignToP1 > alignToP0AtPeak + 0.15f);
        CHECK(hp1After < hp1Before);
    }
}

TEST_CASE("VEX Regression #7 & #10: bodyguard HP after/during VEX & no active shield regen / overload refill") {
    const auto values = loadTestValues();

    auto baseMiniBossHp = [&](EnemyType type) -> float {
        switch (type) {
        case EnemyType::Pyro: return values->pyro.health;
        case EnemyType::Phantom: return values->phantom.health;
        case EnemyType::Technician: return values->technician.health;
        case EnemyType::Juggernaut: return values->juggernaut.health;
        default: return values->soldier.health;
        }
    };

    // 1. Bug #7 (Co-op W10): bodyguard has 55% of its own mini-boss HP (374..1100), NOT 55% of VEX (9570+).
    {
        Loadout lo;
        Game coop(buildIndustrialMap(), values, 701, lo);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "Alpha", lo));
        REQUIRE(coop.addCoopPlayer(1, "Bravo", lo));
        coop.setInvulnerable(true);
        coop.startWave(10);
        const std::array<Input, MAX_COOP_PLAYERS> inp{};
        const std::array<bool, MAX_COOP_PLAYERS> active{true, true, false, false};
        REQUIRE(spawnBossFinaleCoop(coop, *values, active));
        const int vIdx = coop.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runCoop(coop, inp, active, seconds(values->commanderVex.landingDuration + 0.3f));
        coop.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            coop.state().vex.healthMax * 0.30f;
        runCoop(coop, inp, active, 20);

        int guardIdx = -1;
        for (std::size_t i = 0; i < coop.state().soldiers.size(); ++i) {
            const SoldierState& s = coop.state().soldiers[i];
            if (s.alive && isBossEnemy(s.type) && s.type != EnemyType::CommanderVex) {
                guardIdx = static_cast<int>(i);
                break;
            }
        }
        REQUIRE(guardIdx >= 0);
        const SoldierState& guard = coop.state().soldiers[static_cast<std::size_t>(guardIdx)];
        // Co-op with 2 players: additionally * (1 + coopShieldModuleFactorPerPlayer).
        const float coopMod2 = 1.0f + values->bossWave.coopShieldModuleFactorPerPlayer;
        const float expected = baseMiniBossHp(guard.type) * values->commanderVex.bodyguardHpFactor * coopMod2;
        CHECK(guard.maxHealth == doctest::Approx(expected).epsilon(0.01f));
        CHECK(guard.health == doctest::Approx(expected).epsilon(0.01f));
        CHECK(guard.maxHealth <= 1500.0f * coopMod2);
    }

    // 2. Bug #7 (Solo W20): bodyguard remains normally vulnerable and killable even AFTER VEX's death.
    {
        const auto vStrong = valuesWith([](Values& v) {
            v.assaultRifle.adsSpread = 0.0f;
            v.assaultRifle.rangeFull = 60.0f;
            v.assaultRifle.damage = 200.0f;
        });
        Game solo(openVexMap(), vStrong, 702);
        solo.setInvulnerable(true);
        solo.startWave(20);
        REQUIRE(spawnBossFinaleSolo(solo, *vStrong));
        const int vIdx = solo.state().vex.soldierIndex;
        REQUIRE(vIdx >= 0);
        runTicks(solo, 0, seconds(vStrong->commanderVex.landingDuration + 0.3f));
        solo.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            solo.state().vex.healthMax * 0.30f;
        runTicks(solo, 0, 20);

        int guardIdx = -1;
        for (std::size_t i = 0; i < solo.state().soldiers.size(); ++i) {
            const SoldierState& s = solo.state().soldiers[i];
            if (s.alive && isBossEnemy(s.type) && s.type != EnemyType::CommanderVex) {
                guardIdx = static_cast<int>(i);
                break;
            }
        }
        REQUIRE(guardIdx >= 0);
        CHECK(solo.state().soldiers[static_cast<std::size_t>(guardIdx)].maxHealth <= 1500.0f);

        // Kill VEX first while the bodyguard is still alive.
        solo.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health = 1.0f;
        solo.mutableState().vex.shieldActive = false;
        solo.mutableState().vex.shield = 0.0f;
        {
            const float r = solo.state().soldiers[static_cast<std::size_t>(vIdx)].figure.yaw;
            const Vec3 behind = solo.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos -
                                Vec3{std::sin(r), 0.0f, std::cos(r)} * 1.1f;
            solo.teleportPlayer(behind, r);
            solo.step({0, r, 0.0f});
            solo.step({BTN_KNIFE, r, 0.0f});
            runTicks(solo, 0, seconds(vStrong->knife.duration) + 3, r, 0.0f);
        }
        REQUIRE_FALSE(solo.state().vex.active);
        REQUIRE_FALSE(solo.state().soldiers[static_cast<std::size_t>(vIdx)].alive);
        REQUIRE(solo.state().soldiers[static_cast<std::size_t>(guardIdx)].alive);

        // Now reliably kill the surviving bodyguard with normal rifle fire (max 25 shots).
        solo.setEnemiesStandStill(true);
        runTicks(solo, 0, 20); // cleanly stop NavMesh runner
        const float guardHpBefore = solo.state().soldiers[static_cast<std::size_t>(guardIdx)].health;
        {
            const SoldierState& g0 = solo.state().soldiers[static_cast<std::size_t>(guardIdx)];
            const Vec3 dirCenter = length(Vec3{-g0.figure.pos.x, 0.0f, -g0.figure.pos.z}) > 0.5f
                                       ? normalized(Vec3{-g0.figure.pos.x, 0.0f, -g0.figure.pos.z})
                                       : Vec3{0.0f, 0.0f, -1.0f};
            const Vec3 stand = g0.figure.pos + dirCenter * 5.0f;
            solo.teleportPlayer(stand, 0.0f);
            const Vec3 chest0 = positionOf(posePart(computePose(g0.figure), BodyPartKind::Chest));
            const AimAngles b0 = aimAt(solo, chest0);
            runTicks(solo, BTN_AIM, 30, b0.yaw, b0.pitch);
            for (int s = 0; s < 25 && solo.state().soldiers[static_cast<std::size_t>(guardIdx)].alive; ++s) {
                const SoldierState& g = solo.state().soldiers[static_cast<std::size_t>(guardIdx)];
                const Vec3 chest = positionOf(posePart(computePose(g.figure), BodyPartKind::Chest));
                const AimAngles b = aimAt(solo, chest);
                solo.step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
                runTicks(solo, BTN_AIM, 20, b.yaw, b.pitch);
            }
        }
        CHECK(guardHpBefore <= 1500.0f);
        CHECK_FALSE(solo.state().soldiers[static_cast<std::size_t>(guardIdx)].alive);
    }

    // 3. Bug #10: Active VEX shield does NOT regenerate (even with shieldRegenSec set or expiring
    //    overloadCooldown); only AFTER shield break + cooldown may shield overload trigger again.
    {
        const auto vShield = valuesWith([](Values& v) {
            v.assaultRifle.adsSpread = 0.0f;
            v.assaultRifle.rangeFull = 60.0f;
            v.commanderVex.shieldRegenPerSec = 200.0f; // Code must still not regenerate active shield!
            v.commanderVex.overloadCooldown = 4.0f;
            v.commanderVex.laserCooldown = 99.0f;
            v.commanderVex.mortarCooldown = 99.0f;
            v.commanderVex.flareCooldown = 99.0f;
            v.commanderVex.rocketCooldown = 99.0f;
            v.commanderVex.blackoutCooldown = 99.0f;
        });
        Game s(openVexMap(), vShield, 703);
        s.setInvulnerable(true);
        s.setEnemiesStandStill(true);
        s.setWavesPaused(true);
        s.teleportPlayer({0.0f, 0.0f, 16.0f}, PI);
        const int vIdx = s.spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);

        // Phase 2 transition activates the shield with 3600 HP.
        s.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            s.state().vex.healthMax * 0.64f;
        runTicks(s, 0, 5, PI, 0.0f);
        REQUIRE(s.state().vex.phase == 2);
        REQUIRE(s.state().vex.shieldActive);
        CHECK(s.state().vex.shieldMax == doctest::Approx(vShield->commanderVex.shieldMax));
        CHECK(s.state().vex.shield == doctest::Approx(vShield->commanderVex.shieldMax));

        // Lower shield to 1000 HP and wait much longer than overloadCooldown (4 s) -> NO regen, NO refill!
        s.mutableState().vex.shield = 1000.0f;
        bool sawRefillActive = false;
        for (int t = 0; t < seconds(14.0f); ++t) {
            s.step({0, PI, 0.0f});
            if (hasEvent(s, EventKind::VexShieldOverload)) sawRefillActive = true;
            CHECK(s.state().vex.shield == doctest::Approx(1000.0f));
        }
        CHECK_FALSE(sawRefillActive);
        CHECK(s.state().vex.shieldActive);

        // Break shield -> afterwards overloadCooldown counts down and shield overload reactivates cleanly.
        s.mutableState().vex.shield = 1.0f;
        const Vec3 vexChest = positionOf(posePart(computePose(s.state().soldiers[static_cast<std::size_t>(vIdx)].figure),
                                               BodyPartKind::Chest));
        const AimAngles b = aimAt(s, vexChest);
        runTicks(s, BTN_AIM, 20, b.yaw, b.pitch);
        s.step({BTN_AIM | BTN_FIRE, b.yaw, b.pitch});
        REQUIRE_FALSE(s.state().vex.shieldActive);
        REQUIRE(s.state().vex.shield == 0.0f);

        bool sawNewActive = false;
        for (int t = 0; t < seconds(26.0f); ++t) {
            s.step({0, b.yaw, b.pitch});
            if (hasEvent(s, EventKind::VexShieldOverload)) {
                sawNewActive = true;
                break;
            }
        }
        CHECK(sawNewActive);
        CHECK(s.state().vex.shieldActive);
        CHECK(s.state().vex.shield == doctest::Approx(s.state().vex.shieldMax));
    }
}

TEST_CASE("VEX Wall & Building Protection: no glitching through when walking & no jumping through walls") {
    const auto values = loadTestValues();

    // A) Industrial Site: player in office building (ground floor & roof) and in the Great Hall.
    //    VEX must never glitch or jump into the footprint (incl. 1.5 m wall margin) in any phase.
    {
        Game game(buildIndustrialMap(), values, 801);
        game.setInvulnerable(true);
        game.setWavesPaused(true);
        game.teleportPlayer({0.0f, 0.0f, 10.0f}, PI);
        const int vIdx = game.spawnVexInSandbox(1, true);
        REQUIRE(vIdx >= 0);

        auto inBuildingWithMargin = [&](Vec3 p, float margin) {
            for (const Building& bld : game.map().buildings) {
                if (p.x >= bld.x0 - margin && p.x <= bld.x1 + margin && p.z >= bld.z0 - margin && p.z <= bld.z1 + margin) {
                    return true;
                }
            }
            return false;
        };

        // 1. Player into office ground floor (-42, 0, -16) in Phase 1 -> VEX approaches outside, but stays outside.
        game.teleportPlayer({-42.0f, 0.0f, -16.0f}, 0.0f);
        const Vec3 startPos = game.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
        const float startDist = horizontalDistance(startPos, {-42.0f, 0.0f, -16.0f});
        for (int t = 0; t < seconds(7.0f); ++t) {
            game.step({});
            const Vec3 vp = game.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
            CHECK_FALSE(inBuildingWithMargin(vp, 1.5f));
        }
        const float afterGroundDist = horizontalDistance(
            game.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos, {-42.0f, 0.0f, -16.0f});
        CHECK(afterGroundDist < startDist - 2.0f);

        // 2. Phase 3: player onto office roof (-42, 7.0, -16) and then into the Great Hall (-6, 0, -27).
        game.mutableState().soldiers[static_cast<std::size_t>(vIdx)].health =
            game.state().vex.healthMax * 0.25f;
        game.teleportPlayer({-42.0f, 7.0f, -16.0f}, 0.0f);
        for (int t = 0; t < seconds(6.0f); ++t) {
            game.step({});
            const Vec3 vp = game.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
            CHECK_FALSE(inBuildingWithMargin(vp, 1.5f));
        }

        game.teleportPlayer({-6.0f, 0.0f, -27.0f}, 0.0f);
        for (int t = 0; t < seconds(8.0f); ++t) {
            game.step({});
            const Vec3 vp = game.state().soldiers[static_cast<std::size_t>(vIdx)].figure.pos;
            CHECK_FALSE(inBuildingWithMargin(vp, 1.5f));
        }
    }

    // B) Phase 3 exo-jump is reliably blocked by a continuous wall between VEX and player,
    //    while the same setup without a wall jumps cleanly.
    {
        const auto jumpValues = valuesWith([](Values& v) {
            v.commanderVex.walkSpeed = 0.1f;
            v.commanderVex.phase2Speed = 0.1f;
            v.commanderVex.phase3Speed = 0.1f;
            v.commanderVex.jumpCooldown = 2.0f;
            v.commanderVex.laserCooldown = 99.0f;
            v.commanderVex.mortarCooldown = 99.0f;
            v.commanderVex.flareCooldown = 99.0f;
            v.commanderVex.rocketCooldown = 99.0f;
            v.commanderVex.blackoutCooldown = 99.0f;
            v.commanderVex.overloadCooldown = 99.0f;
            v.commanderVex.napalmCooldown = 99.0f;
        });

        Map wallMap = openVexMap();
        wallMap.playerSpawn = {0.0f, 0.0f, 8.0f};
        Block wBlock;
        wBlock.center = {0.0f, 3.0f, 0.0f};
        wBlock.size = {50.0f, 6.0f, 0.6f};
        wBlock.kind = BlockKind::Wall;
        wallMap.blocks.push_back(wBlock);

        Game withWall(wallMap, jumpValues, 802);
        withWall.setInvulnerable(true);
        withWall.setWavesPaused(true);
        // Spawn on north side via spawnVexInSandbox, then place player behind the wall.
        withWall.teleportPlayer({0.0f, 0.0f, -20.0f}, 0.0f);
        const int vActive = withWall.spawnVexInSandbox(3, true);
        REQUIRE(vActive >= 0);
        withWall.teleportPlayer({0.0f, 0.0f, 8.0f}, PI);

        bool jumpedThroughWall = false;
        for (int t = 0; t < seconds(18.0f); ++t) {
            withWall.step({});
            if (withWall.state().vex.jumpActive || hasEvent(withWall, EventKind::VexExoJump)) {
                jumpedThroughWall = true;
            }
            CHECK(withWall.state().soldiers[static_cast<std::size_t>(vActive)].figure.pos.z < -0.5f);
        }
        CHECK_FALSE(jumpedThroughWall);

        // Counter-check without wall: under identical values & distances, exo-jump triggers cleanly!
        Game withoutWall(openVexMap(), jumpValues, 803);
        withoutWall.setInvulnerable(true);
        withoutWall.setWavesPaused(true);
        withoutWall.teleportPlayer({0.0f, 0.0f, -20.0f}, 0.0f);
        const int vFree = withoutWall.spawnVexInSandbox(3, true);
        REQUIRE(vFree >= 0);
        withoutWall.teleportPlayer({0.0f, 0.0f, 8.0f}, PI);
        bool sawJump = false;
        for (int t = 0; t < seconds(18.0f); ++t) {
            withoutWall.step({});
            if (withoutWall.state().vex.jumpActive || hasEvent(withoutWall, EventKind::VexExoJump)) {
                sawJump = true;
                break;
            }
        }
        CHECK(sawJump);
    }
}

TEST_CASE("VEX Co-op Balance (30.11.2026): single co-op factor, join/leave, distributed mortar & rockets") {
    const auto values = loadTestValues();
    const BossWaveValues& bw = values->bossWave;
    const CommanderVexValues& kv = values->commanderVex;
    CHECK(bw.coopHpFactorPerPlayer == doctest::Approx(0.50f));
    CHECK(bw.coopShieldModuleFactorPerPlayer == doctest::Approx(0.50f));
    CHECK(bw.coopReinforcePerPlayer == 1);
    auto hpScale = [&](int n) { return 1.0f + static_cast<float>(n - 1) * bw.coopHpFactorPerPlayer; };
    auto moduleScale = [&](int n) { return 1.0f + static_cast<float>(n - 1) * bw.coopShieldModuleFactorPerPlayer; };

    // 1. Wave 10 with 4 players: HP & shield with the co-op factor; leave/join rescales proportionally.
    {
        Loadout lo;
        Game k(buildIndustrialMap(), values, 900, lo);
        k.enableCoop(true);
        std::array<bool, MAX_COOP_PLAYERS> active{};
        for (int p = 0; p < 4; ++p) {
            REQUIRE(k.addCoopPlayer(p, "P" + std::to_string(p), lo));
            active[static_cast<std::size_t>(p)] = true;
        }
        k.setInvulnerable(true);
        k.startWave(10);
        REQUIRE(spawnBossFinaleCoop(k, *values, active));
        const std::size_t vIdx = static_cast<std::size_t>(k.state().vex.soldierIndex);
        REQUIRE(vIdx < k.state().soldiers.size());
        CHECK(k.state().vex.healthMax == doctest::Approx(kv.health * hpScale(4)));
        CHECK(k.state().vex.shieldMax == doctest::Approx(kv.shieldMax * moduleScale(4)));

        // Wait for landing, then set VEX just above Phase 2 threshold (66%).
        runCoop(k, std::array<Input, MAX_COOP_PLAYERS>{}, active, seconds(kv.landingDuration + 0.3f));
        REQUIRE_FALSE(k.state().vex.landingActive);
        const float ratio = kv.phase2Threshold + 0.01f;
        {
            SoldierState& vx = k.mutableState().soldiers[vIdx];
            vx.health = vx.maxHealth * ratio;
        }
        // Player 3 leaves mid-fight -> 3-player values, percentage stays the same.
        k.removeCoopPlayer(3);
        active[3] = false;
        {
            const SoldierState& vx = k.state().soldiers[vIdx];
            CHECK(k.state().vex.healthMax == doctest::Approx(kv.health * hpScale(3)));
            CHECK(vx.maxHealth == doctest::Approx(kv.health * hpScale(3)));
            CHECK(vx.health / vx.maxHealth == doctest::Approx(ratio));
            CHECK(k.state().vex.shieldMax == doctest::Approx(kv.shieldMax * moduleScale(3)));
        }
        runCoop(k, std::array<Input, MAX_COOP_PLAYERS>{}, active, 5);
        CHECK(k.state().vex.phase == 1); // no unintended phase change from rescaling

        // Player 3 rejoins -> back to 4-player values, percentage unchanged.
        REQUIRE(k.addCoopPlayer(3, "P3", lo));
        active[3] = true;
        {
            const SoldierState& vx = k.state().soldiers[vIdx];
            CHECK(k.state().vex.healthMax == doctest::Approx(kv.health * hpScale(4)));
            CHECK(vx.health / vx.maxHealth == doctest::Approx(ratio));
            CHECK(k.state().vex.shieldMax == doctest::Approx(kv.shieldMax * moduleScale(4)));
        }
        runCoop(k, std::array<Input, MAX_COOP_PLAYERS>{}, active, 5);
        CHECK(k.state().vex.phase == 1);

        // All but one player leave -> solo values.
        k.removeCoopPlayer(3);
        k.removeCoopPlayer(2);
        k.removeCoopPlayer(1);
        CHECK(k.state().vex.healthMax == doctest::Approx(kv.health));
        CHECK(k.state().vex.shieldMax == doctest::Approx(kv.shieldMax));
        const SoldierState& vx = k.state().soldiers[vIdx];
        CHECK(vx.health / vx.maxHealth == doctest::Approx(ratio));
    }

    // Helpers for 2./3.: n co-op players run apart in a star pattern, then VEX spawns in sandbox.
    auto buildSpreadCoop = [](const std::shared_ptr<const Values>& w, int n, std::uint64_t seed,
                              std::array<bool, MAX_COOP_PLAYERS>& active, int phase) {
        Loadout lo;
        auto k = std::make_unique<Game>(openVexMap(), w, seed, lo);
        k->enableCoop(true);
        for (int p = 0; p < n; ++p) {
            REQUIRE(k->addCoopPlayer(p, "P" + std::to_string(p), lo));
            active[static_cast<std::size_t>(p)] = true;
        }
        k->setInvulnerable(true);
        k->setWavesPaused(true);
        std::array<Input, MAX_COOP_PLAYERS> run{};
        for (int p = 0; p < n; ++p) {
            run[static_cast<std::size_t>(p)].buttons = BTN_FORWARD | BTN_SPRINT;
            run[static_cast<std::size_t>(p)].yaw = 2.0f * PI * static_cast<float>(p) / static_cast<float>(n);
        }
        runCoop(*k, run, active, seconds(2.5f));
        runCoop(*k, std::array<Input, MAX_COOP_PLAYERS>{}, active, seconds(0.5f));
        float minDist = 1.0e9f;
        for (int a = 0; a < n; ++a) {
            for (int b = a + 1; b < n; ++b) {
                minDist = std::min(minDist, horizontalDistance(k->playerForSlot(a).pos, k->playerForSlot(b).pos));
            }
        }
        REQUIRE(minDist > 6.0f);
        REQUIRE(k->spawnVexInSandbox(phase, true) >= 0);
        return k;
    };
    auto nextMortarSalvo = [](Game& k, const std::array<bool, MAX_COOP_PLAYERS>& active, int maxTicks,
                              std::vector<MortarTarget>& salvo) {
        const std::array<Input, MAX_COOP_PLAYERS> still{};
        for (int t = 0; t < maxTicks; ++t) {
            const bool wasEmpty = k.state().mortarTargets.empty();
            k.stepCoop(still, active);
            if (wasEmpty && !k.state().mortarTargets.empty()) {
                salvo = k.state().mortarTargets;
                return true;
            }
        }
        return false;
    };
    auto directlyHit = [](const Game& k, int slot, const std::vector<MortarTarget>& salvo) {
        for (const MortarTarget& mt : salvo) {
            if (mt.owner < 0 && horizontalDistance(mt.pos, k.playerForSlot(slot).pos) <= 1.25f) return true;
        }
        return false;
    };
    // No warn laser / no rockets (range 0.5 m) -> first special ability is Mortar.
    const auto valuesMortar = valuesWith([](Values& v) {
        v.commanderVex.laserRange = 0.5f;
        v.commanderVex.mortarCooldown = 1.0f;
    });

    // 2a. 4 players: one salvo with 4 circles, each player gets a direct strike.
    {
        std::array<bool, MAX_COOP_PLAYERS> active{};
        auto k = buildSpreadCoop(valuesMortar, 4, 910, active, 1);
        std::vector<MortarTarget> salvo;
        REQUIRE(nextMortarSalvo(*k, active, seconds(20.0f), salvo));
        CHECK(salvo.size() == 4);
        for (int p = 0; p < 4; ++p) {
            CAPTURE(p);
            CHECK(directlyHit(*k, p, salvo));
        }
    }

    // 2b. 6 players: at most 4 circles per salvo (snapshot budget), but after 2 salvos everyone was targeted once.
    {
        std::array<bool, MAX_COOP_PLAYERS> active{};
        auto k = buildSpreadCoop(valuesMortar, 6, 911, active, 1);
        std::array<bool, 6> hit{};
        for (int s = 0; s < 2; ++s) {
            std::vector<MortarTarget> salvo;
            REQUIRE(nextMortarSalvo(*k, active, seconds(25.0f), salvo));
            CHECK(salvo.size() == 4);
            for (int p = 0; p < 6; ++p) {
                if (directlyHit(*k, p, salvo)) hit[static_cast<std::size_t>(p)] = true;
            }
        }
        for (int p = 0; p < 6; ++p) {
            CAPTURE(p);
            CHECK(hit[static_cast<std::size_t>(p)]);
        }
    }

    // 3. Rocket fan (Phase 2) with 3 spread players: each player gets their own rocket.
    {
        std::array<bool, MAX_COOP_PLAYERS> active{};
        auto k = buildSpreadCoop(values, 3, 920, active, 2);
        const std::array<Input, MAX_COOP_PLAYERS> still{};
        bool seen = false;
        for (int t = 0; t < seconds(45.0f) && !seen; ++t) {
            const bool wasOff = !k->state().vex.rocketLaserActive;
            k->stepCoop(still, active);
            if (!wasOff || !k->state().vex.rocketLaserActive) continue;
            seen = true;
            const auto targets = k->state().vex.rocketTargets;
            for (int p = 0; p < 3; ++p) {
                bool hasRocket = false;
                for (const Vec3& z : targets) {
                    if (horizontalDistance(z, k->playerForSlot(p).pos) <= 0.5f) hasRocket = true;
                }
                CAPTURE(p);
                CHECK(hasRocket);
            }
        }
        CHECK(seen);
    }
}
