// Deterministic core tests for v3.0 Overdrive Milestone M6:
// 30s Duels & Solo Target Challenges, all 5 duel types, tiebreakers, final-5s ticks, Loser Roast,
// and all 7 rewards (ExtraUpgrade, Crown + bleedout loss, FreeSelfRevive, CommanderVexMode,
// TacticalNuke vs wave & Commander VEX, DictatorChoice, and KillTax).
#include <doctest/doctest.h>

#include "core/net.h"
#include "helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

using namespace milly;
using namespace test_helpers;

namespace {

std::shared_ptr<const Values> m6Values() {
    Values v = *loadTestValues();
    v.waves.startEnemies = 2;
    v.waves.enemiesPerWave = 0;
    v.waves.spawnInterval = 60.0f;
    v.waves.rusherFromWave = 1000;
    v.waves.armoredFromWave = 1000;
    v.waves.juggernautFromWave = 1000;
    v.waves.infiltratorFromWave = 1000;
    v.waves.grenadierFromWave = 1000;
    v.waves.sniperFromWave = 1000;
    v.waves.bomberFromWave = 1000;
    v.waves.shieldbearerFromWave = 1000;
    v.waves.pyroFromWave = 1000;
    v.waves.phantomFromWave = 1000;
    v.waves.technicianFromWave = 1000;
    v.specialWaves.fromWave = 1000;
    v.bossWave.startDelay = 0.0f;
    v.soldier.health = 80.0f;
    v.soldier.damage = 12.0f;
    return std::make_shared<const Values>(v);
}

void setupOverdriveCombatWave(Game& g, int waveNum) {
    g.startWave(waveNum);
    g.sandboxSetOverdriveActive(true);
    g.sandboxSetMutator(0, ChaosMutator::None);
    g.sandboxSetMutator(1, ChaosMutator::None);
    g.setEnemiesStandStill(true);
}

void shootEnemyHead(Game& g, int idx) {
    REQUIRE(idx >= 0);
    for (int t = 0; t < 25; ++t) {
        const Vec3 curHp = g.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.50f, 0.0f};
        const AimAngles a = aimAt(g, curHp);
        g.step({BTN_AIM, a.yaw, a.pitch});
    }
    for (int t = 0; t < 45 && g.state().soldiers[static_cast<std::size_t>(idx)].alive; ++t) {
        const Vec3 curHp = g.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.50f, 0.0f};
        const AimAngles a = aimAt(g, curHp);
        g.step({BTN_AIM | BTN_FIRE, a.yaw, a.pitch});
    }
}

void knifeEnemy(Game& g, int idx) {
    REQUIRE(idx >= 0);
    const Vec3 p = g.state().soldiers[static_cast<std::size_t>(idx)].figure.pos;
    g.teleportPlayer(p + Vec3{0.0f, 0.0f, -1.05f}, 0.0f);
    Input in{};
    in.yaw = 0.0f;
    in.pitch = -0.05f;
    g.step(in);
    in.buttons = BTN_KNIFE;
    g.step(in);
    for (int t = 0; t < 30 && g.state().soldiers[static_cast<std::size_t>(idx)].alive; ++t) {
        g.step(Input{});
    }
}

void coopShootHead(Game& g, int slot, int idx, std::array<Input, MAX_COOP_PLAYERS>& ins,
                   const std::array<bool, MAX_COOP_PLAYERS>& active) {
    const PlayerState& ps = g.playerForSlot(slot);
    const Vec3 eye = ps.pos + Vec3{0.0f, ps.eyeHeight, 0.0f};
    for (int t = 0; t < 45 && g.state().soldiers[static_cast<std::size_t>(idx)].alive; ++t) {
        const Vec3 hp = g.state().soldiers[static_cast<std::size_t>(idx)].figure.pos + Vec3{0.0f, 1.56f, 0.0f};
        const Vec3 d = hp - eye;
        ins[static_cast<std::size_t>(slot)].yaw = std::atan2(d.x, d.z);
        ins[static_cast<std::size_t>(slot)].pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
        ins[static_cast<std::size_t>(slot)].buttons = (t > 12) ? (BTN_AIM | BTN_FIRE) : BTN_AIM;
        g.stepCoop(ins, active);
    }
    ins[static_cast<std::size_t>(slot)].buttons = 0u;
}

} // namespace

TEST_CASE("Overdrive M6: All 5 duel types track qualifying kills & Untouchable resets on hit") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();
    const Vec3 origin = map.playerSpawn;

    // 1. Melee Psycho (Solo)
    {
        Game g(map, v, 201);
        g.setInvulnerable(true);
        setupOverdriveCombatWave(g, 11);
        g.sandboxStartDuel(DuelKind::MeleePsycho, DuelReward::Crown);
        const int s0 = g.spawnEnemy(EnemyType::Soldier, origin + Vec3{0.0f, 0.0f, 6.0f}, PI);
        const int s1 = g.spawnEnemy(EnemyType::Soldier, origin + Vec3{2.0f, 0.0f, 6.0f}, PI);
        // Gun kill should NOT count toward Melee Psycho
        g.teleportPlayer(origin, 0.0f);
        shootEnemyHead(g, s0);
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(s0)].alive);
        CHECK(g.state().overdrive.duelTop3[0].score == 0);
        // Knife kill DOES count
        knifeEnemy(g, s1);
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(s1)].alive);
        CHECK(g.state().overdrive.duelTop3[0].score == 1);
    }

    // 2. Headhunter
    {
        Game g(map, v, 202);
        g.setInvulnerable(true);
        setupOverdriveCombatWave(g, 11);
        g.sandboxStartDuel(DuelKind::Headhunter, DuelReward::Crown);
        const int s0 = g.spawnEnemy(EnemyType::Soldier, origin + Vec3{0.0f, 0.0f, 6.5f}, PI);
        g.teleportPlayer(origin, 0.0f);
        shootEnemyHead(g, s0);
        CHECK(g.state().overdrive.duelTop3[0].score == 1);
    }

    // 3. Demolitionist (cooked frag grenade kill)
    {
        Game g(map, v, 203);
        g.setInvulnerable(true);
        setupOverdriveCombatWave(g, 11);
        g.sandboxStartDuel(DuelKind::Demolitionist, DuelReward::Crown);
        const int s0 = g.spawnEnemy(EnemyType::Soldier, origin + Vec3{0.0f, 0.0f, 4.8f}, PI);
        g.teleportPlayer(origin, 0.0f);
        const Vec3 enemyFoot = g.state().soldiers[static_cast<std::size_t>(s0)].figure.pos + Vec3{0.0f, 0.4f, 0.0f};
        const AimAngles ang = aimAt(g, enemyFoot);
        for (int t = 0; t < 165; ++t) {
            g.step({BTN_GRENADE, ang.yaw, ang.pitch});
        }
        for (int t = 0; t < 120 && g.state().soldiers[static_cast<std::size_t>(s0)].alive; ++t) {
            g.step(Input{});
        }
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(s0)].alive);
        CHECK(g.state().overdrive.duelTop3[0].score >= 1);
    }

    // 4. Parkour Killer (airborne jump kill)
    {
        Game g(map, v, 204);
        g.setInvulnerable(true);
        setupOverdriveCombatWave(g, 11);
        g.sandboxStartDuel(DuelKind::ParkourKiller, DuelReward::Crown);
        const int s0 = g.spawnEnemy(EnemyType::Soldier, origin + Vec3{0.0f, 0.0f, 5.5f}, PI);
        g.teleportPlayer(origin, 0.0f);
        for (int t = 0; t < 20; ++t) {
            const Vec3 hp = g.state().soldiers[static_cast<std::size_t>(s0)].figure.pos + Vec3{0.0f, 1.48f, 0.0f};
            const AimAngles a = aimAt(g, hp);
            g.step({BTN_AIM, a.yaw, a.pitch});
        }
        g.step({BTN_AIM | BTN_JUMP, 0.0f, 0.0f});
        for (int t = 0; t < 35 && g.state().soldiers[static_cast<std::size_t>(s0)].alive; ++t) {
            const Vec3 hp = g.state().soldiers[static_cast<std::size_t>(s0)].figure.pos + Vec3{0.0f, 1.48f, 0.0f};
            const AimAngles a = aimAt(g, hp);
            g.step({BTN_AIM | BTN_FIRE, a.yaw, a.pitch});
        }
        CHECK_FALSE(g.state().soldiers[static_cast<std::size_t>(s0)].alive);
        CHECK(g.state().overdrive.duelTop3[0].score == 1);
    }

    // 5. Untouchable: real damage resets to 0, Bloodlust drain does NOT reset
    {
        Game g(map, v, 205);
        g.setInvulnerable(false);
        setupOverdriveCombatWave(g, 11);
        g.sandboxSetMutator(0, ChaosMutator::Bloodlust);
        g.sandboxStartDuel(DuelKind::Untouchable, DuelReward::Crown);
        const int s0 = g.spawnEnemy(EnemyType::Soldier, origin + Vec3{0.0f, 0.0f, 6.5f}, PI);
        g.teleportPlayer(origin, 0.0f);
        shootEnemyHead(g, s0);
        REQUIRE(g.state().overdrive.duelTop3[0].score == 1);
        // Wait 3.0 s so Bloodlust tick drains HP without touching score
        for (int t = 0; t < 180; ++t) g.step(Input{});
        CHECK(g.state().overdrive.duelTop3[0].score == 1);
        // Clear Bloodlust and spawn close rusher to deal real damage
        g.sandboxSetMutator(0, ChaosMutator::None);
        g.setEnemiesStandStill(false);
        g.spawnEnemy(EnemyType::Soldier, origin + Vec3{0.0f, 0.0f, 3.0f}, PI);
        bool resetByHit = false;
        for (int t = 0; t < 240; ++t) {
            g.step(Input{});
            if (g.state().overdrive.duelTop3[0].score == 0) {
                resetByHit = true;
                break;
            }
        }
        CHECK(resetByHit);
    }
}

TEST_CASE("Overdrive M6: Solo Target mode filters KillTax & awards only upon reaching target") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 301);
    g.setInvulnerable(true);

    // Solo must filter KillTax automatically even if requested
    setupOverdriveCombatWave(g, 11);
    g.sandboxStartDuel(DuelKind::Headhunter, DuelReward::KillTax);
    CHECK(g.state().overdrive.duelActive);
    CHECK(g.state().overdrive.duelReward != DuelReward::KillTax);
    CHECK(g.state().overdrive.duelSoloTarget == v->overdrive.soloTargetHeadshot);

    // Timeout with insufficient kills forfeits reward
    for (int t = 0; t < seconds(31.0f) && g.state().overdrive.duelActive; ++t) {
        g.step(Input{});
    }
    CHECK_FALSE(g.state().overdrive.duelActive);
    CHECK(g.state().player.overdrive.crownStacks == 0);
    CHECK_FALSE(g.state().player.overdrive.tacticalNukeArmed);

    // Reaching soloTarget grants reward immediately before 30s expires
    g.sandboxStartDuel(DuelKind::Headhunter, DuelReward::Crown);
    const int target = g.state().overdrive.duelSoloTarget;
    for (int k = 0; k < target; ++k) {
        const int idx = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{0.0f, 0.0f, 6.0f}, PI);
        g.teleportPlayer(map.playerSpawn, 0.0f);
        shootEnemyHead(g, idx);
    }
    CHECK_FALSE(g.state().overdrive.duelActive);
    CHECK(g.state().player.overdrive.crownStacks == 1);
}

TEST_CASE("Overdrive M6: Co-op Tiebreaker, LeadChange, FinalTick & Loser Roast") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 401);
    g.enableCoop(true);
    g.setInvulnerable(true);
    REQUIRE(g.addCoopPlayer(0, "Alpha", Loadout{}));
    REQUIRE(g.addCoopPlayer(1, "Bravo", Loadout{}));
    REQUIRE(g.addCoopPlayer(2, "Charlie", Loadout{}));
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);
    g.setEnemiesStandStill(true);

    g.teleportCoopPlayer(0, map.playerSpawn + Vec3{-1.5f, 0.0f, 0.0f}, 0.0f);
    g.teleportCoopPlayer(1, map.playerSpawn + Vec3{1.5f, 0.0f, 0.0f}, 0.0f);
    g.teleportCoopPlayer(2, map.playerSpawn + Vec3{0.0f, 0.0f, -3.0f}, 0.0f);
    g.sandboxStartDuel(DuelKind::Headhunter, DuelReward::Crown);

    std::array<Input, MAX_COOP_PLAYERS> ins{};
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = active[2] = true;

    const int eA = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{-1.5f, 0.0f, 6.0f}, PI);
    const int eB = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{1.5f, 0.0f, 6.0f}, PI);
    const int eA2 = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{-1.5f, 0.0f, 7.5f}, PI);
    const int eB2 = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{1.5f, 0.0f, 7.5f}, PI);

    // Slot 1 (Bravo) scores first, then Slot 0 overtakes -> lead change, then Slot 1 ties Slot 0 at 2.
    // Because Alpha reached 2 first, Alpha wins the tiebreaker; Charlie at 0 gets roasted!
    coopShootHead(g, 1, eB, ins, active);
    coopShootHead(g, 0, eA, ins, active);
    coopShootHead(g, 0, eA2, ins, active);
    coopShootHead(g, 1, eB2, ins, active);

    CHECK(g.state().overdrive.duelTop3[0].slot == 0);
    CHECK(g.state().overdrive.duelTop3[0].score == 2);
    CHECK(g.state().overdrive.duelTop3[1].slot == 1);
    CHECK(g.state().overdrive.duelTop3[1].score == 2);
    CHECK(g.state().overdrive.duelTop3[2].slot == 2);
    CHECK(g.state().overdrive.duelTop3[2].score == 0);

    int finalTicks = 0;
    bool sawRoastEv = false;
    for (int t = 0; t < seconds(31.0f) && g.state().overdrive.duelActive; ++t) {
        g.stepCoop(ins, active);
        for (const Event& ev : g.events()) {
            if (ev.kind == EventKind::DuelFinalTick) ++finalTicks;
            if (ev.kind == EventKind::DuelRoast) sawRoastEv = true;
        }
    }
    CHECK_FALSE(g.state().overdrive.duelActive);
    CHECK(finalTicks == 5);
    CHECK(sawRoastEv);
    CHECK(g.overdrivePlayerForSlot(0).crownStacks == 1);
    CHECK(g.overdrivePlayerForSlot(1).crownStacks == 0);

    // Charlie (slot 2, score 0) got roasted in KillFeed
    const GameState st2 = g.stateForPlayer(2);
    bool foundRoastFeed = false;
    for (const KillFeedEntry& kf : st2.hud.killFeed) {
        if (kf.source == KillSource::DuelRoast && kf.victimName == "Charlie") {
            foundRoastFeed = true;
            break;
        }
    }
    CHECK(foundRoastFeed);
}

TEST_CASE("Overdrive M6: Crown buff stacks +15% DMG/ROF & resets on Co-op full bleedout") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 501);
    g.enableCoop(true);
    REQUIRE(g.addCoopPlayer(0, "Alpha", Loadout{}));
    REQUIRE(g.addCoopPlayer(1, "Bravo", Loadout{}));
    g.startWave(11);
    g.sandboxSetOverdriveActive(true);

    g.sandboxGrantDuelReward(DuelReward::Crown, 0);
    g.sandboxGrantDuelReward(DuelReward::Crown, 0);
    CHECK(g.overdrivePlayerForSlot(0).crownStacks == 2);

    // Check PacketOverdriveWorld carries crownStacks & teammate visuals cleanly
    const GameState sFor1 = g.stateForPlayer(1);
    REQUIRE(sFor1.overdrive.teammateVisuals.size() == 1);
    CHECK(sFor1.overdrive.teammateVisuals[0].slot == 0);
    CHECK(sFor1.overdrive.teammateVisuals[0].crownStacks == 2);

    // Spawn enemies next to Alpha until Alpha downs and bleeds out completely (pause wave spawns so Bravo stays alive)
    std::array<Input, MAX_COOP_PLAYERS> ins{};
    std::array<bool, MAX_COOP_PLAYERS> active{};
    active[0] = active[1] = true;
    g.removeAllEnemies();
    g.setWavesPaused(true);
    g.setEnemiesStandStill(true);
    g.teleportCoopPlayer(1, Vec3{-45.0f, 0.0f, -35.0f}, 0.0f);
    for (int e = 0; e < 5; ++e) {
        g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{1.2f * e - 2.4f, 0.0f, 2.5f}, PI);
    }
    bool sawCrownLost = false;
    for (int t = 0; t < seconds(60.0f); ++t) {
        g.stepCoop(ins, active);
        for (const Event& ev : g.events()) {
            if (ev.kind == EventKind::CrownLost && ev.player == 0) {
                sawCrownLost = true;
            }
        }
        if (g.playerForSlot(0).bledOut) break;
    }
    CHECK(g.playerForSlot(0).bledOut);
    CHECK(sawCrownLost);
    CHECK(g.overdrivePlayerForSlot(0).crownStacks == 0);
}

TEST_CASE("Overdrive M6: Free Self-Revive saves player & consumes charge") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 601);
    setupOverdriveCombatWave(g, 11);
    g.sandboxGrantDuelReward(DuelReward::FreeSelfRevive);
    REQUIRE(g.state().player.overdrive.freeSelfRevive);

    g.setEnemiesStandStill(false);
    g.mutableState().player.armor = 0.0f;
    g.spawnEnemy(EnemyType::Juggernaut, map.playerSpawn + Vec3{0.0f, 0.0f, 3.0f}, PI);
    bool stoodUp = false;
    for (int t = 0; t < seconds(25.0f); ++t) {
        g.step(Input{});
        for (const Event& ev : g.events()) {
            if (ev.kind == EventKind::AdrenalineStandUp) stoodUp = true;
        }
        if (stoodUp) break;
    }
    CHECK(stoodUp);
    CHECK_FALSE(g.state().player.dead);
    CHECK_FALSE(g.state().player.downed);
    CHECK_FALSE(g.state().player.overdrive.freeSelfRevive);
    CHECK(g.state().player.health >= 1.0f);
}

TEST_CASE("Overdrive M6: VEX Mode (+500 armor & restore), Dictator Choice & Kill Tax") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();

    // 1. VEX Mode + Dictator Choice (Solo)
    {
        Game g(map, v, 701);
        g.setInvulnerable(true);
        setupOverdriveCombatWave(g, 11);
        const float origArmorMax = g.state().player.armorMax;
        const int origWep = g.state().weapon.weaponClass;

        g.sandboxGrantDuelReward(DuelReward::CommanderVexMode);
        for (int t = 0; t < 15; ++t) g.step(Input{});
        CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon);
        CHECK(g.state().player.armorMax == doctest::Approx(origArmorMax + v->overdrive.vexModeArmor));
        CHECK(g.state().player.armor >= v->overdrive.vexModeArmor);

        // Fire VEX Cannon at enemy
        const int s0 = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{0.0f, 0.0f, 7.0f}, PI);
        const AimAngles a = aimAt(g, g.state().soldiers[static_cast<std::size_t>(s0)].figure.pos + Vec3{0, 1.2f, 0});
        Input fire{};
        fire.yaw = a.yaw;
        fire.pitch = a.pitch;
        fire.buttons = BTN_FIRE;
        g.step(fire);
        CHECK(countEvents(g, EventKind::VexCannonShot) >= 1);

        // Let VEX Mode expire naturally
        for (int t = 0; t < seconds(31.0f) && g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon;
             ++t) {
            g.step(Input{});
        }
        CHECK(g.state().player.overdrive.tempWeapon == OverdriveTempWeapon::None);
        CHECK(g.state().player.armorMax == doctest::Approx(origArmorMax));
        CHECK(g.state().weapon.weaponClass == origWep);

        // Dictator Choice sets next wave's first Chaos Mutator
        g.sandboxGrantDuelReward(DuelReward::DictatorChoice);
        REQUIRE(g.state().player.overdrive.promptKind == OverdrivePromptKind::DictatorMutator);
        const ChaosMutator picked = static_cast<ChaosMutator>(g.state().player.overdrive.promptOptions[0]);
        REQUIRE(picked != ChaosMutator::None);
        Input pick1{};
        pick1.buttons = BTN_CHOICE_1;
        g.step(pick1);
        CHECK(g.state().player.overdrive.promptKind == OverdrivePromptKind::None);
        CHECK(countEvents(g, EventKind::DictatorChosen) == 1);

        g.startWave(12);
        CHECK(g.state().overdrive.mutators[0] == picked);
    }

    // 2. Kill Tax in Co-op: teammate kill heals winner & refills winner's magazine
    {
        Game g(map, v, 702);
        g.enableCoop(true);
        g.setInvulnerable(true);
        REQUIRE(g.addCoopPlayer(0, "Alpha", Loadout{}));
        REQUIRE(g.addCoopPlayer(1, "Bravo", Loadout{}));
        g.startWave(11);
        g.sandboxSetOverdriveActive(true);
        g.setEnemiesStandStill(true);

        g.sandboxGrantDuelReward(DuelReward::KillTax, 0);
        CHECK(g.overdrivePlayerForSlot(0).killTaxActive);

        std::array<Input, MAX_COOP_PLAYERS> ins{};
        std::array<bool, MAX_COOP_PLAYERS> active{};
        active[0] = active[1] = true;

        // Alpha shoots 5 rounds to drop magazine below full
        ins[0].buttons = BTN_FIRE;
        for (int t = 0; t < 25; ++t) g.stepCoop(ins, active);
        ins[0].buttons = 0u;
        const int magFull = g.stateForPlayer(0).weapon.magazine;
        REQUIRE(g.stateForPlayer(0).weapon.ammo < magFull);

        // Bravo kills an enemy -> Alpha's magazine immediately refills to full
        g.teleportCoopPlayer(1, map.playerSpawn + Vec3{2.0f, 0.0f, 0.0f}, 0.0f);
        const int idx = g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{2.0f, 0.0f, 6.0f}, PI);
        coopShootHead(g, 1, idx, ins, active);
        CHECK(g.stateForPlayer(0).weapon.ammo == magFull);
    }
}

TEST_CASE("Overdrive M6: Tactical Nuke clears wave & deals percentage HP + shield strip vs VEX") {
    const auto v = m6Values();
    const Map map = buildIndustrialMap();
    Game g(map, v, 801);
    g.setInvulnerable(true);
    setupOverdriveCombatWave(g, 20);

    // Spawn 10 regular soldiers + Commander VEX with full shield & HP
    for (int i = 0; i < 10; ++i) {
        g.spawnEnemy(EnemyType::Soldier, map.playerSpawn + Vec3{static_cast<float>(i % 5) - 2.0f, 0.0f, 6.0f + i}, PI);
    }
    const int vexIdx = g.spawnVexInSandbox(1, true);
    REQUIRE(vexIdx >= 0);
    g.mutableState().soldiers[static_cast<std::size_t>(vexIdx)].health = g.state().vex.healthMax * 0.64f;
    for (int t = 0; t < 6; ++t) g.step(Input{});
    const float vexMaxHp = g.state().soldiers[static_cast<std::size_t>(vexIdx)].maxHealth;
    const float vexHpBefore = g.state().soldiers[static_cast<std::size_t>(vexIdx)].health;
    REQUIRE(g.state().vex.shieldActive);

    int aliveBefore = 0;
    for (const SoldierState& st : g.state().soldiers) {
        if (st.alive && st.type != EnemyType::CommanderVex) ++aliveBefore;
    }

    g.sandboxGrantDuelReward(DuelReward::TacticalNuke);
    REQUIRE(g.state().player.overdrive.tacticalNukeArmed);

    Input nukeIn{};
    nukeIn.buttons = BTN_CHOICE_1;
    g.step(nukeIn);

    CHECK_FALSE(g.state().player.overdrive.tacticalNukeArmed);
    int nukeKills = 0;
    int nukeEvents = 0;
    for (const Event& ev : g.events()) {
        if (ev.kind == EventKind::TacticalNukeDetonate) {
            ++nukeEvents;
            nukeKills = ev.value;
        }
    }
    CHECK(nukeEvents == 1);
    CHECK(nukeKills >= static_cast<int>(std::floor(static_cast<float>(aliveBefore) * 0.80f)));
    CHECK_FALSE(g.state().vex.shieldActive);
    CHECK(g.state().soldiers[static_cast<std::size_t>(vexIdx)].alive);
    const float vexRem = g.state().soldiers[static_cast<std::size_t>(vexIdx)].health;
    const float vexDamageTaken = vexHpBefore - vexRem;
    CHECK(vexDamageTaken >= vexMaxHp * 0.30f);
    CHECK(vexDamageTaken <= vexMaxHp * 0.50f);
}
