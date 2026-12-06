// Overdrive v3.0 Milestone M7 tests:
// Progression stats, 6 Overdrive medals (33 -> 39), 3 Round Awards,
// PacketOverdriveWorld stats sync, OVERDRIVE Banner & Hazard Trophy Charm unlocks.
#include <doctest/doctest.h>

#include "core/game.h"
#include "core/net.h"
#include "core/progress.h"
#include "helpers.h"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace milly;
using namespace test_helpers;

namespace {

Map openOverdriveMap() {
    Map m = buildIndustrialMap();
    m.waves = true;
    return m;
}

void clearRemainingWave(Game& g) {
    g.testClearRegularWave();
    g.step({0u, 0.0f, 0.0f});
}

void keepCombatWaveActive(Game& g) {
    g.stopWaves();
    g.setWavesPaused(false);
    g.mutableState().waves.phase = WavePhase::Combat;
    g.mutableState().waves.left = 50;
    g.mutableState().waves.total = 50;
}

} // namespace

TEST_CASE("Overdrive M7: stats persistence, legacy save compatibility, and Evacuation XP tracking") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;

    Progress p;
    CHECK(p.stats.evacuations == 0);
    CHECK(p.stats.bestOverdriveWave == 0);
    CHECK(p.stats.duelWins == 0);
    CHECK(p.stats.mysteryCrates == 0);

    ProgressEvent odWave;
    odWave.kind = ProgressEvent::Kind::OverdriveWave;
    odWave.wave = 18;
    recordProgressEvent(p, v, odWave);
    CHECK(p.stats.bestOverdriveWave == 18);
    CHECK(p.stats.bestWave == 18);

    ProgressEvent duelWin;
    duelWin.kind = ProgressEvent::Kind::DuelWin;
    duelWin.wave = 18;
    recordProgressEvent(p, v, duelWin);
    recordProgressEvent(p, v, duelWin);
    CHECK(p.stats.duelWins == 2);

    ProgressEvent crateOpen;
    crateOpen.kind = ProgressEvent::Kind::MysteryCrate;
    crateOpen.wave = 18;
    recordProgressEvent(p, v, crateOpen);
    CHECK(p.stats.mysteryCrates == 1);

    const int xpBefore = p.playerXp;
    ProgressEvent evac;
    evac.kind = ProgressEvent::Kind::Evacuation;
    evac.wave = 15;
    evac.xp = 3000;
    recordProgressEvent(p, v, evac);
    CHECK(p.stats.evacuations == 1);
    CHECK(p.stats.bestOverdriveWave == 18);
    CHECK(p.playerXp == xpBefore + 3000);

    const std::string saved = toText(p);
    CHECK(saved.find("evacuations = 1") != std::string::npos);
    CHECK(saved.find("best_overdrive_wave = 18") != std::string::npos);
    CHECK(saved.find("duel_wins = 2") != std::string::npos);
    CHECK(saved.find("mystery_crates = 1") != std::string::npos);

    Progress reloaded;
    std::string err;
    REQUIRE_MESSAGE(progressFromText(saved, &reloaded, &err), err);
    CHECK(reloaded.stats.evacuations == 1);
    CHECK(reloaded.stats.bestOverdriveWave == 18);
    CHECK(reloaded.stats.duelWins == 2);
    CHECK(reloaded.stats.mysteryCrates == 1);
    CHECK(reloaded.playerXp == p.playerXp);

    // Legacy v2 save without M7 fields loads cleanly with zeroed Overdrive stats.
    Progress legacy;
    const std::string legacyToml =
        "version = 1\n"
        "player_xp = 12345\n"
        "[stats]\n"
        "matches = 4\n"
        "best_wave = 10\n";
    REQUIRE_MESSAGE(progressFromText(legacyToml, &legacy, &err), err);
    CHECK(legacy.stats.evacuations == 0);
    CHECK(legacy.stats.bestOverdriveWave == 0);
    CHECK(legacy.stats.duelWins == 0);
    CHECK(legacy.stats.mysteryCrates == 0);
}

TEST_CASE("Overdrive M7: cosmetics (OVERDRIVE banner & Hazard trophy charm) unlock and persist") {
    const auto valuesPtr = loadTestValues();
    const Values& v = *valuesPtr;

    const ProfileItemValues* odBanner = findProfileItem(v, "banner_overdrive");
    REQUIRE(odBanner != nullptr);
    CHECK(odBanner->kind == ProfileKind::Banner);
    CHECK(odBanner->num == 12);
    CHECK(odBanner->condition == ProfileCondition::Evacuations);
    CHECK(odBanner->target == 1);
    CHECK(odBanner->pattern == "camo_hazard");

    Progress prog;
    CHECK_FALSE(isProfileItemUnlocked(v, prog, "banner_overdrive"));
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_overdrive_hazard"));
    CHECK(profileLockReason(v, prog, "banner_overdrive").find("0 / 1") != std::string::npos);
    CHECK(trophyLockReason(v, prog, "trophy_overdrive_hazard").find("0 / 20") != std::string::npos);

    // Overdrive Wave 15 increments Hazard progress to 15/20 but does not unlock yet.
    ProgressEvent w15;
    w15.kind = ProgressEvent::Kind::OverdriveWave;
    w15.wave = 15;
    recordProgressEvent(prog, v, w15);
    CHECK_FALSE(isTrophyUnlocked(v, prog, "trophy_overdrive_hazard"));
    CHECK(trophyLockReason(v, prog, "trophy_overdrive_hazard").find("15 / 20") != std::string::npos);

    // Overdrive Wave 20 unlocks Hazard trophy charm with a Trophy notice.
    ProgressEvent w20;
    w20.kind = ProgressEvent::Kind::OverdriveWave;
    w20.wave = 20;
    const auto n20 = recordProgressEvent(prog, v, w20);
    CHECK(isTrophyUnlocked(v, prog, "trophy_overdrive_hazard"));
    CHECK(isPartUnlocked(v, prog, WeaponClass::AssaultRifle, "trophy_overdrive_hazard"));
    CHECK(trophyLockReason(v, prog, "trophy_overdrive_hazard").empty());
    bool sawTrophyNotice = false;
    for (const ProgressNotice& m : n20) {
        if (m.kind == ProgressNotice::Kind::Trophy && m.itemId == "trophy_overdrive_hazard") {
            sawTrophyNotice = true;
        }
    }
    CHECK(sawTrophyNotice);

    // 1 Evacuation unlocks OVERDRIVE banner + survives NetAppearance roundtrip.
    ProgressEvent evac;
    evac.kind = ProgressEvent::Kind::Evacuation;
    evac.wave = 10;
    evac.xp = 1500;
    const auto nEvac = recordProgressEvent(prog, v, evac);
    CHECK(isProfileItemUnlocked(v, prog, "banner_overdrive"));
    CHECK(profileLockReason(v, prog, "banner_overdrive").empty());
    bool sawBannerNotice = false;
    for (const ProgressNotice& m : nEvac) {
        if (m.kind == ProgressNotice::Kind::Profile && m.itemId == "banner_overdrive") {
            sawBannerNotice = true;
        }
    }
    CHECK(sawBannerNotice);

    Appearance app;
    app.banner = "banner_overdrive";
    const Appearance clean = effectiveAppearance(app, v, &prog);
    CHECK(clean.banner == "banner_overdrive");
    const NetAppearance net = appearanceToNet(v, clean, 12);
    CHECK(appearanceFromNet(v, net).banner == "banner_overdrive");

    // Persistence roundtrip preserves both unlocks.
    Progress loaded;
    std::string err;
    REQUIRE_MESSAGE(progressFromText(toText(prog), &loaded, &err), err);
    CHECK(isProfileItemUnlocked(v, loaded, "banner_overdrive"));
    CHECK(isTrophyUnlocked(v, loaded, "trophy_overdrive_hazard"));
}

TEST_CASE("Overdrive M7: all 6 Overdrive medals (Extracted, Veteran, Crowned, DuelChampion, ClownSurvivor, DoubleChaos)") {
    const auto base = loadTestValues();
    auto values = std::make_shared<Values>(*base);
    values->waves.spawnInterval = 120.0f;
    values->handGrenade.fragCount = 6;
    values->overdrive.duelDuration = 20.0f;

    // 1. Extracted medal + ProgressEvent::Kind::Evacuation on completed extraction
    {
        Game g(openOverdriveMap(), values, 701);
        g.sandboxStartEvac();
        g.teleportPlayer(g.state().overdrive.evacZonePos, 0.0f);
        g.mutableState().overdrive.evacRemaining = 0.05f;
        bool sawEvacProgress = false;
        for (int i = 0; i < 8; ++i) {
            g.step({0u, 0.0f, 0.0f});
            for (const ProgressEvent& pe : g.progressEvents()) {
                if (pe.kind == ProgressEvent::Kind::Evacuation && pe.xp == 1500) {
                    sawEvacProgress = true;
                }
            }
        }
        CHECK(sawEvacProgress);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::Extracted)] == 1);
    }

    // 2. OverdriveVeteran (Wave 12 milestone, not Wave 11) & DoubleChaos (Wave 13+ 2 mutators, not 1 mutator)
    {
        Game g(openOverdriveMap(), values, 702);
        g.setInvulnerable(true);
        g.jumpToWave(11);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMutator(0, ChaosMutator::ChainReaction);
        g.sandboxSetMutator(1, ChaosMutator::None);
        clearRemainingWave(g);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::OverdriveVeteran)] == 0);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::DoubleChaos)] == 0);

        g.jumpToWave(12);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMutator(0, ChaosMutator::ChainReaction);
        g.sandboxSetMutator(1, ChaosMutator::None);
        clearRemainingWave(g);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::OverdriveVeteran)] == 1);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::DoubleChaos)] == 0);

        g.jumpToWave(21);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMutator(0, ChaosMutator::ChainReaction);
        g.sandboxSetMutator(1, ChaosMutator::ArtilleryPanic);
        clearRemainingWave(g);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::DoubleChaos)] == 1);
    }

    // 3. DuelChampion + Crowned medals & ProgressEvent::Kind::DuelWin
    {
        auto duelValues = std::make_shared<Values>(*values);
        duelValues->waves.spawnInterval = 60.0f;
        duelValues->waves.startEnemies = 2;
        duelValues->waves.enemiesPerWave = 0;
        duelValues->soldier.health = 80.0f;

        const Map map = openOverdriveMap();
        Game g(map, duelValues, 703);
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSetMutator(0, ChaosMutator::None);
        g.sandboxSetMutator(1, ChaosMutator::None);
        g.setInvulnerable(true);
        g.setEnemiesStandStill(true);
        g.sandboxStartDuel(DuelKind::Headhunter, DuelReward::Crown);
        const int target = std::max<int>(g.state().overdrive.duelSoloTarget, 1);

        bool sawDuelProgress = false;
        for (int k = 0; k < target; ++k) {
            const int idx = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{0.0f, 0.0f, 6.0f}, PI);
            REQUIRE(idx >= 0);
            g.teleportPlayer(map.playerSpawn, 0.0f);
            for (int t = 0; t < 25; ++t) {
                const Vec3 hp = g.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.50f, 0.0f};
                const AimAngles aim = aimAt(g, hp);
                g.step({BTN_AIM, aim.yaw, aim.pitch});
            }
            for (int t = 0; t < 45 && g.state().soldiers[static_cast<std::size_t>(idx)].alive; ++t) {
                const Vec3 hp = g.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.50f, 0.0f};
                const AimAngles aim = aimAt(g, hp);
                g.step({BTN_AIM | BTN_FIRE, aim.yaw, aim.pitch});
                for (const ProgressEvent& pe : g.progressEvents()) {
                    if (pe.kind == ProgressEvent::Kind::DuelWin) sawDuelProgress = true;
                }
            }
            runTicks(g, 0, 5);
        }
        CHECK(sawDuelProgress);
        CHECK(g.state().hud.duelWins == 1);
        CHECK(g.state().hud.maxCrownStacks == 1);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::DuelChampion)] == 1);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::Crowned)] == 1);
    }

    // 4. ClownSurvivor: 15s survival awards medal + MysteryCrate event; going downed cancels it (Co-op)
    {
        Game g(openOverdriveMap(), values, 704);
        keepCombatWaveActive(g);
        g.setInvulnerable(true);
        g.sandboxSetOverdriveActive(true);
        g.sandboxSpawnMysteryCrate(2, MysteryOutcome::ClownTrap);
        g.teleportPlayer(g.state().overdrive.cratePos, 0.0f);
        g.step({BTN_PLATE, 0.0f, 0.0f});
        REQUIRE(g.state().overdrive.crateOpening);

        bool sawCrateEvent = false;
        const int ticks = seconds(values->overdrive.crateRouletteDuration + 0.5f);
        for (int t = 0; t < ticks; ++t) {
            g.step({0u, 0.0f, 0.0f});
            for (const ProgressEvent& pe : g.progressEvents()) {
                if (pe.kind == ProgressEvent::Kind::MysteryCrate) sawCrateEvent = true;
            }
        }
        CHECK(sawCrateEvent);
        CHECK(g.state().hud.mysteryCrates == 1);
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::ClownSurvivor)] == 0);

        runTicks(g, 0, seconds(15.2f));
        CHECK(g.state().hud.medals[static_cast<std::size_t>(Medal::ClownSurvivor)] == 1);
    }
    {
        // Downed check in Co-op: Clown Trap timer cancels if opener is downed
        Game coop(openOverdriveMap(), values, 705);
        coop.enableCoop(true);
        REQUIRE(coop.addCoopPlayer(0, "Opener", Loadout{}));
        REQUIRE(coop.addCoopPlayer(1, "Buddy", Loadout{}));
        keepCombatWaveActive(coop);
        coop.sandboxSetOverdriveActive(true);
        coop.sandboxSpawnMysteryCrate(2, MysteryOutcome::ClownTrap);
        coop.teleportCoopPlayer(0, coop.state().overdrive.cratePos, 0.0f);

        const std::array<bool, MAX_COOP_PLAYERS> active = {true, true};
        std::array<Input, MAX_COOP_PLAYERS> inp{};
        inp[0].buttons = BTN_PLATE;
        coop.stepCoop(inp, active);
        REQUIRE(coop.state().overdrive.crateOpening);
        inp[0].buttons = 0;

        const int spinTicks = seconds(values->overdrive.crateRouletteDuration + 0.5f);
        for (int t = 0; t < spinTicks; ++t) coop.stepCoop(inp, active);
        CHECK(coop.playerForSlot(0).overdrive.roundMysteryCrates == 1);

        // Down player 0 with self-cooked frag grenades before 15s expires
        for (int gr = 0; gr < 6 && !coop.playerForSlot(0).downed; ++gr) {
            inp[0].buttons = BTN_GRENADE;
            for (int t = 0; t < 210 && !coop.playerForSlot(0).downed; ++t) {
                coop.stepCoop(inp, active);
            }
            inp[0].buttons = 0;
            coop.stepCoop(inp, active);
        }
        REQUIRE(coop.playerForSlot(0).downed);
        const int waitTicks = seconds(16.0f);
        for (int t = 0; t < waitTicks; ++t) coop.stepCoop(inp, active);
        CHECK(coop.state().overdrive.teammateVisuals.size() >= 1);
    }
}

TEST_CASE("Overdrive M7: Round Awards (DuelKing, ChaosMagnet, CrownBearer) & PacketOverdriveWorld roundtrip") {
    std::vector<RoundAwardPlayer> players;
    RoundAwardPlayer p0;
    p0.name = "Alice";
    p0.kills = 80;
    p0.headshots = 15;
    p0.damage = 8000;
    p0.duelWins = 3;
    p0.mysteryCrates = 1;
    p0.maxCrownStacks = 2;

    RoundAwardPlayer p1;
    p1.name = "Bob";
    p1.kills = 75;
    p1.headshots = 20;
    p1.damage = 7600;
    p1.duelWins = 1;
    p1.mysteryCrates = 4;
    p1.maxCrownStacks = 1;

    players.push_back(p0);
    players.push_back(p1);

    const std::vector<RoundAward> awards = computeRoundAwards(players, true, 4);
    bool hasDuelKing = false;
    bool hasCrownBearer = false;
    bool hasChaosMagnet = false;
    for (const RoundAward& a : awards) {
        if (a.kind == RoundAwardKind::DuelKing) {
            hasDuelKing = true;
            CHECK(a.playerName == "Alice");
            CHECK(a.value == 3);
        } else if (a.kind == RoundAwardKind::CrownBearer) {
            hasCrownBearer = true;
            CHECK(a.playerName == "Alice");
            CHECK(a.value == 2);
        } else if (a.kind == RoundAwardKind::ChaosMagnet) {
            hasChaosMagnet = true;
            CHECK(a.playerName == "Bob");
            CHECK(a.value == 4);
        }
    }
    CHECK(hasDuelKing);
    CHECK(hasCrownBearer);
    CHECK(hasChaosMagnet);

    PacketOverdriveWorld pkt;
    pkt.serverTick = 900;
    pkt.world.active = true;
    pkt.player.roundDuelWins = 3;
    pkt.player.roundMysteryCrates = 4;
    pkt.player.roundMaxCrownStacks = 2;
    OverdriveTeammateVisual tv;
    tv.slot = 1;
    tv.roundDuelWins = 1;
    tv.roundMysteryCrates = 2;
    tv.roundMaxCrownStacks = 1;
    pkt.world.teammateVisuals.push_back(tv);

    const auto bytes = packOverdriveWorld(pkt);
    PacketOverdriveWorld unpacked;
    REQUIRE(unpackOverdriveWorld(bytes.data(), bytes.size(), unpacked));
    CHECK(unpacked.player.roundDuelWins == 3);
    CHECK(unpacked.player.roundMysteryCrates == 4);
    CHECK(unpacked.player.roundMaxCrownStacks == 2);
    REQUIRE(unpacked.world.teammateVisuals.size() == 1);
    CHECK(unpacked.world.teammateVisuals[0].roundDuelWins == 1);
    CHECK(unpacked.world.teammateVisuals[0].roundMysteryCrates == 2);
    CHECK(unpacked.world.teammateVisuals[0].roundMaxCrownStacks == 1);
}
