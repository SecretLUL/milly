// Tests for Track D (Mega-Update v9+):
// 5 trophy charms (incl. old save sanitization) as well as Hardcore mode in real game ticks
// (HP, armor, damage, no regeneration, +200% XP, friendly fire, hardcore wave).
#include <doctest/doctest.h>

#include "helpers.h"
#include "core/build.h"
#include "core/progress.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace milly;
using namespace test_helpers;

namespace {

ProgressEvent killEvent(EnemyType type, KillSource source = KillSource::Weapon, int weapon = 0, int xp = 100,
                        bool hardcore = false) {
    ProgressEvent e;
    e.kind = ProgressEvent::Kind::Kill;
    e.enemy = type;
    e.source = source;
    e.weapon = source == KillSource::Weapon ? weapon : -1;
    e.xp = xp;
    e.hardcore = hardcore;
    return e;
}

ProgressEvent waveEvent(int wave, bool hardcore) {
    ProgressEvent e;
    e.kind = ProgressEvent::Kind::Wave;
    e.wave = wave;
    e.hardcore = hardcore;
    return e;
}

bool hasNoticeKind(const std::vector<ProgressNotice>& list, ProgressNotice::Kind kind) {
    return std::any_of(list.begin(), list.end(), [&](const ProgressNotice& m) { return m.kind == kind; });
}

Map emptyWavesMap() {
    Map m = buildEmptyMap();
    m.waves = true;
    m.entrances = {{0.0f, 0.0f, 35.0f}, {35.0f, 0.0f, 0.0f}};
    return m;
}

} // namespace

TEST_CASE("Trophies: all 5 trophy charms unlock specifically and persist when saved") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;
    REQUIRE(v.progress.trophyChallenges.size() == 5);

    Progress prog;
    const char* allIds[5] = {
        "trophy_juggernaut_helmet",
        "trophy_red_barrel",
        "trophy_sniper_round",
        "trophy_bomber_detonator",
        "trophy_hardcore_skull",
    };

    for (const char* id : allIds) {
        CAPTURE(id);
        CHECK_FALSE(isTrophyUnlocked(v, prog, id));
        CHECK_FALSE(isPartUnlocked(v, prog, WeaponClass::AssaultRifle, id));
        CHECK_FALSE(trophyLockReason(v, prog, id).empty());
    }

    // 1. Juggernaut Helmet: 10 Juggernaut kills
    for (int i = 0; i < 9; ++i) {
        auto m = recordProgressEvent(prog, v, killEvent(EnemyType::Juggernaut));
        CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_juggernaut_helmet"));
        CHECK_FALSE(hasNoticeKind(m, ProgressNotice::Kind::Trophy));
    }
    CHECK(trophyLockReason(v, prog, "trophy_juggernaut_helmet").find("9 / 10") != std::string::npos);
    {
        auto m = recordProgressEvent(prog, v, killEvent(EnemyType::Juggernaut));
        CHECK(isTrophyUnlocked(v, prog, "trophy_juggernaut_helmet"));
        CHECK(isPartUnlocked(v, prog, WeaponClass::AssaultRifle, "trophy_juggernaut_helmet"));
        CHECK(hasNoticeKind(m, ProgressNotice::Kind::Trophy));
        CHECK(trophyLockReason(v, prog, "trophy_juggernaut_helmet").empty());
    }

    // 2. Red Barrel: 25 barrel kills
    for (int i = 0; i < 24; ++i) recordProgressEvent(prog, v, killEvent(EnemyType::Soldier, KillSource::Barrel));
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_red_barrel"));
    {
        auto m = recordProgressEvent(prog, v, killEvent(EnemyType::Soldier, KillSource::Barrel));
        CHECK(isTrophyUnlocked(v, prog, "trophy_red_barrel"));
        CHECK(hasNoticeKind(m, ProgressNotice::Kind::Trophy));
    }

    // 3. Sniper Round: 15 Sniper kills
    for (int i = 0; i < 14; ++i) recordProgressEvent(prog, v, killEvent(EnemyType::Sniper));
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_sniper_round"));
    {
        auto m = recordProgressEvent(prog, v, killEvent(EnemyType::Sniper));
        CHECK(isTrophyUnlocked(v, prog, "trophy_sniper_round"));
        CHECK(hasNoticeKind(m, ProgressNotice::Kind::Trophy));
    }

    // 4. Bomber Detonator: 20 Bomber kills
    for (int i = 0; i < 19; ++i) recordProgressEvent(prog, v, killEvent(EnemyType::Bomber));
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_bomber_detonator"));
    {
        auto m = recordProgressEvent(prog, v, killEvent(EnemyType::Bomber));
        CHECK(isTrophyUnlocked(v, prog, "trophy_bomber_detonator"));
        CHECK(hasNoticeKind(m, ProgressNotice::Kind::Trophy));
    }

    // 5. Hardcore Skull: normal wave 10 does NOT count, hardcore wave 10 unlocks
    recordProgressEvent(prog, v, waveEvent(10, false));
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_hardcore_skull"));
    recordProgressEvent(prog, v, waveEvent(9, true));
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_hardcore_skull"));
    {
        auto m = recordProgressEvent(prog, v, waveEvent(10, true));
        CHECK(isTrophyUnlocked(v, prog, "trophy_hardcore_skull"));
        CHECK(hasNoticeKind(m, ProgressNotice::Kind::Trophy));
    }

    // Save and load (roundtrip)
    const std::string text = toText(prog);
    CHECK(text.find("trophies_unlocked") != std::string::npos);
    CHECK(text.find("trophy_progress") != std::string::npos);

    Progress loaded;
    std::string error;
    REQUIRE(progressFromText(text, &loaded, &error));
    for (const char* id : allIds) {
        CAPTURE(id);
        CHECK(isTrophyUnlocked(v, loaded, id));
    }
    CHECK(loaded.trophyProgress.size() == prog.trophyProgress.size());

    // Backwards compatibility: old save with removed prestige fields is cleanly loaded & sanitized
    const std::string oldText =
        "version = 1\n"
        "player_xp = 52443\n"
        "prestige = 1\n"
        "prestige_tokens = 2\n"
        "dauerhaft_frei = ['waffe:mp']\n"
        "new = ['assault_rifle:trophaee_prestige_stern', 'smg:holo']\n"
        "trophies_unlocked = ['trophy_red_barrel', 'trophaee_prestige_stern']\n"
        "[trophy_progress]\n"
        "trophy_red_barrel = 25\n"
        "trophaee_prestige_stern = 1\n";
    Progress old;
    REQUIRE(progressFromText(oldText, &old, &error));
    CHECK(old.playerXp == 52443);
    CHECK(isTrophyUnlocked(v, old, "trophy_red_barrel"));
    CHECK(old.unlockedTrophies.size() == 1);
    CHECK(old.trophyProgress.size() == 1);
    CHECK(old.unseen.size() == 1);
    CHECK(old.unseen[0] == "smg:holo");
    const std::string newText = toText(old);
    CHECK(newText.find("prestige") == std::string::npos);
    CHECK(newText.find("dauerhaft_frei") == std::string::npos);
}

TEST_CASE("Hardcore: HP, armor, no regeneration, weapon damage, enemy damage, +200% XP and wave trophy") {
    const auto values = loadTestValues();
    const HardcoreValues& hc = values->hardcore;
    CHECK(hc.xpBonus == doctest::Approx(2.00f));
    CHECK(hc.friendlyFire);
    CHECK(hc.friendlyFireFactor == doctest::Approx(0.50f));

    // 1. HP, armor and disabled regeneration in live game ticks
    {
        Game normal(emptyWavesMap(), values, 11);
        normal.stopWaves();
        Game hardcore(emptyWavesMap(), values, 11);
        hardcore.stopWaves();
        hardcore.setHardcore(true);

        normal.step({});
        hardcore.step({});

        const float expectedHp = values->player.maxHealth * hc.playerHpFactor;
        const float expectedArmor = values->armor.plates * values->armor.pointsPerPlate * hc.playerArmorFactor;
        CHECK(hardcore.isHardcore());
        CHECK(hardcore.state().player.healthMax == doctest::Approx(expectedHp));
        CHECK(hardcore.state().player.health == doctest::Approx(expectedHp));
        CHECK(hardcore.state().player.armorMax == doctest::Approx(expectedArmor));
        CHECK(hardcore.state().player.armor == doctest::Approx(expectedArmor));

        // Damage both (clear armor first, then hurt HP)
        normal.setArmor(0.0f);
        hardcore.setArmor(0.0f);
        normal.damagePlayer(30.0f, {0.0f, 0.0f, 10.0f});
        hardcore.damagePlayer(30.0f, {0.0f, 0.0f, 10.0f});
        const float hpNormalAfter = normal.state().player.health;
        const float hpHcAfter = hardcore.state().player.health;

        // Wait significantly longer than regenDelay
        const int waitTicks = seconds(values->player.regenDelay + 3.0f);
        runTicks(normal, 0, waitTicks);
        runTicks(hardcore, 0, waitTicks);
        CHECK(normal.state().player.health > hpNormalAfter + 5.0f);
        CHECK(hardcore.state().player.health == doctest::Approx(hpHcAfter));
        // Max HP and max armor stayed within hardcore limit across all ticks
        CHECK(hardcore.state().player.healthMax == doctest::Approx(expectedHp));
        CHECK(hardcore.state().player.armorMax == doctest::Approx(expectedArmor));
    }

    // 2. Player damage (1.60x) & +200% XP (3x total) on kill in real game ticks
    {
        Game normal(emptyWavesMap(), values, 19);
        normal.stopWaves();
        Game hardcore(emptyWavesMap(), values, 19);
        hardcore.stopWaves();
        hardcore.setHardcore(true);

        const int eNorm = normal.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI);
        const int eHc = hardcore.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI);
        REQUIRE(eNorm >= 0);
        REQUIRE(eHc >= 0);
        normal.setEnemiesStandStill(true);
        hardcore.setEnemiesStandStill(true);

        const float hpStart = normal.state().soldiers[static_cast<std::size_t>(eNorm)].health;
        // Fire one aimed body shot
        normal.step({BTN_FIRE, 0.0f, -0.05f});
        hardcore.step({BTN_FIRE, 0.0f, -0.05f});
        const float dmgNorm = hpStart - normal.state().soldiers[static_cast<std::size_t>(eNorm)].health;
        const float dmgHc = hpStart - hardcore.state().soldiers[static_cast<std::size_t>(eHc)].health;
        REQUIRE(dmgNorm > 1.0f);
        CHECK(dmgHc == doctest::Approx(dmgNorm * hc.playerDamageFactor).epsilon(0.02f));

        // Kill enemy with aimed single shots and check +200% XP (3x) and hardcore flag
        int xpNorm = 0, xpHc = 0;
        bool hcFlagFound = false;
        for (int t = 0; t < 240; ++t) {
            const float rY = normal.state().player.recoilYaw;
            const float rP = normal.state().player.recoilPitch;
            normal.step({BTN_FIRE | BTN_AIM, -rY, -0.05f - rP});
            for (const ProgressEvent& e : normal.progressEvents()) {
                if (e.kind == ProgressEvent::Kind::Kill) xpNorm += e.xp;
            }
            if (!normal.state().soldiers[static_cast<std::size_t>(eNorm)].alive) break;
        }
        for (int t = 0; t < 240; ++t) {
            const float rY = hardcore.state().player.recoilYaw;
            const float rP = hardcore.state().player.recoilPitch;
            hardcore.step({BTN_FIRE | BTN_AIM, -rY, -0.05f - rP});
            for (const ProgressEvent& e : hardcore.progressEvents()) {
                if (e.kind == ProgressEvent::Kind::Kill) {
                    xpHc += e.xp;
                    if (e.hardcore) hcFlagFound = true;
                }
            }
            if (!hardcore.state().soldiers[static_cast<std::size_t>(eHc)].alive) break;
        }
        REQUIRE(xpNorm > 0);
        CHECK(hcFlagFound);
        CHECK(xpHc == static_cast<int>(std::lround(static_cast<float>(xpNorm) * (1.0f + hc.xpBonus))));
        CHECK(xpHc == xpNorm * 3);
    }

    // 3. Enemy damage (1.75x) in real game ticks
    {
        auto hitValues = std::make_shared<Values>(*values);
        hitValues->soldier.hitClose = 1.0f;
        hitValues->soldier.hitDistant = 1.0f;
        hitValues->soldier.hitMoving = 1.0f;
        hitValues->soldier.reactionTime = 0.0f;
        hitValues->perception.detectClose = 0.01f;
        hitValues->perception.detectDistant = 0.01f;

        Game normal(emptyWavesMap(), hitValues, 42);
        normal.stopWaves();
        normal.setArmor(0.0f);
        Game hardcore(emptyWavesMap(), hitValues, 42);
        hardcore.stopWaves();
        hardcore.setHardcore(true);
        hardcore.setArmor(0.0f);

        REQUIRE(normal.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI) >= 0);
        REQUIRE(hardcore.spawnEnemy(EnemyType::Soldier, {0.0f, 0.0f, 8.0f}, PI) >= 0);
        normal.setEnemiesStandStill(true);
        hardcore.setEnemiesStandStill(true);

        float firstDmgNorm = 0.0f;
        float firstDmgHc = 0.0f;
        const float startNorm = normal.state().player.health;
        const float startHc = hardcore.state().player.health;
        for (int t = 0; t < 180; ++t) {
            normal.step({});
            if (normal.state().player.health < startNorm) {
                firstDmgNorm = startNorm - normal.state().player.health;
                break;
            }
        }
        for (int t = 0; t < 180; ++t) {
            hardcore.step({});
            if (hardcore.state().player.health < startHc) {
                firstDmgHc = startHc - hardcore.state().player.health;
                break;
            }
        }
        REQUIRE(firstDmgNorm > 0.5f);
        CHECK(firstDmgHc == doctest::Approx(firstDmgNorm * hc.enemyDamageFactor).epsilon(0.02f));
    }

    // 4. Hardcore wave start marks ProgressEvent::hardcore -> trophy counts up
    {
        Game hardcore(buildIndustrialMap(), values, 5);
        hardcore.setHardcore(true);
        Progress prog;
        bool waveHardcoreSeen = false;
        for (int t = 0; t < seconds(values->waves.prepTime) + 5; ++t) {
            hardcore.step({});
            for (const ProgressEvent& e : hardcore.progressEvents()) {
                if (e.kind == ProgressEvent::Kind::Wave && e.hardcore) waveHardcoreSeen = true;
                recordProgressEvent(prog, *values, e);
            }
        }
        CHECK(waveHardcoreSeen);
        CHECK(trophyLockReason(*values, prog, "trophy_hardcore_skull").find("1 / 10") != std::string::npos);
    }
}

TEST_CASE("Hardcore Co-op: Friendly Fire (bullets, downed, anti-XP-farm, grenade, knife, flashbang, flamethrower)") {
    const auto values = loadTestValues();
    Loadout lo;
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = true;
    active[1] = true;

    auto aimAtTeammate = [](const Game& g, int from, int to, float pitch = -0.10f) {
        const Vec3 a = g.stateForPlayer(from).player.pos;
        const Vec3 b = g.stateForPlayer(to).player.pos;
        Input inp;
        inp.yaw = std::atan2(b.x - a.x, b.z - a.z);
        inp.pitch = pitch;
        return inp;
    };

    // 1. Normal co-op (not hardcore): shots at teammates deal NO damage.
    {
        Game normal(emptyWavesMap(), values, 71, lo);
        normal.enableCoop(true);
        REQUIRE(normal.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(normal.addCoopPlayer(1, "Freund", lo));
        normal.stopWaves();

        const float totalBefore = normal.stateForPlayer(1).player.health + normal.stateForPlayer(1).player.armor;
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        inp[0] = aimAtTeammate(normal, 0, 1);
        inp[0].buttons = BTN_FIRE | BTN_AIM;
        bool ffEventSeen = false;
        for (int t = 0; t < 15; ++t) {
            normal.stepCoop(inp, active);
            for (const Event& ev : normal.events()) {
                if (ev.kind == EventKind::FriendlyFireHit) ffEventSeen = true;
            }
        }
        const float totalAfter = normal.stateForPlayer(1).player.health + normal.stateForPlayer(1).player.armor;
        CHECK(totalAfter == doctest::Approx(totalBefore));
        CHECK_FALSE(ffEventSeen);
    }

    // 2. Hardcore co-op: bullets hurt & down teammates, but 0 kills/XP/killstreaks & 0 medic XP on revive.
    {
        Game hc(emptyWavesMap(), values, 73, lo);
        hc.enableCoop(true);
        hc.setHardcore(true);
        REQUIRE(hc.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(hc.addCoopPlayer(1, "Freund", lo));
        hc.stopWaves();

        const float totalBefore = hc.stateForPlayer(1).player.health + hc.stateForPlayer(1).player.armor;
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        bool shooterFf = false;
        bool victimFf = false;
        bool downFf = false;
        int ffProgressXp = 0;
        for (int t = 0; t < 180; ++t) {
            const GameState s0 = hc.stateForPlayer(0);
            inp[0] = aimAtTeammate(hc, 0, 1, -0.10f - s0.player.recoilPitch);
            inp[0].yaw -= s0.player.recoilYaw;
            inp[0].buttons = BTN_FIRE | BTN_AIM;
            hc.stepCoop(inp, active);
            for (const Event& ev : hc.events()) {
                if (ev.kind == EventKind::FriendlyFireHit) {
                    if (ev.player == 0 && (ev.value & 32) == 0) shooterFf = true;
                    if (ev.player == 1 && (ev.value & 32) != 0) victimFf = true;
                    if ((ev.value & 16) != 0) downFf = true;
                }
            }
            for (const ProgressEvent& fe : hc.progressEvents()) {
                ffProgressXp += fe.xp;
            }
            if (hc.stateForPlayer(1).player.downed) break;
        }
        const GameState s0After = hc.stateForPlayer(0);
        const GameState s1After = hc.stateForPlayer(1);
        CHECK(s1After.player.health + s1After.player.armor < totalBefore);
        REQUIRE(s1After.player.downed);
        CHECK_FALSE(s1After.player.dead);
        CHECK_FALSE(s1After.player.bledOut);
        CHECK(shooterFf);
        CHECK(victimFf);
        CHECK(downFf);
        // No kill, no XP, no hit stats, no killstreak progress from friendly fire!
        CHECK(s0After.hud.kills == 0);
        CHECK(s0After.hud.xpTotal == 0);
        CHECK(s0After.hud.damageSum == doctest::Approx(0.0f));
        CHECK(s0After.waves.hits == 0);
        CHECK(s0After.player.killstreak == 0);
        CHECK(ffProgressXp == 0);

        // Continuing to shoot the downed teammate does NOT finish them off early.
        for (int t = 0; t < 30; ++t) {
            inp[0] = aimAtTeammate(hc, 0, 1, -0.35f);
            inp[0].buttons = BTN_FIRE;
            hc.stepCoop(inp, active);
        }
        CHECK(hc.stateForPlayer(1).player.downed);
        CHECK_FALSE(hc.stateForPlayer(1).player.bledOut);

        // Reviving after friendly-fire down: teammate gets back up, but 0 medic XP (anti-XP-farm!).
        int reviveXp = 0;
        int reviveCounter = 0; // Player profile: after friendly-fire down, reviving does not count as a revive
        for (int t = 0; t < 260; ++t) {
            const Vec3 p0 = hc.stateForPlayer(0).player.pos;
            const Vec3 p1 = hc.stateForPlayer(1).player.pos;
            inp[0] = {};
            inp[1] = {};
            if (length(p1 - p0) > 1.6f) {
                inp[0].yaw = std::atan2(p1.x - p0.x, p1.z - p0.z);
                inp[0].buttons = BTN_FORWARD;
            } else {
                inp[0].buttons = BTN_PLATE;
            }
            hc.stepCoop(inp, active);
            for (const ProgressEvent& fe : hc.progressEvents()) {
                if (fe.kind == ProgressEvent::Kind::TeamBonus) reviveXp += fe.xp;
                if (fe.kind == ProgressEvent::Kind::Revive) ++reviveCounter;
            }
            if (!hc.stateForPlayer(1).player.downed) break;
        }
        CHECK_FALSE(hc.stateForPlayer(1).player.downed);
        CHECK(hc.stateForPlayer(0).hud.xpTotal == 0);
        CHECK(reviveXp == 0);
        CHECK(reviveCounter == 0);
    }

    // 3. Hardcore co-op: frag grenade, knife, flashbang & flamethrower apply as friendly fire.
    {
        // 3a. Frag grenade
        Game hcFrag(emptyWavesMap(), values, 79, lo);
        hcFrag.enableCoop(true);
        hcFrag.setHardcore(true);
        REQUIRE(hcFrag.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(hcFrag.addCoopPlayer(1, "Freund", lo));
        hcFrag.stopWaves();
        const float hpBefore = hcFrag.stateForPlayer(1).player.health + hcFrag.stateForPlayer(1).player.armor;
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        inp[0] = aimAtTeammate(hcFrag, 0, 1, -0.2f);
        inp[0].buttons = BTN_GRENADE;
        for (int t = 0; t < 240; ++t) {
            hcFrag.stepCoop(inp, active);
            if (hcFrag.stateForPlayer(1).player.health + hcFrag.stateForPlayer(1).player.armor < hpBefore - 1.0f) {
                break;
            }
        }
        CHECK(hcFrag.stateForPlayer(1).player.health + hcFrag.stateForPlayer(1).player.armor < hpBefore - 1.0f);

        // 3b. Knife (player 0 runs close and stabs)
        Game hcKnife(emptyWavesMap(), values, 83, lo);
        hcKnife.enableCoop(true);
        hcKnife.setHardcore(true);
        REQUIRE(hcKnife.addCoopPlayer(0, "Ammar", lo));
        REQUIRE(hcKnife.addCoopPlayer(1, "Freund", lo));
        hcKnife.stopWaves();
        const float mBefore = hcKnife.stateForPlayer(1).player.health + hcKnife.stateForPlayer(1).player.armor;
        for (int t = 0; t < 60; ++t) {
            inp[0] = aimAtTeammate(hcKnife, 0, 1, 0.0f);
            const float dist = length(hcKnife.stateForPlayer(1).player.pos - hcKnife.stateForPlayer(0).player.pos);
            inp[0].buttons = (dist > 1.5f) ? BTN_FORWARD : BTN_KNIFE;
            hcKnife.stepCoop(inp, active);
            if (hcKnife.stateForPlayer(1).player.health + hcKnife.stateForPlayer(1).player.armor < mBefore - 1.0f) {
                break;
            }
        }
        CHECK(hcKnife.stateForPlayer(1).player.health + hcKnife.stateForPlayer(1).player.armor < mBefore - 1.0f);

        // 3c. Flashbang (player 1 looks at player 0; fuse ~3.5 s -> cook until detonation in front of player 1)
        Loadout loFlash = lo;
        loFlash.tactical = TacticalKind::Flash;
        Game hcFlash(emptyWavesMap(), values, 89, loFlash);
        hcFlash.enableCoop(true);
        hcFlash.setHardcore(true);
        REQUIRE(hcFlash.addCoopPlayer(0, "Ammar", loFlash));
        REQUIRE(hcFlash.addCoopPlayer(1, "Freund", loFlash));
        hcFlash.stopWaves();
        bool flashed = false;
        for (int t = 0; t < 260; ++t) {
            inp[0] = aimAtTeammate(hcFlash, 0, 1, 0.0f);
            inp[1] = aimAtTeammate(hcFlash, 1, 0, 0.0f);
            inp[0].buttons = BTN_TACTICAL;
            hcFlash.stepCoop(inp, active);
            if (hcFlash.stateForPlayer(1).hud.flashblind > 0.1f) {
                flashed = true;
                break;
            }
        }
        CHECK(flashed);

        // 3d. M2 Flamethrower
        Loadout loFlame = lo;
        loFlame.primary = WeaponClass::Flamethrower;
        Game hcFlame(emptyWavesMap(), values, 97, loFlame);
        hcFlame.enableCoop(true);
        hcFlame.setHardcore(true);
        REQUIRE(hcFlame.addCoopPlayer(0, "Ammar", loFlame));
        REQUIRE(hcFlame.addCoopPlayer(1, "Freund", loFlame));
        hcFlame.stopWaves();
        const float fBefore = hcFlame.stateForPlayer(1).player.health + hcFlame.stateForPlayer(1).player.armor;
        for (int t = 0; t < 20; ++t) {
            inp[0] = aimAtTeammate(hcFlame, 0, 1, -0.08f);
            inp[0].buttons = BTN_FIRE;
            hcFlame.stepCoop(inp, active);
        }
        CHECK(hcFlame.stateForPlayer(1).player.health + hcFlame.stateForPlayer(1).player.armor < fBefore - 1.0f);
    }
}
